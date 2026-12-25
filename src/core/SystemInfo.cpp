#include "core/SystemInfo.h"

#include <QFile>
#include <QMap>
#include <QProcess>

namespace zshmgr {

SystemInfo SystemInfo::detect()
{
    QFile file(QStringLiteral("/etc/os-release"));
    SystemInfo info = fromOsRelease(
        file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString());
    info.desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").section(QLatin1Char(':'), -1);
    info.session = qEnvironmentVariable("XDG_SESSION_TYPE");
    return info;
}

SystemInfo SystemInfo::fromOsRelease(const QString& content)
{
    QMap<QString, QString> values;
    for (const auto& line : content.split(QLatin1Char('\n'))) {
        const auto equals = line.indexOf(QLatin1Char('='));
        if (equals <= 0) {
            continue;
        }
        QString value = line.mid(equals + 1).trimmed();
        if (value.size() >= 2 && (value.startsWith(QLatin1Char('"')) ||
                                  value.startsWith(QLatin1Char('\'')))) {
            value = value.mid(1, value.size() - 2);
        }
        values.insert(line.left(equals).trimmed(), value);
    }

    static const QMap<QString, PackageManager> families{
        {QStringLiteral("debian"), PackageManager::Apt},
        {QStringLiteral("ubuntu"), PackageManager::Apt},
        {QStringLiteral("fedora"), PackageManager::Dnf},
        {QStringLiteral("rhel"), PackageManager::Dnf},
        {QStringLiteral("centos"), PackageManager::Dnf},
        {QStringLiteral("arch"), PackageManager::Pacman},
        {QStringLiteral("suse"), PackageManager::Zypper},
        {QStringLiteral("opensuse"), PackageManager::Zypper},
        {QStringLiteral("gentoo"), PackageManager::Portage},
        {QStringLiteral("alpine"), PackageManager::Apk},
    };
    SystemInfo info;
    info.distribution = values.value(QStringLiteral("PRETTY_NAME"), QStringLiteral("Linux"));
    const QStringList identifiers =
        (values.value(QStringLiteral("ID")) + QLatin1Char(' ') +
         values.value(QStringLiteral("ID_LIKE")))
            .split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const auto& id : identifiers) {
        if (families.contains(id)) {
            info.packageManager = families.value(id);
            break;
        }
    }
    return info;
}

QString SystemInfo::packageFor(const QString& program) const
{
    // Programs whose package has another name on some distributions.
    struct Entry
    {
        const char* program;
        const char* apt;
        const char* dnf;
        const char* pacman;
        const char* zypper;
        const char* portage;
        const char* apk;
    };
    static constexpr Entry entries[] = {
        {"pygmentize", "python3-pygments", "python3-pygments", "python-pygments", "python3-Pygments",
         "dev-python/pygments", "py3-pygments"},
        {"batcat", "bat", "bat", "bat", "bat", "sys-apps/bat", "bat"},
        {"fdfind", "fd-find", "fd-find", "fd", "fd", "sys-apps/fd", "fd"},
        {"rg", "ripgrep", "ripgrep", "ripgrep", "ripgrep", "sys-apps/ripgrep", "ripgrep"},
        {"python3", "python3", "python3", "python", "python3", "dev-lang/python", "python3"},
        {"pip", "python3-pip", "python3-pip", "python-pip", "python3-pip", "dev-python/pip", "py3-pip"},
        {"node", "nodejs", "nodejs", "nodejs", "nodejs", "net-libs/nodejs", "nodejs"},
        {"docker", "docker.io", "moby-engine", "docker", "docker", "app-containers/docker", "docker"},
        {"ag", "silversearcher-ag", "the_silver_searcher", "the_silver_searcher",
         "the_silver_searcher", "sys-apps/the_silver_searcher", "the_silver_searcher"},
        {"fzf", "fzf", "fzf", "fzf", "fzf", "app-shells/fzf", "fzf"},
        {"zoxide", "zoxide", "zoxide", "zoxide", "zoxide", "app-shells/zoxide", "zoxide"},
        {"tmux", "tmux", "tmux", "tmux", "tmux", "app-misc/tmux", "tmux"},
        {"git", "git", "git", "git", "git", "dev-vcs/git", "git"},
    };
    for (const auto& entry : entries) {
        if (program != QLatin1String(entry.program)) {
            continue;
        }
        switch (packageManager) {
        case PackageManager::Apt: return QString::fromLatin1(entry.apt);
        case PackageManager::Dnf: return QString::fromLatin1(entry.dnf);
        case PackageManager::Pacman: return QString::fromLatin1(entry.pacman);
        case PackageManager::Zypper: return QString::fromLatin1(entry.zypper);
        case PackageManager::Portage: return QString::fromLatin1(entry.portage);
        case PackageManager::Apk: return QString::fromLatin1(entry.apk);
        case PackageManager::Unknown: break;
        }
    }
    // Portage needs a category, which cannot be guessed.
    return packageManager == PackageManager::Portage ? QString() : program;
}

