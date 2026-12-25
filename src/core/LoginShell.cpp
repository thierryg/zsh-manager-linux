#include "core/LoginShell.h"

#include "core/FileStore.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <unistd.h>

namespace zshmgr {
namespace {

QStringList readLines(const QString& path)
{
    const auto content = readFile(path);
    return content ? QString::fromUtf8(*content).split(QLatin1Char('\n'), Qt::SkipEmptyParts)
                   : QStringList{};
}

/// Changes each "user shell" pair received as arguments. The names are never
/// part of the program text, so they cannot be interpreted as code.
constexpr auto kChangeScript = R"(PATH=/usr/sbin:/usr/bin:/sbin:/bin
status=0
while [ $# -ge 2 ]; do
    if command -v usermod >/dev/null 2>&1; then
        usermod -s "$2" "$1" || status=1
    else
        chsh -s "$2" "$1" || status=1
    fi
    shift 2
done
exit $status)";

} // namespace

LoginShellManager::LoginShellManager(std::shared_ptr<const IProcessRunner> runner, QString stateFile,
                                     AccountFiles files)
    : m_runner(std::move(runner)), m_stateFile(std::move(stateFile)), m_files(std::move(files))
{
}

QStringList LoginShellManager::validShells() const
{
    QStringList shells;
    for (const auto& line : readLines(m_files.shells)) {
        const QString shell = line.trimmed();
        if (shell.startsWith(QLatin1Char('/')) && QFileInfo(shell).isExecutable()) {
            shells.append(shell);
        }
    }
    return shells;
}

QList<UserAccount> LoginShellManager::accounts() const
{
    uint minimum = 1000;
    uint maximum = 60000;
    for (const auto& line : readLines(m_files.loginDefinitions)) {
        const auto words = line.simplified().split(QLatin1Char(' '));
        if (words.size() >= 2 && words.first() == QLatin1String("UID_MIN")) {
            minimum = words.at(1).toUInt();
        } else if (words.size() >= 2 && words.first() == QLatin1String("UID_MAX")) {
            maximum = words.at(1).toUInt();
        }
    }
    QList<UserAccount> accounts;
    for (const auto& line : readLines(m_files.passwd)) {
        const auto fields = line.split(QLatin1Char(':'));
        if (fields.size() != 7) {
            continue;
        }
        bool valid = false;
        UserAccount account{fields.at(0), fields.at(4).section(QLatin1Char(','), 0, 0), fields.at(5),
                            fields.at(6), fields.at(2).toUInt(&valid)};
        const bool person = account.uid == 0 || (account.uid >= minimum && account.uid <= maximum);
        const QString program = account.shell.section(QLatin1Char('/'), -1);
        const bool locked = program == QLatin1String("nologin") || program == QLatin1String("false") ||
                            program == QLatin1String("sync");
        account.current = account.uid == ::getuid();
        if (valid && !locked && (person || account.current)) {
            accounts.append(account);
        }
    }
    std::stable_sort(accounts.begin(), accounts.end(), [](const auto& a, const auto& b) {
        const auto rank = [](const UserAccount& account) {
            return account.current ? 0 : account.isRoot() ? 2 : 1;
        };
        return rank(a) < rank(b);
    });
    return accounts;
}

Result<QString> LoginShellManager::zshPath() const
{
    for (const auto& shell : validShells()) {
        if (shell.endsWith(QLatin1String("/zsh"))) {
            return shell;
        }
    }
    return fail(ErrorCode::NotFound, QStringLiteral("No zsh is registered in /etc/shells."),
                QStringLiteral("Install the zsh package of your distribution."));
}

Result<ProcessRequest> LoginShellManager::command(const QMap<QString, QString>& shells,
                                                  Elevation elevation) const
{
    if (shells.isEmpty()) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("No account is selected."));
    }
    const auto known = accounts();
    const auto valid = validShells();
    QStringList arguments{QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                          QString::fromLatin1(kChangeScript), QStringLiteral("zsh-manager")};
    for (auto it = shells.cbegin(); it != shells.cend(); ++it) {
        const bool exists = std::any_of(known.cbegin(), known.cend(), [&](const auto& account) {
            return account.name == it.key();
        });
        if (!exists || it.key().startsWith(QLatin1Char('-'))) {
            return fail(ErrorCode::InvalidArgument,
                        QStringLiteral("\"%1\" is not a local user account.").arg(it.key()));
        }
        if (!valid.contains(it.value())) {
            return fail(ErrorCode::InvalidArgument,
                        QStringLiteral("%1 is not a valid login shell.").arg(it.value()));
        }
        arguments << it.key() << it.value();
    }
    QString program = arguments.takeFirst();
    if (::geteuid() != 0) {
        const QString wrapper = elevation == Elevation::Graphical ? QStringLiteral("pkexec")
                                                                  : QStringLiteral("sudo");
        if (m_runner->findExecutable(wrapper).isEmpty()) {
            QStringList manual;
            for (auto it = shells.cbegin(); it != shells.cend(); ++it) {
                manual.append(QStringLiteral("chsh -s %1 %2").arg(it.value(), it.key()));
            }
            return fail(ErrorCode::NotFound, QStringLiteral("%1 is not installed.").arg(wrapper),
                        QStringLiteral("Run as root:\n%1").arg(manual.join(QLatin1Char('\n'))));
        }
        arguments.prepend(program);
        program = wrapper;
    }
    // The time includes the entry of the password.
    return ProcessRequest{.program = program, .arguments = arguments, .timeout = std::chrono::minutes{3}};
}

