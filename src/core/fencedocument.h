#pragma once
#include <QJsonObject>
#include <QList>
#include <QRect>
#include <QString>
#include <QStringList>

namespace Fences {

inline constexpr int SchemaVersion = 1;
inline constexpr int MinWidth = 160;
inline constexpr int MinHeight = 96;
inline constexpr int MaxTitleLength = 120;

struct Settings {
    int hideDelay = 650;          // ms before a docked fence slides away
    int animationDuration = 220;  // ms, InOutQuad
    int handleThickness = 8;      // px
    int handleLength = 0;         // px, 0 = whole fence side
    int snapThreshold = 24;       // px from an edge that docks on release
    int panelClearance = -1;      // px, -1 = automatic
    double defaultOpacity = 0.8;
    int iconSize = 0;           // px; 0 = match the desktop
    bool snapToFences = true;   // fences snap to each other and avoid overlapping
    bool dimWhenUnfocused = false; // use KDE's inactive-window colours while the desktop has focus
    QJsonObject toJson() const;
    static Settings fromJson(const QJsonObject &o);
    bool set(const QString &key, const QJsonValue &value); // clamps; false for unknown key/type
};

struct Appearance {
    bool followTheme = true;
    QString color;          // #rrggbb, used when !followTheme
    double opacity = -1;    // -1 = Settings::defaultOpacity
};

struct Fence {
    QString id;
    QString title;
    QString screen;
    QRect geometry;         // free (undocked) geometry in surface coordinates
    QString dock = QStringLiteral("none");
    bool locked = false;
    bool rolledUp = false;
    bool closed = false;
    Appearance appearance;
    bool titleCentered = false;     // name centred in the title bar
    bool titleButtons = true;       // lock / roll up / settings / close buttons
    double hiddenTitleOpacity = 1;  // name on the edge bar while hidden: 0.1..1
    int iconSize = 0;               // px 16..256; 0 = the global setting
    QString folder;                 // file:// URL: show this folder's contents (empty = shortcuts)
    bool folderOpensInDolphin = false; // subfolders open in Dolphin instead of inside the fence
    bool hiddenTitle = false;   // show the title on the edge tab while hidden
    double hiddenOpacity = 1;   // edge bar while hidden: MinHiddenOpacity..1
    QStringList items;      // file:// URLs, references only
};

class FenceDocument {
public:
    Settings settings;
    QList<Fence> fences;

    static FenceDocument fromJson(const QByteArray &json, QString *error = nullptr, int *version = nullptr);
    QByteArray toJson() const;

    int indexOf(const QString &id) const;
    const Fence *fence(const QString &id) const;

    QString addFence(const QString &screen, const QRect &geometry, const QString &title = {});
    bool removeFence(const QString &id); // forgets the fence record only, never touches files
    bool setTitle(const QString &id, const QString &title);
    bool setGeometry(const QString &id, const QRect &geometry);
    bool setScreen(const QString &id, const QString &screen);
    bool setDock(const QString &id, const QString &edge);
    bool setLocked(const QString &id, bool locked);
    bool setRolledUp(const QString &id, bool rolledUp);
    bool setClosed(const QString &id, bool closed);
    bool setFollowTheme(const QString &id, bool follow);
    bool setColor(const QString &id, const QString &color);
    bool setOpacity(const QString &id, double opacity);
    bool resetAppearance(const QString &id);
    bool setTitleStyle(const QString &id, const QString &style);
    bool setHiddenTitle(const QString &id, bool show);
    bool setTitleCentered(const QString &id, bool centered);
    bool setTitleButtons(const QString &id, bool show);
    bool setHiddenTitleOpacity(const QString &id, double opacity);
    bool setFolder(const QString &id, const QString &url); // empty = back to shortcuts
    bool setFolderOpensInDolphin(const QString &id, bool dolphin);
    bool setIconSize(const QString &id, int px); // 0 = follow the global setting
    bool setHiddenOpacity(const QString &id, double opacity);
    static bool isValidHiddenOpacity(double opacity);
    static bool isValidTitleStyle(const QString &style);

    int addItems(const QString &id, const QStringList &urls, int index = -1); // returns count added
    bool removeItem(const QString &id, const QString &url);
    bool moveItem(const QString &fromId, const QString &url, const QString &toId, int index);
    bool replaceItem(const QString &id, const QString &oldUrl, const QString &newUrl);

    static QString normalizeUrl(const QString &url); // empty if not an absolute local file URL
    static bool isValidEdge(const QString &edge);
    static QString sanitizeTitle(const QString &title);
    static QRect sanitizeGeometry(const QRect &r);

private:
    Fence *find(const QString &id);
};

}
