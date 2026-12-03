#include <QApplication>
#include <QtTest>
#include <QTemporaryDir>
#include <QDialog>
#include <QLabel>
#include "controller.h"
#include "previewprovider.h"
#include <QQuickTextureFactory>
#include <QImage>
class ControllerTest: public QObject {
 Q_OBJECT
private slots:
 void surfacesHiddenDuringPlasmaEditMode() {
   QVERIFY(Controller::surfacesShownFor(false));
   QVERIFY(!Controller::surfacesShownFor(true));
   QTemporaryDir dir; Controller c(dir.filePath("config.json"),nullptr,dir.path());
   QVERIFY(!c.plasmaEditMode());
   c.setPlasmaEditMode(true); QVERIFY(c.plasmaEditMode());
   c.setPlasmaEditMode(false); QVERIFY(!c.plasmaEditMode());
 }
 void virtualDesktopSwitchReachesSectors() {
   QTemporaryDir dir; Controller c(dir.filePath("config.json"),nullptr,dir.path());
   QSignalSpy spy(&c,&Controller::virtualDesktopChanged);
   QVERIFY(QMetaObject::invokeMethod(&c,"kwinVirtualDesktopChanged",Qt::DirectConnection,Q_ARG(QString,QString("desktop-2"))));
   QCOMPARE(spy.count(),1);
 }
 void renameOwnedFile() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"); QDir().mkpath(desktop);
   const auto config=dir.filePath("config.json"), oldPath=desktop+"/Original.txt", newPath=desktop+"/New name.txt";
   QFile file(oldPath); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("preserved"); file.close();
   Controller c(config,nullptr,desktop); const auto id=c.CreateFence();
   const auto oldUrl=QUrl::fromLocalFile(oldPath).toString(), newUrl=QUrl::fromLocalFile(newPath).toString(QUrl::FullyEncoded);
   QCOMPARE(c.AddUrls(id,{oldUrl}),1);
   bool renamed=false;
   QVERIFY(QMetaObject::invokeMethod(&c,"RenameItem",Qt::DirectConnection,Q_RETURN_ARG(bool,renamed),
       Q_ARG(QString,id),Q_ARG(QString,oldUrl),Q_ARG(QString,QString("New name.txt"))));
   QVERIFY(renamed); QVERIFY(!QFileInfo::exists(oldPath));
   QFile result(newPath); QVERIFY(result.open(QIODevice::ReadOnly)); QCOMPARE(result.readAll(),QByteArray("preserved"));
   QCOMPARE(c.DesktopAssignments(),QStringList{newUrl}); QVERIFY(c.flush());
   Controller restored(config,nullptr,desktop); QCOMPARE(restored.DesktopAssignments(),QStringList{newUrl});
 }
 void renameGuardsAndSymlink() {
   QTemporaryDir dir; Controller c(dir.filePath("config.json"),nullptr,dir.path());
   auto id=c.CreateFence();
   QFile target(dir.filePath("target")); QVERIFY(target.open(QIODevice::WriteOnly)); target.write("safe"); target.close();
   const auto oldPath=dir.filePath("link"), oldUrl=QUrl::fromLocalFile(oldPath).toString();
   QVERIFY(QFile::link(target.fileName(),oldPath)); QCOMPARE(c.AddUrls(id,{oldUrl}),1);
   auto rename=[&](const QString &url,const QString &name){bool ok=false;
     if(!QMetaObject::invokeMethod(&c,"RenameItem",Qt::DirectConnection,Q_RETURN_ARG(bool,ok),
         Q_ARG(QString,id),Q_ARG(QString,url),Q_ARG(QString,name))) return false;
     return ok;};
   for(const auto &name:QStringList{"",".","..","../escape","nested/name","target"}) QVERIFY(!rename(oldUrl,name));
   QVERIFY(c.Lock(id,true)); QVERIFY(!rename(oldUrl,"renamed")); QVERIFY(c.Lock(id,false));
   QVERIFY(!rename(QUrl::fromLocalFile(target.fileName()).toString(),"unowned"));
   QVERIFY(rename(oldUrl,"renamed")); QVERIFY(QFileInfo(dir.filePath("renamed")).isSymLink());
   QCOMPARE(QFileInfo(dir.filePath("renamed")).symLinkTarget(),target.fileName());
   QVERIFY(target.open(QIODevice::ReadOnly)); QCOMPARE(target.readAll(),QByteArray("safe"));
 }
 void repairMissingReference() {
   QTemporaryDir dir; Controller c(dir.filePath("config.json"),nullptr,dir.path());
   const auto a=c.CreateFence(),b=c.CreateFence();
   const auto missing=QUrl::fromLocalFile(dir.filePath("gone.txt")).toString();
   QFile file(dir.filePath("replacement.txt")); QVERIFY(file.open(QIODevice::WriteOnly));file.write("keep");file.close();
   const auto replacement=QUrl::fromLocalFile(file.fileName()).toString();
   QCOMPARE(c.AddUrls(a,{missing}),1);QCOMPARE(c.AddUrls(b,{replacement}),1);
   auto repair=[&](const QString &next){bool ok=false;
     if(!QMetaObject::invokeMethod(&c,"RepairItem",Qt::DirectConnection,Q_RETURN_ARG(bool,ok),
         Q_ARG(QString,a),Q_ARG(QString,missing),Q_ARG(QString,next)))return false;
     return ok;};
   QVERIFY(!repair(replacement)); QVERIFY(c.RemoveItem(b,replacement));
   QVERIFY(!repair(missing)); QVERIFY(c.Lock(a,true)); QVERIFY(!repair(replacement)); QVERIFY(c.Lock(a,false));
   QVERIFY(repair(replacement)); QCOMPARE(c.DesktopAssignments(),QStringList{replacement});
   QVERIFY(!QFileInfo::exists(dir.filePath("gone.txt")));
   QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("keep"));
   Controller restored(dir.filePath("config.json"),nullptr,dir.path());QCOMPARE(restored.DesktopAssignments(),QStringList{replacement});
 }
 void renameFolderUpdatesNestedReferences() {
   QTemporaryDir dir; Controller c(dir.filePath("config.json"),nullptr,dir.path());
   const auto a=c.CreateFence(),b=c.CreateFence();
   const auto folder=dir.filePath("Before");QDir().mkpath(folder);
   QFile child(folder+"/child.txt");QVERIFY(child.open(QIODevice::WriteOnly));child.write("nested");child.close();
   const auto url=QUrl::fromLocalFile(folder).toString();
   QCOMPARE(c.AddUrls(a,{url}),1);QCOMPARE(c.AddUrls(b,{QUrl::fromLocalFile(child.fileName()).toString()}),1);
   QVERIFY(c.Lock(b,true));QVERIFY(!c.RenameItem(a,url,"After"));QVERIFY(QFileInfo::exists(child.fileName()));
   QVERIFY(c.Lock(b,false));QVERIFY(c.RenameItem(a,url,"After"));
   const auto newChild=dir.filePath("After/child.txt");
   QCOMPARE(c.record(b).value("items").toList().first().toMap().value("url").toString(),QUrl::fromLocalFile(newChild).toString());
   QFile result(newChild);QVERIFY(result.open(QIODevice::ReadOnly));QCOMPARE(result.readAll(),QByteArray("nested"));
 }
 void missingMenuFitsWrappedText() {
   QTemporaryDir dir;Controller c(dir.filePath("config.json"));const auto id=c.CreateFence();
   const auto url=QUrl::fromLocalFile(dir.path()+"/"+QString(170,'a')+"/Missing.txt").toString();
   QCOMPARE(c.AddUrls(id,{url}),1);c.itemMenu(id,url);
   QScopedPointer<QDialog> dialog;
   for(auto*w:QApplication::topLevelWidgets())if(w->windowTitle()=="Fence item")dialog.reset(qobject_cast<QDialog*>(w));
   QVERIFY(dialog);QTest::qWait(50);
   int wrapped=0;
   for(auto*label:dialog->findChildren<QLabel*>())if(label->wordWrap()){
     ++wrapped;QVERIFY2(label->height()>=label->heightForWidth(label->width()),qPrintable(label->text()));
   }
   QCOMPARE(wrapped,2);
 }
 void desktopAssignmentsLifecycle() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"); QDir().mkpath(desktop);
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   const auto a=c.CreateFence(), b=c.CreateFence();
   const auto url=QUrl::fromLocalFile(desktop+"/A space.txt").toString(QUrl::FullyEncoded);
   const auto link=QUrl::fromLocalFile(desktop+"/Link").toString(QUrl::FullyEncoded);
   QFile original(dir.filePath("outside")); QVERIFY(original.open(QIODevice::WriteOnly)); original.write("safe"); original.close();
   QVERIFY(QFile::link(original.fileName(),desktop+"/Link"));
   QSignalSpy changes(&c,&Controller::DesktopAssignmentsChanged);
   QCOMPARE(c.AddUrls(a,{url,link,QUrl::fromLocalFile(desktop+"/sub/child").toString(),QUrl::fromLocalFile(dir.filePath("outside")).toString()}),4);
   QStringList expected{url,link}; expected.sort(); QCOMPARE(c.DesktopAssignments(),expected); QVERIFY(changes.count()>0);
   changes.clear(); QVERIFY(c.MoveItem(a,url,b,-1)); QVERIFY(changes.count()>0);
   QVERIFY(c.CloseFence(a)); QCOMPARE(c.DesktopAssignments(),QStringList{url});
   QVERIFY(c.Reopen(a)); QCOMPARE(c.DesktopAssignments(),expected);
   QVERIFY(c.RemoveItem(b,url)); QCOMPARE(c.DesktopAssignments(),QStringList{link});
   changes.clear(); QVERIFY(c.Forget(a)); QVERIFY(c.DesktopAssignments().isEmpty()); QVERIFY(changes.count()>0);
   QVERIFY(QFileInfo(desktop+"/Link").isSymLink()); QVERIFY(QFileInfo::exists(original.fileName()));
 }
 void tokenReleaseAndTransfer() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"); QDir().mkpath(desktop);
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   const auto a=c.CreateFence(), b=c.CreateFence();
   const auto url=QUrl::fromLocalFile(desktop+"/Keep.txt").toString();
   const auto dest=QUrl::fromLocalFile(desktop).toString();
   QFile file(desktop+"/Keep.txt"); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("original"); file.close();
   QCOMPARE(c.AddUrls(a,{url}),1);
   QVERIFY(c.beginItemDragToken(a,"file:///not-a-member").isEmpty());
   const auto token=c.beginItemDragToken(a,url); QVERIFY(!token.isEmpty()); QVERIFY(c.itemDragActive());
   QVERIFY(!c.ReleaseDesktopItem("invented",dest));
   QVERIFY(!c.ReleaseDesktopItem(token,QUrl::fromLocalFile(dir.path()).toString()));
   QSignalSpy changes(&c,&QAbstractItemModel::dataChanged);
   QVERIFY(c.TransferDraggedItem(token,b)); QCOMPARE(changes.count(),0);
   QVERIFY(!c.ReleaseDesktopItem(token,dest));
   c.endItemDragToken(token); QCOMPARE(changes.count(),0); QTRY_VERIFY(!c.itemDragActive()); QTRY_VERIFY(changes.count()>0);
   const auto release=c.beginItemDragToken(b,url); QVERIFY(release!=token);
   c.endItemDragToken(release); QVERIFY(c.ReleaseDesktopItem(release,dest));
   QVERIFY(c.DesktopAssignments().isEmpty()); QVERIFY(!c.ReleaseDesktopItem(release,dest));
   QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),QByteArray("original"));
 }
 void dragAuthorizationBounds() {
   QTemporaryDir dir;const auto desktop=dir.filePath("Desktop");QDir().mkpath(desktop);
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   const auto a=c.CreateFence(),b=c.CreateFence();
   const auto url=QUrl::fromLocalFile(desktop+"/A.txt").toString();
   const auto dest=QUrl::fromLocalFile(desktop).toString();
   QCOMPARE(c.AddUrls(a,{url}),1);
   QVERIFY(c.Lock(a,true));QCOMPARE(c.AddUrls(b,{url}),0);QVERIFY(c.beginItemDragToken(a,url).isEmpty());
   QVERIFY(c.Lock(a,false));QCOMPARE(c.AddUrls(b,{url}),1);
   QVERIFY(c.record(a).value("items").toList().isEmpty());
   auto token=c.beginItemDragToken(b,url);QVERIFY(!token.isEmpty());
   QVERIFY(c.Lock(b,true));QVERIFY(!c.ReleaseDesktopItem(token,dest));
   QVERIFY(c.Lock(b,false));c.endItemDragToken(token);QTRY_VERIFY(!c.itemDragActive());
   QTest::qWait(1600);QVERIFY(!c.ReleaseDesktopItem(token,dest));
   token=c.beginItemDragToken(b,url);QVERIFY(!token.isEmpty());
   QVERIFY(c.CloseFence(b));QVERIFY(!c.ReleaseDesktopItem(token,dest));
   c.endItemDragToken(token);QTRY_VERIFY(!c.itemDragActive());
   QVERIFY(c.Reopen(b));
   token=c.beginItemDragToken(b,url);QVERIFY(!token.isEmpty());
   c.endItemDragToken(token,false);
   QVERIFY(!c.ReleaseDesktopItem(token,dest));
   QTRY_VERIFY(!c.itemDragActive());
   const auto outside=QUrl::fromLocalFile(dir.filePath("outside")).toString();
   QCOMPARE(c.AddUrls(b,{outside}),1);token=c.beginItemDragToken(b,outside);
   QVERIFY(!c.ReleaseDesktopItem(token,dest));
   c.endItemDragToken(token);
 }
 void createAndRestore() {
   QTemporaryDir dir;
   const auto path=dir.filePath("config.json");
   QString id;
   { Controller c(path); QSignalSpy rows(&c,&QAbstractItemModel::rowsInserted);
     id=c.CreateFence(); QVERIFY(!id.isEmpty()); QCOMPARE(c.rowCount(),1);
     QCOMPARE(rows.count(),1); QVERIFY(c.Rename(id,"Work")); QVERIFY(c.flush()); }
   Controller c(path); QCOMPARE(c.rowCount(),1); QCOMPARE(c.record(id).value("title").toString(),QString("Work"));
 }
 void themeColorsStayActiveWhenUnfocused() {
   // KDE gives unfocused windows a different (inactive) selection colour; fences
   // sit on the desktop and must keep the active one.
   QTemporaryDir dir; Controller c(dir.filePath("config.json"));
   const QPalette old=QGuiApplication::palette();
   QPalette p(old);
   p.setColor(QPalette::Active,QPalette::Highlight,QColor("#5fb3c7"));
   p.setColor(QPalette::Inactive,QPalette::Highlight,QColor("#2d545d"));
   p.setColor(QPalette::Active,QPalette::HighlightedText,QColor("#0c1416"));
   p.setColor(QPalette::Active,QPalette::Window,QColor("#202326"));
   p.setColor(QPalette::Active,QPalette::WindowText,QColor("#fcfcfc"));
   QSignalSpy spy(&c,&Controller::themeColorsChanged);
   QApplication::setPalette(p);
   QTRY_VERIFY(spy.count()>=1);
   const auto t=c.themeColors();
   QCOMPARE(t.value("highlight").value<QColor>(),QColor("#5fb3c7"));
   QCOMPARE(t.value("highlightedText").value<QColor>(),QColor("#0c1416"));
   QCOMPARE(t.value("background").value<QColor>(),QColor("#202326"));
   QCOMPARE(t.value("text").value<QColor>(),QColor("#fcfcfc"));
   QApplication::setPalette(old);
 }
 void sortingRulesSendNewDesktopFilesToSectors() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"), state=dir.filePath("state"); QDir().mkpath(desktop);
   auto touch=[&](const QString &name,const QByteArray &bytes={}){QFile f(desktop+"/"+name);QVERIFY(f.open(QIODevice::WriteOnly));f.write(bytes);};
   auto url=[&](const QString &name){return QUrl::fromLocalFile(desktop+"/"+name).toString(QUrl::FullyEncoded);};
   touch("old.png",QByteArray::fromHex("89504e470d0a1a0a"));                // there before: not "new"
   touch("mine.png",QByteArray::fromHex("89504e470d0a1a0a"));
   { QFile f(desktop+"/.hidden");QVERIFY(f.open(QIODevice::WriteOnly));f.write("mine.png\n"); } // the user's own hidden line
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   c.enableDesktopHiding(state);
   const auto pics=c.CreateFence(), tools=c.CreateFence(), folder=c.CreateFence(), closed=c.CreateFence();
   QVERIFY(c.SetFolder(folder,QUrl::fromLocalFile(dir.path()).toString()));
   QVERIFY(c.CloseFence(closed));
   auto rule=[](const QString &kind,const QString &pattern,const QString &fence,bool on=true){
     return QJsonObject{{"kind",kind},{"pattern",pattern},{"fence",fence},{"enabled",on}};};
   // A bad rule rejects the whole list; the old rules stay.
   QVERIFY(!c.SetRules(QJsonDocument(QJsonArray{rule("type","images",pics),rule("type","bogus",pics)}).toJson()));
   QVERIFY(!c.SetRules("not json"));
   QCOMPARE(c.Rules(),QString("[]"));
   // Rules pointing at a folder sector or a closed sector are skipped in favour of the next one.
   QVERIFY(c.SetRules(QJsonDocument(QJsonArray{rule("extension","AppImage",folder),rule("extension","AppImage",closed),
       rule("extension","AppImage",tools),rule("type","images",pics),rule("name","*",tools,false),rule("name","download*",pics)}).toJson()));
   QCOMPARE(QJsonDocument::fromJson(c.Rules().toUtf8()).array().size(),6);
   touch("pog.AppImage");
   touch("photo.jpg",QByteArray::fromHex("ffd8ffe0"));
   touch("download.png.part");            // in progress: left alone
   touch("readme.txt");                   // no rule matches
   QTRY_VERIFY_WITH_TIMEOUT(c.record(tools).value("items").toList().size()==1,5000);
   QTRY_VERIFY_WITH_TIMEOUT(c.record(pics).value("items").toList().size()==1,5000);
   QCOMPARE(c.record(tools).value("items").toList()[0].toMap().value("url").toString(),url("pog.AppImage"));
   QCOMPARE(c.record(pics).value("items").toList()[0].toMap().value("url").toString(),url("photo.jpg"));
   QVERIFY(c.record(folder).value("items").toList().size()>0);                  // its own listing, nothing added
   QVERIFY(QFileInfo::exists(desktop+"/pog.AppImage"));                         // nothing moved on disk
   QVERIFY(QFileInfo::exists(dir.filePath("pog.AppImage"))==false);
   const auto hidden=[&]{QFile f(desktop+"/.hidden");return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();};
   QVERIFY(hidden().contains("pog.AppImage")); QVERIFY(hidden().contains("photo.jpg")); // hidden from the desktop like a drop
   QTest::qWait(1200);
   QCOMPARE(c.record(pics).value("items").toList().size(),1);                   // the .part file and readme stayed loose
   // "Sort desktop now" takes existing loose icons, but not ones the user hid.
   QCOMPARE(c.SortDesktopNow(),1);
   const auto picItems=c.record(pics).value("items").toList();
   QCOMPARE(picItems.size(),2);
   QVERIFY(picItems[0].toMap().value("url").toString()==url("old.png")||picItems[1].toMap().value("url").toString()==url("old.png"));
   QCOMPARE(c.SortDesktopNow(),0);                                             // already sorted
   // A file already in a sector is never taken over by a rule.
   QVERIFY(c.SetRules(QJsonDocument(QJsonArray{rule("type","images",tools)}).toJson()));
   QCOMPARE(c.SortDesktopNow(),0);
   // Rules persist.
   QVERIFY(c.flush());
   Controller again(dir.filePath("config.json"),nullptr,desktop);
   QCOMPARE(QJsonDocument::fromJson(again.Rules().toUtf8()).array()[0].toObject().value("fence").toString(),tools);
 }
 void layoutSnapshotsSaveAndRestoreEverything() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"); QDir().mkpath(desktop);
   for(const auto &name:QStringList{"a.txt","b.txt"}){QFile f(desktop+"/"+name);QVERIFY(f.open(QIODevice::WriteOnly));}
   auto url=[&](const QString &name){return QUrl::fromLocalFile(desktop+"/"+name).toString(QUrl::FullyEncoded);};
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   const auto one=c.CreateFence();
   QCOMPARE(c.AddUrls(one,{url("a.txt")}),1);
   c.moveFence(one,100,120,true);
   QVERIFY(!c.SaveLayout("  "));
   QVERIFY(c.SaveLayout("Work"));
   // Change it all.
   c.moveFence(one,300,200,true); QCOMPARE(c.AddUrls(one,{url("b.txt")}),1);
   QVERIFY(c.SetAppearance(one,false,"#abcdef",0.5));
   const auto two=c.CreateFence();
   QSignalSpy reset(&c,&QAbstractItemModel::modelReset);
   QVERIFY(c.RestoreLayout("Work"));
   QCOMPARE(reset.count(),1);
   QCOMPARE(c.rowCount(),1);
   QCOMPARE(c.record(one).value("x").toInt(),100);
   QCOMPARE(c.record(one).value("items").toList().size(),1);
   QCOMPARE(c.record(one).value("followTheme").toBool(),true);
   QVERIFY(c.record(two).isEmpty());
   // The layout before restoring is kept, so a restore can be undone.
   const auto names=[&]{QStringList n;for(const auto &v:QJsonDocument::fromJson(c.Layouts().toUtf8()).array())n<<v.toObject().value("name").toString();return n;};
   QCOMPARE(names(),(QStringList{"Work","Before last restore"}));
   QVERIFY(c.RestoreLayout("Before last restore"));
   QCOMPARE(c.rowCount(),2);
   QCOMPARE(c.record(one).value("items").toList().size(),2);
   QCOMPARE(c.record(one).value("x").toInt(),300);
   QVERIFY(!c.RestoreLayout("Missing"));
   QVERIFY(c.RenameLayout("Work","Office")); QVERIFY(!c.RenameLayout("Office","Before last restore"));
   QVERIFY(c.DeleteLayout("Before last restore"));
   QCOMPARE(names(),QStringList{"Office"});
   QCOMPARE(QJsonDocument::fromJson(c.Layouts().toUtf8()).array()[0].toObject().value("sectors").toInt(),1);
 }
 void monitorSetupsRememberTheirOwnLayout() {
   QTemporaryDir dir; const auto config=dir.filePath("config.json");
   Controller c(config,nullptr,dir.filePath("Desktop"));
   const auto id=c.CreateFence();
   c.setScreenSetup("laptop");               // first setup: just adopted
   c.moveFence(id,100,100,true);
   QVERIFY(c.flush());
   c.setScreenSetup("docked");               // new setup, nothing saved for it: stays put
   QCOMPARE(c.record(id).value("x").toInt(),100);
   QCOMPARE(c.ScreenSetup(),QString("docked"));
   c.moveFence(id,300,150,true);
   c.setScreenSetup("laptop");               // back on the laptop: its layout returns
   QCOMPARE(c.record(id).value("x").toInt(),100);
   c.setScreenSetup("docked");
   QCOMPARE(c.record(id).value("x").toInt(),300);
   QCOMPARE(c.record(id).value("y").toInt(),150);
   // Turned off: no switching.
   QVERIFY(c.SetOption("layoutPerSetup","false"));
   c.setScreenSetup("laptop");
   QCOMPARE(c.record(id).value("x").toInt(),300);
   QVERIFY(Controller::currentScreenSetup().size()>0);
 }
 void previewsComeFromKdePlugins() {
   QCOMPARE(PreviewProvider::urlFromId("file:///a%20b/c?123"),QString("file:///a%20b/c"));
   QCOMPARE(PreviewProvider::urlFromId("file:///plain"),QString("file:///plain"));
   QVERIFY(PreviewProvider::plugins().size()>0);
   QTemporaryDir dir; const auto folder=dir.filePath("Pics"); QDir().mkpath(folder);
   for(const auto &[name,colour]:QList<QPair<QString,QColor>>{{"red.png",Qt::red},{"blue.png",Qt::blue}}){
     QImage img(96,96,QImage::Format_RGB32);img.fill(colour);QVERIFY(img.save(folder+"/"+name));}
   PreviewProvider provider;
   auto get=[&](const QString &path){
     std::unique_ptr<QQuickImageResponse> r(provider.requestImageResponse(QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)+"?1",QSize(128,128)));
     QSignalSpy done(r.get(),&QQuickImageResponse::finished);
     if(!done.wait(20000))return QImage();
     std::unique_ptr<QQuickTextureFactory> t(r->textureFactory());
     const auto img=t?t->image():QImage();
     return img.width()>1?img:QImage();                               // 1x1 marker = no preview
   };
   const auto file=get(folder+"/red.png");
   QVERIFY(!file.isNull());
   QVERIFY(qRed(file.pixel(file.width()/2,file.height()/2))>200);       // the picture itself
   if(!PreviewProvider::plugins().contains("directorythumbnail"))QSKIP("folder previews turned off in Dolphin");
   const auto preview=get(folder);
   QVERIFY2(!preview.isNull(),"KDE drew no folder preview");
   bool red=false,blue=false;                                          // the folder shows what is inside
   for(int y=0;y<preview.height();y+=2)for(int x=0;x<preview.width();x+=2){const QColor c=preview.pixelColor(x,y);
     if(c.red()>200&&c.green()<60&&c.blue()<60)red=true;if(c.blue()>200&&c.red()<60&&c.green()<60)blue=true;}
   QVERIFY(red&&blue);
   QVERIFY(get(dir.filePath("missing.png")).isNull());                // nothing to preview: QML keeps the icon
 }
 void quickHideTogglesEverySector() {
   QTemporaryDir dir; Controller c(dir.filePath("config.json"),nullptr,dir.filePath("Desktop"));
   const auto id=c.CreateFence();
   QSignalSpy spy(&c,&Controller::quickHiddenChanged);
   QVERIFY(!c.QuickHidden());
   QVERIFY(c.ToggleQuickHide()); QVERIFY(c.QuickHidden()); QCOMPARE(spy.count(),1);
   QVERIFY(!c.record(id).value("closed").toBool());          // only out of sight, nothing changes
   QVERIFY(!c.ToggleQuickHide()); QVERIFY(!c.QuickHidden());
   c.SetQuickHidden(true); QVERIFY(c.DrawFence()); QVERIFY(!c.QuickHidden()); c.cancelDrawing();   // drawing shows them again
   c.SetQuickHidden(true); QVERIFY(!c.CreateFence().isEmpty()); QVERIFY(!c.QuickHidden());
   // Turned off in settings: the shortcut and mouse action do nothing (but can always show).
   QVERIFY(c.SetOption("quickHide","false"));
   QVERIFY(!c.ToggleQuickHide()); QVERIFY(!c.QuickHidden());
   c.SetQuickHidden(true); QVERIFY(!c.ToggleQuickHide()); QVERIFY(!c.QuickHidden());
   QVERIFY(c.flush());
   Controller again(dir.filePath("config.json"),nullptr,dir.filePath("Desktop"));
   QVERIFY(!again.QuickHidden());                           // never saved: a restart shows every sector
 }
 void tabsStackSectorsIntoOne() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"); QDir().mkpath(desktop);
   for(const auto &name:QStringList{"a.txt","b.txt"}){QFile f(desktop+"/"+name);QVERIFY(f.open(QIODevice::WriteOnly));}
   auto url=[&](const QString &name){return QUrl::fromLocalFile(desktop+"/"+name).toString(QUrl::FullyEncoded);};
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   const auto a=c.CreateFenceAt("x",20,40,300,200,false), b=c.CreateFenceAt("x",400,40,300,220,false);
   QCOMPARE(c.AddUrls(a,{url("a.txt")}),1); QCOMPARE(c.AddUrls(b,{url("b.txt")}),1);
   QVERIFY(c.Rename(a,"Work")); QVERIFY(c.Rename(b,"Games"));
   const auto screen=c.record(a).value("screen").toString();
   // Drop target: B's title bar, not its body; never the dragged sector's own stack.
   QCOMPARE(c.tabTargetAt(screen,450,50,a),b);
   QVERIFY(c.tabTargetAt(screen,450,150,a).isEmpty());
   QVERIFY(c.tabTargetAt(screen,450,50,b).isEmpty());
   QVERIFY(c.AddTab(b,a));
   // The stack sits where B was; A is shown, B is behind its tab.
   auto ra=c.record(a), rb=c.record(b);
   QCOMPARE(ra.value("x").toInt(),400); QCOMPARE(ra.value("height").toInt(),220);
   QVERIFY(!ra.value("tabHidden").toBool()); QVERIFY(rb.value("tabHidden").toBool());
   const auto tabs=ra.value("tabs").toList();
   QCOMPARE(tabs.size(),2);
   QCOMPARE(tabs[0].toMap().value("title").toString(),QString("Games"));
   QVERIFY(tabs[1].toMap().value("active").toBool());
   QCOMPARE(ra.value("items").toList().size(),1);              // each tab shows its own icons
   QCOMPARE(c.DesktopAssignments().size(),2);                  // the other tab's icons stay hidden
   QVERIFY(c.tabTargetAt(screen,450,50,a).isEmpty());          // own stack
   // Switching, moving and closing act on the stack.
   QVERIFY(c.SetActiveTab(b));
   QVERIFY(c.record(a).value("tabHidden").toBool()); QVERIFY(!c.record(b).value("tabHidden").toBool());
   c.moveFence(a,100,300,true);
   QCOMPARE(c.record(b).value("x").toInt(),100); QCOMPARE(c.record(a).value("y").toInt(),300);
   QVERIFY(c.SetAppearance(a,false,"#445566",0.7));
   QCOMPARE(c.record(b).value("color").toString(),QString("#445566"));   // one look for the stack
   QVERIFY(c.CloseFence(a));
   QVERIFY(c.record(b).value("closed").toBool());
   QVERIFY(c.DesktopAssignments().isEmpty());                  // closed stack: every icon back on the desktop
   QVERIFY(c.Reopen(b)); QCOMPARE(c.DesktopAssignments().size(),2);
   QVERIFY(c.Lock(a,true));
   QVERIFY(c.record(b).value("locked").toBool());
   QVERIFY(!c.DetachTab(a)); QVERIFY(!c.RemoveItem(b,url("b.txt")));
   QVERIFY(c.Lock(b,false));
   // Detach: out beside the stack, not on top of it.
   QVERIFY(c.DetachTab(a));
   ra=c.record(a); rb=c.record(b);
   QVERIFY(ra.value("tabs").toList().isEmpty()); QVERIFY(!ra.value("tabHidden").toBool()); QVERIFY(!rb.value("tabHidden").toBool());
   QVERIFY(!QRect(ra.value("x").toInt(),ra.value("y").toInt(),ra.value("width").toInt(),ra.value("height").toInt())
            .intersects(QRect(rb.value("x").toInt(),rb.value("y").toInt(),rb.value("width").toInt(),rb.value("height").toInt())));
   QVERIFY(!c.DetachTab(a));
   // Stacks persist.
   QVERIFY(c.AddTab(a,b)); QVERIFY(c.flush());
   Controller again(dir.filePath("config.json"),nullptr,desktop);
   QCOMPARE(again.record(a).value("tabs").toList().size(),2);
   QVERIFY(again.record(a).value("tabHidden").toBool());
 }
 void styleOpacityAndCreateAt() {
   QTemporaryDir dir; const auto path=dir.filePath("config.json"); QString id;
   { Controller c(path);
     id=c.CreateFenceAt(QString("no-such-output"),40,50,30,20,false);
     QVERIFY(!id.isEmpty());
     auto r=c.record(id);
     QCOMPARE(r.value("x").toInt(),40); QCOMPARE(r.value("y").toInt(),50);
     QCOMPARE(r.value("width").toInt(),Fences::MinWidth); QCOMPARE(r.value("height").toInt(),Fences::MinHeight);
     QCOMPARE(r.value("hiddenTitle").toBool(),false);
     QCOMPARE(r.value("titleCentered").toBool(),false); QCOMPARE(r.value("titleButtons").toBool(),true);
     QCOMPARE(r.value("hiddenTitleOpacity").toDouble(),1.0); QVERIFY(!r.contains("hiddenTextFollows"));
     QVERIFY(c.SetTitleCentered(id,true)); QCOMPARE(c.record(id).value("titleCentered").toBool(),true);
     QVERIFY(c.SetTitleButtons(id,false)); QCOMPARE(c.record(id).value("titleButtons").toBool(),false);
     QVERIFY(c.SetHiddenTitleOpacity(id,0.5)); QCOMPARE(c.record(id).value("hiddenTitleOpacity").toDouble(),0.5); QVERIFY(!c.SetHiddenTitleOpacity(id,0));
     QVERIFY(!c.SetTitleCentered("missing",true)); QVERIFY(!c.SetTitleButtons("missing",true)); QVERIFY(!c.SetHiddenTitleOpacity("missing",0.5));
     QVERIFY(c.SetTitleStyle(id,"minimal")); QVERIFY(!c.SetTitleStyle(id,"bogus"));
     QVERIFY(c.SetHiddenTitle(id,true));
     QCOMPARE(c.record(id).value("hiddenOpacity").toDouble(),1.0);
     QVERIFY(c.SetHiddenOpacity(id,0.4)); QCOMPARE(c.record(id).value("hiddenOpacity").toDouble(),0.4);
     QVERIFY(!c.SetHiddenOpacity(id,0)); QVERIFY(!c.SetHiddenOpacity("missing",0.5));
     QVERIFY(c.SetOpacity(id,0.25)); QCOMPARE(c.record(id).value("opacity").toDouble(),0.25);
     QVERIFY(!c.SetOpacity(id,1.5)); QVERIFY(!c.SetOpacity(id,std::nan("")));
     QVERIFY(c.SetOpacity(id,0)); QCOMPARE(c.record(id).value("opacity").toDouble(),0.0);
     QVERIFY(!c.SetTitleStyle("missing","full"));
     QVERIFY(c.flush()); }
   Controller c(path); auto r=c.record(id);
   QCOMPARE(r.value("titleCentered").toBool(),true); QCOMPARE(r.value("titleButtons").toBool(),false); QCOMPARE(r.value("hiddenTitle").toBool(),true);
   QCOMPARE(r.value("opacity").toDouble(),0.0);
   QVERIFY(c.SetOpacity(id,-1)); QCOMPARE(c.record(id).value("opacity").toDouble(),c.settings().value("defaultOpacity").toDouble());
 }
 void drawModeCreatesFenceOrCancels() {
   QTemporaryDir dir; Controller c(dir.filePath("config.json"));
   QSignalSpy spy(&c,&Controller::drawingChanged);
   QVERIFY(!c.drawing());
   QCOMPARE(c.finishDrawing("no-such-output",40,50,300,200),QString()); // only while drawing
   QCOMPARE(c.rowCount(),0);
   QVERIFY(c.DrawFence()); QVERIFY(c.drawing());
   QVERIFY(c.DrawFence()); QCOMPARE(spy.count(),1); // already drawing: no second change
   // A click or a tiny box is a cancel, not a fence.
   QCOMPARE(c.finishDrawing("no-such-output",10,10,23,200),QString());
   QVERIFY(!c.drawing()); QCOMPARE(c.rowCount(),0); QCOMPARE(spy.count(),2);
   QVERIFY(c.DrawFence());
   QCOMPARE(c.finishDrawing("no-such-output",10,10,200,23),QString()); QCOMPARE(c.rowCount(),0);
   QVERIFY(c.DrawFence());
   const auto id=c.finishDrawing("no-such-output",40,50,300,200);
   QVERIFY(!id.isEmpty()); QVERIFY(!c.drawing());
   auto r=c.record(id);
   QCOMPARE(r.value("x").toInt(),40); QCOMPARE(r.value("y").toInt(),50);
   QCOMPARE(r.value("width").toInt(),300); QCOMPARE(r.value("height").toInt(),200);
   // A drawn fence asks for its name right away.
   auto renameDialog=[]{for(auto *w:QApplication::topLevelWidgets())if(w->isVisible()&&w->windowTitle()=="Rename fence")return w;return (QWidget*)nullptr;};
   QTRY_VERIFY(renameDialog());
   // Wide enough that the window title isn't elided beside extra decoration buttons.
   QTRY_VERIFY(renameDialog()->width()>=460);
   renameDialog()->close(); QTRY_VERIFY(!renameDialog());
   QVERIFY(c.DrawFence()); c.cancelDrawing(); QVERIFY(!c.drawing()); QCOMPARE(c.rowCount(),1);
   const int changes=spy.count(); c.cancelDrawing(); QCOMPARE(spy.count(),changes);
   // Not while a fence item is being dragged.
   const auto file=QUrl::fromLocalFile(dir.filePath("item.txt")).toString();
   QCOMPARE(c.AddUrls(id,{file}),1);
   const auto token=c.beginItemDragToken(id,file); QVERIFY(!token.isEmpty());
   QVERIFY(!c.DrawFence()); QVERIFY(!c.drawing());
   c.endItemDragToken(token); QTRY_VERIFY(!c.itemDragActive());
   QVERIFY(c.Lock(id,true));
 }
 void droppedUrlsPreferTheDraggedEntry() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop");
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   const auto d=[&](const QString &n){return QUrl::fromLocalFile(desktop+"/"+n).toString(QUrl::FullyEncoded);};
   // desktop:/ entries become the entry itself (not the symlink target from text/uri-list).
   QCOMPARE(c.droppedUrls("desktop:/pog.AppImage\r\n",{"file:///apps/pog-real.AppImage"}),QStringList{d("pog.AppImage")});
   QCOMPARE(c.droppedUrls("# comment\r\ndesktop:/My%20App.desktop\r\ndesktop:/Sub/x.txt\r\n",{"file:///a","file:///b"}),(QStringList{d("My App.desktop"),d("Sub/x.txt")}));
   QCOMPARE(c.droppedUrls("desktop:///y.txt",{"file:///y"}),QStringList{d("y.txt")});
   // Anything else (e.g. files from Dolphin): the plain URL offered alongside.
   QCOMPARE(c.droppedUrls("file:///home/me/real.txt\r\n",{"file:///home/me/real.txt"}),QStringList{"file:///home/me/real.txt"});
   // Other schemes: the local URL offered alongside, by position.
   QCOMPARE(c.droppedUrls("trash:/0-a\r\ndesktop:/b\r\n",{"file:///t/a","file:///x/b-target"}),(QStringList{"file:///t/a",d("b")}));
   // Lists that don't line up, or nothing usable: the plain URLs.
   QCOMPARE(c.droppedUrls("trash:/0-a\r\n",{"file:///t/a","file:///t/b"}),(QStringList{"file:///t/a","file:///t/b"}));
   QCOMPARE(c.droppedUrls("",{"file:///t/a"}),QStringList{"file:///t/a"});
   // Never escape the desktop folder.
   QCOMPARE(c.droppedUrls("desktop:/../secret\r\n",{"file:///t/a"}),QStringList{"file:///t/a"});
 }
 void desktopLinkFilesShowTheirOwnIconAndName() {
   // KDE "Link to location" files (network shares etc.) are desktop files of
   // Type=Link, often without a .desktop suffix: show their Icon/Name like Folder View.
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop");QDir().mkpath(desktop);
   auto write=[&](const QString &n,const QByteArray &t){QFile f(desktop+"/"+n);QVERIFY(f.open(QIODevice::WriteOnly));f.write(t);};
   write("Raid","[Desktop Entry]\nIcon=knetattach\nName=Raid share\nType=Link\nURL[$e]=smb://nas.local/Raid\n");
   write("web.desktop","[Desktop Entry]\nIcon=internet-web-browser\nName=Site\nType=Link\nURL=https://kde.org\n");
   write("app.desktop","[Desktop Entry]\nIcon=utilities-terminal\nName=Term\nType=Application\nExec=true\n");
   write("notes.txt","[Desktop Entry]\nIcon=nope\nName=Fake\n");   // only true desktop files count
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   const auto id=c.CreateFence();
   QStringList urls;for(const auto &n:{"Raid","web.desktop","app.desktop","notes.txt"})urls<<QUrl::fromLocalFile(desktop+"/"+n).toString();
   QVERIFY(c.AddUrls(id,urls));
   QMap<QString,QPair<QString,QString>> got;
   for(const auto &i:c.record(id).value("items").toList()){const auto m=i.toMap();got[QUrl(m.value("url").toString()).fileName()]={m.value("name").toString(),m.value("icon").toString()};}
   QCOMPARE(got.value("Raid"),qMakePair(QString("Raid share"),QString("knetattach")));
   QCOMPARE(got.value("web.desktop"),qMakePair(QString("Site"),QString("internet-web-browser")));
   QCOMPARE(got.value("app.desktop"),qMakePair(QString("Term"),QString("utilities-terminal")));
   QCOMPARE(got.value("notes.txt").first,QString("notes.txt"));
   QVERIFY(got.value("notes.txt").second!="nope");
 }
 void desktopLauncherLinkDroppedByTargetIsHidden() {
   // Folder View offers a desktop symlink's target (/usr/share/applications/…)
   // when it is dragged; the fence must claim the desktop entry itself.
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"),apps=dir.filePath("apps"),state=dir.filePath("state");
   QDir().mkpath(desktop);QDir().mkpath(apps);
   for(const auto &n:QStringList{"term.desktop","two.desktop","other.desktop"}){QFile f(apps+"/"+n);QVERIFY(f.open(QIODevice::WriteOnly));}
   QVERIFY(QFile::link(apps+"/term.desktop",desktop+"/term.desktop"));
   QVERIFY(QFile::link(apps+"/two.desktop",desktop+"/two-a.desktop"));   // two links to one target: ambiguous
   QVERIFY(QFile::link(apps+"/two.desktop",desktop+"/two-b.desktop"));
   auto read=[&]{QFile f(desktop+"/.hidden");return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};
   const auto target=QUrl::fromLocalFile(apps+"/term.desktop").toString(), entry=QUrl::fromLocalFile(desktop+"/term.desktop").toString(QUrl::FullyEncoded);
   QString id;
   { Controller c(dir.filePath("config.json"),nullptr,desktop);
     c.enableDesktopHiding(state);
     id=c.CreateFence();
     QCOMPARE(c.AddUrls(id,{target}),1);
     QCOMPARE(c.record(id).value("items").toList().first().toMap().value("url").toString(),entry);
     QCOMPARE(read(),QByteArray("term.desktop\n"));
     QCOMPARE(c.AddUrls(id,{target}),0);                                  // already there
     QCOMPARE(c.AddUrls(id,{QUrl::fromLocalFile(apps+"/two.desktop").toString()}),1);
     QCOMPARE(c.AddUrls(id,{QUrl::fromLocalFile(apps+"/other.desktop").toString()}),1); // not on the desktop
     QCOMPARE(read(),QByteArray("term.desktop\n"));
     QVERIFY(c.flush()); }
   // A fence saved before this fix holds the target; startup adopts the desktop entry.
   { QFile f(dir.filePath("config.json"));QVERIFY(f.open(QIODevice::ReadOnly));auto json=f.readAll();f.close();
     json.replace(entry.toUtf8(),target.toUtf8());
     QVERIFY(f.open(QIODevice::WriteOnly|QIODevice::Truncate));f.write(json);f.close();
     QFile::remove(desktop+"/.hidden"); }
   { Controller c(dir.filePath("config.json"),nullptr,desktop);
     c.enableDesktopHiding(state);
     QStringList urls;for(const auto &i:c.record(id).value("items").toList())urls<<i.toMap().value("url").toString();
     QVERIFY(urls.contains(entry)); QVERIFY(!urls.contains(target));
     QCOMPARE(read(),QByteArray("term.desktop\n")); }
   { QFile f(dir.filePath("config.json"));QVERIFY(f.open(QIODevice::ReadOnly));const auto saved=f.readAll();
     QVERIFY(saved.contains(entry.toUtf8()));QVERIFY(!saved.contains(target.toUtf8())); } // the fix-up is saved
   // Another fence already holds the desktop entry: never duplicate it.
   { Controller c(dir.filePath("config.json"),nullptr,desktop);
     const auto other=c.CreateFence();
     QVERIFY(c.flush());
     QFile f(dir.filePath("config.json"));QVERIFY(f.open(QIODevice::ReadOnly));auto json=f.readAll();f.close();
     auto doc=QJsonDocument::fromJson(json).object();auto fences=doc.value("fences").toArray();
     for(int i=0;i<fences.size();++i){auto o=fences[i].toObject();
       if(o.value("id").toString()==other)o.insert("items",QJsonArray{target});
       fences[i]=o;}
     doc.insert("fences",fences);
     QVERIFY(f.open(QIODevice::WriteOnly|QIODevice::Truncate));f.write(QJsonDocument(doc).toJson());f.close(); }
   { Controller c(dir.filePath("config.json"),nullptr,desktop);
     c.enableDesktopHiding(state);
     int copies=0;for(const auto &f:QJsonDocument::fromJson(c.State().toUtf8()).object().value("fences").toArray())
       for(const auto &i:f.toObject().value("items").toArray())if(i.toString()==entry)++copies;
     QCOMPARE(copies,1); }
 }
 void folderFenceListsBrowsesAndTransfers() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"),tools=dir.filePath("Tools"),state=dir.filePath("state");
   QDir().mkpath(desktop);QDir().mkpath(tools+"/Sub/Deeper");QDir().mkpath(tools+"/alpha dir");
   auto touch=[](const QString &p,const QByteArray &data=QByteArray("x")){QFile f(p);f.open(QIODevice::WriteOnly);f.write(data);};
   touch(tools+"/b.txt");touch(tools+"/A.txt");touch(tools+"/.dot");touch(tools+"/secret.txt");touch(tools+"/.hidden","secret.txt\n");
   touch(tools+"/Sub/inner.txt");touch(desktop+"/On desktop.txt");
   const auto toolsUrl=QUrl::fromLocalFile(tools).toString(QUrl::FullyEncoded);
   Controller c(dir.filePath("config.json"),nullptr,desktop);
   QStringList opened; c.setOpener([&](const QUrl &u){opened<<u.toString(QUrl::FullyEncoded);}); // never launch apps in tests
   c.enableDesktopHiding(state);
   const auto id=c.CreateFence();
   QCOMPARE(c.AddUrls(id,{QUrl::fromLocalFile(desktop+"/On desktop.txt").toString()}),1);
   QCOMPARE(c.DesktopAssignments().size(),1);
   QVERIFY(!c.SetFolder(id,"https://example.com"));
   QVERIFY(c.SetFolder(id,toolsUrl));
   auto r=c.record(id);
   QCOMPARE(r.value("title").toString(),QString("Tools"));                 // a default name takes the folder's
   QCOMPARE(r.value("folder").toString(),toolsUrl);
   QVERIFY(c.DesktopAssignments().isEmpty());                              // shows the folder, hides nothing
   QVERIFY(!QFileInfo::exists(desktop+"/.hidden"));
   auto names=[&]{QStringList n;for(const auto &i:c.record(id).value("items").toList())n<<i.toMap().value("name").toString();return n;};
   QCOMPARE(names(),(QStringList{"alpha dir","Sub","A.txt","b.txt"}));      // folders first, like Folder View
   touch(desktop+"/Fresh.txt");
   QCOMPARE(c.AddUrls(id,{QUrl::fromLocalFile(desktop+"/Fresh.txt").toString()}),0); // drops ask instead
   // Browse inside, with a path back to the root, never above it.
   const auto sub=QUrl::fromLocalFile(tools+"/Sub").toString(QUrl::FullyEncoded);
   c.activateItem(id,sub);
   QCOMPARE(names(),(QStringList{"Deeper","inner.txt"}));
   auto crumbs=c.record(id).value("crumbs").toList();
   QCOMPARE(crumbs.size(),2);QCOMPARE(crumbs[0].toMap().value("name").toString(),QString("Tools"));
   QCOMPARE(crumbs[1].toMap().value("url").toString(),sub);
   QVERIFY(!c.BrowseFolder(id,QUrl::fromLocalFile(dir.path()).toString()));   // outside the folder
   QVERIFY(!c.BrowseFolder(id,QUrl::fromLocalFile(tools+"/A.txt").toString())); // not a folder
   QVERIFY(c.FolderUp(id));QCOMPARE(c.record(id).value("crumbs").toList().size(),1);
   QVERIFY(!c.FolderUp(id));                                               // already at the top
   QVERIFY(c.SetFolderOpensInDolphin(id,true));
   c.activateItem(id,sub);QCOMPARE(c.record(id).value("crumbs").toList().size(),1); // left to Dolphin
   QCOMPARE(opened,QStringList{sub});
   c.activateItem(id,QUrl::fromLocalFile(tools+"/A.txt").toString(QUrl::FullyEncoded));
   QCOMPARE(opened.size(),2);
   QVERIFY(c.SetFolderOpensInDolphin(id,false));
   // Live: a new file shows up without a restart.
   // Live: each new file is announced at once (not just by the 3 s refresh).
   QSignalSpy changes(&c,&QAbstractItemModel::dataChanged);
   for(const char *n:{"new.txt","new2.txt","new3.txt"}){
     QTest::qWait(200);changes.clear();touch(tools+"/"+n);
     QTRY_VERIFY_WITH_TIMEOUT(changes.count()>0,400);QVERIFY(names().contains(n));
   }
   // Copy / move / link into the folder being shown.
   touch(dir.filePath("copy-me.txt"),"c");touch(dir.filePath("move-me.txt"),"m");touch(dir.filePath("link-me.txt"),"l");
   c.folderTransfer(id,{QUrl::fromLocalFile(dir.filePath("copy-me.txt")).toString()},"copy");
   c.folderTransfer(id,{QUrl::fromLocalFile(dir.filePath("move-me.txt")).toString()},"move");
   c.folderTransfer(id,{QUrl::fromLocalFile(dir.filePath("link-me.txt")).toString()},"link");
   QTRY_VERIFY(QFileInfo::exists(tools+"/copy-me.txt")); QVERIFY(QFileInfo::exists(dir.filePath("copy-me.txt")));
   QTRY_VERIFY(QFileInfo::exists(tools+"/move-me.txt")); QTRY_VERIFY(!QFileInfo::exists(dir.filePath("move-me.txt")));
   QTRY_VERIFY(QFileInfo(tools+"/link-me.txt").isSymLink());
   c.activateItem(id,sub);
   c.folderTransfer(id,{QUrl::fromLocalFile(tools+"/b.txt").toString()},"move");   // into the folder being browsed
   QTRY_VERIFY(QFileInfo::exists(tools+"/Sub/b.txt"));
   QCOMPARE(c.folderTransfer(id,{QUrl::fromLocalFile(tools+"/Sub/inner.txt").toString()},"copy"),0); // already here
   QCOMPARE(c.folderTransfer(id,{QUrl::fromLocalFile(tools+"/A.txt").toString()},"delete"),0); // unknown action: nothing
   QTest::qWait(300);QVERIFY(QFileInfo::exists(tools+"/A.txt"));
   // Back to shortcuts: the old references come back and are hidden again.
   QVERIFY(c.SetFolder(id,""));
   QCOMPARE(c.DesktopAssignments().size(),1);
   QCOMPARE(c.record(id).value("crumbs").toList().size(),0);
   QVERIFY(c.SetFolder(id,toolsUrl));QCOMPARE(c.record(id).value("crumbs").toList().size(),1); // starts at the top again
   QCOMPARE(c.record(id).value("folderMissing").toBool(),false);
   // The browsed subfolder disappears: back to the top.
   c.activateItem(id,sub);QCOMPARE(c.record(id).value("crumbs").toList().size(),2);
   QVERIFY(QDir(tools+"/Sub").removeRecursively());
   QCOMPARE(c.record(id).value("crumbs").toList().size(),1);QVERIFY(names().contains("A.txt"));
   QVERIFY(QDir(tools).removeRecursively());
   QTRY_VERIFY(c.record(id).value("folderMissing").toBool());
   QVERIFY(c.record(id).value("items").toList().isEmpty());
   // Re-created: noticed straight away through its parent folder.
   QTest::qWait(200);changes.clear();
   QVERIFY(QDir().mkpath(tools));
   QTRY_VERIFY_WITH_TIMEOUT(changes.count()>0,400);QVERIFY(!c.record(id).value("folderMissing").toBool());
 }
 void fencesSnapTogetherWithoutOverlapping() {
   QTemporaryDir dir;
   Controller c(dir.filePath("config.json"),nullptr,dir.filePath("Desktop"));
   const auto screen=QGuiApplication::primaryScreen()->name();   // offscreen: 800x600
   const auto a=c.CreateFenceAt(screen,100,100,300,200,false),b=c.CreateFenceAt(screen,450,100,200,150,false);
   auto geo=[&](const QString &id){const auto g=c.record(id);return QRect(g["x"].toInt(),g["y"].toInt(),g["width"].toInt(),g["height"].toInt());};
   QCOMPARE(geo(a),QRect(100,100,300,200));
   // Dragging b near a's right side locks it flush, tops aligned — while dragging too.
   c.moveFence(b,412,90,false); QCOMPARE(geo(b).topLeft(),QPoint(400,100));
   c.moveFence(b,412,90,true);  QCOMPARE(geo(b).topLeft(),QPoint(400,100));
   // While still dragging over a, it follows the pointer; only the drop resolves overlap.
   c.moveFence(b,150,200,false); QCOMPARE(geo(b).topLeft(),QPoint(150,200));
   // Dropped on top of a: moved to the nearest free spot beside it (below).
   c.moveFence(b,150,200,true); QCOMPARE(geo(b),QRect(150,300,200,150));
   // Resizing a into b stops at b's edge.
   c.moveFence(b,400,100,true); c.resizeFence(a,500,150); QCOMPARE(geo(a).size(),QSize(300,150));
   // Closed fences don't count.
   c.CloseFence(b); c.resizeFence(a,450,200); QCOMPARE(geo(a).size(),QSize(450,200));
   c.Reopen(b); c.resizeFence(a,300,200);
   // Turned off: free placement, overlaps allowed.
   QVERIFY(c.SetOption("snapToFences","false"));
   c.moveFence(b,412,90,true); QCOMPARE(geo(b).topLeft(),QPoint(412,90));
   c.moveFence(b,150,200,true); QCOMPARE(geo(b).topLeft(),QPoint(150,200));
   c.resizeFence(a,500,150); QCOMPARE(geo(a).size(),QSize(500,150));
 }
 void iconSizeFollowsDesktopUnlessChosen() {
   QTemporaryDir dir; const auto rc=dir.filePath("appletsrc");
   auto writeRc=[&](int index){QFile f(rc);QVERIFY(f.open(QIODevice::WriteOnly|QIODevice::Truncate));
     f.write("[Containments][42]\nlastScreen=0\nplugin=org.kde.plasma.folder\n\n");
     if(index>=0)f.write("[Containments][42][Configuration][General]\niconSize="+QByteArray::number(index)+"\n");};
   writeRc(-1);
   Controller c(dir.filePath("config.json"),nullptr,dir.filePath("Desktop"));
   c.setDesktopConfigPath(rc);
   const auto id=c.CreateFence();
   QCOMPARE(c.record(id).value("iconSize").toInt(),64);           // the desktop's (default) size
   QCOMPARE(c.record(id).value("iconSizeSetting").toInt(),0);
   QCOMPARE(c.settings().value("iconSize").toInt(),0);
   // Changing the desktop's icon size is followed without a restart.
   QTest::qWait(1100); writeRc(4);
   QTRY_COMPARE_WITH_TIMEOUT(c.record(id).value("iconSize").toInt(),96,5000);
   QVERIFY(c.SetOption("iconSize","48")); QCOMPARE(c.record(id).value("iconSize").toInt(),48);   // global choice
   QVERIFY(c.SetIconSize(id,128)); QCOMPARE(c.record(id).value("iconSize").toInt(),128);          // this fence
   QCOMPARE(c.record(id).value("iconSizeSetting").toInt(),128);
   QVERIFY(!c.SetIconSize(id,8)); QVERIFY(!c.SetIconSize("missing",64));
   QVERIFY(c.SetIconSize(id,0)); QCOMPARE(c.record(id).value("iconSize").toInt(),48);
   QVERIFY(c.SetOption("iconSize","0")); QCOMPARE(c.record(id).value("iconSize").toInt(),96);
   QCOMPARE(c.desktopIconSize(),96);
 }
 void stockDesktopHidingFollowsOpenFences() {
   QTemporaryDir dir; const auto desktop=dir.filePath("Desktop"), state=dir.filePath("state"); QDir().mkpath(desktop);
   for(const auto &name:QStringList{"Notes.txt","Other.txt"}){QFile f(desktop+"/"+name);QVERIFY(f.open(QIODevice::WriteOnly));}
   const auto hidden=desktop+"/.hidden";
   auto read=[&]{QFile f(hidden);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray("<none>");};
   QString id;
   { Controller c(dir.filePath("config.json"),nullptr,desktop);
     c.enableDesktopHiding(state);
     id=c.CreateFence();
     QCOMPARE(c.AddUrls(id,{QUrl::fromLocalFile(desktop+"/Notes.txt").toString()}),1);
     QCOMPARE(c.AddUrls(id,{QUrl::fromLocalFile(dir.filePath("outside.txt")).toString()}),1); // not a desktop item
     QCOMPARE(read(),QByteArray("Notes.txt\n"));
     QVERIFY(c.CloseFence(id)); QCOMPARE(read(),QByteArray("<none>"));
     QVERIFY(c.Reopen(id)); QCOMPARE(read(),QByteArray("Notes.txt\n"));
     QVERIFY(c.flush()); }
   // A restarted helper reconciles with the saved fences (and nothing else).
   { Controller c(dir.filePath("config.json"),nullptr,desktop);
     QFile f(hidden); QVERIFY(f.open(QIODevice::Append)); f.write("users own\n"); f.close();
     c.enableDesktopHiding(state);
     QCOMPARE(read(),QByteArray("Notes.txt\nusers own\n"));
     QVERIFY(c.ReleaseDesktop());
     QCOMPARE(read(),QByteArray("users own\n"));
     // Released stays released for this run, even when fences change.
     QVERIFY(c.AddUrls(id,{QUrl::fromLocalFile(desktop+"/Other.txt").toString()}));
     QCOMPARE(read(),QByteArray("users own\n"));
     QVERIFY(c.Forget(id)); }
 }
 void acceptsUrlsAsQmlDropsDeliverThem() {
   // QML's QUrl.toString() is human-readable (spaces unencoded); drops must still be stored.
   QTemporaryDir dir; Controller c(dir.filePath("config.json"));
   const auto id=c.CreateFence();
   QCOMPARE(c.AddUrls(id,{"file:///home/someone/Documents/My Notes.txt"}),1);
   QCOMPARE(c.record(id).value("items").toList().first().toMap().value("url").toString(),
            QString("file:///home/someone/Documents/My%20Notes.txt"));
 }
};
QTEST_MAIN(ControllerTest)
#include "test_controller.moc"
