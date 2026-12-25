/// @file StartupFiles.h
/// The text files that zsh and Oh My Zsh read.
#pragma once

#include "core/AppPaths.h"
#include "core/BackupManager.h"
#include "core/ProcessRunner.h"

#include <optional>

namespace zshmgr {

/// A file that the user can edit, whether it exists or not.
struct StartupFile
{
    QString path;
    QString name; ///< For display, for example .zshenv or custom/work.zsh.
    QString description;
    bool script{true}; ///< The syntax is verified before saving.
};

/// Lists and saves the startup files, with a verification and a backup.
class StartupFiles
{
public:
    StartupFiles(std::shared_ptr<const IProcessRunner> runner, AppPaths paths)
        : m_runner(std::move(runner)), m_paths(std::move(paths))
    {
    }

    /// Startup files in the order in which zsh reads them, then custom/*.zsh.
    [[nodiscard]] QList<StartupFile> list() const;

    /// File that corresponds to a backup, including the history.
    [[nodiscard]] std::optional<StartupFile> fileOf(const Backup& backup) const;

    /// Verifies and replaces a file. The previous content becomes a backup.
    Status save(const StartupFile& file, const QByteArray& content, const QString& reason) const;

    /// Describes a new script of the custom directory.
    [[nodiscard]] Result<StartupFile> newCustomFile(const QString& name) const;

private:
    std::shared_ptr<const IProcessRunner> m_runner;
    AppPaths m_paths;
};

} // namespace zshmgr
