/// @file screenshots.cpp
/// Renders the documentation images with demonstration data. The real
/// configuration of the user is never read. The themes and the plugins come from
/// the copy of Oh My Zsh given as the second argument.
#include "core/Themes.h"
#include "gui/AppContext.h"
#include "gui/MainWindow.h"
#include "gui/Theme.h"
#include "gui/dialogs/Dialogs.h"
#include "gui/pages/OptionsPage.h"
#include "gui/pages/PluginsPage.h"
#include "gui/pages/ThemesPage.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>

#include <pwd.h>
#include <unistd.h>

using namespace zshmgr;

namespace {

/// Runs every program, and replaces the real names of the user and of the
/// computer in the prompts.
class DemoRunner final : public IProcessRunner
{
public:
    Result<ProcessOutput> run(const ProcessRequest& request) const override
    {
        auto output = m_system.run(request);
        if (output) {
            const auto* entry = ::getpwuid(::getuid());
            const QByteArray host = QSysInfo::machineHostName().toUtf8();
            if (entry && QByteArray(entry->pw_name).size() > 1) {
                output->standardOutput.replace(entry->pw_name, "alice");
            }
            if (host.size() > 1) {
                output->standardOutput.replace(host, "workstation");
                output->standardOutput.replace(host.split('.').first(), "workstation");
            }
        }
        return output;
    }
    QString findExecutable(const QString& name) const override { return m_system.findExecutable(name); }

private:
    SystemProcessRunner m_system;
};

void write(const QString& path, const QByteArray& content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(content);
    }
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
}

