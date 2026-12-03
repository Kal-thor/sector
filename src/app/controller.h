#pragma once
#include "fencedocument.h"
#include "fencestore.h"
#include "hiddenlist.h"
#include <QAbstractListModel>
#include <memory>
#include <functional>
#include <QFileSystemWatcher>
#include <QUrl>
#include <QTimer>
#include <QHash>
#include <QPointer>
#include <QRect>
#include <QDeadlineTimer>
#include <QSet>
class QScreen;
class QQuickView;
class QDialog;
class QMenu;

class Controller : public QAbstractListModel {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.kal_thor.sector")
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)
    Q_PROPERTY(bool itemDragActive READ itemDragActive NOTIFY itemDragActiveChanged)
    Q_PROPERTY(QString desktopUrl READ desktopUrl CONSTANT)
    Q_PROPERTY(bool drawing READ drawing NOTIFY drawingChanged)
    // Active-group theme colours (highlight, highlightedText, background, text).
    // Fences use these instead of Kirigami.Theme, which switches to the inactive
    // palette whenever the desktop rather than the helper has focus.
    Q_PROPERTY(QVariantMap themeColors READ themeColors NOTIFY themeColorsChanged)
    // Quick-hide: every sector out of sight until toggled back (not saved; a
    // restart always shows them).
    Q_PROPERTY(bool quickHidden READ QuickHidden NOTIFY quickHiddenChanged)
public:
    enum { RecordRole = Qt::UserRole + 1 };
    explicit Controller(const QString &path, QObject *parent=nullptr, const QString &desktopDirectory={});
    ~Controller() override;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index,int role) const override;
    QHash<int,QByteArray> roleNames() const override;
    QVariantMap settings() const;
    QVariantMap themeColors() const;
    bool eventFilter(QObject *watched, QEvent *event) override;
    QString errorMessage() const { return m_error; }
    void startSurfaces();
    void stopSurfaces();
    // Hide fenced desktop icons from the stock desktop through ~/Desktop/.hidden.
    void enableDesktopHiding(const QString &stateDirectory);
    QString desktopUrl() const;
    bool drawing() const {return m_drawing;}
    // KWin treats the fence surfaces as desktop windows stacked above Plasma's own
    // desktop, so when an edit-mode popup closes KWin hands focus to them; plasmashell
    // then has no focused window and leaves edit mode (e.g. mid-drag of a panel widget).
    // The surfaces are therefore unmapped while Plasma is in edit mode.
    static bool surfacesShownFor(bool plasmaEditMode){return !plasmaEditMode;}
    bool plasmaEditMode() const {return m_plasmaEditMode;}
    void setPlasmaEditMode(bool on);
    // Draw mode: the fence surfaces cover the screen and the user drags a box.
    Q_INVOKABLE QString finishDrawing(const QString &screen,int x,int y,int width,int height);
    Q_INVOKABLE void cancelDrawing();
    Q_INVOKABLE void updateMask(const QString &screen, const QVariantList &rects);
    Q_INVOKABLE void openFenceSettings(const QString &id);
    Q_INVOKABLE void fenceMenu(const QString &id,double globalX,double globalY);
    Q_INVOKABLE void renameFenceDialog(const QString &id);
    Q_INVOKABLE void openItem(const QString &url);
    // Folder fences: show a folder's live contents (like Folder View).
    Q_INVOKABLE void activateItem(const QString &id,const QString &url); // browse a subfolder or open
    Q_INVOKABLE int folderTransfer(const QString &id,const QStringList &urls,const QString &action); // move|copy|link
    Q_INVOKABLE void folderItemMenu(const QString &id,const QString &url,double globalX,double globalY);
    Q_INVOKABLE void startFolderItemDrag(const QString &id,const QString &url);
    Q_INVOKABLE void chooseFolder(const QString &id);
    // Tests replace this so nothing is launched.
    void setOpener(std::function<void(const QUrl &)> opener){m_opener=std::move(opener);}
    // Where the stock desktop keeps its icon size (tests point this elsewhere).
    void setDesktopConfigPath(const QString &path);
    int desktopIconSize(int screen=0) const;
    QList<QRect> neighbours(const Fences::Fence &f) const;
    // URLs to use for a drop: the dragged entries from KDE's own list
    // (application/x-kde4-urilist; desktop:/name = the Desktop entry, not its
    // symlink target) where it lines up with the plain URLs, else the plain URLs.
    Q_INVOKABLE QStringList droppedUrls(const QString &kdeList,const QStringList &urls) const;
    Q_INVOKABLE void addFiles(const QString &id);
    Q_INVOKABLE void repairItem(const QString &id,const QString &url,bool directory=false);
    Q_INVOKABLE void itemMenu(const QString &id,const QString &url);
    Q_INVOKABLE void renameItemDialog(const QString &id,const QString &url);
    Q_INVOKABLE void moveFence(const QString &id,double x,double y,bool finished);
    Q_INVOKABLE void resizeFence(const QString &id,double w,double h);
    Q_INVOKABLE QVariantMap record(const QString &id) const;
    Q_INVOKABLE void notifyError(const QString &message);
    bool flush();
    bool itemDragActive() const { return m_itemDragActive; }
    Q_INVOKABLE QString beginItemDragToken(const QString &id,const QString &url);
    Q_INVOKABLE void endItemDragToken(const QString &token,bool accepted=true);
    Q_INVOKABLE void startItemDrag(const QString &id,const QString &url);
    // Sorting rules and layouts dialogs (fence menu / main settings).
    Q_INVOKABLE void openRulesDialog(const QString &fenceId={});
    Q_INVOKABLE void openLayoutsDialog();
    // The sector whose title bar is under (x, y) on `screen`, for dropping a
    // dragged sector on it as a new tab ("" if none or not allowed).
    Q_INVOKABLE QString tabTargetAt(const QString &screen,double x,double y,const QString &dragged) const;
    // The monitor setup changed (or, in tests, pretend it did): remember the old
    // setup's layout and switch to the one saved for `key`, if any.
    void setScreenSetup(const QString &key);
    static QString currentScreenSetup();
