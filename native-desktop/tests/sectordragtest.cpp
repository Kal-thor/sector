// SPDX-License-Identifier: GPL-2.0-or-later
#include "sectordrag.h"
#include <QTest>
#include <QMimeData>
#include <QJsonDocument>
#include <QJsonArray>
class SectorDragTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void decisions() {
        QMimeData mime;
        const QUrl root(QStringLiteral("file:///Desktop"));
        QCOMPARE(SectorDrag::decision(&mime, true, -1, Qt::CopyAction, root), SectorDrag::Ordinary);
        mime.setData(SectorDrag::fenceMime, QByteArray("opaque token"));
        QCOMPARE(SectorDrag::decision(&mime, true, -1, Qt::CopyAction, root), SectorDrag::Release);
        QCOMPARE(SectorDrag::decision(&mime, true, -1, Qt::LinkAction, root), SectorDrag::Release);
        QCOMPARE(SectorDrag::decision(&mime, true, -1, Qt::MoveAction, root), SectorDrag::Reject);
        QCOMPARE(SectorDrag::decision(&mime, false, -1, Qt::CopyAction, root), SectorDrag::Reject);
        QCOMPARE(SectorDrag::decision(&mime, true, 0, Qt::CopyAction, root), SectorDrag::Reject);
        QCOMPARE(SectorDrag::decision(&mime, true, -1, Qt::CopyAction, QUrl()), SectorDrag::Reject);
        mime.setData(SectorDrag::fenceMime, {});
        QCOMPARE(SectorDrag::decision(&mime, true, -1, Qt::CopyAction, root), SectorDrag::Reject);
    }
    void entryMime() {
        QMimeData mime;
        QList<QUrl> offered{QUrl(QStringLiteral("file:///usr/share/applications/app.desktop"))};
        QList<QUrl> entries{QUrl(QStringLiteral("file:///Desktop/A%20B.desktop")), QUrl(QStringLiteral("file:///Desktop/a.desktop"))};
        mime.setUrls(offered);
        SectorDrag::addDesktopEntries(&mime, entries);
        QCOMPARE(mime.urls(), offered);
        const auto array = QJsonDocument::fromJson(mime.data(SectorDrag::desktopMime)).array();
        QCOMPARE(array.size(), 2);
        QCOMPARE(array.at(0).toString(), entries.at(0).toString(QUrl::FullyEncoded));
        QCOMPARE(array.at(1).toString(), entries.at(1).toString(QUrl::FullyEncoded));
    }
};
QTEST_GUILESS_MAIN(SectorDragTest)
#include "sectordragtest.moc"
