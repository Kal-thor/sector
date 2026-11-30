#include "sortrules.h"
#include <QFileInfo>
#include <QMimeDatabase>
#include <QRegularExpression>

namespace Fences {
namespace {
struct Preset { const char *key; const char *label; QStringList mimes; QStringList extensions; };
// MIME patterns ("image/*" or exact names, parents included) plus extensions for
// types the MIME database names inconsistently.
const QList<Preset> &presets() {
    static const QList<Preset> list{
        {"images", "Images", {"image/*"}, {}},
        {"videos", "Videos", {"video/*"}, {}},
        {"audio", "Music and audio", {"audio/*"}, {}},
        {"documents", "Documents", {"application/pdf", "text/plain", "application/vnd.oasis.opendocument.*",
                                    "application/msword", "application/vnd.ms-*", "application/vnd.openxmlformats-officedocument.*",
                                    "application/rtf", "application/epub+zip", "application/x-mobipocket-ebook"}, {}},
        {"archives", "Archives", {"application/zip", "application/x-tar", "application/x-*-compressed-tar", "application/x-compressed-tar",
                                  "application/x-7z-compressed", "application/vnd.rar", "application/x-rar", "application/gzip",
                                  "application/x-xz", "application/x-bzip2", "application/zstd", "application/x-zstd-compressed-tar",
                                  "application/x-iso9660-image", "application/x-cd-image"}, {"zip", "7z", "rar", "tar", "gz", "xz", "zst", "iso"}},
        {"apps", "Apps and launchers", {"application/x-desktop", "application/vnd.appimage", "application/x-appimage",
                                        "application/x-executable", "application/vnd.flatpak.ref"}, {"appimage", "desktop"}},
        {"code", "Code and scripts", {"text/x-*", "application/x-shellscript", "application/javascript", "application/json",
                                      "application/x-python*", "application/xml", "text/html", "text/css", "application/toml",
                                      "application/x-yaml"}, {}},
        {"folders", "Folders", {"inode/directory"}, {}},
    };
    return list;
}
const Preset *preset(const QString &key) {
    for (const auto &p : presets()) if (key == QLatin1String(p.key)) return &p;
    return nullptr;
}
QStringList parts(const QString &pattern) {
    QStringList out;
    for (auto p : pattern.split(QRegularExpression(QStringLiteral("[,;]")), Qt::SkipEmptyParts)) {
        p = p.trimmed();
        if (!p.isEmpty()) out << p;
    }
    return out;
}
QStringList extensions(const QString &pattern) {
    QStringList out;
    for (auto p : parts(pattern)) {
        while (p.startsWith(QLatin1Char('.')) || p.startsWith(QLatin1Char('*'))) p.remove(0, 1);
        if (!p.isEmpty()) out << p.toLower();
    }
    return out;
}
bool hasExtension(const QString &fileName, const QStringList &exts) {
    const auto lower = fileName.toLower();
    for (const auto &e : exts)
        if (lower.size() > e.size() + 1 && lower.endsWith(QLatin1Char('.') + e)) return true;
    return false;
}
bool wildcard(const QString &pattern, const QString &text) {
    const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(pattern, QRegularExpression::UnanchoredWildcardConversion),
                                QRegularExpression::CaseInsensitiveOption);
    const auto anchored = QRegularExpression(QRegularExpression::anchoredPattern(re.pattern()), re.patternOptions());
    return anchored.match(text).hasMatch();
}
bool mimeMatches(const QString &pattern, const QString &mime, const QStringList &parents) {
    QStringList all{mime}; all += parents;
    for (const auto &m : all) if (!m.isEmpty() && wildcard(pattern, m)) return true;
    return false;
}
bool validMime(const QString &p) { return QRegularExpression(QStringLiteral("^[A-Za-z0-9.+_-]+/[A-Za-z0-9.+_*-]+$")).match(p).hasMatch(); }
}

QStringList SortRule::typePresets() {
    QStringList keys;
    for (const auto &p : presets()) keys << QLatin1String(p.key);
    return keys;
}
QString SortRule::typeLabel(const QString &key) {
    const auto *p = preset(key);
    return p ? QString::fromLatin1(p->label) : QString();
}
bool SortRule::isValid() const {
    if (fence.trimmed().isEmpty()) return false;
    if (kind == QLatin1String("type")) return preset(pattern) != nullptr;
    if (kind == QLatin1String("extension")) return !extensions(pattern).isEmpty();
    if (kind == QLatin1String("name")) return !parts(pattern).isEmpty();
    if (kind == QLatin1String("mime")) {
        const auto list = parts(pattern);
        if (list.isEmpty()) return false;
        for (const auto &m : list) if (!validMime(m)) return false;
        return true;
    }
    return false;
}
bool SortRule::matches(const QString &fileName, const QString &mime, const QStringList &parents) const {
    if (!isValid()) return false;
    if (kind == QLatin1String("extension")) return hasExtension(fileName, extensions(pattern));
    if (kind == QLatin1String("name")) {
        for (const auto &p : parts(pattern)) if (wildcard(p, fileName)) return true;
        return false;
    }
    if (kind == QLatin1String("mime")) {
        for (const auto &p : parts(pattern)) if (mimeMatches(p, mime, parents)) return true;
        return false;
    }
    const auto *p = preset(pattern);
    for (const auto &m : p->mimes) if (mimeMatches(m, mime, parents)) return true;
    return hasExtension(fileName, p->extensions);
}
QJsonObject SortRule::toJson() const {
    return {{"kind", kind}, {"pattern", pattern}, {"fence", fence}, {"enabled", enabled}};
}
std::optional<SortRule> SortRule::fromJson(const QJsonObject &o) {
    if (!o.value("kind").isString() || !o.value("pattern").isString() || !o.value("fence").isString()) return std::nullopt;
    if (o.contains("enabled") && !o.value("enabled").isBool()) return std::nullopt;
    SortRule r;
    r.kind = o.value("kind").toString();
    r.pattern = o.value("pattern").toString().trimmed();
    r.fence = o.value("fence").toString();
    r.enabled = o.value("enabled").toBool(true);
    if (!r.isValid()) return std::nullopt;
    return r;
}
QString SortRule::firstMatch(const QList<SortRule> &rules, const QString &fileName, const QString &mime,
                             const QStringList &parents, const std::function<bool(const QString &)> &acceptFence) {
    for (const auto &r : rules)
        if (r.enabled && r.matches(fileName, mime, parents) && (!acceptFence || acceptFence(r.fence))) return r.fence;
    return {};
}
QString SortRule::firstMatchForFile(const QList<SortRule> &rules, const QString &path,
                                    const std::function<bool(const QString &)> &acceptFence) {
    static QMimeDatabase db;
    const QFileInfo info(path);
    const auto type = db.mimeTypeForFile(info);
    return firstMatch(rules, info.fileName(), type.name(), type.allAncestors(), acceptFence);
}
bool SortRule::isTransientName(const QString &n) {
    if (n.isEmpty() || n.startsWith(QLatin1Char('.'))) return true;
    static const QStringList suffixes{".part", ".crdownload", ".download", ".tmp", ".partial", ".kate-swp", "~"};
    for (const auto &s : suffixes) if (n.endsWith(s, Qt::CaseInsensitive)) return true;
    return false;
}

}
