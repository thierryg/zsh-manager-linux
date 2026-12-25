/// @file AppPaths.h
/// Locations of the files the application reads and writes.
#pragma once

#include <QString>

namespace zshmgr {

class ZshrcDocument;

/// Resolved file locations. Every service receives them explicitly, which keeps
/// the tests away from the real home directory.
struct AppPaths
{
    QString home;            ///< Home directory of the user.
    QString zdotdir;         ///< Directory of the startup files, usually the home directory.
    QString omzDirectory;    ///< Usually ~/.oh-my-zsh.
    QString customDirectory; ///< Usually ~/.oh-my-zsh/custom.
    QString cacheDirectory;  ///< Oh My Zsh cache, which holds the date of the last update.
    QString historyFile;     ///< Usually ~/.zsh_history.
    QString dataDirectory;   ///< Private data of this application (backups).
    QString configHome;      ///< Usually ~/.config.

    /// Resolves the locations from HOME, ZDOTDIR and the XDG variables.
    [[nodiscard]] static AppPaths fromEnvironment();

    /// Resolves the default locations under a given home directory.
    [[nodiscard]] static AppPaths forHome(const QString& home);

    /// Applies the ZSH, ZSH_CUSTOM and HISTFILE variables set in ~/.zshrc.
    void readFrom(const ZshrcDocument& document);

    [[nodiscard]] QString zshrc() const;
    [[nodiscard]] QString backupsDirectory() const;
    [[nodiscard]] QString autostartFile() const;

    /// Expands ~ and the variables whose value is known. The result still
    /// contains "$" when the path depends on something else.
    [[nodiscard]] QString expand(const QString& path) const;

    /// Replaces the home directory with "~" for display.
    [[nodiscard]] QString contract(const QString& path) const;

private:
    void setOmzDirectory(const QString& path);
};

} // namespace zshmgr
