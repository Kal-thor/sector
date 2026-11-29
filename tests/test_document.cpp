#include "fencedocument.h"
#include "desktopicons.h"
#include <QtTest>
using namespace Fences;
class DocumentTest : public QObject {
  Q_OBJECT
private slots:
  void jsonRoundTripValidation() {
    FenceDocument d;
    auto id = d.addFence("HDMI", QRect(-30, 20, 320, 240), " Work ");
    d.addFence("", {});
    d.addItems(id, {"file:///missing/a", "file:///missing/./a"});
    d.setDock(id, "left");
    d.setColor(id, "#123456");
    d.setFollowTheme(id, false);
    d.setOpacity(id, 0.3);
    d.setLocked(id, true);
    d.setClosed(id, true);
    d.setRolledUp(id, true);
    d.settings.set("hideDelay", 123);
    QString error = "stale";
    int version = 0;
    auto bytes = d.toJson();
    auto copy = FenceDocument::fromJson(bytes, &error, &version);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(version, 1);
    QCOMPARE(copy.toJson(), bytes);
    QCOMPARE(copy.fences.size(), 2);
    QVERIFY(copy.fences.last().items.isEmpty());
    for (auto bad : {QByteArray("garbage"), QByteArray("[]"), QByteArray("{}"),
                     QByteArray("{\"version\":1,\"fences\":{}}"),
                     QByteArray("{\"version\":0,\"fences\":[]}"),
                     QByteArray("{\"version\":1.5,\"fences\":[]}")}) {
      auto invalid = FenceDocument::fromJson(bad, &error);
      QVERIFY(!error.isEmpty());
      QVERIFY(invalid.fences.isEmpty());
    }
    auto root = QJsonDocument::fromJson(bytes).object();
    auto fs = root["fences"].toArray();
    fs.append(fs.first());
    root["fences"] = fs;
    FenceDocument::fromJson(QJsonDocument(root).toJson(), &error);
    QVERIFY(!error.isEmpty());
    root = QJsonDocument::fromJson(bytes).object();
    fs = root["fences"].toArray();
    auto f = fs[0].toObject();
    f["items"] = QJsonArray{"https://remote", "file:///missing/a",
                            "file:///missing/./a"};
    f["title"] = " ";
    f["dock"] = "bad";
    f["appearance"] = QJsonObject{{"color", "invalid"}, {"opacity", 8}};
    fs[0] = f;
    root["fences"] = fs;
    copy = FenceDocument::fromJson(QJsonDocument(root).toJson(), &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(copy.fences[0].items.size(), 1);
    QCOMPARE(copy.fences[0].title, QString("New Fence"));
    QCOMPARE(copy.fences[0].dock, QString("none"));
    QCOMPARE(copy.fences[0].appearance.opacity, -1.0);
    QVERIFY(copy.fences[0].appearance.color.isEmpty());
    f["items"] = true;
    fs[0] = f;
    root["fences"] = fs;
    FenceDocument::fromJson(QJsonDocument(root).toJson(), &error);
    QVERIFY(!error.isEmpty());
    FenceDocument::fromJson("{\"version\":2,\"fences\":[]}", &error, &version);
    QCOMPARE(version, 2);
    QVERIFY(!error.isEmpty());
  }
  void settingsBounds() {
    Settings s;
    struct Bound {
      const char *key;
      int lo;
      int hi;
    };
    for (auto b :
         {Bound{"hideDelay", 0, 10000}, Bound{"animationDuration", 0, 5000},
          Bound{"handleThickness", 2, 64}, Bound{"handleLength", 0, 4096},
          Bound{"snapThreshold", 0, 256}, Bound{"panelClearance", -1, 512},
          }) {
      QVERIFY(s.set(b.key, -10000));
      QCOMPARE(s.toJson()[b.key].toInt(), b.lo);
      QVERIFY(s.set(b.key, 100000));
      QCOMPARE(s.toJson()[b.key].toInt(), b.hi);
      QVERIFY(!s.set(b.key, "bad"));
      QVERIFY(!s.set(b.key, 1.5));
    }
    // Snap fences to each other: on by default.
    QCOMPARE(Settings{}.snapToFences, true);
    QVERIFY(s.set("snapToFences", false)); QCOMPARE(s.snapToFences, false);
    QCOMPARE(Settings::fromJson(s.toJson()).snapToFences, false);
    QVERIFY(s.set("snapToFences", true)); QCOMPARE(s.snapToFences, true);
    QVERIFY(!s.set("snapToFences", 1)); QVERIFY(!s.set("hideDelay", true));
    QCOMPARE(Settings::fromJson(QJsonObject{}).snapToFences, true);
    // Inactive-window colours while the desktop has focus: off by default.
    QCOMPARE(Settings{}.dimWhenUnfocused, false);
    QVERIFY(s.set("dimWhenUnfocused", true)); QCOMPARE(s.dimWhenUnfocused, true);
    QCOMPARE(s.snapToFences, true);   // separate fields
    QCOMPARE(Settings::fromJson(s.toJson()).dimWhenUnfocused, true);
    QVERIFY(!s.set("dimWhenUnfocused", 1)); QCOMPARE(s.dimWhenUnfocused, true);
    QVERIFY(s.set("dimWhenUnfocused", false)); QCOMPARE(s.dimWhenUnfocused, false);
    QCOMPARE(Settings::fromJson(QJsonObject{}).dimWhenUnfocused, false);
    // Icon size: 0 = match the desktop (the default), else 16..256 px.
    QCOMPARE(Settings{}.iconSize, 0);
    QVERIFY(s.set("iconSize", 0)); QCOMPARE(s.iconSize, 0);
    QVERIFY(s.set("iconSize", -5)); QCOMPARE(s.iconSize, 0);
    QVERIFY(s.set("iconSize", 3)); QCOMPARE(s.iconSize, 16);
    QVERIFY(s.set("iconSize", 100000)); QCOMPARE(s.iconSize, 256);
    QVERIFY(s.set("iconSize", 64)); QCOMPARE(s.iconSize, 64);
    QVERIFY(!s.set("iconSize", 1.5)); QVERIFY(!s.set("iconSize", "big"));
    QVERIFY(s.set("defaultOpacity", -2));
    QCOMPARE(s.defaultOpacity, 0.0);
    QVERIFY(s.set("defaultOpacity", 2));
    QCOMPARE(s.defaultOpacity, 1.0);
    QVERIFY(!s.set("unknown", 1));
    QVERIFY(!s.set("defaultOpacity", true));
    QCOMPARE(Settings::fromJson(s.toJson()).toJson(), s.toJson());
  }
  void editingPolicy() {
    FenceDocument d;
    auto id = d.addFence("", {});
    auto b = d.addFence("", {});
    QVERIFY(d.setGeometry(id, QRect(-10, 20, 400, 300)));
    QVERIFY(d.setScreen(id, "HDMI"));
    for (auto edge : {"none", "left", "right", "top", "bottom"}) {
      QVERIFY(FenceDocument::isValidEdge(edge));
      QVERIFY(d.setDock(id, edge));
    }
    QVERIFY(!d.setDock(id, "center"));
    QVERIFY(!FenceDocument::isValidEdge(""));
    QVERIFY(d.setColor(id, "#ABCDEF"));
    QCOMPARE(d.fence(id)->appearance.color, QString("#abcdef"));
    QVERIFY(!d.setColor(id, "nonsense"));
    QVERIFY(d.setFollowTheme(id, false));
    QVERIFY(d.setOpacity(id, 0.4));
    QVERIFY(!d.setOpacity(id, 2));
    QVERIFY(!d.setOpacity(id, -0.5));
    QVERIFY(!d.setOpacity(id, std::numeric_limits<double>::quiet_NaN()));
    QVERIFY(d.setOpacity(id, -1));
    QVERIFY(d.resetAppearance(id));
    QVERIFY(d.fence(id)->appearance.followTheme);
    QCOMPARE(d.fence(id)->appearance.opacity, -1.0);
    d.addItems(id, {"file:///tmp/a"});
    d.addItems(b, {"file:///tmp/b"});
    QVERIFY(d.setLocked(id, true));
    auto before = d.fence(id)->geometry;
    QVERIFY(!d.setGeometry(id, {}));
    QCOMPARE(d.fence(id)->geometry, before);
    QVERIFY(!d.setScreen(id, "other"));
    QVERIFY(!d.setDock(id, "none"));
    QVERIFY(!d.setTitle(id, "changed"));
    QVERIFY(!d.removeFence(id));
    QCOMPARE(d.addItems(id, {"file:///tmp/z"}), 0);
    QVERIFY(!d.removeItem(id, "file:///tmp/a"));
    QVERIFY(!d.replaceItem(id, "file:///tmp/a", "file:///tmp/z"));
    QVERIFY(!d.moveItem(id, "file:///tmp/a", b, 0));
    QVERIFY(!d.moveItem(b, "file:///tmp/b", id, 0));
    QVERIFY(d.setRolledUp(id, true));
    QVERIFY(d.setClosed(id, true));
    QVERIFY(d.setLocked(id, false));
    QVERIFY(d.setGeometry(id, {}));
    QVERIFY(!d.setLocked("missing", false));
    QVERIFY(!d.setClosed("missing", true));
    QVERIFY(!d.resetAppearance("missing"));
  }
  void items() {
    QCOMPARE(FenceDocument::normalizeUrl("file:///tmp/a/../missing%20file"),
             QString("file:///tmp/missing%20file"));
    for (auto s : {"relative", "/tmp/a", "file:relative", "https://x/y",
                   "file://remote/tmp/a", "file:///tmp/a?x", "file:///tmp/a#x",
                   "file:///tmp/%00"})
      QVERIFY2(FenceDocument::normalizeUrl(s).isEmpty(), s);
    FenceDocument d;
    auto a = d.addFence("", {}), b = d.addFence("", {});
    QCOMPARE(d.addItems(a, {"file:///tmp/a", "file:///tmp/./a", "file:///tmp/b",
                            "file:///tmp/c", "https://x"}),
             3);
    QVERIFY(d.moveItem(a, "file:///tmp/a", a, 2));
    QCOMPARE(d.fence(a)->items,
             QStringList({"file:///tmp/b", "file:///tmp/c", "file:///tmp/a"}));
    QCOMPARE(d.addItems(b, {"file:///tmp/a"}), 1);
    QVERIFY(!d.moveItem(a, "file:///tmp/a", b, 0));
    QVERIFY(d.fence(a)->items.contains("file:///tmp/a"));
    QVERIFY(d.moveItem(a, "file:///tmp/b", b, 0));
    QCOMPARE(d.fence(b)->items.first(), QString("file:///tmp/b"));
    QVERIFY(!d.replaceItem(b, "file:///tmp/b", "file:///tmp/a"));
    QVERIFY(d.replaceItem(b, "file:///tmp/b", "file:///tmp/z"));
    QVERIFY(!d.replaceItem(b, "file:///tmp/z", "http://x"));
    QVERIFY(d.removeItem(b, "file:///tmp/./z"));
    QVERIFY(!d.removeItem(b, "file:///tmp/z"));
    QVERIFY(!d.moveItem(a, "file:///tmp/c", "missing", 0));
    QTemporaryDir dir;
    QFile source(dir.filePath("source"));
    QVERIFY(source.open(QIODevice::WriteOnly));
    source.write("untouched");
    source.close();
    QString url = QUrl::fromLocalFile(source.fileName()).toString();
    d.addItems(a, {url});
    QVERIFY(d.removeItem(a, url));
    d.addItems(a, {url});
    QVERIFY(d.removeFence(a));
    QVERIFY(source.open(QIODevice::ReadOnly));
    QCOMPARE(source.readAll(), QByteArray("untouched"));
  }
  void creation() {
    FenceDocument d;
    auto id = d.addFence("screen", QRect(10, 20, 1, 2), "  Work  ");
    QVERIFY(!id.isEmpty());
    QCOMPARE(d.indexOf(id), 0);
    QVERIFY(d.fence(id));
    QCOMPARE(d.fence(id)->title, QString("Work"));
    QCOMPARE(d.fence(id)->geometry, QRect(10, 20, MinWidth, MinHeight));
    QVERIFY(d.fence(id)->items.isEmpty());
    QCOMPARE(FenceDocument::sanitizeTitle("  "), QString("New Fence"));
    QCOMPARE(FenceDocument::sanitizeTitle(QString(200, 'x')).size(),
             MaxTitleLength);
    QVERIFY(d.setTitle(id, " Next "));
    QCOMPARE(d.fence(id)->title, QString("Next"));
    QVERIFY(!d.setTitle("missing", "x"));
    QVERIFY(d.removeFence(id));
    QVERIFY(!d.removeFence(id));
  }
  void titleStyle() {
    FenceDocument d;
    auto id = d.addFence("screen", QRect(0, 0, 300, 200));
    QCOMPARE(d.fence(id)->titleCentered, false);
    QCOMPARE(d.fence(id)->hiddenTitle, false);
    QVERIFY(d.setLocked(id, true)); // appearance, not position or contents
    QVERIFY(d.setTitleStyle(id, "minimal"));
    QVERIFY(!d.setTitleStyle(id, "bogus"));
    QCOMPARE(d.fence(id)->titleCentered, true);
    QVERIFY(d.setHiddenTitle(id, true));
    QVERIFY(!d.setTitleStyle("missing", "full"));
    QVERIFY(!d.setHiddenTitle("missing", true));
    QString error;
    auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.fence(id)->titleCentered, true);
    QCOMPARE(copy.fence(id)->hiddenTitle, true);
    const QByteArray old = "{\"version\":1,\"fences\":[{\"id\":\"a\",\"geometry\":{\"x\":0,\"y\":0,\"width\":200,\"height\":200}}]}";
    auto legacy = FenceDocument::fromJson(old, &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(legacy.fence("a")->titleCentered, false);
    QCOMPARE(legacy.fence("a")->hiddenTitle, false);
    auto unknown = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"titleStyle\":\"future\",\"geometry\""), &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(unknown.fence("a")->titleCentered, false);
    QCOMPARE(unknown.fence("a")->titleButtons, true);
    FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"titleStyle\":5,\"geometry\""), &error);
    QVERIFY(!error.isEmpty());
    error.clear();
    FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"hiddenTitle\":\"yes\",\"geometry\""), &error);
    QVERIFY(!error.isEmpty());
  }
  void titleOptions() {
    FenceDocument d;
    auto id = d.addFence("screen", QRect(0, 0, 300, 200));
    QCOMPARE(d.fence(id)->titleCentered, false);
    QCOMPARE(d.fence(id)->titleButtons, true);
    QVERIFY(d.setLocked(id, true));
    // Independent switches.
    QVERIFY(d.setTitleCentered(id, true));
    QCOMPARE(d.fence(id)->titleButtons, true);
    QVERIFY(d.setTitleButtons(id, false));
    QCOMPARE(d.fence(id)->titleCentered, true);
    QVERIFY(d.setTitleCentered(id, false));
    QCOMPARE(d.fence(id)->titleButtons, false);
    QVERIFY(!d.setTitleCentered("missing", true));
    QVERIFY(!d.setTitleButtons("missing", true));
    // The old style names still work as presets.
    QVERIFY(d.setTitleStyle(id, "minimal"));
    QCOMPARE(d.fence(id)->titleCentered, true); QCOMPARE(d.fence(id)->titleButtons, false);
    QVERIFY(d.setTitleStyle(id, "full"));
    QCOMPARE(d.fence(id)->titleCentered, false); QCOMPARE(d.fence(id)->titleButtons, true);
    QVERIFY(d.setTitleButtons(id, false));
    QString error;
    auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.fence(id)->titleCentered, false);
    QCOMPARE(copy.fence(id)->titleButtons, false);
    // Files from before the split: "minimal" meant centred without buttons.
    const QByteArray old = "{\"version\":1,\"fences\":[{\"id\":\"a\",\"titleStyle\":\"minimal\",\"geometry\":{\"x\":0,\"y\":0,\"width\":200,\"height\":200}}]}";
    auto legacy = FenceDocument::fromJson(old, &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(legacy.fence("a")->titleCentered, true);
    QCOMPARE(legacy.fence("a")->titleButtons, false);
    // New fields win over the old style name.
    auto both = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"titleCentered\":false,\"geometry\""), &error);
    QCOMPARE(both.fence("a")->titleCentered, false);
    QCOMPARE(both.fence("a")->titleButtons, false);
    for (const char *key : {"titleCentered", "titleButtons"}) {
      error.clear();
      FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", QByteArray("\"") + key + "\":\"yes\",\"geometry\""), &error);
      QVERIFY2(!error.isEmpty(), key);
    }
  }
  void hiddenOpacity() {
    FenceDocument d;
    auto id = d.addFence("screen", QRect(0, 0, 300, 200));
    QCOMPARE(d.fence(id)->hiddenOpacity, 1.0); // solid, the old look
    QVERIFY(d.setLocked(id, true));           // appearance, allowed when locked
    QVERIFY(d.setHiddenOpacity(id, 0.4));
    QVERIFY(d.setHiddenOpacity(id, 0.1));     // faintest allowed: still findable
    QVERIFY(!d.setHiddenOpacity(id, 0.09));
    QVERIFY(!d.setHiddenOpacity(id, 0));
    QVERIFY(!d.setHiddenOpacity(id, 1.01));
    QVERIFY(!d.setHiddenOpacity(id, std::numeric_limits<double>::quiet_NaN()));
    QVERIFY(!d.setHiddenOpacity("missing", 0.5));
    QCOMPARE(d.fence(id)->hiddenOpacity, 0.1);
    QVERIFY(d.setHiddenOpacity(id, 0.65));
    QString error;
    auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.fence(id)->hiddenOpacity, 0.65);
    const QByteArray old = "{\"version\":1,\"fences\":[{\"id\":\"a\",\"geometry\":{\"x\":0,\"y\":0,\"width\":200,\"height\":200}}]}";
    QCOMPARE(FenceDocument::fromJson(old, &error).fence("a")->hiddenOpacity, 1.0);
    QVERIFY(error.isEmpty());
    // Out-of-range saved values fall back to solid; a wrong type is an error.
    for (const char *bad : {"0", "0.05", "1.5"}) {
      auto doc = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", QByteArray("\"hiddenOpacity\":") + bad + ",\"geometry\""), &error);
      QVERIFY2(error.isEmpty(), bad);
      QCOMPARE(doc.fence("a")->hiddenOpacity, 1.0);
    }
    FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"hiddenOpacity\":\"half\",\"geometry\""), &error);
    QVERIFY(!error.isEmpty());
  }
  void folderFence() {
    FenceDocument d;
    auto id = d.addFence("screen", QRect(0, 0, 300, 200));
    QCOMPARE(d.fence(id)->folder, QString());
    QCOMPARE(d.fence(id)->folderOpensInDolphin, false);
    QVERIFY(d.setLocked(id, true)); // what it shows is appearance, allowed while locked
    QVERIFY(d.setFolder(id, "file:///home/user/Tools"));
    QCOMPARE(d.fence(id)->folder, QString("file:///home/user/Tools"));
    QVERIFY(d.setFolder(id, "file:///home/user/My%20Docs/"));            // normalised
    QCOMPARE(d.fence(id)->folder, QString("file:///home/user/My%20Docs"));
    QVERIFY(!d.setFolder(id, "https://example.com/x"));                  // local folders only
    QVERIFY(!d.setFolder(id, "relative/path"));
    QVERIFY(!d.setFolder("missing", "file:///tmp"));
    QCOMPARE(d.fence(id)->folder, QString("file:///home/user/My%20Docs"));
    QVERIFY(d.setFolderOpensInDolphin(id, true));
    QVERIFY(!d.setFolderOpensInDolphin("missing", true));
    QString error;
    auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.fence(id)->folder, QString("file:///home/user/My%20Docs"));
    QCOMPARE(copy.fence(id)->folderOpensInDolphin, true);
    QVERIFY(d.setFolder(id, ""));                                        // back to a shortcut fence
    QCOMPARE(d.fence(id)->folder, QString());
    const QByteArray old = "{\"version\":1,\"fences\":[{\"id\":\"a\",\"geometry\":{\"x\":0,\"y\":0,\"width\":200,\"height\":200}}]}";
    QCOMPARE(FenceDocument::fromJson(old, &error).fence("a")->folder, QString());
    auto remote = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"folder\":\"smb://host/share\",\"geometry\""), &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(remote.fence("a")->folder, QString());                       // unusable value: ignored
    for (const char *bad : {"\"folder\":5", "\"folderOpensInDolphin\":\"yes\""}) {
      error.clear();
      FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", QByteArray(bad) + ",\"geometry\""), &error);
      QVERIFY2(!error.isEmpty(), bad);
    }
  }
  void fenceIconSize() {
    FenceDocument d;
    auto id = d.addFence("screen", QRect(0, 0, 300, 200));
    QCOMPARE(d.fence(id)->iconSize, 0); // follow the global setting
    QVERIFY(d.setLocked(id, true));
    QVERIFY(d.setIconSize(id, 96));
    QVERIFY(d.setIconSize(id, 16)); QVERIFY(d.setIconSize(id, 256));
    QVERIFY(!d.setIconSize(id, 15)); QVERIFY(!d.setIconSize(id, 257)); QVERIFY(!d.setIconSize(id, -1));
    QVERIFY(!d.setIconSize("missing", 64));
    QCOMPARE(d.fence(id)->iconSize, 256);
    QVERIFY(d.setIconSize(id, 0));
    QVERIFY(d.setIconSize(id, 128));
    QString error;
    auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.fence(id)->iconSize, 128);
    const QByteArray old = "{\"version\":1,\"fences\":[{\"id\":\"a\",\"geometry\":{\"x\":0,\"y\":0,\"width\":200,\"height\":200}}]}";
    QCOMPARE(FenceDocument::fromJson(old, &error).fence("a")->iconSize, 0);
    for (const char *bad : {"9", "999", "1.5"}) {
      auto doc = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", QByteArray("\"iconSize\":") + bad + ",\"geometry\""), &error);
      QVERIFY2(error.isEmpty(), bad);
      QCOMPARE(doc.fence("a")->iconSize, 0);
    }
    FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"iconSize\":\"big\",\"geometry\""), &error);
    QVERIFY(!error.isEmpty());
  }
  void desktopIconSize() {
    // Folder View's own steps: 0=22 1=32 2=48 3=64 (default) 4=96 5=128 6=256.
    QCOMPARE(Fences::desktopIconSize(QByteArray()), 64);
    const QByteArray panel = "[Containments][23]\nformfactor=2\nlocation=4\nplugin=org.kde.panel\n\n"
                             "[Containments][23][Applets][5][Configuration][General]\niconSize=1\n\n";
    const QByteArray widget = "[Containments][42][Applets][50]\nplugin=org.kde.plasma.folder\n\n"
                              "[Containments][42][Applets][50][Configuration][General]\niconSize=6\nurl=file:///x\n\n";
    const QByteArray desktop = "[Containments][42]\nlastScreen=0\nplugin=org.kde.plasma.folder\n\n";
    QCOMPARE(Fences::desktopIconSize(panel + desktop + widget), 64);            // unset: default, widgets ignored
    QCOMPARE(Fences::desktopIconSize(panel + desktop + widget + "[Containments][42][Configuration][General]\niconSize=2\n"), 48);
    QCOMPARE(Fences::desktopIconSize(desktop + "[Containments][42][Configuration][General]\niconSize=0\n"), 22);
    QCOMPARE(Fences::desktopIconSize(desktop + "[Containments][42][Configuration][General]\niconSize=6\n"), 256);
    QCOMPARE(Fences::desktopIconSize(desktop + "[Containments][42][Configuration][General]\niconSize=9\n"), 64); // out of range
    // Several desktops (screens/activities): the one on screen 0.
    const QByteArray two = "[Containments][7]\nlastScreen=1\nplugin=org.kde.plasma.folder\n\n[Containments][7][Configuration][General]\niconSize=5\n\n"
                           "[Containments][8]\nlastScreen=0\nplugin=org.kde.plasma.folder\n\n[Containments][8][Configuration][General]\niconSize=1\n\n";
    QCOMPARE(Fences::desktopIconSize(two), 32);
    QCOMPARE(Fences::desktopIconSize(two, 1), 128);
  }
  void hiddenTitleOpacity() {
    FenceDocument d;
    auto id = d.addFence("screen", QRect(0, 0, 300, 200));
    QCOMPARE(d.fence(id)->hiddenTitleOpacity, 1.0);
    QVERIFY(d.setLocked(id, true));
    QVERIFY(d.setHiddenTitleOpacity(id, 0.1));
    QVERIFY(!d.setHiddenTitleOpacity(id, 0.09));
    QVERIFY(!d.setHiddenTitleOpacity(id, 1.01));
    QVERIFY(!d.setHiddenTitleOpacity(id, std::numeric_limits<double>::quiet_NaN()));
    QVERIFY(!d.setHiddenTitleOpacity("missing", 0.5));
    QVERIFY(d.setHiddenTitleOpacity(id, 0.65));
    QVERIFY(d.setHiddenOpacity(id, 0.3));
    QCOMPARE(d.fence(id)->hiddenTitleOpacity, 0.65); // independent of the bar
    QString error;
    auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.fence(id)->hiddenTitleOpacity, 0.65);
    QVERIFY(!d.toJson().contains("hiddenTextFollows"));
    const QByteArray old = "{\"version\":1,\"fences\":[{\"id\":\"a\",\"hiddenOpacity\":0.4,\"geometry\":{\"x\":0,\"y\":0,\"width\":200,\"height\":200}}]}";
    QCOMPARE(FenceDocument::fromJson(old, &error).fence("a")->hiddenTitleOpacity, 1.0);
    // The removed "name fades with the bar" switch carries over as the same value.
    auto faded = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"hiddenTextFollows\":true,\"geometry\""), &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(faded.fence("a")->hiddenTitleOpacity, 0.4);
    auto both = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"hiddenTextFollows\":true,\"hiddenTitleOpacity\":0.8,\"geometry\""), &error);
    QCOMPARE(both.fence("a")->hiddenTitleOpacity, 0.8);
    for (const char *bad : {"0", "1.5"}) {
      auto doc = FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", QByteArray("\"hiddenTitleOpacity\":") + bad + ",\"geometry\""), &error);
      QVERIFY2(error.isEmpty(), bad);
      QCOMPARE(doc.fence("a")->hiddenTitleOpacity, 1.0);
    }
    FenceDocument::fromJson(QByteArray(old).replace("\"geometry\"", "\"hiddenTitleOpacity\":\"half\",\"geometry\""), &error);
    QVERIFY(!error.isEmpty());
  }
};
QTEST_GUILESS_MAIN(DocumentTest)
#include "test_document.moc"
