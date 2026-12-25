/// @file main.cpp
/// Entry point of the graphical application.
#include "gui/AppContext.h"
#include "gui/MainWindow.h"
#include "gui/SingleInstance.h"
#include "gui/Theme.h"
#include "gui/TrayController.h"
#include "gui/widgets/Widgets.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QSettings>
#include <QThreadPool>
#include <QTimer>

#include <unistd.h>

using namespace zshmgr;

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("zsh-manager"));
    QApplication::setApplicationDisplayName(QStringLiteral("Zsh Manager"));
    QApplication::setOrganizationName(QStringLiteral("zsh-manager-linux"));
    QApplication::setApplicationVersion(QStringLiteral(ZSHMGR_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("zsh-manager"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/zsh-manager/icons/zsh-manager.svg")));
    QApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Graphical manager for the zsh configuration."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption tray(QStringLiteral("tray"),
                                  QStringLiteral("Start hidden, with an icon in the tray."));
    const QCommandLineOption page(QStringLiteral("page"),
                                  QStringLiteral("Open a page, for example themes or health."),
                                  QStringLiteral("name"));
    parser.addOptions({tray, page});
    parser.process(application);

    SingleInstance instance(QStringLiteral("zsh-manager-linux-%1").arg(::getuid()));
    if (!instance.acquire(!parser.isSet(tray))) {
        return 0;
    }

    Theme::apply(application, Theme::savedMode());
    AppContext context(std::make_shared<SystemProcessRunner>(), AppPaths::fromEnvironment());
    if (const auto status = context.start(); !status) {
        // The window still opens: backups can repair a damaged file.
        showError(nullptr, status.error());
    }

    MainWindow window(context);
    QObject::connect(&window, &MainWindow::themeChanged, &application,
                     [&application] { Theme::apply(application, Theme::savedMode()); });
    TrayController trayController(context, window);

    const auto updateTray = [&] {
        const bool available = QSystemTrayIcon::isSystemTrayAvailable();
        if (available) {
            trayController.show();
        }
        window.setHideOnClose(
            available && QSettings().value(QStringLiteral("closeToTray"), true).toBool());
        return available;
    };
    QObject::connect(&application, &QGuiApplication::applicationStateChanged, &application,
                     updateTray);
    QObject::connect(&instance, &SingleInstance::activationRequested, &window,
                     &MainWindow::present);

    if (parser.isSet(page)) {
        window.showPage(parser.value(page));
    }
    if (!parser.isSet(tray)) {
        updateTray();
        window.present();
    } else if (!updateTray()) {
        // At login the tray can appear after this program: wait, then fall back
        // to the window rather than running invisibly.
        auto* retry = new QTimer(&application);
        QObject::connect(retry, &QTimer::timeout, &application,
                         [&, retry, attempts = 0]() mutable {
                             if (updateTray()) {
                                 retry->deleteLater();
                             } else if (++attempts >= 30) {
                                 retry->deleteLater();
                                 window.showMinimized();
                             }
                         });
        retry->start(std::chrono::seconds{2});
    }

    const int code = QApplication::exec();
    QThreadPool::globalInstance()->waitForDone();
    return code;
}
