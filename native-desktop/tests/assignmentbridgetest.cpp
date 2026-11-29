// SPDX-License-Identifier: GPL-2.0-or-later
#include "assignmentbridge.h"
#include <QTest>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>

class Helper : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.kal_thor.sector")
public:
    QStringList values{QStringLiteral("file:///Desktop/A")};
    int calls = 0;
    bool delay = false;
    QList<QPair<QDBusConnection,QDBusMessage>> pending;
    QVariantList created;
public Q_SLOTS:
    QString CreateFenceAt(const QString &screen, int x, int y, int w, int h, bool askName) {
        created = {screen, x, y, w, h, askName};
        return QStringLiteral("new-id");
    }
    QStringList DesktopAssignments() {
        ++calls;
        if (delay) { setDelayedReply(true); pending.append({connection(),message()}); }
        return values;
    }
Q_SIGNALS:
    void DesktopAssignmentsChanged();
};
class AssignmentBridgeTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void lifecycle() {
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("helper"));
        Helper helper;
        QVERIFY(bus.registerObject(QStringLiteral("/Fences"), &helper, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
        QVERIFY(bus.registerService(QStringLiteral("io.github.kal_thor.sector")));
        AssignmentBridge bridge;
        QVERIFY(!bridge.enabled());
        QVERIFY(bridge.urls().isEmpty());
        QTest::qWait(50);
        QCOMPARE(helper.calls, 0);
        bridge.setEnabled(true);
        QTRY_COMPARE(bridge.urls(), helper.values);
        helper.values = {QStringLiteral("file:///Desktop/B")};
        Q_EMIT helper.DesktopAssignmentsChanged();
        QTRY_COMPARE(bridge.urls(), helper.values);
        bridge.setEnabled(false);
        QVERIFY(bridge.urls().isEmpty());
        int calls = helper.calls;
        Q_EMIT helper.DesktopAssignmentsChanged();
        QTest::qWait(50);
        QCOMPARE(helper.calls, calls);
        bridge.setEnabled(true);
        QTRY_COMPARE(bridge.urls(), helper.values);
        QVERIFY(bus.unregisterService(QStringLiteral("io.github.kal_thor.sector")));
        QTRY_VERIFY(bridge.urls().isEmpty());
        QVERIFY(bus.registerService(QStringLiteral("io.github.kal_thor.sector")));
        QTRY_COMPARE(bridge.urls(), helper.values);
        helper.delay = true;
        Q_EMIT helper.DesktopAssignmentsChanged();
        QTRY_COMPARE(helper.pending.size(), 1);
        Q_EMIT helper.DesktopAssignmentsChanged();
        QTRY_COMPARE(helper.pending.size(), 2);
        const QStringList latest{QStringLiteral("file:///Desktop/Latest")};
        auto send = [&](int index, const QStringList &values) {
            auto request=helper.pending.at(index);
            QVERIFY(request.first.send(request.second.createReply(QVariant::fromValue(values))));
        };
        send(1,latest);
        QTRY_COMPARE(bridge.urls(),latest);
        send(0,helper.values);
        QTest::qWait(50);
        QCOMPARE(bridge.urls(),latest);
        Q_EMIT helper.DesktopAssignmentsChanged();
        QTRY_COMPARE(helper.pending.size(), 3);
        bridge.setEnabled(false);
        send(2,latest);
        QTest::qWait(50);
        QVERIFY(bridge.urls().isEmpty());
        helper.delay=false;
        bridge.setEnabled(true);
        QTRY_COMPARE(bridge.urls(),helper.values);
        helper.delay=true;
        Q_EMIT helper.DesktopAssignmentsChanged();
        QTRY_COMPARE(helper.pending.size(), 4);
        auto request=helper.pending.at(3);
        QVERIFY(request.first.send(request.second.createErrorReply(QStringLiteral("local.sector.TestError"),QStringLiteral("unavailable"))));
        QTRY_VERIFY(bridge.urls().isEmpty());
        bus.unregisterService(QStringLiteral("io.github.kal_thor.sector"));
        bus.unregisterObject(QStringLiteral("/Fences"));
    }
    void createFenceOnlyWithRunningHelper() {
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("create-helper"));
        Helper helper;
        AssignmentBridge bridge;
        bridge.setEnabled(true);
        QTest::qWait(50);
        QVERIFY(!bridge.helperAvailable());
        QVERIFY(!bridge.createFence(QStringLiteral("DP-1"), 10, 20, 300, 200));
        QVERIFY(bus.registerObject(QStringLiteral("/Fences"), &helper, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
        QVERIFY(bus.registerService(QStringLiteral("io.github.kal_thor.sector")));
        QTRY_VERIFY(bridge.helperAvailable());
        QVERIFY(bridge.createFence(QStringLiteral("DP-1"), 10, 20, 300, 200));
        QTRY_COMPARE(helper.created, (QVariantList{QStringLiteral("DP-1"), 10, 20, 300, 200, true}));
        bridge.setEnabled(false);
        QVERIFY(!bridge.helperAvailable());
        helper.created.clear();
        QVERIFY(!bridge.createFence(QStringLiteral("DP-1"), 10, 20, 300, 200));
        QTest::qWait(50);
        QVERIFY(helper.created.isEmpty());
        bus.unregisterService(QStringLiteral("io.github.kal_thor.sector"));
        bus.unregisterObject(QStringLiteral("/Fences"));
    }
};
QTEST_GUILESS_MAIN(AssignmentBridgeTest)
#include "assignmentbridgetest.moc"
