#include "controller.h"
#include "geometry.h"
#include <QApplication>
#include <QScreen>
#include <QQuickView>
#include <QQuickItem>
#include <QQmlContext>
#include <QStandardPaths>
#include <QFileInfo>
#include <QDir>
#include <QUrl>
#include <QMimeDatabase>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QListWidget>
#include <QLabel>
#include <QFileDialog>
#include <QColorDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QMenu>
#include <QActionGroup>
#include <QWindow>
#include <QFile>
#include <KIO/OpenUrlJob>
#include <KIO/JobUiDelegateFactory>
#include <KService>
#include <KIO/ApplicationLauncherJob>
#include <LayerShellQt/Window>
#include <KIO/CopyJob>
#include <KIO/FileUndoManager>
#include <KIO/DeleteOrTrashJob>
#include <KIO/RenameFileDialog>
#include <KFileItem>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <KPropertiesDialog>
#include <QCollator>
#include "desktopicons.h"
#include <KDesktopFile>
#include <QDrag>
#include <QMimeData>
#include <cmath>

using namespace Fences;
namespace {
QVariantMap itemRecord(const QString &path,const QString &url) {
    static QMimeDatabase mime;
    QFileInfo info(path);
    QString name=info.fileName(),icon=info.isDir()?"folder":mime.mimeTypeForFile(info).iconName();
    // Desktop files (apps, and Type=Link files that may lack the suffix) carry their own name/icon.
    if(info.exists()&&mime.mimeTypeForFile(info).inherits("application/x-desktop")) {
        const KDesktopFile file(path);
        if(!file.readName().isEmpty())name=file.readName();
        if(!file.readIcon().isEmpty())icon=file.readIcon();
    }
    return {{"url",url},{"name",name},{"icon",icon},{"exists",info.exists()},{"directory",info.isDir()}};
}
QString asset(const QString &name) {
    const QString installed=QStandardPaths::locate(QStandardPaths::GenericDataLocation,"sector/"+name);
    if(!installed.isEmpty()) return installed;
    return QStringLiteral(FENCES_SOURCE_DIR)+"/"+(name=="panels.js" ? "app/" : "")+name;
}
QScreen *findScreen(const QString &name) {
    for(auto *s:QGuiApplication::screens()) if(s->name()==name)return s;
    return QGuiApplication::primaryScreen();
}
}
Controller::Controller(const QString &path,QObject *parent,const QString &desktopDirectory):QAbstractListModel(parent),m_store(path),
    m_desktopDirectory(QDir::cleanPath(desktopDirectory.isEmpty()?QStandardPaths::writableLocation(QStandardPaths::DesktopLocation):desktopDirectory)) {
    const auto result=m_store.load(m_doc,&m_error);
    m_blocked=result==FenceStore::LoadResult::Corrupt || result==FenceStore::LoadResult::NewerVersion;
    m_saveTimer.setSingleShot(true);m_saveTimer.setInterval(500);
    connect(&m_saveTimer,&QTimer::timeout,this,[this]{flush();});
    m_refreshTimer.setInterval(3000);
    connect(&m_refreshTimer,&QTimer::timeout,this,[this]{readDesktopConfig();if(!m_itemDragActive&&rowCount())emit dataChanged(index(0),index(rowCount()-1),{RecordRole});});
    setDesktopConfigPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/plasma-org.kde.plasma.desktop-appletsrc");
    m_refreshTimer.start();
    // Folder fences follow their folder live (debounced: a copy fires many events).
    m_folderRefresh.setSingleShot(true);m_folderRefresh.setInterval(150);
    connect(&m_folderWatch,&QFileSystemWatcher::directoryChanged,&m_folderRefresh,qOverload<>(&QTimer::start));
    connect(&m_folderRefresh,&QTimer::timeout,this,[this]{
        watchFolders();
        for(int i=0;i<rowCount();++i)if(!m_doc.fences[i].folder.isEmpty())emit dataChanged(index(i),index(i),{RecordRole});
    });
    watchFolders();
    if(qApp)qApp->installEventFilter(this);   // theme colour changes (themeColors)
}
Controller::~Controller(){if(m_saveTimer.isActive())flush();stopSurfaces();}
int Controller::rowCount(const QModelIndex &parent)const{return parent.isValid()?0:m_doc.fences.size();}
QHash<int,QByteArray> Controller::roleNames()const{return {{RecordRole,"record"}};}
QVariant Controller::data(const QModelIndex &i,int role)const {
    if(!i.isValid()||i.row()<0||i.row()>=rowCount()||role!=RecordRole)return {};
    return record(m_doc.fences[i.row()].id);
}
QVariantMap Controller::settings()const{return m_doc.settings.toJson().toVariantMap();}
QVariantMap Controller::themeColors()const{
    const QPalette p=QGuiApplication::palette();
    return {{"highlight",p.color(QPalette::Active,QPalette::Highlight)},{"highlightedText",p.color(QPalette::Active,QPalette::HighlightedText)},
            {"background",p.color(QPalette::Active,QPalette::Window)},{"text",p.color(QPalette::Active,QPalette::WindowText)}};
}
bool Controller::eventFilter(QObject *watched,QEvent *event){
    if(watched==qApp&&event->type()==QEvent::ApplicationPaletteChange)emit themeColorsChanged();
    return QAbstractListModel::eventFilter(watched,event);
}
QString Controller::effectiveScreen(const Fence &f)const {auto *s=findScreen(f.screen);return s?s->name():f.screen;}
QMargins Controller::clearance(QScreen *s)const {
    if(!s)return {};
    const QRect screen=s->geometry();QMargins result;
    for(const QRect &panel:m_panels) {
        const auto p=panel.intersected(screen);if(p.isEmpty())continue;
        if(p.width()>p.height()) {
            if(p.center().y()>screen.center().y())result.setBottom(qMax(result.bottom(),screen.bottom()-p.top()+1));
            else result.setTop(qMax(result.top(),p.bottom()-screen.top()+1));
        } else {
            if(p.center().x()>screen.center().x())result.setRight(qMax(result.right(),screen.right()-p.left()+1));
            else result.setLeft(qMax(result.left(),p.right()-screen.left()+1));
        }
    }
    if(m_doc.settings.panelClearance>=0)result.setBottom(m_doc.settings.panelClearance);
    return result;
}
QRect Controller::displayGeometry(const Fence &f)const {
    QScreen *s=findScreen(f.screen);const QSize area=s?s->geometry().size():QSize(1920,1080);
    QRect r=f.geometry;if(f.rolledUp)r.setHeight(38);
    return f.dock=="none"?Geometry::clamped(r,area):Geometry::docked(r,f.dock,area,clearance(s));
}
QVariantMap Controller::record(const QString &id)const {
    const Fence *f=m_doc.fence(id);if(!f)return {};
    const auto g=displayGeometry(*f);QVariantList items;
    QVariantList crumbs;bool missing=false;
    if(!f->folder.isEmpty()){
        const auto root=folderRoot(*f),current=folderCurrent(*f);
        missing=!QFileInfo(root).isDir();
        if(!missing)items=folderEntries(current);
        // Path bar: the folder's own name, then each folder browsed into.
        QString path=root;crumbs.append(QVariantMap{{"name",QFileInfo(root).fileName()},{"url",QUrl::fromLocalFile(root).toString(QUrl::FullyEncoded)}});
        for(const auto &part:QDir(root).relativeFilePath(current).split('/',Qt::SkipEmptyParts)){
            if(part==".")continue;path+="/"+part;
            crumbs.append(QVariantMap{{"name",part},{"url",QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)}});
        }
    } else for(const auto &url:f->items)items.append(itemRecord(QUrl(url).toLocalFile(),url));
    return {{"id",f->id},{"title",f->title},{"screen",effectiveScreen(*f)},
        {"x",g.x()},{"y",g.y()},{"width",g.width()},{"height",g.height()},
        {"dock",f->dock},{"locked",f->locked},{"rolledUp",f->rolledUp},{"closed",f->closed},
        {"followTheme",f->appearance.followTheme},{"color",f->appearance.color.isEmpty()?"#30343b":f->appearance.color},
        {"opacity",f->appearance.opacity<0?m_doc.settings.defaultOpacity:f->appearance.opacity},
        {"opacitySetting",f->appearance.opacity},{"titleCentered",f->titleCentered},{"titleButtons",f->titleButtons},{"hiddenTitleOpacity",f->hiddenTitleOpacity},{"hiddenTitle",f->hiddenTitle},{"hiddenOpacity",f->hiddenOpacity},
        {"iconSize",f->iconSize>0?f->iconSize:m_doc.settings.iconSize>0?m_doc.settings.iconSize
            :desktopIconSize(qMax(0,int(QGuiApplication::screens().indexOf(findScreen(f->screen)))))},{"iconSizeSetting",f->iconSize},
        {"folder",f->folder},{"folderOpensInDolphin",f->folderOpensInDolphin},{"crumbs",crumbs},{"folderMissing",missing},
        {"busy",!m_fenceDialogs.value(id).isNull()||!m_fenceMenus.value(id).isNull()},{"items",items}};
}
void Controller::notifyError(const QString &s){m_error=s;emit errorChanged();qWarning().noquote()<<s;}
void Controller::saveSoon(){if(!m_blocked)m_saveTimer.start();}
bool Controller::flush(){
    m_saveTimer.stop();if(m_blocked)return false;
    QString error;if(!m_store.save(m_doc,&error)){notifyError(error);return false;}return true;
}
bool Controller::isDesktopItem(const QString &input) const {
    const auto url=FenceDocument::normalizeUrl(input);
    if(url.isEmpty() || m_desktopDirectory.isEmpty())return false;
    const auto path=QUrl(url).toLocalFile();
    return path!=m_desktopDirectory && QFileInfo(path).path()==m_desktopDirectory;
}
QStringList Controller::droppedUrls(const QString &kdeList,const QStringList &urls) const {
    QStringList entries;
    for(const auto &line:kdeList.split(QLatin1Char('\n'))){const auto t=line.trimmed();if(!t.isEmpty()&&!t.startsWith(QLatin1Char('#')))entries<<t;}
    if(entries.size()!=urls.size())return urls;
    const auto desktop=QDir::cleanPath(m_desktopDirectory);
    QStringList result;
    for(int i=0;i<entries.size();++i){
        const QUrl u(entries[i]);
        if(u.scheme()==QLatin1String("desktop")){
            const auto path=QDir::cleanPath(desktop+QLatin1Char('/')+u.path());
            result<<(path.startsWith(desktop+QLatin1Char('/'))?QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded):urls[i]);
        }else result<<urls[i];
    }
    return result;
}
QString Controller::desktopEntryFor(const QString &url) const {
    // Dragging a desktop launcher that is a symlink offers its target (for
    // example /usr/share/applications/org.kde.konsole.desktop). Map it back to
    // the desktop entry, but only when exactly one entry links there. Only
    // launchers are offered this way; other files keep their own identity.
    const QUrl parsed(url);if(!parsed.isLocalFile()||!url.endsWith(QLatin1String(".desktop")))return url;
    const auto target=QFileInfo(parsed.toLocalFile()).absoluteFilePath();
    QString found;
    const auto entries=QDir(m_desktopDirectory).entryInfoList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);
    for(const auto &e:entries)if(e.isSymLink()&&QFileInfo(e.symLinkTarget()).absoluteFilePath()==target){
        if(!found.isEmpty())return url;
        found=QUrl::fromLocalFile(e.absoluteFilePath()).toString(QUrl::FullyEncoded);
    }
    return found.isEmpty()?url:FenceDocument::normalizeUrl(found);
}
void Controller::adoptDesktopEntries(){
    bool any=false;
    for(auto &f:m_doc.fences)for(auto &item:f.items){
        const auto entry=desktopEntryFor(item);
        if(entry==item)continue;
        bool taken=false;for(const auto &o:m_doc.fences)if(o.items.contains(entry))taken=true;
        if(taken)continue;
        item=entry;any=true;
    }
    if(any){emit dataChanged(index(0),index(rowCount()-1),{RecordRole});saveSoon();}
}
QStringList Controller::DesktopAssignments() const {
    QStringList urls;
    for(const auto &f:m_doc.fences)if(!f.closed&&f.folder.isEmpty())
        for(const auto &url:f.items)if(isDesktopItem(url))urls.append(FenceDocument::normalizeUrl(url));
    urls.removeDuplicates();urls.sort();return urls;
}
QString Controller::desktopUrl() const {return QUrl::fromLocalFile(m_desktopDirectory).toString(QUrl::FullyEncoded);}
void Controller::enableDesktopHiding(const QString &stateDirectory){
    // Stock Folder View re-places an icon that reappears in its first free
    // cell (Positioner::sourceRowsInserted overwrites the saved cell while the
    // folder is re-listed), so released icons land there, like a new file.
    m_hiding=std::make_unique<HiddenList>(m_desktopDirectory,stateDirectory+"/desktop-hidden.json");
    if(!m_blocked)adoptDesktopEntries(); // fences saved before launcher links were mapped
    m_hidingApplied.clear();m_hidingReleased=false;
    // Reconcile with the saved fences, including after a crash.
    m_hidingApplied={QStringLiteral("\n")}; syncDesktopHiding();
}
void Controller::syncDesktopHiding(){
    if(!m_hiding||m_hidingReleased||m_blocked)return;
    QStringList names;for(const auto &url:DesktopAssignments())names<<QUrl(url).fileName();
    if(names==m_hidingApplied)return;
    QString error;
    if(m_hiding->apply(names,&error))m_hidingApplied=names;
    else notifyError("Could not update the desktop's hidden-icon list: "+error);
}
bool Controller::DrawFence(){
    if(m_blocked||m_itemDragActive)return false;
    setDrawing(true);return true;
}
void Controller::cancelDrawing(){setDrawing(false);}
QString Controller::finishDrawing(const QString &screen,int x,int y,int width,int height){
    if(!m_drawing)return {};
    setDrawing(false);
    // A click or a tiny box cancels instead of making a fence.
    constexpr int smallest=24;
    if(width<smallest||height<smallest)return {};
    return CreateFenceAt(screen,x,y,width,height,true);
}
void Controller::setDrawing(bool on){
    if(m_drawing==on)return;
    m_drawing=on;
    // While drawing, the surfaces sit above windows and take the keyboard (Esc).
    using W=LayerShellQt::Window;
    for(auto *v:std::as_const(m_surfaces)){
        auto *layer=W::get(v);
        layer->setLayer(on?W::LayerOverlay:W::LayerBottom);
        layer->setKeyboardInteractivity(on?W::KeyboardInteractivityExclusive:W::KeyboardInteractivityOnDemand);
        if(on)v->requestActivate();
    }
    emit drawingChanged();
}
bool Controller::ReleaseDesktop(){
    if(!m_hiding)return true;
    QString error;
    if(!m_hiding->release(&error)){notifyError("Could not show desktop icons again: "+error);return false;}
    m_hidingReleased=true;m_hidingApplied.clear();return true;
}
void Controller::changed(const QString &id){
    emit DesktopAssignmentsChanged();
    syncDesktopHiding();
    saveSoon();
    if(m_itemDragActive){m_deferredChange=true;return;}
    int i=m_doc.indexOf(id);
    if(i>=0)emit dataChanged(index(i),index(i),{RecordRole});
    else if(rowCount())emit dataChanged(index(0),index(rowCount()-1),{RecordRole});
}
QString Controller::CreateFence(){
    if(m_blocked||m_itemDragActive)return {};
    QScreen *s=QGuiApplication::primaryScreen();
    const int offset=(rowCount()%6)*32;
    const QSize area=s?s->geometry().size():QSize(1920,1080);
    const int row=m_doc.fences.size();beginInsertRows({},row,row);
    const QString id=m_doc.addFence(s?s->name():QString(),QRect((area.width()-360)/2+offset,(area.height()-280)/3+offset,360,280));
    endInsertRows();
    changed(id);return id;
}
QString Controller::CreateFenceAt(const QString &screen,int x,int y,int width,int height,bool askName){
    if(m_blocked||m_itemDragActive)return {};
    QScreen *s=findScreen(screen);
    const QSize area=s?s->geometry().size():QSize(1920,1080);
    QRect r=Geometry::clamped(QRect(x,y,qMax(MinWidth,width),qMax(MinHeight,height)),area);
    const int row=m_doc.fences.size();beginInsertRows({},row,row);
    const QString id=m_doc.addFence(s?s->name():screen,r);
    endInsertRows();changed(id);
    if(askName)QTimer::singleShot(0,this,[this,id]{renameFenceDialog(id);});
    return id;
}
bool Controller::Rename(const QString &id,const QString &s){if(m_blocked||!m_doc.setTitle(id,s))return false;changed(id);return true;}
bool Controller::Dock(const QString &id,const QString &s){if(m_blocked||!m_doc.setDock(id,s))return false;changed(id);return true;}
bool Controller::Lock(const QString &id,bool b){if(m_blocked||!m_doc.setLocked(id,b))return false;changed(id);return true;}
bool Controller::RollUp(const QString &id,bool b){if(m_blocked||!m_doc.setRolledUp(id,b))return false;changed(id);return true;}
bool Controller::CloseFence(const QString &id){if(m_blocked||!m_doc.setClosed(id,true))return false;changed(id);return true;}
bool Controller::Reopen(const QString &id){if(m_blocked||!m_doc.setClosed(id,false))return false;changed(id);return true;}
bool Controller::Forget(const QString &id){
    if(m_blocked||m_itemDragActive)return false;int i=m_doc.indexOf(id);if(i<0||m_doc.fences[i].locked)return false;
    beginRemoveRows({},i,i);m_doc.removeFence(id);endRemoveRows();changed();return true;
}
int Controller::AddUrls(const QString &id,const QStringList &input){
    const auto *target=m_doc.fence(id);
    // Folder fences hold real files: drops there ask Move / Copy / Link instead.
    if(m_blocked||!target||target->locked||target->closed||!target->folder.isEmpty())return 0;
    // Drops and D-Bus callers may send human-readable URLs; the document stores strict encoded ones.
    QStringList urls;for(const auto &u:input){const QUrl url(u,QUrl::TolerantMode);if(url.isValid())urls<<url.toString(QUrl::FullyEncoded);}
    int n=0;
    for(const auto &raw:urls){
        const auto url=desktopEntryFor(FenceDocument::normalizeUrl(raw));if(url.isEmpty())continue;
        if(!isDesktopItem(url)){n+=m_doc.addItems(id,{url});continue;}
        auto next=m_doc;bool allowed=true;
        for(auto &f:next.fences)if(f.id!=id&&f.items.contains(url)){
            if(f.locked){allowed=false;break;}f.items.removeAll(url);
        }
        if(!allowed||m_doc.fence(id)->items.contains(url))continue;
        if(next.addItems(id,{url})){m_doc=next;++n;}
    }
    if(n)changed();return n;}
