// A desktop mouse action ("Hide or show sectors") for System Settings > Desktop >
// Mouse Actions. Plasma triggers a single-action plugin on button press; this
// only asks the Sector helper to toggle quick-hide over D-Bus.
#include <Plasma/ContainmentActions>
#include <KPluginFactory>
#include <QAction>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QIcon>

class SectorQuickHide : public Plasma::ContainmentActions
{
    Q_OBJECT
public:
    SectorQuickHide(QObject *parent, const QVariantList &args)
        : Plasma::ContainmentActions(parent, args)
        , m_action(new QAction(QIcon::fromTheme(QStringLiteral("view-visible")), QStringLiteral("Hide or show sectors"), this))
    {
        connect(m_action, &QAction::triggered, this, [] {
            auto call = QDBusMessage::createMethodCall(QStringLiteral("io.github.kal_thor.sector"), QStringLiteral("/Fences"),
                                                       QStringLiteral("io.github.kal_thor.sector"), QStringLiteral("ToggleQuickHide"));
            call.setAutoStartService(false); // never start the helper from inside plasmashell
            QDBusConnection::sessionBus().asyncCall(call);
        });
    }
    QList<QAction *> contextualActions() override
    {
        return {m_action};
    }

private:
    QAction *const m_action;
};

K_PLUGIN_CLASS_WITH_JSON(SectorQuickHide, "sector-quickhide.json")

#include "quickhide.moc"
