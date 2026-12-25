#include "gui/Theme.h"

#include <QApplication>
#include <QStandardPaths>
#include <QThreadPool>

#include <gmock/gmock.h>

int main(int argc, char* argv[])
{
    for (const char* name : {"ZDOTDIR", "ZSH", "ZSH_CUSTOM", "XDG_CONFIG_HOME", "XDG_DATA_HOME"}) {
        qunsetenv(name);
    }
    QStandardPaths::setTestModeEnabled(true); // Private QSettings files.
    QApplication application(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("zsh-manager-linux-test"));
    QApplication::setApplicationName(QStringLiteral("test"));
    zshmgr::Theme::apply(application, zshmgr::ThemeMode::Light);
    testing::InitGoogleMock(&argc, argv);
    const int code = RUN_ALL_TESTS();
    QThreadPool::globalInstance()->waitForDone();
    return code;
}