QStringList SystemInfo::installCommand(const QStringList& packages) const
{
    if (packages.isEmpty()) {
        return {};
    }
    QStringList command{QStringLiteral("sudo")};
    switch (packageManager) {
    case PackageManager::Apt:
        command += {QStringLiteral("apt-get"), QStringLiteral("install")};
        break;
    case PackageManager::Dnf:
        command += {QStringLiteral("dnf"), QStringLiteral("install")};
        break;
    case PackageManager::Pacman:
        command += {QStringLiteral("pacman"), QStringLiteral("-S"), QStringLiteral("--needed")};
        break;
    case PackageManager::Zypper:
        command += {QStringLiteral("zypper"), QStringLiteral("install")};
        break;
    case PackageManager::Portage:
        command += {QStringLiteral("emerge"), QStringLiteral("--ask"),
                    QStringLiteral("--noreplace")};
        break;
    case PackageManager::Apk:
        command += {QStringLiteral("apk"), QStringLiteral("add")};
        break;
    case PackageManager::Unknown:
        return {};
    }
    return command + packages;
}

Result<QStringList> TerminalLauncher::commandLine(const QStringList& command) const
{
    if (command.isEmpty()) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("No command was given."));
    }
    // The command is passed as positional parameters, never as shell text.
    const QStringList wrapped =
        QStringList{QStringLiteral("sh"), QStringLiteral("-c"),
                    QStringLiteral("\"$@\"; code=$?; printf '\\nExit code: %s. Press Enter to "
                                   "close.' \"$code\"; read -r _"),
                    QStringLiteral("zsh-manager")} +
        command;

    struct Terminal
    {
        const char* program;
        const char* separator;
    };
    static constexpr Terminal terminals[] = {
        {"gnome-terminal", "--"}, {"kgx", "--"},        {"ptyxis", "--"},
        {"konsole", "-e"},        {"xfce4-terminal", "-x"}, {"mate-terminal", "-x"},
        {"alacritty", "-e"},  {"kitty", "--"},
        {"foot", "--"},           {"xterm", "-e"},      {"x-terminal-emulator", "-e"},
    };
    for (const auto& terminal : terminals) {
        const QString program = m_runner.findExecutable(QString::fromLatin1(terminal.program));
        if (!program.isEmpty()) {
            return QStringList{program, QString::fromLatin1(terminal.separator)} + wrapped;
        }
    }
    return fail(ErrorCode::NotFound, QStringLiteral("No terminal emulator was found."),
                QStringLiteral("Run this command yourself:\n%1")
                    .arg(command.join(QLatin1Char(' '))));
}

Status TerminalLauncher::launch(const QStringList& command) const
{
    auto line = commandLine(command);
    if (!line) {
        return std::unexpected(line.error());
    }
    const QString program = line->takeFirst();
    if (!QProcess::startDetached(program, *line)) {
        return fail(ErrorCode::Process, QStringLiteral("Cannot start %1.").arg(program));
    }
    return {};
}

} // namespace zshmgr
