#include "controller.h"
#include <QDir>
#include <QDrag>
#include <QMimeData>
#include <QQuickView>
#include <QUrl>
#include <QUuid>

QString Controller::beginItemDragToken(const QString &id,const QString &raw) {
    const auto url=Fences::FenceDocument::normalizeUrl(raw);
    const auto *f=m_doc.fence(id);
    if(m_blocked||m_itemDragActive||!f||f->closed||f->locked||url.isEmpty()||!f->items.contains(url))return {};
    m_dragToken=QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_dragFence=id;m_dragUrl=url;m_dragConsumed=false;
    m_dragExpiry=QDeadlineTimer(QDeadlineTimer::Forever);
    m_itemDragActive=true;emit itemDragActiveChanged();return m_dragToken;
}
bool Controller::validDragToken(const QString &token) const {
    const auto *f=m_doc.fence(m_dragFence);
    return !m_blocked&&!token.isEmpty()&&token==m_dragToken&&!m_dragConsumed&&!m_dragExpiry.hasExpired()
        &&f&&!f->locked&&!f->closed&&f->items.contains(m_dragUrl);
}
void Controller::endItemDragToken(const QString &token,bool accepted) {
    if(token!=m_dragToken||!m_itemDragActive)return;
    if(!accepted)m_dragConsumed=true;
    // The destination sends an asynchronous bus request just after Qt's drag loop exits.
    m_dragExpiry=QDeadlineTimer(1500);
    QTimer::singleShot(0,this,[this,token]{
        if(token!=m_dragToken)return;
        m_itemDragActive=false;emit itemDragActiveChanged();
        if(m_deferredChange){m_deferredChange=false;changed();}
    });
}
void Controller::startItemDrag(const QString &id,const QString &url) {
    const auto *f=m_doc.fence(id);if(!f)return;
    auto *view=m_surfaces.value(effectiveScreen(*f));if(!view)return;
    const auto token=beginItemDragToken(id,url);if(token.isEmpty())return;
    auto *mime=new QMimeData;
    mime->setUrls({QUrl(m_dragUrl)});
    mime->setData("application/x-sector-fence-item",token.toUtf8());
    auto *drag=new QDrag(view);drag->setMimeData(mime);
    const auto action=drag->exec(Qt::CopyAction|Qt::LinkAction,Qt::CopyAction);
    endItemDragToken(token,action!=Qt::IgnoreAction);drag->deleteLater();
}
bool Controller::ReleaseDesktopItem(const QString &token,const QString &destinationUrl) {
    const auto destination=Fences::FenceDocument::normalizeUrl(destinationUrl);
    if(!validDragToken(token)||!isDesktopItem(m_dragUrl)||destination.isEmpty()
        ||QDir::cleanPath(QUrl(destination).toLocalFile())!=m_desktopDirectory)return false;
    // Restore visibility even when a legacy reference document contains duplicate owners.
    auto next=m_doc;
    for(auto &f:next.fences)if(f.items.contains(m_dragUrl)){
        if(f.locked)return false;f.items.removeAll(m_dragUrl);
    }
    m_doc=next;m_dragConsumed=true;changed();return true;
}
bool Controller::TransferDraggedItem(const QString &token,const QString &targetFence) {
    const auto *target=m_doc.fence(targetFence);
    if(!validDragToken(token)||!target||target->closed||target->locked)return false;
    if(!m_doc.moveItem(m_dragFence,m_dragUrl,targetFence,-1))return false;
    m_dragConsumed=true;changed();return true;
}