/// Lets the layouts, the background work and the deferred deletions finish.
void settle()
{
    for (int i = 0; i < 4; ++i) {
        QEventLoop loop;
        QTimer::singleShot(120, &loop, &QEventLoop::quit);
        loop.exec();
        QThreadPool::globalInstance()->waitForDone();
    }
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("PATH", "/usr/local/bin:/usr/bin:/bin");
    qputenv("USER", "alice");
    qputenv("LOGNAME", "alice");
    qunsetenv("ZDOTDIR");
    QStandardPaths::setTestModeEnabled(true);
    QApplication application(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("zsh-manager-linux-demo"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/zsh-manager/icons/zsh-manager.svg")));
    QApplication::setFont(QFont(QStringLiteral("Ubuntu"), 10));
    const QString output = application.arguments().value(1, QStringLiteral("docs/screenshots"));
    const QString source = application.arguments().value(2, QDir::homePath() + QStringLiteral("/.oh-my-zsh"));
    QDir().mkpath(output);
    const auto save = [&](QWidget& widget, const QString& name) {
        settle();
        const QString file = output + QLatin1Char('/') + name + QStringLiteral(".png");
        if (!widget.grab().save(file)) {
            qFatal("Cannot write %s", qPrintable(file));
        }
    };

    const QTemporaryDir directory(QStringLiteral("/tmp/alice-XXXXXX"));
    const auto paths = AppPaths::forHome(directory.path());
    qputenv("HOME", directory.path().toUtf8());
    // A link is enough: nothing is written there, and custom/ stays separate.
    if (!QFile::link(source, paths.omzDirectory)) {
        qFatal("Cannot use %s", qPrintable(source));
    }
    write(paths.zshrc(),
          "# Configuration of Alice\nexport ZSH=\"$HOME/.oh-my-zsh\"\nexport ZSH_CUSTOM=\"$HOME/.zsh-custom\"\n"
          "export ZSH_CACHE_DIR=\"$HOME/.cache/oh-my-zsh\"\nZSH_THEME=\"agnoster\"\nZSH_DISABLE_COMPFIX=true\n"
          "HIST_STAMPS=\"yyyy-mm-dd\"\nzstyle ':omz:update' mode reminder\n\n"
          "plugins=(\n  git\n  sudo\n  colored-man-pages\n  command-not-found\n  extract\n  fzf\n)\n\n"
          "source \"$ZSH/oh-my-zsh.sh\"\n\n# Aliases\nalias ll='ls -lh'\nalias la='ls -lAh'\n"
          "alias -g G='| grep'\nalias -s md=less\n\nsetopt AUTO_CD EXTENDED_GLOB\nexport EDITOR=vim\n"
          "bindkey '^[[1;5C' forward-word\nbindkey '^[[1;5D' backward-word\nhash -d logs=/var/log\n"
          "zmodload zsh/datetime\n");
    QByteArray history;
    const QList<QByteArray> commands{"git status", "git pull", "make test", "ls -lh", "vim README.md", "docker ps",
                                     "git commit", "cd src", "git push", "ssh web-01"};
    for (int i = 0; i < 640; ++i) {
        const QByteArray command = commands.at((i * 7 + i / 5) % commands.size());
        history += i < 120 ? command + '\n' : ": " + QByteArray::number(1790000000 + i * 5400) + ":0;" + command + '\n';
    }
    write(paths.historyFile, history);
    write(paths.home + QStringLiteral("/passwd"),
          "root:x:0:0:root:/root:/bin/bash\nalice:x:" + QByteArray::number(::getuid()) +
              ":1000:Alice Martin:/home/alice:/usr/bin/zsh\nbob:x:1001:1001:Bob Dupont:/home/bob:/bin/bash\n"
              "carol:x:1002:1002:Carol Nguyen:/home/carol:/bin/bash\n");

    Theme::apply(application, ThemeMode::Light);
    AppContext context(std::make_shared<DemoRunner>(), paths, nullptr,
                       AccountFiles{.passwd = paths.home + QStringLiteral("/passwd")});
    if (!context.start()) {
        qFatal("Cannot load the demonstration data");
    }
    // One saved change gives the Backups page something to show.
    static_cast<void>(context.session.stage(QStringLiteral("Option"), [](ZshrcDocument& document) -> Status {
        document.setOption(QStringLiteral("CORRECT"), true);
        document.setPathEntries({QStringLiteral("~/.local/bin")});
        return {};
    }));
    if (!context.session.apply()) {
        qFatal("Cannot save the demonstration data");
    }
    MainWindow window(context);
    window.resize(1180, 800);
    window.present();
    while (context.isProbing()) {
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
    }
    if (!context.shell()) {
        qFatal("%s", qPrintable(context.probeError()));
    }

    auto* themes = static_cast<ThemesPage*>(window.page(QStringLiteral("themes")));
    window.showPage(QStringLiteral("themes"));
    while (!themes->isComplete()) {
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
    }
    for (const auto& id : window.pageIds()) {
        window.showPage(id);
        if (id == QLatin1String("plugins")) {
            settle();
            static_cast<PluginsPage*>(window.page(id))->select(QStringLiteral("git"));
        }
        save(window, id);
    }

    window.showPage(QStringLiteral("settings"));
    static_cast<void>(context.session.stage(QStringLiteral("Theme: bira"), [](ZshrcDocument& document) {
        return document.setVariable(QStringLiteral("ZSH_THEME"), QStringLiteral("bira"), Placement::BeforeOmz);
    }));
    static_cast<void>(context.session.stage(QStringLiteral("Enable docker"), [](ZshrcDocument& document) {
        return document.enablePlugin(QStringLiteral("docker"));
    }));
    static_cast<void>(context.session.stage(QStringLiteral("Alias ports"), [](ZshrcDocument& document) {
        return document.setAlias(AliasKind::Regular, QStringLiteral("ports"), QStringLiteral("ss -tulpn"));
    }));
    window.toggleHelp();
    save(window, QStringLiteral("pending-and-help"));
    window.toggleHelp();
    {
        ReviewDialog review(context.session);
        review.show();
        save(review, QStringLiteral("review"));
    }
    context.session.discard();

    Theme::apply(application, ThemeMode::Dark);
    window.showPage(QStringLiteral("themes"));
    save(window, QStringLiteral("themes-dark"));
    window.showPage(QStringLiteral("overview"));
    save(window, QStringLiteral("overview-dark"));
    Theme::apply(application, ThemeMode::Light);
    window.resize(560, 800);
    save(window, QStringLiteral("overview-narrow"));
    {
        AboutDialog about;
        about.show();
        save(about, QStringLiteral("about"));
    }
    return 0;
}
