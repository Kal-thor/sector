#include "fencestore.h"
#include <QtTest>
using namespace Fences;
static QByteArray read(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    return {};
  return f.readAll();
}
static bool write(const QString &path, const QByteArray &bytes) {
  QFile f(path);
  return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}
class StoreTest : public QObject {
  Q_OBJECT
private slots:
  void rejectsUnsafePublicItems() {
    QTemporaryDir dir;
    FenceStore s(dir.filePath("fences.json"));
    FenceDocument d;
    d.addFence("", {});
    d.fences[0].items = {"https://remote/a"};
    QString error;
    QVERIFY(!s.save(d, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!QFile::exists(s.path()));
  }
  void rejectsInvalidMemoryDocument() {
    QTemporaryDir dir;
    FenceStore s(dir.filePath("fences.json"));
    FenceDocument d;
    d.addFence("", {});
    QVERIFY(s.save(d));
    auto original = read(s.path());
    d.fences.append(d.fences.first());
    QString error;
    QVERIFY(!s.save(d, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(read(s.path()), original);
    QVERIFY(!QFile::exists(s.backupPath()));
  }
  void hugeFutureVersion() {
    QTemporaryDir dir;
    FenceStore s(dir.filePath("fences.json"));
    QByteArray future = "{\"version\":4294967296}";
    QVERIFY(write(s.path(), future));
    FenceDocument d;
    QString error;
    QCOMPARE(s.load(d, &error), FenceStore::LoadResult::NewerVersion);
    QVERIFY(!s.save(d, &error));
    QCOMPARE(read(s.path()), future);
  }
  void recovery() {
    QTemporaryDir dir;
    FenceStore s(dir.filePath("fences.json"));
    FenceDocument d;
    auto id = d.addFence("", {}, "good");
    QVERIFY(s.save(d));
    auto good = d.toJson();
    d.setTitle(id, "new");
    QVERIFY(s.save(d));
    QVERIFY(write(s.path(), "broken"));
    QString error;
    FenceDocument recovered;
    QCOMPARE(s.load(recovered, &error),
             FenceStore::LoadResult::RecoveredFromBackup);
    QVERIFY(!error.isEmpty());
    QCOMPARE(recovered.toJson(), good);
    QCOMPARE(read(s.path()), QByteArray("broken"));
    QVERIFY(s.save(recovered, &error));
    QVERIFY(error.isEmpty());
    QCOMPARE(read(s.backupPath()), good);
    QVERIFY(QFile::remove(s.path()));
    QCOMPARE(s.load(recovered, &error),
             FenceStore::LoadResult::RecoveredFromBackup);
    QCOMPARE(recovered.toJson(), good);
    QVERIFY(write(s.path(), "broken"));
    QVERIFY(write(s.backupPath(), "also broken"));
    auto before = recovered.toJson();
    QCOMPARE(s.load(recovered, &error), FenceStore::LoadResult::Corrupt);
    QVERIFY(!error.isEmpty());
    QCOMPARE(recovered.toJson(), before);
  }
  void futureProtected() {
    QTemporaryDir dir;
    FenceStore s(dir.filePath("fences.json"));
    FenceDocument d;
    d.addFence("", {});
    QVERIFY(s.save(d));
    QVERIFY(s.save(d));
    QByteArray future = "{\"version\":2,\"unknown\":true}";
    QVERIFY(write(s.path(), future));
    auto before = d.toJson();
    QString error;
    QCOMPARE(s.load(d, &error), FenceStore::LoadResult::NewerVersion);
    QVERIFY(s.readOnly());
    QCOMPARE(d.toJson(), before);
    QVERIFY(!error.isEmpty());
    QVERIFY(!s.save(d, &error));
    QCOMPARE(read(s.path()), future);
    FenceStore fresh(s.path());
    QVERIFY(!fresh.save(d, &error));
    QVERIFY(fresh.readOnly());
    QCOMPARE(read(s.path()), future);
    QVERIFY(write(s.path(), before));
    QCOMPARE(s.load(d, &error), FenceStore::LoadResult::Loaded);
    QVERIFY(!s.readOnly());
    QVERIFY(error.isEmpty());
    QVERIFY(write(s.backupPath(), future));
    QVERIFY(!s.save(d, &error));
    QCOMPARE(read(s.backupPath()), future);
    QCOMPARE(read(s.path()), before);
  }
  void atomicRoundTrip() {
    QTemporaryDir dir;
    FenceStore store(dir.filePath("nested/fences.json"));
    FenceDocument d;
    QString error = "stale";
    QCOMPARE(store.load(d, &error), FenceStore::LoadResult::Missing);
    QVERIFY(error.isEmpty());
    auto id = d.addFence("screen", {}, "first");
    QVERIFY2(store.save(d, &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(!QFile::exists(store.backupPath()));
    auto first = read(store.path());
    QCOMPARE(first, d.toJson());
    d.setTitle(id, "second");
    QVERIFY(store.save(d, &error));
    QCOMPARE(read(store.backupPath()), first);
    QCOMPARE(read(store.path()), d.toJson());
    FenceDocument loaded;
    error = "stale";
    QCOMPARE(store.load(loaded, &error), FenceStore::LoadResult::Loaded);
    QVERIFY(error.isEmpty());
    QCOMPARE(loaded.toJson(), d.toJson());
    // A backup write failure must abort before replacing the primary.
    QVERIFY(QFile::remove(store.backupPath()));
    QVERIFY(QDir().mkdir(store.backupPath()));
    d.setTitle(id, "third");
    QVERIFY(!store.save(d, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(read(store.path()), loaded.toJson());
    QVERIFY(QDir().rmdir(store.backupPath()));
    QVERIFY(store.save(d, &error));
    QVERIFY(error.isEmpty());
  }
};
QTEST_GUILESS_MAIN(StoreTest)
#include "test_store.moc"
