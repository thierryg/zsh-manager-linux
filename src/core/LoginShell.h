/// @file LoginShell.h
/// Default shell of the users of this computer.
#pragma once

#include "core/ProcessRunner.h"
#include "core/Result.h"

#include <QList>
#include <QMap>
#include <QString>

#include <memory>

namespace zshmgr {

/// Local account that a person can open.
struct UserAccount
{
    QString name{};
    QString fullName{};
    QString home{};
    QString shell{};
    uint uid{0};
    bool current{false};

    [[nodiscard]] bool isRoot() const { return uid == 0; }
    [[nodiscard]] bool usesZsh() const { return shell.endsWith(QLatin1String("/zsh")); }
};

/// System files read by LoginShellManager. Tests use copies.
struct AccountFiles
{
    QString passwd{QStringLiteral("/etc/passwd")};
    QString shells{QStringLiteral("/etc/shells")};
    QString loginDefinitions{QStringLiteral("/etc/login.defs")};
};

/// Reads and changes login shells.
///
/// Accounts are changed by usermod or chsh, never by editing /etc/passwd. The
/// administrator password is requested by pkexec or sudo, once for all the
/// selected accounts. The replaced shells are remembered, for restore().
class LoginShellManager
{
public:
    /// Program that gives administrator rights.
    enum class Elevation { Graphical, Terminal };

    LoginShellManager(std::shared_ptr<const IProcessRunner> runner, QString stateFile,
                      AccountFiles files = {});

    /// The current user, the other people, then root. System accounts and
    /// accounts without a usable shell are left out.
    [[nodiscard]] QList<UserAccount> accounts() const;

    /// The zsh listed in /etc/shells. Another zsh, for example one in a home
    /// directory, is refused: a login shell must exist for every user.
    [[nodiscard]] Result<QString> zshPath() const;

    /// Shells accepted as login shells.
    [[nodiscard]] QStringList validShells() const;

    /// Makes zsh the default shell of the accounts.
    Status enableZsh(const QStringList& users, Elevation elevation) const;

    /// Gives back the shells that enableZsh() replaced.
    Status restore(const QStringList& users, Elevation elevation) const;

    /// Accounts changed by enableZsh(), with their previous shell.
    [[nodiscard]] QMap<QString, QString> replacedShells() const;

    /// Command that performs a change; exposed for the --dry-run option.
    [[nodiscard]] Result<ProcessRequest> command(const QMap<QString, QString>& shells,
                                                 Elevation elevation) const;

private:
    Status change(const QMap<QString, QString>& shells, Elevation elevation) const;
    Status remember(const QMap<QString, QString>& shells) const;

    std::shared_ptr<const IProcessRunner> m_runner;
    QString m_stateFile;
    AccountFiles m_files;
};

} // namespace zshmgr
