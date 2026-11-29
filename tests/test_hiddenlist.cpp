#include <QtTest>
#include <QTemporaryDir>
#include "hiddenlist.h"
using namespace Fences;

// KDE's ~/Desktop/.hidden: one exact name per line. The helper may only ever
// add or remove its OWN lines; everything the user wrote must survive.
class HiddenListTest : public QObject {
  Q_OBJECT
  static QByteArray read(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
  }
  static void write(const QString &path, const QByteArray &data) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(data);
  }
private slots:
  void mergeKeepsUserLinesAndOwnsOnlyItsOwn() {
    HiddenListState state, next;
    bool remove = true;
    auto out = HiddenList::merge("user one\n\nuser two\n", true, state,
                                 {"Fenced A", "user two", "Fenced A"}, &next, &remove);
    QCOMPARE(out, QByteArray("user one\n\nuser two\nFenced A\n"));
    QCOMPARE(next.owned, QStringList{"Fenced A"}); // "user two" stays the user's
    QVERIFY(!next.createdFile);
    QVERIFY(!remove);
    out = HiddenList::merge(out, true, next, {}, &next, &remove);
    QCOMPARE(out, QByteArray("user one\n\nuser two\n"));
    QVERIFY(next.owned.isEmpty());
    QVERIFY(!remove);
  }
  void ownLinesStayInPlace() {
    // Our lines stay where they are (no churn when nothing changes), and a
    // duplicated own line collapses to one.
    HiddenListState state{QStringList{"Ours"}, false}, next;
    bool remove = false;
    QCOMPARE(HiddenList::merge("Ours\nuser\nOurs\n", true, state, {"Ours"}, &next, &remove),
             QByteArray("Ours\nuser\n"));
    QCOMPARE(HiddenList::merge("Ours\nuser\n", true, state, {"Ours", "New"}, &next, &remove),
             QByteArray("Ours\nuser\nNew\n"));
    QCOMPARE(next.owned, (QStringList{"New", "Ours"}));
  }
  void createdFileIsRemovedWhenEmptyAgain() {
    HiddenListState state, next;
    bool remove = false;
    auto out = HiddenList::merge({}, false, state, {"B", "A"}, &next, &remove);
    QCOMPARE(out, QByteArray("A\nB\n"));
    QVERIFY(next.createdFile);
    HiddenList::merge(out, true, next, {}, &next, &remove);
    QVERIFY(remove);
    QVERIFY(!next.createdFile);
    // A user who adds their own line keeps the file.
    state = {QStringList{"A"}, true};
    HiddenList::merge("A\nmine\n", true, state, {}, &next, &remove);
    QVERIFY(!remove);
    QVERIFY(!next.createdFile); // it is the user's file now
  }
  void unrepresentableNamesAreSkipped() {
    HiddenListState state, next;
    bool remove = false;
    QStringList skipped;
    auto out = HiddenList::merge({}, false, state,
        {"ok", "", ".", "..", "a/b", "two\nlines", "cr\rname", "spaces  kept "}, &next, &remove, &skipped);
    QCOMPARE(out, QByteArray("ok\nspaces  kept \n"));
    QCOMPARE(skipped.size(), 6);
  }
  void applyIsAtomicAndCrashSafe() {
    QTemporaryDir dir;
    const auto file = dir.filePath(".hidden"), statePath = dir.filePath("state/hidden.json");
    write(file, "mine\n");
    {
      HiddenList list(dir.path(), statePath);
      QString error;
      QVERIFY2(list.apply({"Fenced"}, &error), qPrintable(error));
      QCOMPARE(read(file), QByteArray("mine\nFenced\n"));
      QCOMPARE(list.owned(), QStringList{"Fenced"});
    }
    // A new helper instance (after restart or crash) still knows its lines.
    HiddenList again(dir.path(), statePath);
    QCOMPARE(again.owned(), QStringList{"Fenced"});
    // The user edits the file meanwhile; their change survives our update.
    write(file, "mine\nFenced\nadded by user\n");
    QVERIFY(again.apply({"Other"}, nullptr));
    QCOMPARE(read(file), QByteArray("mine\nadded by user\nOther\n"));
    QVERIFY(again.release(nullptr));
    QCOMPARE(read(file), QByteArray("mine\nadded by user\n"));
    QVERIFY(!QFileInfo::exists(dir.filePath(".hidden.sector-tmp")));
  }
  void ownedRecordedBeforeFileWrite() {
    // If the helper dies between writing state and the file, a later run must
    // still treat the name as its own instead of leaking a hidden icon.
    HiddenListState before{QStringList{"Old"}, false};
    const auto pending = HiddenList::pendingState(before, HiddenListState{QStringList{"New"}, true});
    QCOMPARE(pending.owned, (QStringList{"New", "Old"}));
    QVERIFY(pending.createdFile);
  }
  void failedWriteKeepsOwnershipAndFile() {
    // Desktop folder not writable (no temp file can be created beside .hidden),
    // while .hidden itself still is: never fall back to a non-atomic in-place
    // write, and record the pending name first so a later run can clean it.
    QTemporaryDir dir, stateDir;
    const QString desktop = dir.filePath("Desktop");
    QVERIFY(QDir().mkpath(desktop));
    write(desktop + "/.hidden", "mine\n");
    const auto statePath = stateDir.filePath("hidden.json");
    HiddenList list(desktop, statePath);
    QVERIFY(QFile::setPermissions(desktop, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    QString error;
    QVERIFY(!list.apply({"New"}, &error));
    QVERIFY(QFile::setPermissions(desktop, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    QCOMPARE(read(desktop + "/.hidden"), QByteArray("mine\n"));
    QCOMPARE(HiddenList(desktop, statePath).owned(), QStringList{"New"});
    HiddenList recovered(desktop, statePath);
    QVERIFY(recovered.release(nullptr));
    QCOMPARE(read(desktop + "/.hidden"), QByteArray("mine\n"));
    QVERIFY(recovered.owned().isEmpty());
  }
  void unchangedDoesNotRewrite() {
    QTemporaryDir dir;
    HiddenList list(dir.path(), dir.filePath("state.json"));
    QVERIFY(list.apply({"A"}, nullptr));
    const auto stamp = QFileInfo(dir.filePath(".hidden")).lastModified();
    QTest::qWait(20);
    QVERIFY(list.apply({"A"}, nullptr));
    QCOMPARE(QFileInfo(dir.filePath(".hidden")).lastModified(), stamp);
    QVERIFY(list.release(nullptr));
    QVERIFY(!QFileInfo::exists(dir.filePath(".hidden")));
  }
};
QTEST_GUILESS_MAIN(HiddenListTest)
#include "test_hiddenlist.moc"