Status LoginShellManager::change(const QMap<QString, QString>& shells, Elevation elevation) const
{
    const auto request = command(shells, elevation);
    if (!request) {
        return std::unexpected(request.error());
    }
    const auto output = m_runner->run(*request);
    if (!output) {
        return std::unexpected(output.error());
    }
    // pkexec returns 126 when the dialog is closed.
    if (elevation == Elevation::Graphical && output->exitCode == 126) {
        return fail(ErrorCode::Process, QStringLiteral("The authentication was cancelled."));
    }
    if (!output->succeeded()) {
        return fail(ErrorCode::Process, QStringLiteral("The default shell could not be changed."),
                    output->errorText());
    }
    return {};
}

Status LoginShellManager::enableZsh(const QStringList& users, Elevation elevation) const
{
    const auto zsh = zshPath();
    if (!zsh) {
        return std::unexpected(zsh.error());
    }
    // A shell that cannot start would lock the users out.
    if (const auto test = runChecked(*m_runner, {.program = *zsh, .arguments = {QStringLiteral("-fc"),
                                                                                QStringLiteral("exit 0")}});
        !test) {
        return std::unexpected(test.error());
    }
    QMap<QString, QString> shells;
    auto replaced = replacedShells();
    const auto known = accounts();
    for (const auto& user : users) {
        const auto account = std::find_if(known.cbegin(), known.cend(),
                                          [&](const auto& item) { return item.name == user; });
        if (account != known.cend() && account->usesZsh()) {
            continue;
        }
        shells.insert(user, *zsh);
        if (account != known.cend()) {
            replaced.insert(user, account->shell);
        }
    }
    if (shells.isEmpty()) {
        return {};
    }
    if (auto status = change(shells, elevation); !status) {
        return status;
    }
    return remember(replaced);
}

Status LoginShellManager::restore(const QStringList& users, Elevation elevation) const
{
    auto replaced = replacedShells();
    QMap<QString, QString> shells;
    for (const auto& user : users) {
        if (!replaced.contains(user)) {
            return fail(ErrorCode::NotFound,
                        QStringLiteral("The previous shell of \"%1\" is not known.").arg(user));
        }
        shells.insert(user, replaced.take(user));
    }
    if (auto status = change(shells, elevation); !status) {
        return status;
    }
    return remember(replaced);
}

QMap<QString, QString> LoginShellManager::replacedShells() const
{
    QMap<QString, QString> shells;
    const auto content = readFile(m_stateFile);
    const auto object = QJsonDocument::fromJson(content.value_or(QByteArray())).object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        shells.insert(it.key(), it.value().toString());
    }
    return shells;
}

Status LoginShellManager::remember(const QMap<QString, QString>& shells) const
{
    QJsonObject object;
    for (auto it = shells.cbegin(); it != shells.cend(); ++it) {
        object.insert(it.key(), it.value());
    }
    return writeFile(m_stateFile, QJsonDocument(object).toJson());
}

} // namespace zshmgr
