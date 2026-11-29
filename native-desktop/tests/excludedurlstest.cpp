#include "foldermodel.h"
#include <QApplication>
#include <QFile>
#include <QMetaProperty>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class ExcludedUrlsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void exactNamesSymlinksAndUserFilters()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QStringList names{QStringLiteral("Report.txt"), QStringLiteral("report.txt"), QStringLiteral("a*b?.txt"),
                                QStringLiteral("axbz.txt"), QStringLiteral("two words.txt"), QStringLiteral("target.txt"),
                                QStringLiteral("keep.md")};
        QHash<QString, QByteArray> before;
        for (const QString &name : names) {
            QFile file(dir.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(name.toUtf8());
            before.insert(name, name.toUtf8());
        }
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("target.txt")), dir.filePath(QStringLiteral("link.txt"))));
        const QFileInfo linkBefore(dir.filePath(QStringLiteral("link.txt")));
        FolderModel model;
        model.classBegin();
        model.setUrl(QUrl::fromLocalFile(dir.path()).toString());
        model.componentComplete();
        QTRY_COMPARE(model.rowCount(), 8);
        auto shown = [&model] {
            QStringList result;
            for (int row = 0; row < model.rowCount(); ++row) {
                result.append(model.index(row, 0).data(FolderModel::FileNameRole).toString());
            }
            result.sort();
            return result;
        };
        auto url = [&dir](const QString &name) {
            return QUrl::fromLocalFile(dir.filePath(name)).toString();
        };
        QVERIFY(model.setProperty("excludedUrls", QStringList{url(QStringLiteral("Report.txt")), url(QStringLiteral("a*b?.txt")),
                                                             url(QStringLiteral("two words.txt")), url(QStringLiteral("link.txt"))}));
        QTRY_COMPARE(shown(), (QStringList{QStringLiteral("axbz.txt"), QStringLiteral("keep.md"), QStringLiteral("report.txt"), QStringLiteral("target.txt")}));
        // Existing hide-matches filter composes; each mechanism removes its own rows.
        model.setFilterPattern(QStringLiteral("*.md"));
        model.setFilterMimeTypes(QStringList{QStringLiteral("all/all")});
        model.setFilterMode(FolderModel::FilterHideMatches);
        QTRY_COMPARE(shown(), (QStringList{QStringLiteral("axbz.txt"), QStringLiteral("report.txt"), QStringLiteral("target.txt")}));
        QCOMPARE(model.filterPattern(), QStringLiteral("*.md"));
        QVERIFY(model.setProperty("excludedUrls", QStringList{url(QStringLiteral("target.txt"))}));
        QTRY_COMPARE(shown(), (QStringList{QStringLiteral("Report.txt"), QStringLiteral("a*b?.txt"), QStringLiteral("axbz.txt"),
                                          QStringLiteral("link.txt"), QStringLiteral("report.txt"), QStringLiteral("two words.txt")}));
        QVERIFY(model.setProperty("excludedUrls", QStringList{}));
        model.setFilterMode(FolderModel::NoFilter);
        QTRY_COMPARE(model.rowCount(), 8);
        for (auto it = before.cbegin(); it != before.cend(); ++it) {
            QFile file(dir.filePath(it.key()));
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), it.value());
        }
        const QFileInfo linkAfter(dir.filePath(QStringLiteral("link.txt")));
        QVERIFY(linkAfter.isSymLink());
        QCOMPARE(linkAfter.symLinkTarget(), linkBefore.symLinkTarget());
    }

    void scopeOnUrlChangeAndBeforeCompletion()
    {
        QTemporaryDir first;
        QTemporaryDir second;
        QVERIFY(first.isValid());
        QVERIFY(second.isValid());
        const QString firstUrl = QUrl::fromLocalFile(first.filePath(QStringLiteral("entry.txt"))).toString();
        const QString secondUrl = QUrl::fromLocalFile(second.filePath(QStringLiteral("entry.txt"))).toString();
        for (const QString &url : {firstUrl, secondUrl}) {
            QFile file(QUrl(url).toLocalFile());
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        FolderModel model;
        model.classBegin();
        QVERIFY(model.setProperty("excludedUrls", QStringList{firstUrl, secondUrl}));
        model.setUrl(QUrl::fromLocalFile(first.path()).toString());
        model.componentComplete();
        QTRY_COMPARE(model.status(), FolderModel::Ready);
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.property("excludedUrls").toStringList(), QStringList{firstUrl});
        model.setUrl(QUrl::fromLocalFile(second.path()).toString());
        QTRY_COMPARE(model.rowCount(), 1);
        QVERIFY(model.property("excludedUrls").toStringList().isEmpty());
    }

    void unsafeAndOutsideEntries()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("entry.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        FolderModel model;
        model.classBegin();
        model.setUrl(QUrl::fromLocalFile(dir.path()).toString());
        model.componentComplete();
        QTRY_COMPARE(model.rowCount(), 1);
        const QString entry = QUrl::fromLocalFile(file.fileName()).toString();
        const QStringList invalid{
            QString(), QStringLiteral("entry.txt"), file.fileName(),
            QStringLiteral("https://host/entry.txt"), QStringLiteral("file://host") + file.fileName(),
            QStringLiteral("file://user@localhost") + file.fileName(), entry + QStringLiteral("?query"),
            entry + QStringLiteral("#fragment"), QStringLiteral("file:///bad%zz"),
            QStringLiteral("desktop:/../entry.txt"), QStringLiteral("desktop:entry.txt"),
            QStringLiteral("desktop://host/entry.txt"), QStringLiteral("file:///bad%00name"),
            QUrl::fromLocalFile(dir.filePath(QStringLiteral("child/../entry.txt"))).toString(),
            QUrl::fromLocalFile(dir.path()).toString(),
            QUrl::fromLocalFile(dir.filePath(QStringLiteral("child/entry.txt"))).toString(),
            QUrl::fromLocalFile(dir.path() + QStringLiteral("-outside/entry.txt")).toString()
        };
        for (const QString &candidate : invalid) {
            QVERIFY(model.setProperty("excludedUrls", QStringList{candidate}));
            QVERIFY2(model.property("excludedUrls").toStringList().isEmpty(), qPrintable(candidate));
            QCOMPARE(model.rowCount(), 1);
        }
    }

    void desktopAlias()
    {
        const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
        QTemporaryDir dir(desktop + QStringLiteral("/entries-XXXXXX"));
        QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("space name.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        FolderModel model;
        model.classBegin();
        model.setUrl(QUrl::fromLocalFile(dir.path()).toString());
        model.componentComplete();
        QTRY_COMPARE(model.rowCount(), 1);
        QUrl alias;
        alias.setScheme(QStringLiteral("desktop"));
        alias.setPath(QStringLiteral("/") + QDir(desktop).relativeFilePath(file.fileName()));
        QVERIFY(model.setProperty("excludedUrls", QStringList{alias.toString()}));
        QTRY_COMPARE(model.rowCount(), 0);
        QCOMPARE(model.property("excludedUrls").toStringList(), QStringList{QUrl::fromLocalFile(file.fileName()).toString(QUrl::FullyEncoded)});
        QSignalSpy changed(&model, SIGNAL(excludedUrlsChanged()));
        QVERIFY(model.setProperty("excludedUrls", QStringList{QUrl::fromLocalFile(file.fileName()).toString(), alias.toString()}));
        QCOMPARE(changed.count(), 0);
        QVERIFY(model.setProperty("excludedUrls", QStringList{}));
        QTRY_COMPARE(model.rowCount(), 1);
    }

    void exactEntryAndRestore()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("entry.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("unchanged"), 9);
        file.close();
        FolderModel model;
        model.classBegin();
        model.setUrl(QUrl::fromLocalFile(dir.path()).toString());
        model.componentComplete();
        QTRY_COMPARE(model.rowCount(), 1);
        const int property = model.metaObject()->indexOfProperty("excludedUrls");
        QVERIFY2(property >= 0, "FolderModel must expose a declared excludedUrls Q_PROPERTY");
        QVERIFY(model.metaObject()->property(property).hasNotifySignal());
        QCOMPARE(model.property("excludedUrls").toStringList(), QStringList());
        QVERIFY(model.setProperty("excludedUrls", QStringList{QUrl::fromLocalFile(file.fileName()).toString()}));
        QTRY_COMPARE(model.rowCount(), 0);
        QVERIFY(model.setProperty("excludedUrls", QStringList{}));
        QTRY_COMPARE(model.rowCount(), 1);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("unchanged"));
    }

    void exclusionsAreNotPersisted()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        QVERIFY2(config.contains(QStringLiteral("sector-test-")) || config.endsWith(QStringLiteral("/.qttest/config")), qPrintable(config));
        const QStringList configBefore = QDir(config).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
        {
            FolderModel model;
            model.setUrl(QUrl::fromLocalFile(dir.path()).toString());
            QVERIFY(model.setProperty("excludedUrls", QStringList{QUrl::fromLocalFile(dir.filePath(QStringLiteral("x"))).toString()}));
            QCOMPARE(model.property("excludedUrls").toStringList().size(), 1);
        }
        FolderModel fresh;
        fresh.setUrl(QUrl::fromLocalFile(dir.path()).toString());
        QVERIFY(fresh.property("excludedUrls").toStringList().isEmpty());
        QCOMPARE(QDir(config).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden), configBefore);
    }
};

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    ExcludedUrlsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "excludedurlstest.moc"
