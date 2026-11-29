// SPDX-FileCopyrightText: 2026 Sector contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QStringList>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QtQml/qqmlregistration.h>
class QDBusServiceWatcher;

// A view-scoped claim subscription. Never activates the helper.
class AssignmentBridge : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QStringList urls READ urls NOTIFY urlsChanged)
    Q_PROPERTY(bool helperAvailable READ helperAvailable NOTIFY helperAvailableChanged)
public:
    explicit AssignmentBridge(QObject *parent = nullptr);
    ~AssignmentBridge() override;
    bool enabled() const { return m_enabled; }
    QStringList urls() const { return m_urls; }
    bool helperAvailable() const { return !m_owner.isEmpty(); }
    void setEnabled(bool enabled);
    // Asks the running helper to create a fence over a sketched desktop
    // rectangle (screen-local logical coordinates). Never activates it.
    Q_INVOKABLE bool createFence(const QString &screen, int x, int y, int width, int height);
Q_SIGNALS:
    void enabledChanged();
    void urlsChanged();
    void helperAvailableChanged();
private Q_SLOTS:
    void assignmentsChanged(const QDBusMessage &message);
private:
    void setOwner(const QString &owner);
    void refresh();
    void setUrls(const QStringList &urls);
    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    bool m_enabled = false;
    QString m_owner;
    QStringList m_urls;
    quint64 m_generation = 0;
};