private slots:
    void kwinShowingDesktopChanged(bool showing);
    void kwinVirtualDesktopChanged(const QString &id);
public slots:
    Q_SCRIPTABLE QString CreateFence();
    Q_SCRIPTABLE QString CreateFenceAt(const QString &screen,int x,int y,int width,int height,bool askName);
    Q_SCRIPTABLE bool Rename(const QString &id,const QString &title);
    Q_SCRIPTABLE bool Dock(const QString &id,const QString &edge);
    Q_SCRIPTABLE bool Lock(const QString &id,bool locked);
    Q_SCRIPTABLE bool RollUp(const QString &id,bool rolled);
    Q_SCRIPTABLE bool CloseFence(const QString &id);
    Q_SCRIPTABLE bool Reopen(const QString &id);
    Q_SCRIPTABLE bool Forget(const QString &id);
    Q_SCRIPTABLE int AddUrls(const QString &id,const QStringList &urls);
    Q_SCRIPTABLE bool RemoveItem(const QString &id,const QString &url);
    Q_SCRIPTABLE bool RenameItem(const QString &id,const QString &url,const QString &name);
    Q_SCRIPTABLE bool RepairItem(const QString &id,const QString &url,const QString &replacement);
    Q_SCRIPTABLE bool MoveItem(const QString &from,const QString &url,const QString &to,int index);
    Q_SCRIPTABLE bool SetOption(const QString &key,const QString &jsonValue);
    Q_SCRIPTABLE bool SetAppearance(const QString &id,bool follow,const QString &color,double opacity);
    Q_SCRIPTABLE bool ResetAppearance(const QString &id);
    Q_SCRIPTABLE bool SetOpacity(const QString &id,double opacity);
    Q_SCRIPTABLE bool SetTitleStyle(const QString &id,const QString &style);
    Q_SCRIPTABLE bool SetHiddenTitle(const QString &id,bool show);
    Q_SCRIPTABLE bool SetHiddenOpacity(const QString &id,double opacity);
    Q_SCRIPTABLE bool SetTitleCentered(const QString &id,bool centered);
    Q_SCRIPTABLE bool SetTitleButtons(const QString &id,bool show);
    Q_SCRIPTABLE bool SetHiddenTitleOpacity(const QString &id,double opacity);
    Q_SCRIPTABLE bool SetIconSize(const QString &id,int px); // 0 = the global setting
    Q_SCRIPTABLE bool SetFolder(const QString &id,const QString &url); // empty = shortcuts again
    Q_SCRIPTABLE bool SetFolderOpensInDolphin(const QString &id,bool dolphin);
    Q_SCRIPTABLE bool BrowseFolder(const QString &id,const QString &url);
    Q_SCRIPTABLE bool FolderUp(const QString &id);
    Q_SCRIPTABLE QStringList DesktopAssignments() const;
    Q_SCRIPTABLE bool ReleaseDesktopItem(const QString &token,const QString &destinationUrl);
    Q_SCRIPTABLE bool TransferDraggedItem(const QString &token,const QString &targetFence);
    Q_SCRIPTABLE QString State() const;
    Q_SCRIPTABLE void ShowSettings();
    Q_SCRIPTABLE void Quit();
    Q_SCRIPTABLE void PanelGeometry(const QString &json);
    // Show every fenced icon on the desktop again (fences are kept) and stop
    // hiding for the rest of this run. Used before uninstalling or switching away.
    Q_SCRIPTABLE bool ReleaseDesktop();
    // Start drawing a new fence (fence menu, global shortcut, desktop mouse action).
    Q_SCRIPTABLE bool DrawFence();
    Q_SCRIPTABLE bool Drawing() const {return m_drawing;}
    // Sorting rules: new desktop files go to a shortcut sector (nothing moves on disk).
    Q_SCRIPTABLE QString Rules() const;                  // JSON array
    Q_SCRIPTABLE bool SetRules(const QString &json);     // all-or-nothing
    Q_SCRIPTABLE int SortDesktopNow();                   // loose desktop icons; returns how many were sorted
    // Layout snapshots: named ones restore everything, including each sector's icons.
    Q_SCRIPTABLE QString Layouts() const;                // JSON array of {name, saved, sectors}
    Q_SCRIPTABLE bool SaveLayout(const QString &name);
    Q_SCRIPTABLE bool RestoreLayout(const QString &name); // keeps the current one as "Before last restore"
    Q_SCRIPTABLE bool RenameLayout(const QString &from,const QString &to);
    Q_SCRIPTABLE bool DeleteLayout(const QString &name);
    Q_SCRIPTABLE QString ScreenSetup() const {return m_setupKey;}
    Q_SCRIPTABLE bool ToggleQuickHide();                 // returns the new state; false if turned off in settings
    Q_SCRIPTABLE bool QuickHidden() const {return m_quickHidden;}
    Q_SCRIPTABLE void SetQuickHidden(bool hidden);
    // Tabs: stack sectors into one. Any id in a stack may be passed.
    Q_SCRIPTABLE bool AddTab(const QString &target,const QString &sector);
    Q_SCRIPTABLE bool DetachTab(const QString &id);
    Q_SCRIPTABLE bool SetActiveTab(const QString &id);
