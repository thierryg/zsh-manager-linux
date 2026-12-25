/// @file ShellProbe.h
/// Reads the effective state of an interactive shell.
#pragma once

#include "core/AppPaths.h"
#include "core/ProcessRunner.h"

#include <memory>

namespace zshmgr {

/// State of a shell after it has read the whole configuration.
struct ShellState
{
    QString version;
    QString theme;
    QString omzDirectory;
    QString customDirectory;
    QString historyFile;
    int historySize{0};
    int savedHistory{0};
    QStringList plugins{};
    QStringList path{};
    QStringList modules{};
    QMap<QString, bool> options{};    ///< Normalized names.
    QMap<QString, QString> aliases{}; ///< Regular aliases.
    QMap<QString, QString> globalAliases{};
    QMap<QString, QString> suffixAliases{};
    int functionCount{0};
    int startupMilliseconds{0};
    QString messages{}; ///< Text written to the standard error during the startup.
};

/// Starts one interactive shell, exactly like a new terminal, and reports its
/// state. This is the only way to know values that the configuration computes.
/// The variable ZSH_MANAGER_PROBE is set to 1 for scripts that want to know.
class ShellProbe
{
public:
    ShellProbe(std::shared_ptr<const IProcessRunner> runner, AppPaths paths)
        : m_runner(std::move(runner)), m_paths(std::move(paths))
    {
    }

    [[nodiscard]] Result<ShellState> run() const;

    /// Decodes the output of the probe script.
    [[nodiscard]] static Result<ShellState> parse(const QByteArray& output);

private:
    std::shared_ptr<const IProcessRunner> m_runner;
    AppPaths m_paths;
};

} // namespace zshmgr
