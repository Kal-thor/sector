#include "sortrules.h"
#include <QtTest>
#include <QTemporaryDir>
using namespace Fences;
class SortRulesTest : public QObject {
  Q_OBJECT
  static SortRule rule(const QString &kind, const QString &pattern, const QString &fence) {
    SortRule r; r.kind = kind; r.pattern = pattern; r.fence = fence; return r;
  }
private slots:
  void presetsAreKnown() {
    const auto presets = SortRule::typePresets();
    QVERIFY(presets.size() >= 8);
    for (const auto &key : {"images", "videos", "audio", "documents", "archives", "apps", "code", "folders"})
      QVERIFY2(presets.contains(QString(key)), key);
    for (const auto &key : presets) QVERIFY(!SortRule::typeLabel(key).isEmpty());
    QVERIFY(SortRule::typeLabel("nope").isEmpty());
  }
  void validation() {
    QVERIFY(rule("type", "images", "f").isValid());
    QVERIFY(!rule("type", "nonsense", "f").isValid());
    QVERIFY(rule("extension", "AppImage, sh", "f").isValid());
    QVERIFY(!rule("extension", " , ", "f").isValid());
    QVERIFY(rule("name", "*invoice*", "f").isValid());
    QVERIFY(!rule("name", "  ", "f").isValid());
    QVERIFY(rule("mime", "image/*", "f").isValid());
    QVERIFY(!rule("mime", "image", "f").isValid());
    QVERIFY(!rule("type", "images", "").isValid());   // needs a target sector
    QVERIFY(!rule("colour", "x", "f").isValid());
  }
  void extensionAndNameMatching() {
    const auto ext = rule("extension", ".AppImage, sh", "tools");
    QVERIFY(ext.matches("pog-2.1.0.AppImage", {}, {}));
    QVERIFY(ext.matches("POG.appimage", {}, {}));       // case-insensitive
    QVERIFY(ext.matches("run.sh", {}, {}));
    QVERIFY(!ext.matches("appimage", {}, {}));          // the whole name is not an extension
    QVERIFY(!ext.matches(".AppImage", {}, {}));         // nor is a bare dot name
    QVERIFY(!ext.matches("notes.shx", {}, {}));
    QVERIFY(rule("extension", "tar.gz", "a").matches("backup.tar.gz", {}, {}));
    const auto name = rule("name", "*invoice*; Screenshot_*", "docs");
    QVERIFY(name.matches("2026 Invoice March.pdf", {}, {}));
    QVERIFY(name.matches("Screenshot_20261129.png", {}, {}));
    QVERIFY(!name.matches("my screenshot.png", {}, {}));
  }
  void typeAndMimeMatching() {
    const auto images = rule("type", "images", "pics");
    QVERIFY(images.matches("a.png", "image/png", {}));
    QVERIFY(images.matches("a.svg", "image/svg+xml", {}));
    QVERIFY(!images.matches("a.mp4", "video/mp4", {}));
    const auto docs = rule("type", "documents", "d");
    QVERIFY(docs.matches("a.pdf", "application/pdf", {}));
    QVERIFY(docs.matches("a.odt", "application/vnd.oasis.opendocument.text", {}));
    QVERIFY(docs.matches("a.txt", "text/plain", {}));
    const auto apps = rule("type", "apps", "t");
    QVERIFY(apps.matches("x.desktop", "application/x-desktop", {}));
    QVERIFY(apps.matches("Raid", "application/x-desktop", {}));
    QVERIFY(apps.matches("pog.AppImage", "application/vnd.appimage", {}));
    QVERIFY(!apps.matches("a.png", "image/png", {}));
    // Parent types count: a subclass of text/plain is still a document.
    QVERIFY(docs.matches("notes.md", "text/markdown", {"text/plain"}));
    QVERIFY(rule("type", "folders", "f").matches("Stuff", "inode/directory", {}));
    QVERIFY(!rule("type", "folders", "f").matches("a.png", "image/png", {}));
    QVERIFY(rule("mime", "image/*", "f").matches("a.png", "image/png", {}));
    QVERIFY(rule("mime", "application/pdf", "f").matches("a.pdf", "application/pdf", {}));
    QVERIFY(!rule("mime", "application/pdf", "f").matches("a.png", "image/png", {}));
  }
  void firstMatchWinsAndDisabledSkipped() {
    QList<SortRule> rules{rule("extension", "png", "first"), rule("type", "images", "second")};
    QCOMPARE(SortRule::firstMatch(rules, "a.png", "image/png", {}), QString("first"));
    QCOMPARE(SortRule::firstMatch(rules, "a.jpg", "image/jpeg", {}), QString("second"));
    rules[0].enabled = false;
    QCOMPARE(SortRule::firstMatch(rules, "a.png", "image/png", {}), QString("second"));
    QVERIFY(SortRule::firstMatch(rules, "a.mp4", "video/mp4", {}).isEmpty());
    // A target refused by the caller (missing or folder sector) falls through to the next rule.
    rules[0].enabled = true;
    QCOMPARE(SortRule::firstMatch(rules, "a.png", "image/png", {}, [](const QString &f) { return f != "first"; }), QString("second"));
  }
  void forFileUsesTheRealType() {
    QTemporaryDir dir; QVERIFY(dir.isValid());
    QFile png(dir.filePath("picture.png")); QVERIFY(png.open(QIODevice::WriteOnly));
    png.write(QByteArray::fromHex("89504e470d0a1a0a")); png.close();
    QDir(dir.path()).mkdir("Stuff");
    QList<SortRule> rules{rule("type", "folders", "dirs"), rule("type", "images", "pics")};
    QCOMPARE(SortRule::firstMatchForFile(rules, dir.filePath("picture.png")), QString("pics"));
    QCOMPARE(SortRule::firstMatchForFile(rules, dir.filePath("Stuff")), QString("dirs"));
  }
  void jsonRoundTrip() {
    auto r = rule("name", "*invoice*", "abc"); r.enabled = false;
    const auto copy = SortRule::fromJson(r.toJson());
    QVERIFY(copy.has_value());
    QCOMPARE(copy->kind, r.kind); QCOMPARE(copy->pattern, r.pattern);
    QCOMPARE(copy->fence, r.fence); QCOMPARE(copy->enabled, false);
    QCOMPARE(copy->toJson(), r.toJson());
    QVERIFY(!SortRule::fromJson(QJsonObject{{"kind", "type"}, {"pattern", "bogus"}, {"fence", "x"}}).has_value());
    QVERIFY(!SortRule::fromJson(QJsonObject{{"kind", 3}, {"pattern", "png"}, {"fence", "x"}}).has_value());
    QVERIFY(!SortRule::fromJson(QJsonObject{{"kind", "extension"}, {"pattern", "png"}, {"fence", "x"}, {"enabled", "yes"}}).has_value());
    // Missing "enabled" means on.
    QCOMPARE(SortRule::fromJson(QJsonObject{{"kind", "extension"}, {"pattern", "png"}, {"fence", "x"}})->enabled, true);
  }
  void partialDownloadsAreSkipped() {
    for (const auto &n : {"file.part", "a.crdownload", "x.download", "y.tmp", ".hidden", ".dotfile", "Unconfirmed 123.crdownload"})
      QVERIFY2(SortRule::isTransientName(n), n);
    for (const auto &n : {"file.pdf", "partial.pdf", "Downloads"})
      QVERIFY2(!SortRule::isTransientName(n), n);
  }
};
QTEST_MAIN(SortRulesTest)
#include "test_sortrules.moc"