signals:
    Q_SCRIPTABLE void DesktopAssignmentsChanged();
    void itemDragActiveChanged();
    void drawingChanged();
    void settingsChanged();
    void themeColorsChanged();
    void quickHiddenChanged();
    void errorChanged();
    // The current virtual desktop changed (sectors drop selections and hide).
    void virtualDesktopChanged();
private:
    void changed(const QString &id={});
    void saveSoon();
    void rebuildSurfaces();
    QString effectiveScreen(const Fences::Fence &fence) const;
    QMargins clearance(QScreen *screen) const;
    QRect displayGeometry(const Fences::Fence &fence) const;
    void observePanels();
    void syncDesktopHiding();
    QString desktopEntryFor(const QString &url) const;
    void adoptDesktopEntries();
    QString folderRoot(const Fences::Fence &f) const;    // local path, empty if not a folder fence
    QString folderCurrent(const Fences::Fence &f) const; // browsed path inside the root
    QVariantList folderEntries(const QString &path) const;
    void watchFolders();
    bool acceptsSorting(const QString &fenceId) const;
    bool sortEntry(const QString &path);       // true if a rule placed it
    void scanDesktop();                        // new desktop entries -> rules
    QSet<QString> m_desktopKnown;
    QFileSystemWatcher m_desktopWatch;
    QTimer m_desktopScan;
    QString m_setupKey;
    bool m_quickHidden=false;
    QTimer m_setupTimer;
    QPointer<QDialog> m_rulesDialog, m_layoutsDialog;
    QHash<QString,QString> m_browse; // fence id -> browsed local path (not saved)
    QFileSystemWatcher m_folderWatch;
    QTimer m_folderRefresh;
    std::function<void(const QUrl &)> m_opener;
    void readDesktopConfig();
    QString m_desktopConfigPath;
    QByteArray m_desktopConfig;
    void setDrawing(bool on);
    bool m_drawing=false;
    void pollPlasmaEditMode();
    bool m_plasmaEditMode=false;
    QTimer m_editModePoll; // runs only while KWin shows the desktop (edit mode does)
    std::unique_ptr<Fences::HiddenList> m_hiding;
    QStringList m_hidingApplied;
    bool m_hidingReleased=false;
    Fences::FenceDocument m_doc;
    Fences::FenceStore m_store;
    QTimer m_saveTimer;
    QTimer m_refreshTimer;
    QString m_error;
    QString m_desktopDirectory;
    bool isDesktopItem(const QString &url) const;
    bool validDragToken(const QString &token) const;
    QString m_dragToken, m_dragFence, m_dragUrl;
    QDeadlineTimer m_dragExpiry;
    bool m_itemDragActive=false, m_dragConsumed=false, m_deferredChange=false;
    QHash<QString,QQuickView*> m_surfaces;
    QList<QRect> m_panels;
    QPointer<QDialog> m_settingsDialog;
    QHash<QString,QPointer<QDialog>> m_fenceDialogs;
    QHash<QString,QPointer<QMenu>> m_fenceMenus;
    bool m_surfacesEnabled=false;
    bool m_blocked=false;
};