// SPDX-FileCopyrightText: 2026 Sector contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QMimeData>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
namespace SectorDrag {
inline const QString fenceMime=QStringLiteral("application/x-sector-fence-item");
inline const QString desktopMime=QStringLiteral("application/x-sector-desktop-entry-urls");
enum Decision { Ordinary, Reject, Release };
inline Decision decision(const QMimeData *mime, bool containment, int row, Qt::DropAction action, const QUrl &root) {
    if(!mime->hasFormat(fenceMime))return Ordinary;
    if(!containment||row>=0||(action!=Qt::CopyAction&&action!=Qt::LinkAction)
        ||!root.isLocalFile()||mime->data(fenceMime).isEmpty())return Reject;
    return Release;
}
inline void addDesktopEntries(QMimeData *mime,const QList<QUrl> &urls) {
    QJsonArray entries;for(const auto &url:urls)entries.append(url.toString(QUrl::FullyEncoded));
    mime->setData(desktopMime,QJsonDocument(entries).toJson(QJsonDocument::Compact));
}
inline void release(QObject *context,const QString &token,const QUrl &root) {
    const auto bus=QDBusConnection::sessionBus();
    auto query=QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),QStringLiteral("org.freedesktop.DBus"),QStringLiteral("GetNameOwner"));
    query<<QStringLiteral("io.github.kal_thor.sector");query.setAutoStartService(false);
    auto *pending=new QDBusPendingCallWatcher(bus.asyncCall(query),context);
    QObject::connect(pending,&QDBusPendingCallWatcher::finished,context,[bus,token,root](QDBusPendingCallWatcher *call){
        QDBusPendingReply<QString> reply=*call;call->deleteLater();
        if(reply.isError()||reply.value().isEmpty())return;
        auto request=QDBusMessage::createMethodCall(reply.value(),QStringLiteral("/Fences"),
            QStringLiteral("io.github.kal_thor.sector"),QStringLiteral("ReleaseDesktopItem"));
        request<<token<<root.toString(QUrl::FullyEncoded);request.setAutoStartService(false);
        bus.asyncCall(request);
    });
}
}
