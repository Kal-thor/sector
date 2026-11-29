// SPDX-License-Identifier: GPL-2.0-or-later
#include "foldermodel.h"
#include "sectordrag.h"
#include <QApplication>
#include <QDBusConnection>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
class ReleaseHelper : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.kal_thor.sector")
public:
    int calls=0;
    QString token,destination;
public Q_SLOTS:
    bool ReleaseDesktopItem(const QString &t,const QString &d) { ++calls;token=t;destination=d;return true; }
};
class NativeDropTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void tokenRoutesToReleaseNotFilesystem() {
        QTemporaryDir root,source;
        QFile file(source.filePath(QStringLiteral("keep.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));file.write("original");file.close();
        FolderModel model;
        model.classBegin();model.setUrl(QUrl::fromLocalFile(root.path()).toString());model.componentComplete();
        QTRY_COMPARE(model.status(),FolderModel::Ready);
        model.setUsedByContainment(true);
        auto bus=QDBusConnection::sessionBus();
        ReleaseHelper helper;
        QVERIFY(bus.registerObject(QStringLiteral("/Fences"),&helper,QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(QStringLiteral("io.github.kal_thor.sector")));
        QMimeData mime;
        mime.setData(SectorDrag::fenceMime,QByteArray("test-token"));
        mime.setUrls({QUrl::fromLocalFile(file.fileName())});
        QObject event;
        event.setProperty("mimeData",QVariant::fromValue(static_cast<QObject *>(&mime)));
        event.setProperty("proposedAction",int(Qt::CopyAction));
        event.setProperty("possibleActions",int(Qt::CopyAction));
        event.setProperty("modifiers",int(Qt::ControlModifier));
        model.drop(nullptr,&event,-1);
        QTRY_COMPARE(helper.calls,1);
        QCOMPARE(helper.token,QStringLiteral("test-token"));
        QCOMPARE(helper.destination,QUrl::fromLocalFile(root.path()).toString(QUrl::FullyEncoded));
        model.drop(nullptr,&event,0); // not a blank desktop target
        event.setProperty("proposedAction",int(Qt::MoveAction));
        model.drop(nullptr,&event,-1);
        model.setUsedByContainment(false);
        event.setProperty("proposedAction",int(Qt::CopyAction));
        model.drop(nullptr,&event,-1);
        // The secondary popup/current-folder drop entry point must reject too.
        model.dropCwd(&event);
        QTest::qWait(800);
        QCOMPARE(helper.calls,1);
        QVERIFY(!QFile::exists(root.filePath(QStringLiteral("keep.txt"))));
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("original"));
        bus.unregisterService(QStringLiteral("io.github.kal_thor.sector"));
        bus.unregisterObject(QStringLiteral("/Fences"));
    }
};
QTEST_MAIN(NativeDropTest)
#include "nativedroptest.moc"
