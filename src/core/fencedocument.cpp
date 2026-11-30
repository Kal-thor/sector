#include "fencedocument.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QSet>
#include <climits>
#include <cmath>
namespace Fences {
QJsonObject Settings::toJson() const {
  return {{"hideDelay", hideDelay},
          {"animationDuration", animationDuration},
          {"handleThickness", handleThickness},
          {"handleLength", handleLength},
          {"snapThreshold", snapThreshold},
          {"panelClearance", panelClearance},
          {"defaultOpacity", defaultOpacity},
          {"iconSize", iconSize},
          {"snapToFences", snapToFences},
          {"dimWhenUnfocused", dimWhenUnfocused},
          {"layoutPerSetup", layoutPerSetup},
          {"showPreviews", showPreviews},
          {"quickHide", quickHide}};
}
Settings Settings::fromJson(const QJsonObject &o) {
  Settings result;
  for (auto it = o.begin(); it != o.end(); ++it)
    result.set(it.key(), it.value());
  return result;
}
bool Settings::set(const QString &key, const QJsonValue &value) {
  static const QList<QPair<const char *, bool Settings::*>> flags{
      {"snapToFences", &Settings::snapToFences},
      {"dimWhenUnfocused", &Settings::dimWhenUnfocused},
      {"layoutPerSetup", &Settings::layoutPerSetup},
      {"showPreviews", &Settings::showPreviews},
      {"quickHide", &Settings::quickHide}};
  for (const auto &[name, field] : flags)
    if (key == QLatin1String(name)) {
      if (!value.isBool())
        return false;
      this->*field = value.toBool();
      return true;
    }
  if (!value.isDouble() || !std::isfinite(value.toDouble()))
    return false;
  double n = value.toDouble();
  if (key == "defaultOpacity") {
    defaultOpacity = qBound(0.0, n, 1.0);
    return true;
  }
  if (std::floor(n) != n)
    return false;
  struct Bound {
    const char *key;
    int Settings::*field;
    int lo;
    int hi;
  };
  static const Bound bounds[] = {
      {"hideDelay", &Settings::hideDelay, 0, 10000},
      {"animationDuration", &Settings::animationDuration, 0, 5000},
      {"handleThickness", &Settings::handleThickness, 2, 64},
      {"handleLength", &Settings::handleLength, 0, 4096},
      {"snapThreshold", &Settings::snapThreshold, 0, 256},
      {"panelClearance", &Settings::panelClearance, -1, 512}};
  if (key == "iconSize") { // 0 (or less) = match the desktop
    iconSize = n <= 0 ? 0 : int(qBound(16.0, n, 256.0));
    return true;
  }
  for (const auto &b : bounds)
    if (key == QLatin1String(b.key)) {
      this->*(b.field) = int(qBound(double(b.lo), n, double(b.hi)));
      return true;
    }
  return false;
}
FenceDocument FenceDocument::fromJson(const QByteArray &json, QString *error,
                                      int *version) {
  if (error)
    error->clear();
  if (version)
    *version = 0;
  auto fail = [&](const QString &why) {
    if (error)
      *error = why;
    return FenceDocument{};
  };
  QJsonParseError parse;
  auto parsed = QJsonDocument::fromJson(json, &parse);
  if (parse.error != QJsonParseError::NoError || !parsed.isObject())
    return fail(QStringLiteral("Invalid JSON document: ") +
                parse.errorString());
  auto root = parsed.object();
  const auto v = root.value("version");
  if (!v.isDouble() || v.toDouble() < 1 ||
      std::floor(v.toDouble()) != v.toDouble())
    return fail(QStringLiteral("Invalid schema version"));
  const int schema = int(qMin(v.toDouble(), double(INT_MAX)));
  if (version)
    *version = schema;
  if (schema != SchemaVersion)
    return fail(QStringLiteral("Unsupported schema version %1").arg(schema));
  if (!root.value("fences").isArray() ||
      (root.contains("settings") && !root.value("settings").isObject()))
    return fail(QStringLiteral("Invalid document structure"));
  FenceDocument result;
  result.settings = Settings::fromJson(root.value("settings").toObject());
  for (const auto &entry : root.value("fences").toArray()) {
    if (!entry.isObject())
      return fail(QStringLiteral("Fence must be an object"));
    const auto o = entry.toObject();
    if (o.value("id").isString() && result.indexOf(o.value("id").toString()) >= 0)
      return fail(QStringLiteral("Missing or duplicate fence id"));
    Fence f;
    QString why;
    if (!fenceFromJson(o, &f, &why))
      return fail(why);
    result.fences.append(f);
  }
  result.normalizeTabs();
  // Rules and snapshots are optional extras: unusable entries are dropped, never fatal.
  for (const auto &entry : root.value("rules").toArray())
    if (const auto rule = SortRule::fromJson(entry.toObject()))
      result.rules.append(*rule);
  for (const auto &entry : root.value("snapshots").toArray()) {
    const auto o = entry.toObject();
    LayoutSnapshot snap;
    snap.name = sanitizeSnapshotName(o.value("name").toString());
    snap.setup = o.value("setup").toString();
    snap.saved = o.value("saved").toString();
    if (snap.name.isEmpty() == snap.setup.isEmpty() || !o.value("fences").isArray())
      continue; // exactly one of name / setup
    bool ok = true;
    QStringList ids;
    for (const auto &fv : o.value("fences").toArray()) {
      Fence f;
      if (!fv.isObject() || !fenceFromJson(fv.toObject(), &f, nullptr) || ids.contains(f.id)) {
        ok = false;
        break;
      }
      ids << f.id;
      snap.fences.append(f);
    }
    if (ok) {
      FenceDocument check;
      check.fences = snap.fences;
      check.normalizeTabs();
      snap.fences = check.fences;
    }
    const bool duplicate = snap.name.isEmpty() ? result.hasSetup(snap.setup) : result.snapshot(snap.name) != nullptr;
    if (ok && !duplicate)
      result.snapshots.append(snap);
  }
  return result;
}
bool FenceDocument::fenceFromJson(const QJsonObject &o, Fence *out, QString *error) {
  auto bad = [&](const QString &why) {
    if (error)
      *error = why;
    return false;
  };
  if (!o.value("id").isString() || o.value("id").toString().trimmed().isEmpty())
    return bad(QStringLiteral("Missing or duplicate fence id"));
  for (auto key : {"title", "screen", "dock", "folder"})
    if (o.contains(key) && !o.value(key).isString())
      return bad(QStringLiteral("Invalid fence string field"));
  if ((o.contains("hiddenOpacity") && !o.value("hiddenOpacity").isDouble()) ||
      (o.contains("iconSize") && !o.value("iconSize").isDouble()) ||
      (o.contains("hiddenTitleOpacity") && !o.value("hiddenTitleOpacity").isDouble()))
    return bad(QStringLiteral("Invalid fence hidden opacity"));
  if (o.contains("titleStyle") && !o.value("titleStyle").isString())
    return bad(QStringLiteral("Invalid fence title style"));
  for (auto key : {"locked", "rolledUp", "closed", "hiddenTitle", "titleCentered", "titleButtons", "hiddenTextFollows", "folderOpensInDolphin"})
    if (o.contains(key) && !o.value(key).isBool())
      return bad(QStringLiteral("Invalid fence boolean field"));
  if (!o.value("geometry").isObject() ||
      (o.contains("items") && !o.value("items").isArray()) ||
      (o.contains("appearance") && !o.value("appearance").isObject()))
    return bad(QStringLiteral("Invalid fence structure"));
  auto g = o.value("geometry").toObject();
  for (auto key : {"x", "y", "width", "height"}) {
    auto n = g.value(key);
    if (!n.isDouble() || std::floor(n.toDouble()) != n.toDouble() ||
        n.toDouble() < INT_MIN || n.toDouble() > INT_MAX)
      return bad(QStringLiteral("Invalid geometry"));
  }
  Fence &f = *out;
  f = Fence{};
  f.id = o.value("id").toString();
  f.title = sanitizeTitle(o.value("title").toString());
  f.screen = o.value("screen").toString();
  f.geometry = sanitizeGeometry(
      QRect(g.value("x").toInt(), g.value("y").toInt(),
            g.value("width").toInt(), g.value("height").toInt()));
  const auto edge = o.value("dock").toString();
  if (isValidEdge(edge))
    f.dock = edge;
  f.locked = o.value("locked").toBool();
  f.rolledUp = o.value("rolledUp").toBool();
  f.closed = o.value("closed").toBool();
  // Before the split, "minimal" meant a centred name without buttons.
  const bool minimal = o.value("titleStyle").toString() == QLatin1String("minimal");
  f.titleCentered = o.value("titleCentered").toBool(minimal);
  f.titleButtons = o.value("titleButtons").toBool(!minimal);
  f.hiddenTitle = o.value("hiddenTitle").toBool();
  f.folder = normalizeUrl(o.value("folder").toString()); // unusable values: shortcuts
  f.folderOpensInDolphin = o.value("folderOpensInDolphin").toBool();
  if (const int px = o.value("iconSize").toInt(0); px == 0 || (px >= 16 && px <= 256))
    f.iconSize = px;
  if (isValidHiddenOpacity(o.value("hiddenOpacity").toDouble(1)))
    f.hiddenOpacity = o.value("hiddenOpacity").toDouble(1);
  // The removed "name fades with the bar" switch becomes the same name opacity.
  const double title = o.value("hiddenTitleOpacity").toDouble(o.value("hiddenTextFollows").toBool() ? f.hiddenOpacity : 1);
  if (isValidHiddenOpacity(title))
    f.hiddenTitleOpacity = title;
  auto a = o.value("appearance").toObject();
  if (a.contains("followTheme") && !a.value("followTheme").isBool())
    return bad(QStringLiteral("Invalid appearance"));
  if (a.contains("color") && !a.value("color").isString())
    return bad(QStringLiteral("Invalid appearance color"));
  if (a.contains("opacity") && !a.value("opacity").isDouble())
    return bad(QStringLiteral("Invalid appearance opacity"));
  f.appearance.followTheme = a.value("followTheme").toBool(true);
  auto color = a.value("color").toString();
  if (QRegularExpression(QStringLiteral("^#[0-9a-fA-F]{6}$"))
          .match(color)
          .hasMatch())
    f.appearance.color = color.toLower();
  double opacity = a.value("opacity").toDouble(-1);
  if (opacity == -1 || (opacity >= 0 && opacity <= 1))
    f.appearance.opacity = opacity;
  for (const auto &item : o.value("items").toArray()) {
    if (!item.isString())
      return bad(QStringLiteral("Item must be a URL string"));
    auto url = normalizeUrl(item.toString());
    if (!url.isEmpty() && !f.items.contains(url))
      f.items.append(url);
  }
  if ((o.contains("tabs") && !o.value("tabs").isArray()) || (o.contains("activeTab") && !o.value("activeTab").isString()))
    return bad(QStringLiteral("Invalid fence tabs"));
  for (const auto &tab : o.value("tabs").toArray())
    if (tab.isString() && !tab.toString().isEmpty() && tab.toString() != f.id && !f.tabs.contains(tab.toString()))
      f.tabs.append(tab.toString());
  f.activeTab = o.value("activeTab").toString();
  return true;
}
QJsonObject FenceDocument::fenceToJson(const Fence &f) {
  QJsonObject geometry{{"x", f.geometry.x()},
                       {"y", f.geometry.y()},
                       {"width", f.geometry.width()},
                       {"height", f.geometry.height()}};
  QJsonObject appearance{{"followTheme", f.appearance.followTheme},
                         {"color", f.appearance.color},
                         {"opacity", f.appearance.opacity}};
  return QJsonObject{{"id", f.id},
                     {"title", f.title},
                     {"screen", f.screen},
                     {"geometry", geometry},
                     {"dock", f.dock},
                     {"locked", f.locked},
                     {"rolledUp", f.rolledUp},
                     {"closed", f.closed},
                     {"titleCentered", f.titleCentered},
                     {"titleButtons", f.titleButtons},
                     {"hiddenTitleOpacity", f.hiddenTitleOpacity},
                     {"iconSize", f.iconSize},
                     {"folder", f.folder},
                     {"folderOpensInDolphin", f.folderOpensInDolphin},
                     {"hiddenTitle", f.hiddenTitle},
                     {"hiddenOpacity", f.hiddenOpacity},
                     {"appearance", appearance},
                     {"items", QJsonArray::fromStringList(f.items)},
                     {"tabs", QJsonArray::fromStringList(f.tabs)},
                     {"activeTab", f.activeTab}};
}
QByteArray FenceDocument::toJson() const {
  QJsonArray list;
  for (const auto &f : fences)
    list.append(fenceToJson(f));
  QJsonArray ruleList;
  for (const auto &r : rules)
    ruleList.append(r.toJson());
  QJsonArray snapList;
  for (const auto &snap : snapshots) {
    QJsonArray fs;
    for (const auto &f : snap.fences)
      fs.append(fenceToJson(f));
    snapList.append(QJsonObject{{"name", snap.name}, {"setup", snap.setup}, {"saved", snap.saved}, {"fences", fs}});
  }
  return QJsonDocument(QJsonObject{{"version", SchemaVersion},
                                   {"settings", settings.toJson()},
                                   {"fences", list},
                                   {"rules", ruleList},
                                   {"snapshots", snapList}})
      .toJson(QJsonDocument::Indented);
}
int FenceDocument::indexOf(const QString &id) const {
  for (int i = 0; i < fences.size(); ++i)
    if (fences[i].id == id)
      return i;
  return -1;
}
const Fence *FenceDocument::fence(const QString &id) const {
  int i = indexOf(id);
  return i < 0 ? nullptr : &fences[i];
}
Fence *FenceDocument::find(const QString &id) {
  int i = indexOf(id);
  return i < 0 ? nullptr : &fences[i];
}
QString FenceDocument::addFence(const QString &screen, const QRect &geometry,
                                const QString &title) {
  Fence f;
  f.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  f.screen = screen;
  f.geometry = sanitizeGeometry(geometry);
  f.title = sanitizeTitle(title);
  fences.append(f);
  return f.id;
}
bool FenceDocument::removeFence(const QString &id) {
  int i = indexOf(id);
  if (i < 0 || fences[i].locked)
    return false;
  // A stack keeps going without it: the next tab takes over as host if needed.
  if (tabGroup(id).size() > 1)
    detachTab(id, fences[i].geometry);
  fences.removeAt(indexOf(id));
  return true;
}
bool FenceDocument::setTitle(const QString &id, const QString &title) {
  auto f = find(id);
  if (!f || f->locked)
    return false;
  f->title = sanitizeTitle(title);
  return true;
}
bool FenceDocument::setGeometry(const QString &id, const QRect &value) {
  auto f = find(id);
  if (!f || f->locked)
    return false;
  f->geometry = sanitizeGeometry(value);
  return true;
}
bool FenceDocument::setScreen(const QString &id, const QString &value) {
  auto f = find(id);
  if (!f || f->locked)
    return false;
  f->screen = value;
  return true;
}
bool FenceDocument::setDock(const QString &id, const QString &value) {
  auto f = find(id);
  if (!f || f->locked || !isValidEdge(value))
    return false;
  f->dock = value;
  return true;
}
bool FenceDocument::setLocked(const QString &id, bool value) {
  auto f = find(id);
  if (!f || false)
    return false;
  f->locked = value;
  return true;
}
bool FenceDocument::setRolledUp(const QString &id, bool value) {
  auto f = find(id);
  if (!f || false)
    return false;
  f->rolledUp = value;
  return true;
}
bool FenceDocument::setClosed(const QString &id, bool value) {
  auto f = find(id);
  if (!f || false)
    return false;
  f->closed = value;
  return true;
}
bool FenceDocument::setFollowTheme(const QString &id, bool value) {
  auto f = find(id);
  if (!f || false)
    return false;
  f->appearance.followTheme = value;
  return true;
}
bool FenceDocument::setColor(const QString &id, const QString &value) {
  auto f = find(id);
  if (!f || !QRegularExpression(QStringLiteral("^#[0-9a-fA-F]{6}$"))
                 .match(value)
                 .hasMatch())
    return false;
  f->appearance.color = value.toLower();
  return true;
}
bool FenceDocument::setOpacity(const QString &id, double value) {
  auto f = find(id);
  if (!f || !std::isfinite(value) || (value != -1 && (value < 0 || value > 1)))
    return false;
  f->appearance.opacity = value;
  return true;
}
bool FenceDocument::resetAppearance(const QString &id) {
  auto f = find(id);
  if (!f)
    return false;
  f->appearance = Appearance{};
  return true;
}
bool FenceDocument::isValidTitleStyle(const QString &style) {
  return style == QLatin1String("full") || style == QLatin1String("minimal");
}
bool FenceDocument::setTitleStyle(const QString &id, const QString &style) {
  auto f = find(id);
  if (!f || !isValidTitleStyle(style))
    return false;
  // Presets kept for older callers: full = left name + buttons.
  const bool minimal = style == QLatin1String("minimal");
  f->titleCentered = minimal;
  f->titleButtons = !minimal;
  return true;
}
bool FenceDocument::setTitleCentered(const QString &id, bool centered) {
  auto f = find(id);
  if (!f)
    return false;
  f->titleCentered = centered;
  return true;
}
bool FenceDocument::setTitleButtons(const QString &id, bool show) {
  auto f = find(id);
  if (!f)
    return false;
  f->titleButtons = show;
  return true;
}
bool FenceDocument::setFolder(const QString &id, const QString &url) {
  auto f = find(id);
  const auto folder = url.isEmpty() ? QString() : normalizeUrl(url);
  if (!f || (!url.isEmpty() && folder.isEmpty()))
    return false;
  f->folder = folder;
  return true;
}
bool FenceDocument::setIconSize(const QString &id, int px) {
  auto f = find(id);
  if (!f || (px != 0 && (px < 16 || px > 256)))
    return false;
  f->iconSize = px;
  return true;
}
bool FenceDocument::setFolderOpensInDolphin(const QString &id, bool dolphin) {
  auto f = find(id);
  if (!f)
    return false;
  f->folderOpensInDolphin = dolphin;
  return true;
}
bool FenceDocument::setHiddenTitleOpacity(const QString &id, double value) {
  auto f = find(id);
  if (!f || !isValidHiddenOpacity(value))
    return false;
  f->hiddenTitleOpacity = value;
  return true;
}
bool FenceDocument::setHiddenTitle(const QString &id, bool show) {
  auto f = find(id);
  if (!f)
    return false;
  f->hiddenTitle = show;
  return true;
}
// The edge bar never goes fully clear: an invisible bar can't be found.
bool FenceDocument::isValidHiddenOpacity(double value) {
  return value >= 0.1 && value <= 1; // NaN fails both comparisons
}
bool FenceDocument::setHiddenOpacity(const QString &id, double value) {
  auto f = find(id);
  if (!f || !isValidHiddenOpacity(value))
    return false;
  f->hiddenOpacity = value;
  return true;
}
const LayoutSnapshot *FenceDocument::snapshot(const QString &name) const {
  const auto clean = sanitizeSnapshotName(name);
  for (const auto &snap : snapshots)
    if (!clean.isEmpty() && snap.name == clean)
      return &snap;
  return nullptr;
}
QStringList FenceDocument::snapshotNames() const {
  QStringList names;
  for (const auto &snap : snapshots)
    if (!snap.name.isEmpty())
      names << snap.name;
  return names;
}
QString FenceDocument::sanitizeSnapshotName(const QString &name) {
  return name.simplified().left(MaxTitleLength);
}
bool FenceDocument::saveSnapshot(const QString &name, const QString &savedAt) {
  const auto clean = sanitizeSnapshotName(name);
  if (clean.isEmpty())
    return false;
  LayoutSnapshot snap{clean, {}, savedAt, fences};
  for (auto &existing : snapshots)
    if (existing.name == clean) {
      existing = snap;
      return true;
    }
  snapshots.append(snap);
  return true;
}
bool FenceDocument::restoreSnapshot(const QString &name) {
  const auto *snap = snapshot(name);
  if (!snap)
    return false;
  fences = snap->fences;
  normalizeTabs();
  return true;
}
bool FenceDocument::removeSnapshot(const QString &name) {
  const auto clean = sanitizeSnapshotName(name);
  for (int i = 0; i < snapshots.size(); ++i)
    if (!clean.isEmpty() && snapshots[i].name == clean) {
      snapshots.removeAt(i);
      return true;
    }
  return false;
}
bool FenceDocument::renameSnapshot(const QString &from, const QString &to) {
  const auto target = sanitizeSnapshotName(to);
  const auto *source = snapshot(from);
  if (!source || target.isEmpty() || (target != source->name && snapshot(target)))
    return false;
  for (auto &snap : snapshots)
    if (snap.name == source->name) {
      snap.name = target;
      break;
    }
  return true;
}
bool FenceDocument::hasSetup(const QString &setup) const {
  for (const auto &snap : snapshots)
    if (!setup.isEmpty() && snap.setup == setup)
      return true;
  return false;
}
void FenceDocument::rememberSetup(const QString &setup, const QString &savedAt) {
  if (setup.isEmpty())
    return;
  for (auto &snap : snapshots)
    if (snap.setup == setup) {
      snap.fences = fences;
      snap.saved = savedAt;
      return;
    }
  snapshots.append(LayoutSnapshot{{}, setup, savedAt, fences});
}
bool FenceDocument::applySetup(const QString &setup) {
  for (const auto &snap : snapshots) {
    if (setup.isEmpty() || snap.setup != setup)
      continue;
    bool changed = false;
    for (auto &f : fences)
      for (const auto &saved : snap.fences) {
        if (saved.id != f.id)
          continue;
        // Where it sits and how it is shown; contents and looks stay as they are now.
        if (f.screen != saved.screen || f.geometry != saved.geometry || f.dock != saved.dock ||
            f.rolledUp != saved.rolledUp || f.closed != saved.closed)
          changed = true;
        f.screen = saved.screen;
        f.geometry = saved.geometry;
        f.dock = saved.dock;
        f.rolledUp = saved.rolledUp;
        f.closed = saved.closed;
      }
    return changed;
  }
  return false;
}
QString FenceDocument::tabHost(const QString &id) const {
  for (const auto &f : fences)
    if (f.tabs.contains(id))
      return f.id;
  return indexOf(id) < 0 ? QString() : id;
}
QStringList FenceDocument::tabGroup(const QString &id) const {
  const auto *host = fence(tabHost(id));
  if (!host)
    return {};
  return QStringList{host->id} + host->tabs;
}
QString FenceDocument::activeTabOf(const QString &id) const {
  const auto *host = fence(tabHost(id));
  if (!host)
    return {};
  return host->activeTab.isEmpty() || !host->tabs.contains(host->activeTab) ? host->id : host->activeTab;
}
void FenceDocument::normalizeTabs() {
  // A tab must exist, can't be its own host, and sits in one stack only (the
  // first that lists it). A sector that holds tabs is never someone's tab.
  QSet<QString> hosts;
  for (const auto &f : fences)
    for (const auto &t : f.tabs)
      if (indexOf(t) >= 0 && t != f.id) {
        hosts.insert(f.id);
        break;
      }
  QSet<QString> claimed;
  for (auto &f : fences) {
    QStringList kept;
    if (hosts.contains(f.id))
      for (const auto &t : f.tabs)
        if (indexOf(t) >= 0 && t != f.id && !hosts.contains(t) && !claimed.contains(t) && !kept.contains(t))
          kept << t;
    f.tabs = kept;
    for (const auto &t : kept)
      claimed.insert(t);
  }
  for (auto &f : fences)
    if (!f.activeTab.isEmpty() && !f.tabs.contains(f.activeTab))
      f.activeTab.clear();
}
bool FenceDocument::addTab(const QString &target, const QString &member) {
  const auto hostId = tabHost(target);
  const auto *host = fence(hostId);
  const auto *m = fence(member);
  if (!host || !m || tabGroup(hostId).contains(member) || host->locked || fence(tabHost(member))->locked)
    return false;
  // Out of any stack it was in; a stack of its own comes along.
  if (tabHost(member) != member)
    detachTab(member, m->geometry);
  auto *moving = find(member);
  QStringList ids{member};
  ids += moving->tabs;
  moving->tabs.clear();
  moving->activeTab.clear();
  auto *h = find(hostId);
  for (const auto &id : ids)
    if (!h->tabs.contains(id))
      h->tabs.append(id);
  for (const auto &id : ids)
    if (auto *f = find(id))
      f->closed = false;
  h->activeTab = member;
  return true;
}
bool FenceDocument::detachTab(const QString &id, const QRect &geometry) {
  const auto group = tabGroup(id);
  if (group.size() < 2)
    return false;
  const QString shown = activeTabOf(id);
  auto *host = find(group.first());
  if (id == host->id) {
    // The next tab becomes the stack's host and keeps its place and looks.
    auto *next = find(host->tabs.first());
    next->tabs = host->tabs.mid(1);
    next->activeTab = shown == id || shown == next->id ? QString() : shown;
    next->geometry = host->geometry;
    next->screen = host->screen;
    next->dock = host->dock;
    next->rolledUp = host->rolledUp;
    next->closed = host->closed;
    next->locked = host->locked;
    next->appearance = host->appearance;
    next->titleCentered = host->titleCentered;
    next->titleButtons = host->titleButtons;
    next->hiddenTitle = host->hiddenTitle;
    next->hiddenOpacity = host->hiddenOpacity;
    next->hiddenTitleOpacity = host->hiddenTitleOpacity;
    host->tabs.clear();
    host->activeTab.clear();
  } else {
    const int at = host->tabs.indexOf(id);
    host->tabs.removeAll(id);
    if (shown == id)
      host->activeTab = at > 0 ? host->tabs.value(at - 1) : QString();
    find(id)->screen = host->screen;
  }
  auto *f = find(id);
  f->geometry = sanitizeGeometry(geometry);
  f->dock = QStringLiteral("none");
  f->closed = false;
  f->rolledUp = false;
  return true;
}
bool FenceDocument::setActiveTab(const QString &id) {
  auto *host = find(tabHost(id));
  if (!host)
    return false;
  host->activeTab = id == host->id ? QString() : id;
  return true;
}
int FenceDocument::addItems(const QString &id, const QStringList &urls,
                            int index) {
  auto f = find(id);
  if (!f || f->locked)
    return 0;
  int at = index < 0 ? f->items.size() : qMin(index, int(f->items.size()));
  int count = 0;
  for (const auto &raw : urls) {
    auto url = normalizeUrl(raw);
    if (url.isEmpty() || f->items.contains(url))
      continue;
    f->items.insert(at++, url);
    ++count;
  }
  return count;
}
bool FenceDocument::removeItem(const QString &id, const QString &url) {
  auto f = find(id);
  if (!f || f->locked)
    return false;
  return f->items.removeOne(normalizeUrl(url));
}
bool FenceDocument::moveItem(const QString &fromId, const QString &raw,
                             const QString &toId, int index) {
  auto from = find(fromId);
  auto to = find(toId);
  auto url = normalizeUrl(raw);
  if (!from || !to || from->locked || to->locked || url.isEmpty() ||
      !from->items.contains(url))
    return false;
  if (from != to && to->items.contains(url))
    return false;
  from->items.removeOne(url);
  const int at =
      index < 0 ? to->items.size() : qMin(index, int(to->items.size()));
  to->items.insert(at, url);
  return true;
}
bool FenceDocument::replaceItem(const QString &id, const QString &oldUrl,
                                const QString &newUrl) {
  auto f = find(id);
  auto old = normalizeUrl(oldUrl), next = normalizeUrl(newUrl);
  if (!f || f->locked || old.isEmpty() || next.isEmpty())
    return false;
  int i = f->items.indexOf(old);
  if (i < 0 || (old != next && f->items.contains(next)))
    return false;
  f->items[i] = next;
  return true;
}
QString FenceDocument::normalizeUrl(const QString &raw) {
  QUrl url(raw, QUrl::StrictMode);
  if (!url.isValid() || url.scheme() != QStringLiteral("file") ||
      !url.host().isEmpty() || !url.userInfo().isEmpty() || url.port() != -1 ||
      url.hasQuery() || url.hasFragment())
    return {};
  const auto path = url.toLocalFile();
  if (!QDir::isAbsolutePath(path) || path.contains(QChar::Null))
    return {};
  return QUrl::fromLocalFile(QDir::cleanPath(path))
      .toString(QUrl::FullyEncoded);
}
bool FenceDocument::isValidEdge(const QString &edge) {
  return edge == "none" || edge == "left" || edge == "right" || edge == "top" ||
         edge == "bottom";
}
QString FenceDocument::sanitizeTitle(const QString &t) {
  auto s = t.trimmed().left(MaxTitleLength);
  return s.isEmpty() ? QStringLiteral("New Fence") : s;
}
QRect FenceDocument::sanitizeGeometry(const QRect &r) {
  return QRect(r.x(), r.y(), qMax(MinWidth, r.width()),
               qMax(MinHeight, r.height()));
}
} // namespace Fences
