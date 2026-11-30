#include "controller.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QTimer>
#include <QMessageBox>
#include <QAction>
#include <KGlobalAccel>
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("sector");app.setOrganizationName("Sector");
    app.setDesktopFileName("io.github.kal_thor.sector");app.setQuitOnLastWindowClosed(false);
    QCommandLineParser args;args.addHelpOption();
    args.addOption({"settings","Open settings"});args.addOption({"new","Create a fence"});
    args.addOption({"fences-file","Fence data file (for isolated tests)","path"});
    args.addOption({"no-observer","Do not load the KWin panel observer (isolated tests)"});
    args.addOption({"no-hide-list","Do not hide fenced icons through ~/Desktop/.hidden (Sector desktop tests)"});
    args.addOption({"release-desktop","Show every fenced icon on the desktop again and stop the helper (fences are kept)"});
    args.addOption({"draw","Draw a new fence (drag a box on the desktop)"});
    args.addOption({"no-shortcut","Do not register the global \"draw a new fence\" shortcut (tests)"});
    args.process(app);
    auto bus=QDBusConnection::sessionBus();
    QString path=args.value("fences-file");
    if(path.isEmpty())path=QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/sector/config.json";
    const QString stateDirectory=QFileInfo(path).absolutePath();
    if(!bus.registerService("io.github.kal_thor.sector")) {
        QDBusInterface remote("io.github.kal_thor.sector","/Fences","io.github.kal_thor.sector",bus);
        if(!remote.isValid())return 2;
        if(args.isSet("release-desktop")){
            const QDBusReply<bool> released=remote.call("ReleaseDesktop");
            remote.call("Quit");return released.isValid()&&released.value()?0:5;
        }
        remote.call(args.isSet("draw")?"DrawFence":args.isSet("new")?"CreateFence":"ShowSettings");return 0;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    if(args.isSet("release-desktop")){
        // Helper not running: remove only the helper's own lines.
        Fences::HiddenList hiding(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),stateDirectory+"/desktop-hidden.json");
        QString error;if(hiding.release(&error))return 0;
        qWarning().noquote()<<error;return 5;
    }
    QLockFile lock(path+".lock");if(!lock.tryLock(0))return 3;
    Controller controller(path);
    if(!bus.registerObject("/Fences",&controller,QDBusConnection::ExportScriptableSlots|QDBusConnection::ExportScriptableSignals))return 4;
    if(args.isSet("no-observer"))qputenv("PLASMA_FENCES_NO_OBSERVER","1");
    if(!args.isSet("no-hide-list"))controller.enableDesktopHiding(stateDirectory);
    controller.startSurfaces();
    if(controller.rowCount()==0||args.isSet("new"))controller.CreateFence();
    if(args.isSet("settings"))QTimer::singleShot(0,&controller,&Controller::ShowSettings);
    if(args.isSet("draw"))QTimer::singleShot(0,&controller,&Controller::DrawFence);
    // Meta+Shift+N by default; changeable in System Settings > Shortcuts.
    QAction draw("Draw a new fence");
    draw.setObjectName("draw-fence");
    draw.setProperty("componentName","sector");
    draw.setProperty("componentDisplayName","Sector");
    QObject::connect(&draw,&QAction::triggered,&controller,[&]{controller.DrawFence();});
    if(!args.isSet("no-shortcut")){
        const QList<QKeySequence> keys{QKeySequence(Qt::META|Qt::SHIFT|Qt::Key_N)};
        KGlobalAccel::self()->setDefaultShortcut(&draw,keys);
        KGlobalAccel::self()->setShortcut(&draw,keys); // keeps a user's own choice
    }
    // Meta+Shift+D hides or shows every sector (quick-hide).
    QAction quick("Hide or show all sectors");
    quick.setObjectName("toggle-sectors");
    quick.setProperty("componentName","sector");
    quick.setProperty("componentDisplayName","Sector");
    QObject::connect(&quick,&QAction::triggered,&controller,[&]{controller.ToggleQuickHide();});
    if(!args.isSet("no-shortcut")){
        const QList<QKeySequence> keys{QKeySequence(Qt::META|Qt::SHIFT|Qt::Key_D)};
        KGlobalAccel::self()->setDefaultShortcut(&quick,keys);
        KGlobalAccel::self()->setShortcut(&quick,keys);
    }
    QObject::connect(&app,&QCoreApplication::aboutToQuit,&controller,[&]{controller.flush();});
    return app.exec();
}
