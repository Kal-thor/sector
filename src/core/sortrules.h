#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

namespace Fences {

// A rule that sends new desktop files into a shortcut sector. Rules are kept in
// order and the first enabled rule that matches (and whose sector the caller
// accepts) wins. Nothing is ever moved on disk.
struct SortRule {
    QString kind;       // "type" (a preset below) | "extension" | "name" | "mime"
    QString pattern;    // type key, "AppImage, sh", "*invoice*; Scan*", or "image/*"
    QString fence;      // target sector id
    bool enabled = true;

    bool isValid() const;
    // mime: the file's MIME type name; parents: every type it inherits from.
    bool matches(const QString &fileName, const QString &mime, const QStringList &parents) const;
    QJsonObject toJson() const;
    static std::optional<SortRule> fromJson(const QJsonObject &o);

    static QStringList typePresets();               // stable keys, display order
    static QString typeLabel(const QString &key);   // empty if unknown
    static QString firstMatch(const QList<SortRule> &rules, const QString &fileName, const QString &mime,
                              const QStringList &parents,
                              const std::function<bool(const QString &)> &acceptFence = {});
    static QString firstMatchForFile(const QList<SortRule> &rules, const QString &path,
                                     const std::function<bool(const QString &)> &acceptFence = {});
    // Hidden files and in-progress downloads (.part, .crdownload, ...) are never sorted.
    static bool isTransientName(const QString &fileName);
};

}
