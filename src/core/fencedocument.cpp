#include "fencedocument.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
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
          {"dimWhenUnfocused", dimWhenUnfocused}};
}
Settings Settings::fromJson(const QJsonObject &o) {
  Settings result;
  for (auto it = o.begin(); it != o.end(); ++it)
    result.set(it.key(), it.value());
  return result;
}
bool Settings::set(const QString &key, const QJsonValue &value) {
  if (key == "snapToFences" || key == "dimWhenUnfocused") {
    if (!value.isBool())
      return false;
    (key == "snapToFences" ? snapToFences : dimWhenUnfocused) = value.toBool();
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
    auto o = entry.toObject();
    if (!o.value("id").isString() ||
        o.value("id").toString().trimmed().isEmpty() ||
        result.indexOf(o.value("id").toString()) >= 0)
      return fail(QStringLiteral("Missing or duplicate fence id"));
    for (auto key : {"title", "screen", "dock", "folder"})
      if (o.contains(key) && !o.value(key).isString())
        return fail(QStringLiteral("Invalid fence string field"));
    if ((o.contains("hiddenOpacity") && !o.value("hiddenOpacity").isDouble()) ||
        (o.contains("iconSize") && !o.value("iconSize").isDouble()) ||
        (o.contains("hiddenTitleOpacity") && !o.value("hiddenTitleOpacity").isDouble()))
      return fail(QStringLiteral("Invalid fence hidden opacity"));
    if (o.contains("titleStyle") && !o.value("titleStyle").isString())
      return fail(QStringLiteral("Invalid fence title style"));
    for (auto key : {"locked", "rolledUp", "closed", "hiddenTitle", "titleCentered", "titleButtons", "hiddenTextFollows", "folderOpensInDolphin"})
      if (o.contains(key) && !o.value(key).isBool())
        return fail(QStringLiteral("Invalid fence boolean field"));
    if (!o.value("geometry").isObject() ||
        (o.contains("items") && !o.value("items").isArray()) ||
        (o.contains("appearance") && !o.value("appearance").isObject()))
      return fail(QStringLiteral("Invalid fence structure"));
    auto g = o.value("geometry").toObject();
    for (auto key : {"x", "y", "width", "height"}) {
      auto n = g.value(key);
      if (!n.isDouble() || std::floor(n.toDouble()) != n.toDouble() ||
          n.toDouble() < INT_MIN || n.toDouble() > INT_MAX)
        return fail(QStringLiteral("Invalid geometry"));
    }
    Fence f;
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
      return fail(QStringLiteral("Invalid appearance"));
    if (a.contains("color") && !a.value("color").isString())
      return fail(QStringLiteral("Invalid appearance color"));
    if (a.contains("opacity") && !a.value("opacity").isDouble())
      return fail(QStringLiteral("Invalid appearance opacity"));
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
        return fail(QStringLiteral("Item must be a URL string"));
      auto url = normalizeUrl(item.toString());
      if (!url.isEmpty() && !f.items.contains(url))
        f.items.append(url);
    }
    result.fences.append(f);
  }
  return result;
}
QByteArray FenceDocument::toJson() const {
  QJsonArray list;
  for (const auto &f : fences) {
    QJsonObject geometry{{"x", f.geometry.x()},
                         {"y", f.geometry.y()},
                         {"width", f.geometry.width()},
                         {"height", f.geometry.height()}};
    QJsonObject appearance{{"followTheme", f.appearance.followTheme},
                           {"color", f.appearance.color},
                           {"opacity", f.appearance.opacity}};
    list.append(QJsonObject{{"id", f.id},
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
                            {"items", QJsonArray::fromStringList(f.items)}});
  }
  return QJsonDocument(QJsonObject{{"version", SchemaVersion},
                                   {"settings", settings.toJson()},
                                   {"fences", list}})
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
  fences.removeAt(i);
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
