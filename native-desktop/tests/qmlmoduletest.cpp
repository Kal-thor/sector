#include <QApplication>
#include <QDir>
#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class QmlModuleTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void loadsSectorModuleAndExcludes()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("hidden one.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(SECTOR_QML_DIR));
        QQmlComponent component(&engine);
        component.setData(QByteArrayLiteral("import local.sector.folder\nFolderModel {}"), QUrl::fromLocalFile(dir.filePath(QStringLiteral("Test.qml"))));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> model(component.createWithInitialProperties({
            {QStringLiteral("url"), QUrl::fromLocalFile(dir.path()).toString()},
            {QStringLiteral("excludedUrls"), QStringList{QUrl::fromLocalFile(file.fileName()).toString()}},
        }));
        QVERIFY2(model, qPrintable(component.errorString()));
        QVERIFY(model->inherits("FolderModel"));
        auto *rows = qobject_cast<QAbstractItemModel *>(model.get());
        QVERIFY(rows);
        QTRY_COMPARE(model->property("status").toInt(), 1);
        QCOMPARE(rows->rowCount(), 0);
        QVERIFY(model->setProperty("excludedUrls", QStringList{}));
        QTRY_COMPARE(rows->rowCount(), 1);
    }
};

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    QmlModuleTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "qmlmoduletest.moc"
