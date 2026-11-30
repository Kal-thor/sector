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
  void rulesPersistAndBadOnesAreDropped() {
    FenceDocument d;
    const auto id = d.addFence("S", QRect(0, 0, 300, 200), "Pics");
    SortRule r; r.kind = "type"; r.pattern = "images"; r.fence = id;
    SortRule off; off.kind = "extension"; off.pattern = "AppImage"; off.fence = id; off.enabled = false;
    d.rules = {r, off};
    QString error;
    const auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.rules.size(), 2);
    QCOMPARE(copy.rules[0].pattern, QString("images"));
    QCOMPARE(copy.rules[1].enabled, false);
    QCOMPARE(copy.toJson(), d.toJson());
    // An unusable rule never blocks loading the sectors.
    auto root = QJsonDocument::fromJson(d.toJson()).object();
    auto rules = root["rules"].toArray();
    rules.append(QJsonObject{{"kind", "type"}, {"pattern", "bogus"}, {"fence", id}});
    rules.append(QString("not an object"));
    root["rules"] = rules;
    const auto tolerant = FenceDocument::fromJson(QJsonDocument(root).toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(tolerant.rules.size(), 2);
    QCOMPARE(tolerant.fences.size(), 1);
    // Old files without rules or snapshots still load.
    root.remove("rules"); root.remove("snapshots");
    QVERIFY(FenceDocument::fromJson(QJsonDocument(root).toJson(), &error).rules.isEmpty());
    QVERIFY(error.isEmpty());
  }
  void namedSnapshotsRestoreEverything() {
    FenceDocument d;
    const auto a = d.addFence("S", QRect(10, 10, 300, 200), "A");
    d.addItems(a, {"file:///home/u/Desktop/one.txt"});
    d.setColor(a, "#112233");
    QVERIFY(!d.saveSnapshot("   ", "t0"));
    QVERIFY(d.saveSnapshot("  Work  setup ", "t1"));
    QCOMPARE(d.snapshotNames(), QStringList{"Work setup"});
    // Change everything: move, recolour, new contents, a new sector.
    d.setGeometry(a, QRect(500, 500, 400, 300)); d.setColor(a, "#ffffff");
    d.addItems(a, {"file:///home/u/Desktop/two.txt"});
    const auto b = d.addFence("S", QRect(0, 0, 200, 200), "B");
    QVERIFY(d.restoreSnapshot("Work setup"));
    QCOMPARE(d.fences.size(), 1);
    QCOMPARE(d.fences[0].geometry, QRect(10, 10, 300, 200));
    QCOMPARE(d.fences[0].appearance.color, QString("#112233"));
    QCOMPARE(d.fences[0].items, QStringList{"file:///home/u/Desktop/one.txt"});
    QVERIFY(d.indexOf(b) < 0);
    QVERIFY(!d.restoreSnapshot("Nope"));
    // Same name replaces; rename refuses clashes; remove.
    QVERIFY(d.saveSnapshot("Work setup", "t2"));
    QCOMPARE(d.snapshotNames().size(), 1);
    QCOMPARE(d.snapshot("Work setup")->saved, QString("t2"));
    QVERIFY(d.saveSnapshot("Gaming", "t3"));
    QVERIFY(!d.renameSnapshot("Gaming", "Work setup"));
    QVERIFY(!d.renameSnapshot("Gaming", "  "));
    QVERIFY(d.renameSnapshot("Gaming", "Games"));
    QCOMPARE(d.snapshotNames(), (QStringList{"Work setup", "Games"}));
    QVERIFY(d.removeSnapshot("Games"));
    QVERIFY(!d.removeSnapshot("Games"));
    // Round trip.
    QString error;
    const auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.toJson(), d.toJson());
    QCOMPARE(copy.snapshot("Work setup")->fences[0].items, QStringList{"file:///home/u/Desktop/one.txt"});
  }
  void setupLayoutsMoveSectorsOnly() {
    FenceDocument d;
    const auto a = d.addFence("eDP-1", QRect(10, 10, 300, 200), "A");
    d.addItems(a, {"file:///home/u/Desktop/one.txt"});
    QVERIFY(!d.hasSetup("laptop"));
    d.rememberSetup("laptop", "t1");
    QVERIFY(d.hasSetup("laptop"));
    QVERIFY(d.snapshotNames().isEmpty());          // automatic ones are not named snapshots
    // On the docked setup the sector moves to the big screen and gets more icons.
    d.setScreen(a, "DP-1"); d.setGeometry(a, QRect(2000, 50, 500, 400)); d.setDock(a, "top");
    d.addItems(a, {"file:///home/u/Desktop/two.txt"});
    const auto b = d.addFence("DP-1", QRect(0, 0, 200, 200), "B");
    d.rememberSetup("docked", "t2");
    QVERIFY(d.applySetup("laptop"));
    QCOMPARE(d.fences[0].screen, QString("eDP-1"));
    QCOMPARE(d.fences[0].geometry, QRect(10, 10, 300, 200));
    QCOMPARE(d.fences[0].dock, QString("none"));
    QCOMPARE(d.fences[0].items.size(), 2);           // icons are not taken away
    QVERIFY(d.indexOf(b) >= 0);                     // a sector the setup never saw stays
    QVERIFY(!d.applySetup("laptop"));               // already there
    QVERIFY(d.applySetup("docked"));
    QCOMPARE(d.fences[0].geometry, QRect(2000, 50, 500, 400));
    QVERIFY(!d.applySetup("unknown"));
    QVERIFY(!d.applySetup(""));
    d.rememberSetup("", "t3");
    QCOMPARE(d.snapshots.size(), 2);
    // Round trip keeps both kinds apart.
    QString error;
    const auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(copy.hasSetup("laptop") && copy.hasSetup("docked"));
    QCOMPARE(copy.toJson(), d.toJson());
  }
  void layoutPerSetupSetting() {
    Settings s;
    QCOMPARE(s.layoutPerSetup, true);
    QVERIFY(s.set("layoutPerSetup", false)); QCOMPARE(s.layoutPerSetup, false);
    QCOMPARE(s.snapToFences, true); QCOMPARE(s.dimWhenUnfocused, false);
    QCOMPARE(Settings::fromJson(s.toJson()).layoutPerSetup, false);
    QVERIFY(!s.set("layoutPerSetup", 0));
    // Previews like Dolphin: on by default.
    QCOMPARE(Settings{}.showPreviews, true);
    QVERIFY(s.set("showPreviews", false)); QCOMPARE(s.showPreviews, false);
    QCOMPARE(s.layoutPerSetup, false); QCOMPARE(s.snapToFences, true);
    QCOMPARE(Settings::fromJson(s.toJson()).showPreviews, false);
    QCOMPARE(Settings::fromJson(QJsonObject{}).showPreviews, true);
    QVERIFY(!s.set("showPreviews", "yes"));
    // Quick-hide shortcut and mouse action: on by default.
    QCOMPARE(Settings{}.quickHide, true);
    QVERIFY(s.set("quickHide", false)); QCOMPARE(s.quickHide, false); QCOMPARE(s.showPreviews, false);
    QCOMPARE(Settings::fromJson(s.toJson()).quickHide, false);
  }
  void brokenSnapshotsAreDropped() {
    FenceDocument d;
    d.addFence("S", QRect(0, 0, 300, 200), "A");
    d.saveSnapshot("Good", "t");
    auto root = QJsonDocument::fromJson(d.toJson()).object();
    auto snaps = root["snapshots"].toArray();
    snaps.append(QJsonObject{{"name", "Bad"}, {"setup", ""}, {"saved", ""}, {"fences", QJsonArray{QJsonObject{{"id", "x"}}}}});
    snaps.append(QJsonObject{{"name", "Both"}, {"setup", "s"}, {"saved", ""}, {"fences", QJsonArray{}}});
    snaps.append(QJsonObject{{"name", "Good"}, {"setup", ""}, {"saved", ""}, {"fences", QJsonArray{}}}); // duplicate name
    root["snapshots"] = snaps;
    QString error;
    const auto copy = FenceDocument::fromJson(QJsonDocument(root).toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.snapshotNames(), QStringList{"Good"});
    QCOMPARE(copy.snapshot("Good")->fences.size(), 1);
  }
  void tabsStackSectors() {
    FenceDocument d;
    const auto a = d.addFence("S", QRect(10, 10, 300, 200), "A");
    const auto b = d.addFence("S", QRect(400, 10, 300, 200), "B");
    const auto c = d.addFence("S", QRect(800, 10, 300, 200), "C");
    d.addItems(b, {"file:///home/u/Desktop/b.txt"});
    QCOMPARE(d.tabHost(a), a); QCOMPARE(d.tabGroup(a), QStringList{a});
    QVERIFY(!d.addTab(a, a));
    QVERIFY(d.addTab(a, b));                         // B is now a tab of A, and shown
    QCOMPARE(d.tabGroup(b), (QStringList{a, b}));
    QCOMPARE(d.tabHost(b), a);
    QCOMPARE(d.activeTabOf(a), b);
    QVERIFY(!d.addTab(b, a));                        // already together
    QCOMPARE(d.fence(b)->items.size(), 1);           // its icons come along
    QVERIFY(d.setActiveTab(a)); QCOMPARE(d.activeTabOf(b), a);
    // A stack dropped onto another brings all its tabs.
    QVERIFY(d.addTab(c, a));
    QCOMPARE(d.tabGroup(a), (QStringList{c, a, b}));
    QVERIFY(d.fence(a)->tabs.isEmpty());
    QCOMPARE(d.activeTabOf(c), a);
    // Detach a tab: out on its own where asked; the stack shows its neighbour.
    QVERIFY(d.detachTab(a, QRect(50, 300, 320, 220)));
    QCOMPARE(d.tabGroup(c), (QStringList{c, b}));
    QCOMPARE(d.fence(a)->geometry, QRect(50, 300, 320, 220));
    QCOMPARE(d.activeTabOf(c), c);
    QVERIFY(!d.detachTab(a, QRect()));                // not in a stack
    // Detaching the shown tab further along shows the tab before it.
    QVERIFY(d.addTab(c, a));                          // stack: C, B, A (A shown)
    QCOMPARE(d.tabGroup(c), (QStringList{c, b, a}));
    QVERIFY(d.detachTab(a, QRect(50, 300, 320, 220)));
    QCOMPARE(d.activeTabOf(c), b);
    QCOMPARE(d.fence(c)->activeTab, b);
    // Detaching the host hands the stack (place, edge, looks) to the next tab.
    d.setDock(c, "top"); d.setColor(c, "#112233"); d.setFollowTheme(c, false);
    QVERIFY(d.setActiveTab(b));
    QVERIFY(d.detachTab(c, QRect(900, 500, 300, 200)));
    QCOMPARE(d.tabGroup(b), QStringList{b});
    QCOMPARE(d.fence(b)->geometry, QRect(800, 10, 300, 200));
    QCOMPARE(d.fence(b)->dock, QString("top"));
    QCOMPARE(d.fence(b)->appearance.color, QString("#112233"));
    QCOMPARE(d.fence(c)->dock, QString("none"));
    QCOMPARE(d.fence(c)->geometry, QRect(900, 500, 300, 200));
    // Locked sectors don't join or take tabs.
    d.setLocked(a, true);
    QVERIFY(!d.addTab(a, c)); QVERIFY(!d.addTab(c, a));
    d.setLocked(a, false);
    // Forgetting a tab or a host keeps the rest of the stack.
    QVERIFY(d.addTab(a, b)); QVERIFY(d.addTab(a, c));
    QVERIFY(d.removeFence(b));
    QCOMPARE(d.tabGroup(a), (QStringList{a, c}));
    QVERIFY(d.removeFence(a));
    QCOMPARE(d.tabGroup(c), QStringList{c});
    QCOMPARE(d.fences.size(), 1);
  }
  void tabsSurviveSavingAndBadReferencesAreDropped() {
    FenceDocument d;
    const auto a = d.addFence("S", QRect(10, 10, 300, 200), "A");
    const auto b = d.addFence("S", QRect(400, 10, 300, 200), "B");
    const auto c = d.addFence("S", QRect(800, 10, 300, 200), "C");
    QVERIFY(d.addTab(a, b));
    QString error;
    const auto copy = FenceDocument::fromJson(d.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(copy.tabGroup(b), (QStringList{a, b}));
    QCOMPARE(copy.activeTabOf(a), b);
    QCOMPARE(copy.toJson(), d.toJson());
    // Hand-edited nonsense: missing ids, self, a tab in two stacks, a tab that is a host.
    auto root = QJsonDocument::fromJson(d.toJson()).object();
    auto fences = root["fences"].toArray();
    auto fa = fences[0].toObject(); fa["tabs"] = QJsonArray{b, "ghost", a, b}; fa["activeTab"] = "ghost"; fences[0] = fa;
    auto fc = fences[2].toObject(); fc["tabs"] = QJsonArray{b, a}; fences[2] = fc;
    root["fences"] = fences;
    const auto fixed = FenceDocument::fromJson(QJsonDocument(root).toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(fixed.tabGroup(a), (QStringList{a, b}));
    QVERIFY(fixed.fence(a)->tabs == QStringList{b});
    QVERIFY(fixed.fence(c)->tabs.isEmpty());          // b already stacked; a is a host
    QCOMPARE(fixed.activeTabOf(a), a);                // unknown active tab: the host
    QCOMPARE(FenceDocument::fromJson(fixed.toJson(), &error).toJson(), fixed.toJson());
    // Wrong types are refused like other fence fields.
    fa["tabs"] = "b"; fences[0] = fa; root["fences"] = fences;
    FenceDocument::fromJson(QJsonDocument(root).toJson(), &error);
    QVERIFY(!error.isEmpty());
    // Snapshots keep stacks.
    QVERIFY(d.saveSnapshot("Stacked", "t"));
    QVERIFY(d.detachTab(b, QRect(0, 0, 200, 200)));
    QVERIFY(d.restoreSnapshot("Stacked"));
    QCOMPARE(d.tabGroup(a), (QStringList{a, b}));
  }
};
QTEST_GUILESS_MAIN(DocumentTest)
#include "test_document.moc"
