/// @file Plugins.h
/// Oh My Zsh plugins and external additions.
#pragma once

#include "core/AppPaths.h"
#include "core/ProcessRunner.h"
#include "core/ShellProbe.h"
#include "core/ZshrcDocument.h"

#include <memory>
#include <optional>

namespace zshmgr {

struct PluginInfo
{
    QString name;
    QString directory;
    QString description;
    QStringList requiredPrograms{}; ///< The plugin does nothing without them.
    bool custom{false};
};

/// Finds the plugins and reads their documentation.
class PluginRepository
{
public:
    explicit PluginRepository(AppPaths paths) : m_paths(std::move(paths)) {}

    [[nodiscard]] QList<PluginInfo> list() const;
    [[nodiscard]] QString readme(const PluginInfo& plugin) const;

    /// Aliases defined by a plugin, including the conditional ones.
    [[nodiscard]] QList<AliasInfo> aliases(const PluginInfo& plugin) const;

    /// First sentence of a README, without Markdown markup.
    [[nodiscard]] static QString summary(const QString& readme);

    /// Programs that a plugin tests before it stops, for example:
    /// (( $+commands[fzf] )) || return
    [[nodiscard]] static QStringList programsTestedBy(const QString& source);

private:
    AppPaths m_paths;
};

/// Combines the file with the last known shell to tell which plugins are active.
///
/// Many configurations compute the list of plugins. The names in the file are
/// then incomplete, and only a running shell knows the result.
[[nodiscard]] QStringList enabledPlugins(const ZshrcDocument& stored, const ZshrcDocument& working,
                                         const std::optional<ShellState>& shell);

/// Plugin or theme that is not distributed with Oh My Zsh.
struct Addon
{
    enum class Type { Plugin, Theme };

    QString name;
    Type type{Type::Plugin};
    QString url;
    QString description;
    QString activation{}; ///< Value of ZSH_THEME, for a theme.
};

/// Installs additions with Git in the custom directory.
class AddonManager
{
public:
    AddonManager(std::shared_ptr<const IProcessRunner> runner, AppPaths paths)
        : m_runner(std::move(runner)), m_paths(std::move(paths))
    {
    }

    [[nodiscard]] static const QList<Addon>& catalog();

    /// Builds an addition from the address of a Git repository.
    [[nodiscard]] static Result<Addon> fromUrl(const QString& url, Addon::Type type);

    [[nodiscard]] QString directoryOf(const Addon& addon) const;
    [[nodiscard]] bool isInstalled(const Addon& addon) const;
    Status install(const Addon& addon) const;
    Status update(const Addon& addon) const;
    /// Moves the directory to the trash.
    Status remove(const Addon& addon) const;

private:
    std::shared_ptr<const IProcessRunner> m_runner;
    AppPaths m_paths;
};

} // namespace zshmgr
