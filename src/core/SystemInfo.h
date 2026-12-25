/// @file SystemInfo.h
/// Distribution, desktop environment and package manager detection.
#pragma once

#include "core/ProcessRunner.h"

namespace zshmgr {

/// Families that share a package manager and package names.
enum class PackageManager { Apt, Dnf, Pacman, Zypper, Portage, Apk, Unknown };

/// Facts about the running system.
struct SystemInfo
{
    QString distribution; ///< PRETTY_NAME of os-release.
    PackageManager packageManager{PackageManager::Unknown};
    QString desktop;      ///< For example "GNOME" or "KDE".
    QString session;      ///< "x11" or "wayland".

    [[nodiscard]] static SystemInfo detect();

    /// Builds the information from the content of /etc/os-release.
    [[nodiscard]] static SystemInfo fromOsRelease(const QString& content);

    /// Package that provides a program, for the programs that plugins often need.
    [[nodiscard]] QString packageFor(const QString& program) const;

    /// Command line that installs packages with administrator rights. Empty
    /// when the package manager is not known.
    [[nodiscard]] QStringList installCommand(const QStringList& packages) const;
};

/// Opens interactive commands in the terminal emulator of the desktop.
class TerminalLauncher
{
public:
    explicit TerminalLauncher(const IProcessRunner& runner) : m_runner(runner) {}

    /// Builds the terminal command line. The window stays open at the end.
    [[nodiscard]] Result<QStringList> commandLine(const QStringList& command) const;

    /// Starts the command in a new terminal window.
    [[nodiscard]] Status launch(const QStringList& command) const;

private:
    const IProcessRunner& m_runner;
};

} // namespace zshmgr