bool Controller::RemoveItem(const QString &id,const QString &url){if(m_blocked||!m_doc.removeItem(id,url))return false;changed(id);return true;}
bool Controller::RepairItem(const QString &id,const QString &input,const QString &replacement){
    const auto url=FenceDocument::normalizeUrl(input),target=FenceDocument::normalizeUrl(replacement);
    const auto*f=m_doc.fence(id);
    if(m_blocked||m_itemDragActive||!f||f->closed||f->locked||!f->items.contains(url)||target.isEmpty()
        ||!QFileInfo::exists(QUrl(target).toLocalFile()))return false;
    if(isDesktopItem(target))for(const auto &other:m_doc.fences)
        if(other.id!=id&&other.items.contains(target))return false;
    auto next=m_doc;if(!next.replaceItem(id,url,target))return false;
    QString error;if(!m_store.save(next,&error)){notifyError(error);return false;}
    m_doc=next;changed(id);return true;
}
bool Controller::RenameItem(const QString &id,const QString &input,const QString &name){
    const auto url=FenceDocument::normalizeUrl(input);
    const auto*f=m_doc.fence(id);
    if(m_blocked||m_itemDragActive||!f||f->locked||f->closed||url.isEmpty()||!f->items.contains(url))return false;
    if(name.isEmpty()||name=="."||name==".."||name.contains('/')||name.contains(QChar::Null))return false;
    const auto oldPath=QUrl(url).toLocalFile(); const QFileInfo source(oldPath);
    if(!source.exists()&&!source.isSymLink())return false;
    const auto newPath=source.dir().filePath(name);
    if(newPath==oldPath)return true;
    const QFileInfo destination(newPath);
    if(destination.exists()||destination.isSymLink())return false;
    const auto nextUrl=QUrl::fromLocalFile(newPath).toString(QUrl::FullyEncoded);
    auto next=m_doc;
    for(auto &other:next.fences){
        for(auto &item:other.items){
            if(item!=url&&!(source.isDir()&&item.startsWith(url+'/')))continue;
            if(other.locked)return false;
            const auto replacement=nextUrl+item.mid(url.size());
            for(const auto &existing:m_doc.fences)if(existing.items.contains(replacement))return false;
            item=replacement;
        }
    }
    // Persist the old state before changing the filesystem; never overwrite a
    // destination. A failed new-state save attempts to restore the old name.
    if(!flush()||!QDir().rename(oldPath,newPath))return false;
    QString error;
    if(!m_store.save(next,&error)){
        if(!QDir().rename(newPath,oldPath)){
            m_doc=next;changed();
            notifyError("Rename succeeded but saving its reference and restoring the old name failed: "+error);
        }else notifyError("Rename cancelled because its reference could not be saved: "+error);
        return false;
    }
    m_doc=next;changed();return true;
}
bool Controller::MoveItem(const QString &from,const QString &url,const QString &to,int i){
    if(m_blocked||!m_doc.moveItem(from,url,to,i))return false;changed();return true;
}
bool Controller::SetOption(const QString &key,const QString &value){
    if(m_blocked)return false;auto doc=QJsonDocument::fromJson(("["+value+"]").toUtf8());
    if(!doc.isArray()||doc.array().size()!=1||!m_doc.settings.set(key,doc.array()[0]))return false;
    emit settingsChanged();changed();return true;
}
bool Controller::SetAppearance(const QString &id,bool follow,const QString &color,double opacity){
    if(m_blocked||!m_doc.fence(id))return false;
    if(!QColor(color).isValid()||!std::isfinite(opacity))return false;
    m_doc.setColor(id,color);m_doc.setOpacity(id,opacity);m_doc.setFollowTheme(id,follow);changed(id);return true;
}
bool Controller::ResetAppearance(const QString &id){if(m_blocked||!m_doc.resetAppearance(id))return false;changed(id);return true;}
bool Controller::SetOpacity(const QString &id,double opacity){if(m_blocked||!m_doc.setOpacity(id,opacity))return false;changed(id);return true;}
bool Controller::SetTitleCentered(const QString &id,bool on){if(m_blocked||!m_doc.setTitleCentered(id,on))return false;changed(id);return true;}
bool Controller::SetTitleButtons(const QString &id,bool on){if(m_blocked||!m_doc.setTitleButtons(id,on))return false;changed(id);return true;}
void Controller::setDesktopConfigPath(const QString &path){m_desktopConfigPath=path;readDesktopConfig();}
void Controller::readDesktopConfig(){
    // Re-read on every 3 s refresh: small file, and Plasma saves it by replacing it.
    QFile f(m_desktopConfigPath);m_desktopConfig=f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
int Controller::desktopIconSize(int screen) const {return Fences::desktopIconSize(m_desktopConfig,screen);}
bool Controller::SetIconSize(const QString &id,int px){if(m_blocked||!m_doc.setIconSize(id,px))return false;changed(id);return true;}
QString Controller::folderRoot(const Fence &f) const {return f.folder.isEmpty()?QString():QUrl(f.folder).toLocalFile();}
QString Controller::folderCurrent(const Fence &f) const {
    const auto root=folderRoot(f),browsed=m_browse.value(f.id);
    // Fall back to the top when the browsed folder went away.
    if(browsed.isEmpty()||!QFileInfo(browsed).isDir())return root;
    return browsed;
}
QVariantList Controller::folderEntries(const QString &path) const {
    // Like Folder View: no dot files, nothing listed in the folder's .hidden,
    // folders first, then natural, case-insensitive name order.
    QSet<QString> hidden;
    if(QFile list(path+"/.hidden");list.open(QIODevice::ReadOnly))
        for(const auto &line:QString::fromUtf8(list.readAll()).split('\n'))hidden.insert(line);
    auto entries=QDir(path).entryInfoList(QDir::AllEntries|QDir::System|QDir::NoDotAndDotDot);
    entries.removeIf([&](const QFileInfo &i){return i.fileName().startsWith('.')||hidden.contains(i.fileName());});
    QCollator collator;collator.setNumericMode(true);collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(entries.begin(),entries.end(),[&](const QFileInfo &a,const QFileInfo &b){
        if(a.isDir()!=b.isDir())return a.isDir();
        return collator.compare(a.fileName(),b.fileName())<0;
    });
    QVariantList items;
    for(const auto &e:std::as_const(entries))items.append(itemRecord(e.absoluteFilePath(),QUrl::fromLocalFile(e.absoluteFilePath()).toString(QUrl::FullyEncoded)));
    return items;
}
void Controller::watchFolders(){
    QStringList wanted;
    for(const auto &f:m_doc.fences)if(!f.folder.isEmpty()){
        wanted<<folderCurrent(f);
        // Also the parent, so a deleted or re-created folder is noticed.
        wanted<<QFileInfo(folderRoot(f)).absolutePath();
    }
    wanted.removeDuplicates();
    const auto current=m_folderWatch.directories();
    for(const auto &d:current)if(!wanted.contains(d))m_folderWatch.removePath(d);
    for(const auto &d:std::as_const(wanted))if(!current.contains(d)&&QFileInfo(d).isDir())m_folderWatch.addPath(d);
}
bool Controller::SetFolder(const QString &id,const QString &url){
    const auto *f=m_doc.fence(id);if(m_blocked||!f)return false;
    const bool defaultTitle=f->title==QLatin1String("New Fence");
    if(!m_doc.setFolder(id,url))return false;
    m_browse.remove(id);
    if(!url.isEmpty()&&defaultTitle)m_doc.setTitle(id,QFileInfo(QUrl(m_doc.fence(id)->folder).toLocalFile()).fileName());
    watchFolders();changed(id);return true;
}
bool Controller::SetFolderOpensInDolphin(const QString &id,bool on){if(m_blocked||!m_doc.setFolderOpensInDolphin(id,on))return false;changed(id);return true;}
bool Controller::BrowseFolder(const QString &id,const QString &input){
    const auto *f=m_doc.fence(id);const auto url=FenceDocument::normalizeUrl(input);
    if(m_blocked||!f||f->folder.isEmpty()||url.isEmpty())return false;
    const auto root=folderRoot(*f),path=QUrl(url).toLocalFile();
    if(!QFileInfo(path).isDir()||!(path+"/").startsWith(root+"/"))return false;
    if(path==root)m_browse.remove(id);else m_browse.insert(id,path);
    watchFolders();
    const int i=m_doc.indexOf(id);emit dataChanged(index(i),index(i),{RecordRole});return true;
}
bool Controller::FolderUp(const QString &id){
    const auto *f=m_doc.fence(id);if(!f||f->folder.isEmpty())return false;
    const auto current=folderCurrent(*f);
    return BrowseFolder(id,QUrl::fromLocalFile(QFileInfo(current).absolutePath()).toString());
}
void Controller::activateItem(const QString &id,const QString &url){
    const auto *f=m_doc.fence(id);if(!f)return;
    if(!f->folder.isEmpty()&&!f->folderOpensInDolphin&&QFileInfo(QUrl(url).toLocalFile()).isDir()&&BrowseFolder(id,url))return;
    openItem(url);
}
int Controller::folderTransfer(const QString &id,const QStringList &input,const QString &action){
    const auto *f=m_doc.fence(id);if(m_blocked||!f||f->folder.isEmpty()||f->locked)return 0;
    const auto destination=folderCurrent(*f);if(!QFileInfo(destination).isDir())return 0;
    QList<QUrl> sources;
    for(const auto &raw:input){
        const auto url=FenceDocument::normalizeUrl(raw);if(url.isEmpty())continue;
        const auto path=QUrl(url).toLocalFile();
        if(QFileInfo(path).absolutePath()==destination||path==destination)continue; // already here
        sources<<QUrl(url);
    }
    if(sources.isEmpty())return 0;
    const auto target=QUrl::fromLocalFile(destination);
    KIO::CopyJob *job=nullptr;
    if(action=="move")job=KIO::move(sources,target);
    else if(action=="copy")job=KIO::copy(sources,target);
    else if(action=="link")job=KIO::link(sources,target);
    else return 0;
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled,nullptr));
    KIO::FileUndoManager::self()->recordCopyJob(job); // Ctrl+Z in Dolphin / the desktop undoes it
    connect(job,&KJob::result,this,[this](KJob *j){if(j->error()&&j->error()!=KIO::ERR_USER_CANCELED)notifyError(j->errorString());m_folderRefresh.start();});
    return sources.size();
}
void Controller::folderItemMenu(const QString &id,const QString &url,double globalX,double globalY){
    // KDE's own file menu, as in Folder View: Open with, service menus, Trash, Properties.
    const auto *f=m_doc.fence(id);if(m_blocked||!f||f->folder.isEmpty())return;
    const QUrl target(FenceDocument::normalizeUrl(url));if(!target.isValid()||target.isEmpty())return;
    const KFileItem item(target);
    auto *menu=new QMenu;menu->setAttribute(Qt::WA_DeleteOnClose);
    auto *actions=new KFileItemActions(menu);
    actions->setItemListProperties(KFileItemListProperties(KFileItemList{item}));
    connect(menu->addAction(QIcon::fromTheme("document-open"),"&Open"),&QAction::triggered,this,[this,id,url]{activateItem(id,url);});
    if(item.isDir())connect(menu->addAction(QIcon::fromTheme("system-file-manager"),"Open in &Dolphin"),&QAction::triggered,this,[this,url]{openItem(url);});
    actions->insertOpenWithActionsTo(nullptr,menu,QStringList());
    menu->addSeparator();
    actions->addActionsTo(menu);
    menu->addSeparator();
    auto *rename=menu->addAction(QIcon::fromTheme("edit-rename"),"&Rename…");rename->setEnabled(!f->locked);
    connect(rename,&QAction::triggered,this,[item]{auto*d=new KIO::RenameFileDialog(KFileItemList{item},nullptr);d->setAttribute(Qt::WA_DeleteOnClose);d->open();});
    auto *trash=menu->addAction(QIcon::fromTheme("user-trash"),"Move to &Trash");trash->setEnabled(!f->locked);
    connect(trash,&QAction::triggered,this,[this,target]{
        auto*job=new KIO::DeleteOrTrashJob({target},KIO::AskUserActionInterface::Trash,KIO::AskUserActionInterface::DefaultConfirmation,this);
        connect(job,&KJob::result,this,[this]{m_folderRefresh.start();});job->start();
    });
    menu->addSeparator();
    connect(menu->addAction(QIcon::fromTheme("document-properties"),"&Properties"),&QAction::triggered,this,[item]{KPropertiesDialog::showDialog(item);});
    m_fenceMenus.insert(id,menu);
    connect(menu,&QObject::destroyed,this,[this,id]{m_fenceMenus.remove(id);int i=m_doc.indexOf(id);if(i>=0)emit dataChanged(index(i),index(i),{RecordRole});});
    menu->winId();
    if(auto*view=m_surfaces.value(effectiveScreen(*f)))menu->windowHandle()->setTransientParent(view);
    menu->popup(QPoint(qRound(globalX),qRound(globalY)));
}
void Controller::startFolderItemDrag(const QString &id,const QString &url){
    // Real files: the drop target decides (Dolphin and the desktop ask Move/Copy/Link).
    const auto *f=m_doc.fence(id);if(m_blocked||!f||f->folder.isEmpty()||f->locked)return;
    const auto normalized=FenceDocument::normalizeUrl(url);if(normalized.isEmpty())return;
    auto *view=m_surfaces.value(effectiveScreen(*f));if(!view)return;
    auto *mime=new QMimeData;mime->setUrls({QUrl(normalized)});
    auto *drag=new QDrag(view);drag->setMimeData(mime);
    drag->exec(Qt::CopyAction|Qt::MoveAction|Qt::LinkAction,Qt::MoveAction);
    drag->deleteLater();m_folderRefresh.start();
}
void Controller::chooseFolder(const QString &id){
    const auto *f=m_doc.fence(id);if(m_blocked||!f)return;
    auto *dialog=new QFileDialog(nullptr,"Choose the folder this fence shows",f->folder.isEmpty()?QDir::homePath():folderRoot(*f));
    dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setFileMode(QFileDialog::Directory);dialog->setOption(QFileDialog::ShowDirsOnly);
    connect(dialog,&QFileDialog::fileSelected,this,[this,id](const QString &path){SetFolder(id,QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded));});
    dialog->open();
}
bool Controller::SetHiddenTitleOpacity(const QString &id,double opacity){if(m_blocked||!m_doc.setHiddenTitleOpacity(id,opacity))return false;changed(id);return true;}
bool Controller::SetTitleStyle(const QString &id,const QString &style){if(m_blocked||!m_doc.setTitleStyle(id,style))return false;changed(id);return true;}
bool Controller::SetHiddenOpacity(const QString &id,double opacity){if(m_blocked||!m_doc.setHiddenOpacity(id,opacity))return false;changed(id);return true;}
bool Controller::SetHiddenTitle(const QString &id,bool show){if(m_blocked||!m_doc.setHiddenTitle(id,show))return false;changed(id);return true;}
QString Controller::State()const{return QString::fromUtf8(m_doc.toJson());}
void Controller::moveFence(const QString &id,double x,double y,bool finished){
    const auto *f=m_doc.fence(id);if(m_blocked||!f||f->locked||!std::isfinite(x)||!std::isfinite(y))return;
    auto *s=findScreen(f->screen);const QSize area=s?s->geometry().size():QSize(1920,1080);
    QRect r=f->geometry;r.moveTopLeft(QPoint(qRound(x),qRound(y)));
    const auto others=neighbours(*f);
    if(m_doc.settings.snapToFences)r=Geometry::snapToNeighbours(r,others,m_doc.settings.snapThreshold);
    r=Geometry::clamped(r,area);
    if(finished&&m_doc.settings.snapToFences)r=Geometry::avoidOverlap(r,others,area);
    m_doc.setDock(id,"none");m_doc.setGeometry(id,r);
    if(finished){
        // Snap relative to panel-safe bounds, not under the panel.
        const QMargins c=clearance(s);QRect safe(QPoint(c.left(),c.top()),area-QSize(c.left()+c.right(),c.top()+c.bottom()));
        const QRect relative=r.translated(-safe.topLeft());
        const QString edge=Geometry::nearestEdge(relative,safe.size(),m_doc.settings.snapThreshold);
        m_doc.setDock(id,edge);
    }
    changed(id);
}
void Controller::resizeFence(const QString &id,double w,double h){
    const auto*f=m_doc.fence(id);if(m_blocked||!f||f->locked||f->rolledUp||!std::isfinite(w)||!std::isfinite(h))return;
    QRect r=f->geometry;r.setSize(QSize(qMax(MinWidth,qRound(w)),qMax(MinHeight,qRound(h))));
    if(m_doc.settings.snapToFences)r.setSize(Geometry::snapSize(r,neighbours(*f),m_doc.settings.snapThreshold,QSize(MinWidth,MinHeight)));
    if(m_doc.setGeometry(id,r))changed(id);
}
QList<QRect> Controller::neighbours(const Fence &f) const {
    // Other open fences on the same screen, where they are drawn.
    QList<QRect> rects;
    for(const auto &o:m_doc.fences)if(o.id!=f.id&&!o.closed&&o.screen==f.screen)rects<<displayGeometry(o);
    return rects;
}
void Controller::PanelGeometry(const QString &json){
    const auto d=QJsonDocument::fromJson(json.toUtf8());if(!d.isArray())return;
    QList<QRect> panels;for(const auto &v:d.array()) {auto o=v.toObject();QRect p(o["x"].toInt(),o["y"].toInt(),o["width"].toInt(),o["height"].toInt());if(p.width()>0&&p.height()>0)panels<<p;}
    if(m_panels==panels)return;m_panels=panels;
    if(rowCount())emit dataChanged(index(0),index(rowCount()-1),{RecordRole});
}
void Controller::observePanels(){
    auto unload=QDBusMessage::createMethodCall("org.kde.KWin","/Scripting","org.kde.kwin.Scripting","unloadScript");
    unload<<QString("sector-panels");QDBusConnection::sessionBus().call(unload);
    auto message=QDBusMessage::createMethodCall("org.kde.KWin","/Scripting","org.kde.kwin.Scripting","loadScript");
    message<<asset("panels.js")<<QString("sector-panels");
    auto *watcher=new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message),this);
    connect(watcher,&QDBusPendingCallWatcher::finished,this,[this,watcher]{
        QDBusPendingReply<int> result=*watcher;watcher->deleteLater();
        if(result.isError()||result.value()<0){notifyError("Panel observation unavailable; set bottom clearance in Fences settings if needed.");return;}
        auto run=QDBusMessage::createMethodCall("org.kde.KWin",QString("/Scripting/Script%1").arg(result.value()),"org.kde.kwin.Script","run");
        QDBusConnection::sessionBus().asyncCall(run);
    });
}
void Controller::startSurfaces(){
    if(m_surfacesEnabled)return;m_surfacesEnabled=true;rebuildSurfaces();if(!qEnvironmentVariableIsSet("PLASMA_FENCES_NO_OBSERVER"))observePanels();
    connect(qApp,&QGuiApplication::screenAdded,this,[this](QScreen*){rebuildSurfaces();});
    connect(qApp,&QGuiApplication::screenRemoved,this,[this](QScreen*){rebuildSurfaces();});
}
void Controller::rebuildSurfaces(){
    for(auto *s:QGuiApplication::screens()) {
        if(m_surfaces.contains(s->name()))continue;
        auto *v=new QQuickView;v->setScreen(s);v->setColor(Qt::transparent);
        v->setFlags(Qt::FramelessWindowHint);v->setTitle("Sector");
        v->setResizeMode(QQuickView::SizeRootObjectToView);
        auto *layer=LayerShellQt::Window::get(v);
        using W=LayerShellQt::Window;
        layer->setScope("desktop");layer->setLayer(W::LayerBottom);
        layer->setKeyboardInteractivity(W::KeyboardInteractivityOnDemand);
        layer->setActivateOnShow(false);layer->setExclusiveZone(-1);
        layer->setScreen(s);layer->setAnchors(W::Anchors(W::AnchorLeft)|W::AnchorRight|W::AnchorTop|W::AnchorBottom);
        layer->setDesiredSize(QSize(0,0));v->resize(s->size());
        v->rootContext()->setContextProperty("fencesBackend",this);
        v->rootContext()->setContextProperty("outputName",s->name());
        m_surfaces.insert(s->name(),v);
        v->setMask(QRegion(QRect(-2,-2,1,1)));
        v->setSource(QUrl::fromLocalFile(asset("qml/Desktop.qml")));
        if(v->status()!=QQuickView::Ready){notifyError("Could not load fence interface.");continue;}
        v->show();
        connect(s,&QScreen::geometryChanged,this,[this]{if(rowCount())emit dataChanged(index(0),index(rowCount()-1),{RecordRole});});
    }
    for(auto it=m_surfaces.begin();it!=m_surfaces.end();) {
        bool exists=false;for(auto*s:QGuiApplication::screens())if(s->name()==it.key())exists=true;
        if(!exists){delete it.value();it=m_surfaces.erase(it);}else ++it;
    }
    if(rowCount())emit dataChanged(index(0),index(rowCount()-1),{RecordRole});
}
void Controller::stopSurfaces(){
    if(!m_surfacesEnabled)return;m_surfacesEnabled=false;
    qDeleteAll(m_surfaces);m_surfaces.clear();
    auto m=QDBusMessage::createMethodCall("org.kde.KWin","/Scripting","org.kde.kwin.Scripting","unloadScript");
    m<<QString("sector-panels");QDBusConnection::sessionBus().call(m);
}
void Controller::updateMask(const QString &screen,const QVariantList &rects){
    auto*v=m_surfaces.value(screen);if(!v)return;QRegion mask;
    for(const auto &value:rects){auto m=value.toMap();QRect r(m["x"].toInt(),m["y"].toInt(),m["width"].toInt(),m["height"].toInt());mask|=r.intersected(QRect(QPoint(),v->size()));}
    // An empty QRegion means UNMASKED in Qt. Use an off-window non-empty sentinel.
    if(mask.isEmpty())mask=QRegion(QRect(-2,-2,1,1));
    if(v->mask()!=mask){
        v->setMask(mask);
        // The Wayland input region is committed with surface state. A mask-only
        // change otherwise stays pending until some unrelated repaint, which
        // loses edge reveals after scale/resize changes.
        v->update();
    }
}
void Controller::Quit(){flush();QCoreApplication::quit();}
void Controller::openItem(const QString &input){
    const QString normalized=FenceDocument::normalizeUrl(input);if(normalized.isEmpty())return;
    const QUrl url(normalized);QFileInfo fi(url.toLocalFile());
    if(m_opener){m_opener(url);return;}
    if(!fi.exists()){notifyError("Missing target: "+fi.filePath()+". Right-click the icon to repair its reference.");ShowSettings();return;}
    // Only applications are launched; Type=Link files open their location below.
    if(fi.suffix()=="desktop"&&!fi.isDir()&&KDesktopFile(fi.filePath()).hasApplicationType()){
        bool installed=false;
        for(const auto &dir:QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
            const QString base=QDir(dir).canonicalPath();
            if(!base.isEmpty()&&fi.canonicalFilePath().startsWith(base+"/"))installed=true;
        }
        if(!installed && QMessageBox::question(nullptr,"Launch application?","This launcher can run programs:\n"+fi.filePath()+"\n\nOnly launch it if you trust its source.",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        KService::Ptr service(new KService(fi.filePath()));
        auto*job=new KIO::ApplicationLauncherJob(service,this);
        connect(job,&KJob::result,this,[this](KJob*j){if(j->error()){notifyError(j->errorString());ShowSettings();}});job->start();
    }else {
        auto*job=new KIO::OpenUrlJob(url,this);
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled,nullptr));
        job->setRunExecutables(false);
        connect(job,&KJob::result,this,[this](KJob*j){if(j->error())notifyError(j->errorString());});
        job->start();
    }
}
void Controller::addFiles(const QString &id){
    const auto*f=m_doc.fence(id);if(!f||f->locked)return;
    auto *dialog=new QFileDialog;dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle("Add file references to fence");
    dialog->setFileMode(QFileDialog::ExistingFiles);
    connect(dialog,&QFileDialog::filesSelected,this,[this,id](const QStringList &paths){QStringList urls;for(const auto&p:paths)urls<<QUrl::fromLocalFile(p).toString(QUrl::FullyEncoded);AddUrls(id,urls);});dialog->show();
}
void Controller::repairItem(const QString &id,const QString &url,bool directory){
    const auto*f=m_doc.fence(id);if(m_blocked||!f||f->locked||f->closed)return;
    const auto p=directory?QFileDialog::getExistingDirectory(nullptr,"Choose replacement folder")
                          :QFileDialog::getOpenFileName(nullptr,"Choose replacement file");
    if(!p.isEmpty()&&!RepairItem(id,url,QUrl::fromLocalFile(p).toString(QUrl::FullyEncoded))){
        auto*warning=new QMessageBox(QMessageBox::Warning,"Could not repair reference",
            "The replacement must exist and must not belong to another desktop fence. The original reference was kept.",QMessageBox::Ok);
        warning->setAttribute(Qt::WA_DeleteOnClose);warning->open();
    }
}
void Controller::renameItemDialog(const QString &id,const QString &input){
    const auto url=FenceDocument::normalizeUrl(input); const auto*f=m_doc.fence(id);
    if(m_blocked||m_itemDragActive||!f||f->locked||f->closed||!f->items.contains(url))return;
    auto*d=new QInputDialog;d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle("Rename fence item");d->setLabelText("New file name (original file will be renamed):");
    d->setTextValue(QFileInfo(QUrl(url).toLocalFile()).fileName());d->setOkButtonText("Rename");
    connect(d,&QInputDialog::textValueSelected,this,[this,id,url](const QString &name){
        if(!RenameItem(id,url,name)){
            auto*warning=new QMessageBox(QMessageBox::Warning,"Could not rename",
                "The file may be missing, locked, or already exist under that name. No existing destination is overwritten.",QMessageBox::Ok);
            warning->setAttribute(Qt::WA_DeleteOnClose);warning->open();
        }
    });
    d->open();
}
void Controller::itemMenu(const QString &id,const QString &url){
    const auto*f=m_doc.fence(id);if(!f)return;
    auto*d=new QDialog;d->setAttribute(Qt::WA_DeleteOnClose);d->setWindowTitle("Fence item");
    auto*l=new QVBoxLayout(d);l->setSizeConstraint(QLayout::SetFixedSize);
    auto*name=new QLabel(QUrl(url).toLocalFile());name->setTextInteractionFlags(Qt::TextSelectableByMouse);name->setWordWrap(true);name->setFixedWidth(440);l->addWidget(name);
    const bool exists=QFileInfo::exists(QUrl(url).toLocalFile());
    if(!exists){auto*warning=new QLabel("Missing target — it may have been moved or deleted. Choose a replacement, or remove only this reference. No files are deleted.");warning->setWordWrap(true);warning->setFixedWidth(440);l->addWidget(warning);}
    auto add=[l,d](const QString&t,auto action){auto*b=new QPushButton(t);l->addWidget(b);QObject::connect(b,&QPushButton::clicked,d,action);return b;};
    add("Open",[this,url,d]{d->close();openItem(url);})->setEnabled(exists);
    add("Rename file…",[this,id,url,d]{d->close();renameItemDialog(id,url);})->setEnabled(!f->locked&&exists);
    add("Show containing folder",[this,url,d]{d->close();openItem(QUrl::fromLocalFile(QFileInfo(QUrl(url).toLocalFile()).absolutePath()).toString());});
    add("Choose replacement file…",[this,id,url,d]{d->close();repairItem(id,url);})->setEnabled(!f->locked);
    add("Choose replacement folder…",[this,id,url,d]{d->close();repairItem(id,url,true);})->setEnabled(!f->locked);
    auto*target=new QComboBox;for(const auto&other:m_doc.fences)if(other.id!=id&&!other.closed&&!other.locked)target->addItem(other.title,other.id);l->addWidget(target);
    add("Move reference to selected fence",[this,id,url,target,d]{if(target->currentIndex()>=0)MoveItem(id,url,target->currentData().toString(),-1);d->close();})->setEnabled(!f->locked&&target->count()>0);
    add("Remove reference (keep original file)",[this,id,url,d]{RemoveItem(id,url);d->close();})->setEnabled(!f->locked);
    auto*close=new QDialogButtonBox(QDialogButtonBox::Close);l->addWidget(close);connect(close,&QDialogButtonBox::rejected,d,&QDialog::close);d->adjustSize();d->show();
}
// Call after open(): QInputDialog sizes itself to its contents when shown and
// drops an earlier minimum width, eliding the title beside extra title-bar buttons.
static void widenPrompt(QInputDialog *d){d->setMinimumWidth(460);}
void Controller::renameFenceDialog(const QString &id){
    const auto*f=m_doc.fence(id);if(m_blocked||!f)return;
    if(f->locked){notifyError("Unlock the fence to rename it.");return;}
    auto*d=new QInputDialog;d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle("Rename fence");d->setLabelText("Fence name:");d->setTextValue(f->title);d->setOkButtonText("Rename");
    connect(d,&QInputDialog::textValueSelected,this,[this,id](const QString &title){Rename(id,title);});
    d->open();widenPrompt(d);
}
void Controller::fenceMenu(const QString &id,double globalX,double globalY){
    const auto*f=m_doc.fence(id);if(m_blocked||!f)return;
    auto*menu=new QMenu;menu->setAttribute(Qt::WA_DeleteOnClose);
    auto option=[menu](const QString &text,bool checked,bool enabled=true){
        auto*a=menu->addAction(text);a->setCheckable(true);a->setChecked(checked);a->setEnabled(enabled);return a;};
    auto*rename=menu->addAction(QIcon::fromTheme("edit-rename"),"Rename…");rename->setEnabled(!f->locked);
    connect(rename,&QAction::triggered,this,[this,id]{renameFenceDialog(id);});
    menu->addSeparator();
    auto*lock=option("Lock position and contents",f->locked);lock->setIcon(QIcon::fromTheme("object-locked"));
    connect(lock,&QAction::toggled,this,[this,id](bool on){Lock(id,on);});
    auto*roll=option("Roll up",f->rolledUp);roll->setIcon(QIcon::fromTheme("arrow-up"));
    connect(roll,&QAction::toggled,this,[this,id](bool on){RollUp(id,on);});
    auto*edges=menu->addMenu(QIcon::fromTheme("view-split-left-right"),"Auto-hide at edge");edges->setEnabled(!f->locked);
    auto*edgeGroup=new QActionGroup(edges);
    for(const auto &[edge,label]:QList<QPair<QString,QString>>{{"none","Off"},{"left","Left"},{"right","Right"},{"top","Top"},{"bottom","Bottom"}}){
        auto*a=edges->addAction(label);a->setCheckable(true);a->setChecked(f->dock==edge);edgeGroup->addAction(a);
        connect(a,&QAction::triggered,this,[this,id,edge]{Dock(id,edge);});
    }
    menu->addSeparator();
    // Transparency: global default, presets, and a custom value.
    auto*look=menu->addMenu(QIcon::fromTheme("transform-opacity"),"Transparency");
    auto*opacityGroup=new QActionGroup(look);bool preset=false;
    auto addOpacity=[&](const QString &label,double value){
        auto*a=look->addAction(label);a->setCheckable(true);opacityGroup->addAction(a);
        const bool current=qAbs(f->appearance.opacity-value)<0.005;a->setChecked(current);preset|=current;
        connect(a,&QAction::triggered,this,[this,id,value]{SetOpacity(id,value);});
    };
    addOpacity(QString("Default (%1% opaque)").arg(qRound(m_doc.settings.defaultOpacity*100)),-1);
    look->addSeparator();
    addOpacity("Solid",1);addOpacity("Light — 85%",.85);addOpacity("Medium — 65%",.65);
    addOpacity("Sheer — 40%",.4);addOpacity("Faint — 20%",.2);addOpacity("Clear — outline only",0);
    look->addSeparator();
    auto*custom=look->addAction(preset?QString("Custom…"):QString("Custom (%1%)…").arg(qRound(f->appearance.opacity*100)));
    custom->setCheckable(true);custom->setChecked(!preset);opacityGroup->addAction(custom);
    connect(custom,&QAction::triggered,this,[this,id]{
        const auto*fence=m_doc.fence(id);if(!fence)return;
        auto*d=new QInputDialog;d->setAttribute(Qt::WA_DeleteOnClose);d->setWindowTitle("Fence transparency");
        d->setInputMode(QInputDialog::IntInput);d->setLabelText("Opacity (0 = clear, 100 = solid):");d->setIntRange(0,100);
        d->setIntValue(qRound((fence->appearance.opacity<0?m_doc.settings.defaultOpacity:fence->appearance.opacity)*100));
        connect(d,&QInputDialog::intValueSelected,this,[this,id](int v){SetOpacity(id,v/100.0);});d->open();widenPrompt(d);
    });
    // While hidden at an edge: the bar and its name each have their own opacity
    // (solid by default, never fully clear so the bar can always be found).
    auto hiddenPresets=[&](const QString &heading,double current,const QString &prompt,auto apply){
        look->addSection(heading);
        auto*group=new QActionGroup(look);bool preset=false;
        for(const auto &[label,value]:QList<QPair<QString,double>>{{"Solid (default)",1},{"Light — 85%",.85},{"Medium — 65%",.65},{"Sheer — 40%",.4},{"Faint — 20%",.2}}){
            auto*a=look->addAction(label);a->setCheckable(true);group->addAction(a);
            const bool on=qAbs(current-value)<0.005;a->setChecked(on);preset|=on;
            connect(a,&QAction::triggered,this,[id,value,apply]{apply(id,value);});
        }
        auto*custom=look->addAction(preset?QString("Custom…"):QString("Custom (%1%)…").arg(qRound(current*100)));
        custom->setCheckable(true);custom->setChecked(!preset);group->addAction(custom);
        connect(custom,&QAction::triggered,this,[this,id,current,heading,prompt,apply]{
            auto*d=new QInputDialog;d->setAttribute(Qt::WA_DeleteOnClose);d->setWindowTitle(heading);
            d->setInputMode(QInputDialog::IntInput);d->setLabelText(prompt);d->setIntRange(10,100);d->setIntValue(qRound(current*100));
            connect(d,&QInputDialog::intValueSelected,this,[id,apply](int v){apply(id,v/100.0);});d->open();widenPrompt(d);
        });
    };
    hiddenPresets("Bar while hidden",f->hiddenOpacity,"Bar opacity while hidden (10 = faint, 100 = solid):",
                  [this](const QString &fence,double v){SetHiddenOpacity(fence,v);});
    hiddenPresets("Name on the hidden bar",f->hiddenTitleOpacity,"Name opacity on the hidden bar (10 = faint, 100 = solid):",
                  [this](const QString &fence,double v){SetHiddenTitleOpacity(fence,v);});
    auto*title=menu->addMenu(QIcon::fromTheme("format-text-bold"),"Title bar");
    auto*centred=title->addAction("Centre the name");centred->setCheckable(true);centred->setChecked(f->titleCentered);
    connect(centred,&QAction::toggled,this,[this,id](bool on){SetTitleCentered(id,on);});
    auto*buttonsShown=title->addAction("Show buttons (lock, roll up, settings, close)");buttonsShown->setCheckable(true);buttonsShown->setChecked(f->titleButtons);
    connect(buttonsShown,&QAction::toggled,this,[this,id](bool on){SetTitleButtons(id,on);});
    title->addSection("While hidden at an edge");
    auto*hidden=title->addAction("Show name while hidden at an edge");hidden->setCheckable(true);hidden->setChecked(f->hiddenTitle);
    connect(hidden,&QAction::toggled,this,[this,id](bool on){SetHiddenTitle(id,on);});
    // Icon size: follow the global setting (the desktop's size by default), presets, custom.
    auto*sizes=menu->addMenu(QIcon::fromTheme("zoom-in"),"Icon size");
    auto*sizeGroup=new QActionGroup(sizes);bool sizePreset=false;
    const int globalPx=m_doc.settings.iconSize>0?m_doc.settings.iconSize:desktopIconSize();
    auto addSize=[&](const QString &label,int px){
        auto*a=sizes->addAction(label);a->setCheckable(true);sizeGroup->addAction(a);
        const bool on=f->iconSize==px;a->setChecked(on);sizePreset|=on;
        connect(a,&QAction::triggered,this,[this,id,px]{SetIconSize(id,px);});
    };
    addSize(m_doc.settings.iconSize>0?QString("Default (%1 px)").arg(globalPx):QString("Same as desktop (%1 px)").arg(globalPx),0);
    sizes->addSeparator();
    for(const auto &[label,px]:QList<QPair<QString,int>>{{"Small — 32 px",32},{"Medium — 48 px",48},{"Large — 64 px",64},{"Huge — 96 px",96},{"Enormous — 128 px",128}})addSize(label,px);
    sizes->addSeparator();
    auto*customSize=sizes->addAction(sizePreset?QString("Custom…"):QString("Custom (%1 px)…").arg(f->iconSize));
    customSize->setCheckable(true);customSize->setChecked(!sizePreset);sizeGroup->addAction(customSize);
    connect(customSize,&QAction::triggered,this,[this,id,globalPx]{
        const auto*fence=m_doc.fence(id);if(!fence)return;
        auto*d=new QInputDialog;d->setAttribute(Qt::WA_DeleteOnClose);d->setWindowTitle("Fence icon size");
        d->setInputMode(QInputDialog::IntInput);d->setLabelText("Icon size in pixels (16–256):");d->setIntRange(16,256);
        d->setIntValue(fence->iconSize>0?fence->iconSize:globalPx);
        connect(d,&QInputDialog::intValueSelected,this,[this,id](int v){SetIconSize(id,v);});d->open();widenPrompt(d);
    });
    // What the fence shows: its own shortcuts, or a folder (like Folder View).
    auto*shows=menu->addMenu(QIcon::fromTheme("folder"),"Shows");
    auto*showsGroup=new QActionGroup(shows);
    auto*shortcuts=shows->addAction("Shortcuts you drop in");shortcuts->setCheckable(true);shortcuts->setChecked(f->folder.isEmpty());showsGroup->addAction(shortcuts);
    connect(shortcuts,&QAction::triggered,this,[this,id]{SetFolder(id,QString());});
    auto*folder=shows->addAction(f->folder.isEmpty()?QString("A folder…"):QString("Folder: %1 — change…").arg(QFileInfo(folderRoot(*f)).fileName()));
    folder->setCheckable(true);folder->setChecked(!f->folder.isEmpty());showsGroup->addAction(folder);
    connect(folder,&QAction::triggered,this,[this,id]{chooseFolder(id);});
    if(!f->folder.isEmpty()){
        shows->addSeparator();
        auto*dolphin=shows->addAction("Open subfolders in Dolphin");dolphin->setCheckable(true);dolphin->setChecked(f->folderOpensInDolphin);
        connect(dolphin,&QAction::toggled,this,[this,id](bool on){SetFolderOpensInDolphin(id,on);});
        connect(shows->addAction(QIcon::fromTheme("system-file-manager"),"Open this folder in Dolphin"),&QAction::triggered,this,[this,id]{
            if(const auto*fence=m_doc.fence(id))openItem(QUrl::fromLocalFile(folderCurrent(*fence)).toString());});
    }
    menu->addSeparator();
    connect(menu->addAction(QIcon::fromTheme("configure"),"Fence settings…"),&QAction::triggered,this,[this,id]{openFenceSettings(id);});
    connect(menu->addAction(QIcon::fromTheme("list-add"),"New fence…"),&QAction::triggered,this,[this]{DrawFence();});
    menu->addSeparator();
    connect(menu->addAction(QIcon::fromTheme("window-close"),"Close fence (keep files)"),&QAction::triggered,this,[this,id]{CloseFence(id);});
    // Anchor the popup to the fence surface so the compositor places it beside the pointer.
    // Keep an auto-hidden fence revealed while its menu is open.
    m_fenceMenus.insert(id,menu);
    connect(menu,&QObject::destroyed,this,[this,id]{m_fenceMenus.remove(id);int i=m_doc.indexOf(id);if(i>=0)emit dataChanged(index(i),index(i),{RecordRole});});
    if(int i=m_doc.indexOf(id);i>=0)emit dataChanged(index(i),index(i),{RecordRole});
    menu->winId();
    if(auto*view=m_surfaces.value(effectiveScreen(*f)))menu->windowHandle()->setTransientParent(view);
    menu->popup(QPoint(qRound(globalX),qRound(globalY)));
}
void Controller::openFenceSettings(const QString &id){
    const auto*f=m_doc.fence(id);if(!f)return;
    if(auto*d=m_fenceDialogs.value(id).data()){d->show();d->raise();return;}
    auto*d=new QDialog;d->setAttribute(Qt::WA_DeleteOnClose);d->setWindowTitle("Fence settings");m_fenceDialogs.insert(id,d);
    auto*l=new QVBoxLayout(d);auto*form=new QFormLayout;l->addLayout(form);
    auto*title=new QLineEdit(f->title);form->addRow("Title",title);
    auto*dock=new QComboBox;dock->addItems({"none","left","right","top","bottom"});dock->setCurrentText(f->dock);form->addRow("Auto-hide edge",dock);
    auto*locked=new QCheckBox("Lock position and contents");locked->setChecked(f->locked);form->addRow(locked);
    // Shows: empty = the shortcuts dropped in; a path = that folder's contents.
    auto*folderRow=new QHBoxLayout;auto*folderPath=new QLineEdit(folderRoot(*f));folderPath->setPlaceholderText("Shortcuts you drop in");folderPath->setClearButtonEnabled(true);
    auto*browse=new QPushButton(QIcon::fromTheme("document-open-folder"),"Choose…");folderRow->addWidget(folderPath);folderRow->addWidget(browse);
    form->addRow("Shows folder",folderRow);
    connect(browse,&QPushButton::clicked,d,[folderPath,d]{const auto p=QFileDialog::getExistingDirectory(d,"Choose the folder this fence shows",folderPath->text().isEmpty()?QDir::homePath():folderPath->text());if(!p.isEmpty())folderPath->setText(p);});
    auto*folderDolphin=new QCheckBox("Open subfolders in Dolphin (instead of inside the fence)");folderDolphin->setChecked(f->folderOpensInDolphin);form->addRow(folderDolphin);
    auto*iconSize=new QSpinBox;iconSize->setRange(15,256);iconSize->setSuffix(" px");iconSize->setSpecialValueText("Default (global setting)");
    iconSize->setValue(f->iconSize>0?f->iconSize:15);form->addRow("Icon size",iconSize);
    auto*titleCentered=new QCheckBox("Centre the name");titleCentered->setChecked(f->titleCentered);form->addRow("Title bar",titleCentered);
    auto*titleButtons=new QCheckBox("Show buttons (lock, roll up, settings, close)");titleButtons->setChecked(f->titleButtons);form->addRow(titleButtons);
    auto*hiddenTitle=new QCheckBox("Show name while hidden at an edge");hiddenTitle->setChecked(f->hiddenTitle);form->addRow(hiddenTitle);
    auto*follow=new QCheckBox("Follow global theme");follow->setChecked(f->appearance.followTheme);form->addRow(follow);
    auto*color=new QLineEdit(f->appearance.color.isEmpty()?"#30343b":f->appearance.color);form->addRow("Custom color",color);
    auto*choose=new QPushButton("Choose color…");form->addRow(choose);connect(choose,&QPushButton::clicked,d,[color,d]{auto c=QColorDialog::getColor(QColor(color->text()),d);if(c.isValid())color->setText(c.name());});
    auto*opacity=new QDoubleSpinBox;opacity->setRange(-1,1);opacity->setSingleStep(.05);opacity->setSpecialValueText("Global default");opacity->setValue(f->appearance.opacity);form->addRow("Opacity",opacity);
    auto*hiddenOpacity=new QSpinBox;hiddenOpacity->setRange(10,100);hiddenOpacity->setSuffix("%");hiddenOpacity->setValue(qRound(f->hiddenOpacity*100));form->addRow("Opacity while hidden",hiddenOpacity);
    auto*hiddenTitleOpacity=new QSpinBox;hiddenTitleOpacity->setRange(10,100);hiddenTitleOpacity->setSuffix("%");hiddenTitleOpacity->setValue(qRound(f->hiddenTitleOpacity*100));form->addRow("Name opacity while hidden",hiddenTitleOpacity);
    auto*reset=new QPushButton("Reset to global theme");form->addRow(reset);connect(reset,&QPushButton::clicked,d,[follow,color,opacity]{follow->setChecked(true);color->setText("#30343b");opacity->setValue(-1);});
    auto*files=new QPushButton("Add files…");form->addRow(files);connect(files,&QPushButton::clicked,d,[this,id]{addFiles(id);});
    auto*folder=new QPushButton("Add folder reference…");form->addRow(folder);connect(folder,&QPushButton::clicked,d,[this,id,d]{const auto p=QFileDialog::getExistingDirectory(d,"Choose folder");if(!p.isEmpty())AddUrls(id,{QUrl::fromLocalFile(p).toString(QUrl::FullyEncoded)});});
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);l->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,d,&QDialog::close);
    connect(buttons,&QDialogButtonBox::accepted,d,[this,id,title,dock,locked,follow,color,opacity,titleCentered,titleButtons,hiddenTitle,hiddenOpacity,hiddenTitleOpacity,folderPath,folderDolphin,iconSize,d]{
        if(!QColor(color->text()).isValid()){QMessageBox::warning(d,"Invalid color","Choose a valid color.");return;}
        if(!locked->isChecked())Lock(id,false);
        const auto chosen=folderPath->text().trimmed();
        if(!chosen.isEmpty()&&!QFileInfo(chosen).isDir()){QMessageBox::warning(d,"Folder not found","Choose an existing folder, or clear the field to show shortcuts.");return;}
        SetTitleCentered(id,titleCentered->isChecked());SetTitleButtons(id,titleButtons->isChecked());SetHiddenTitle(id,hiddenTitle->isChecked());SetHiddenOpacity(id,hiddenOpacity->value()/100.0);SetHiddenTitleOpacity(id,hiddenTitleOpacity->value()/100.0);
        Rename(id,title->text());
        if(const auto*fence=m_doc.fence(id);fence&&folderRoot(*fence)!=QDir::cleanPath(chosen)&&!(chosen.isEmpty()&&fence->folder.isEmpty()))
            SetFolder(id,chosen.isEmpty()?QString():QUrl::fromLocalFile(QFileInfo(chosen).absoluteFilePath()).toString(QUrl::FullyEncoded));
        SetFolderOpensInDolphin(id,folderDolphin->isChecked());
        SetIconSize(id,iconSize->value()<16?0:iconSize->value());
Dock(id,dock->currentText());SetAppearance(id,follow->isChecked(),color->text(),opacity->value());Lock(id,locked->isChecked());d->close();
    });
    connect(d,&QObject::destroyed,this,[this,id]{m_fenceDialogs.remove(id);int i=m_doc.indexOf(id);if(i>=0)emit dataChanged(index(i),index(i),{RecordRole});});
    int i=m_doc.indexOf(id);emit dataChanged(index(i),index(i),{RecordRole});d->show();
}
void Controller::ShowSettings(){
    if(m_settingsDialog){m_settingsDialog->show();m_settingsDialog->raise();m_settingsDialog->activateWindow();return;}
    auto*d=new QDialog;d->setAttribute(Qt::WA_DeleteOnClose);d->setWindowTitle("Sector");m_settingsDialog=d;
    auto*l=new QVBoxLayout(d);auto*status=new QLabel(m_error.isEmpty()?"Desktop-only fences · references never move or delete original files.":m_error);status->setWordWrap(true);l->addWidget(status);
    connect(this,&Controller::errorChanged,status,[this,status]{status->setText(m_error);});
    auto*list=new QListWidget;l->addWidget(list);
    auto refresh=[this,list]{QString selected=list->currentItem()?list->currentItem()->data(Qt::UserRole).toString():QString();list->clear();for(const auto&f:m_doc.fences){auto*i=new QListWidgetItem(f.title+(f.closed?" (closed)":""),list);i->setData(Qt::UserRole,f.id);if(f.id==selected)list->setCurrentItem(i);}if(!list->currentItem()&&list->count())list->setCurrentRow(0);};refresh();
    connect(this,&QAbstractItemModel::rowsInserted,d,refresh);connect(this,&QAbstractItemModel::rowsRemoved,d,refresh);
    auto*row=new QHBoxLayout;l->addLayout(row);
    auto add=[row,d](const QString&t,auto action){auto*b=new QPushButton(t);row->addWidget(b);QObject::connect(b,&QPushButton::clicked,d,action);};
    add("New fence",[this]{CreateFence();});
    add("New folder fence…",[this]{const auto id=CreateFence();if(!id.isEmpty())chooseFolder(id);});
    add("Configure",[this,list]{if(list->currentItem())openFenceSettings(list->currentItem()->data(Qt::UserRole).toString());});
    add("Reopen",[this,list,refresh]{if(list->currentItem())Reopen(list->currentItem()->data(Qt::UserRole).toString());refresh();});
    add("Forget…",[this,list,d,refresh]{if(!list->currentItem())return;const auto id=list->currentItem()->data(Qt::UserRole).toString();if(QMessageBox::question(d,"Forget fence?","Remove this fence and its references? Original files will not be deleted.",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){Forget(id);refresh();}});
    auto*form=new QFormLayout;l->addLayout(form);
    auto setting=[this,form,d](const QString&label,const QString&key,int minimum,int maximum,int value){auto*s=new QSpinBox;s->setRange(minimum,maximum);s->setValue(value);form->addRow(label,s);connect(s,&QSpinBox::valueChanged,d,[this,key](int v){SetOption(key,QString::number(v));});};
    setting("Hide delay (ms)","hideDelay",100,5000,m_doc.settings.hideDelay);
    setting("Animation (ms)","animationDuration",0,1500,m_doc.settings.animationDuration);
    setting("Handle thickness (px)","handleThickness",4,32,m_doc.settings.handleThickness);
    setting("Handle length (0 = full edge)","handleLength",0,1000,m_doc.settings.handleLength);
    setting("Snap threshold (px)","snapThreshold",0,100,m_doc.settings.snapThreshold);
    {   auto*snap=new QCheckBox("Snap fences to each other (no overlapping)");snap->setChecked(m_doc.settings.snapToFences);form->addRow(snap);
        connect(snap,&QCheckBox::toggled,d,[this](bool on){SetOption("snapToFences",on?"true":"false");});
    }
    {   // Off by default: fences keep the active theme colours like the rest of the desktop.
        auto*dim=new QCheckBox("Use inactive colours while the desktop has focus");dim->setChecked(m_doc.settings.dimWhenUnfocused);
        dim->setToolTip("Follows your colour scheme's inactive-window colours, so hidden bars and selections can look different after you click the desktop.");
        form->addRow(dim);connect(dim,&QCheckBox::toggled,d,[this](bool on){SetOption("dimWhenUnfocused",on?"true":"false");});
    }
    setting("Bottom panel clearance (-1 = automatic)","panelClearance",-1,200,m_doc.settings.panelClearance);
    {   // 0 = match the desktop's own icon size (Folder View's setting).
        auto*s=new QSpinBox;s->setRange(15,256);s->setSuffix(" px");s->setSpecialValueText(QString("Same as desktop (%1 px)").arg(desktopIconSize()));
        s->setValue(m_doc.settings.iconSize>0?m_doc.settings.iconSize:15);form->addRow("Icon size",s);
        connect(s,&QSpinBox::valueChanged,d,[this](int v){SetOption("iconSize",QString::number(v<16?0:v));});
    }
    auto*opacity=new QDoubleSpinBox;opacity->setRange(.1,1);opacity->setSingleStep(.05);opacity->setValue(m_doc.settings.defaultOpacity);form->addRow("Default opacity",opacity);connect(opacity,&QDoubleSpinBox::valueChanged,d,[this](double v){SetOption("defaultOpacity",QString::number(v));});
    auto*close=new QDialogButtonBox(QDialogButtonBox::Close);l->addWidget(close);connect(close,&QDialogButtonBox::rejected,d,&QDialog::close);d->resize(560,620);d->show();
}
