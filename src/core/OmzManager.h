/// @file OmzManager.h
/// Installation and update of Oh My Zsh.
#pragma once

#include "core/AppPaths.h"
#include "core/ProcessRunner.h"

#include <QDateTime>

#include <memory>

namespace zshmgr {

/// State of the local copy of Oh My Zsh.
struct OmzStatus
{
    bool installed{false};
    bool repository{false}; ///< False when a package or an archive provided the files.
    QString commit{};
    QString branch{};
    QString remote{};
    QDateTime commitDate{};
    QDateTime lastCheck{}; ///< Last check made by Oh My Zsh itself.
    int behind{0};         ///< Commits available since the last search for updates.
    bool modified{false};  ///< Files of Oh My Zsh were changed locally.

    [[nodiscard]] bool isOfficial() const;
};

class OmzManager
{
public:
    static constexpr auto kOfficialUrl = "https://github.com/ohmyzsh/ohmyzsh.git";

    OmzManager(std::shared_ptr<const IProcessRunner> runner, AppPaths paths)
        : m_runner(std::move(runner)), m_paths(std::move(paths))
    {
    }

    [[nodiscard]] OmzStatus status() const;

    /// Downloads the list of new commits without installing them.
    Status fetch() const;

    /// Titles of the commits that an update would install, most recent first.
    [[nodiscard]] QStringList pendingCommits(int limit = 50) const;

    /// Runs the updater of Oh My Zsh and returns its messages. Commits more
    /// recent than the cooldown are not installed.
    Result<QString> update(int cooldownDays = 0) const;

    /// Clones Oh My Zsh, and creates ~/.zshrc from its template if there is none.
    Status install() const;

private:
    [[nodiscard]] QString git(const QStringList& arguments) const;
    [[nodiscard]] QString upstream() const;

    std::shared_ptr<const IProcessRunner> m_runner;
    AppPaths m_paths;
};

} // namespace zshmgr
