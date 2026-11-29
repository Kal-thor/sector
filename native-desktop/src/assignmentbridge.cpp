// SPDX-FileCopyrightText: 2026 Sector contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "assignmentbridge.h"
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

static const QString service = QStringLiteral("io.github.kal_thor.sector");
static const QString path = QStringLiteral("/Fences");
static const QString interface = QStringLiteral("io.github.kal_thor.sector");

AssignmentBridge::AssignmentBridge(QObject *parent)
    : QObject(parent), m_bus(QDBusConnection::sessionBus()) {}
AssignmentBridge::~AssignmentBridge() { setEnabled(false); }

void AssignmentBridge::setUrls(const QStringList &urls)
{
    if (m_urls == urls) return;
    m_urls = urls;
    Q_EMIT urlsChanged();
}

void AssignmentBridge::setEnabled(bool enabled)
{
    if (m_enabled == enabled) return;
    m_enabled = enabled;
    ++m_generation;
    if (!enabled) {
        delete m_watcher;
        m_watcher = nullptr;
        setOwner({});
    } else {
        m_watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
                [this](const QString &, const QString &, const QString &owner) { setOwner(owner); });
        // Query the bus daemon asynchronously, not the activatable helper name.
        auto query = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"), QStringLiteral("GetNameOwner"));
        query << service;
        query.setAutoStartService(false);
        const auto generation = m_generation;
        auto *pending = new QDBusPendingCallWatcher(m_bus.asyncCall(query), this);
        connect(pending, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *call) {
            const QDBusPendingReply<QString> reply = *call;
            call->deleteLater();
            if (!m_enabled || generation != m_generation) return;
            setOwner(reply.isError() ? QString() : reply.value());
        });
    }
    Q_EMIT enabledChanged();
}

void AssignmentBridge::setOwner(const QString &owner)
{
    const bool wasAvailable = helperAvailable();
    ++m_generation;
    if (!m_owner.isEmpty()) {
        m_bus.disconnect(m_owner, path, interface, QStringLiteral("DesktopAssignmentsChanged"), this,
                         SLOT(assignmentsChanged(QDBusMessage)));
    }
    m_owner = m_enabled ? owner : QString();
    setUrls({});
    if (wasAvailable != helperAvailable()) Q_EMIT helperAvailableChanged();
    if (m_owner.isEmpty()) return;
    m_bus.connect(m_owner, path, interface, QStringLiteral("DesktopAssignmentsChanged"), this,
                  SLOT(assignmentsChanged(QDBusMessage)));
    refresh();
}

void AssignmentBridge::assignmentsChanged(const QDBusMessage &message)
{
    if (m_enabled && !m_owner.isEmpty() && message.service() == m_owner) refresh();
}

bool AssignmentBridge::createFence(const QString &screen, int x, int y, int width, int height)
{
    if (!helperAvailable() || width <= 0 || height <= 0) return false;
    auto message = QDBusMessage::createMethodCall(m_owner, path, interface, QStringLiteral("CreateFenceAt"));
    message << screen << x << y << width << height << true;
    message.setAutoStartService(false);
    return m_bus.send(message);
}

void AssignmentBridge::refresh()
{
    const auto generation = ++m_generation;
    const auto owner = m_owner;
    auto message = QDBusMessage::createMethodCall(owner, path, interface, QStringLiteral("DesktopAssignments"));
    message.setAutoStartService(false);
    auto *pending = new QDBusPendingCallWatcher(m_bus.asyncCall(message), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this, [this, generation, owner](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<QStringList> reply = *call;
        call->deleteLater();
        if (!m_enabled || generation != m_generation || owner != m_owner) return;
        setUrls(reply.isError() ? QStringList() : reply.value());
    });
}
