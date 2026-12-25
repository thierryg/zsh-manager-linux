/// @file AppContext.h
/// Composition root: owns the services shared by the user interface.
#pragma once

#include "core/AppPaths.h"
#include "core/Autostart.h"
#include "core/ConfigSession.h"
#include "core/FileWatcher.h"
#include "core/HealthCheck.h"
#include "core/LoginShell.h"
#include "core/ShellProbe.h"
#include "core/SystemInfo.h"

#include <QObject>
#include <QTimer>

#include <optional>

namespace zshmgr {

/// Creates the services once and passes them to the pages (dependency injection).
class AppContext : public QObject
{
    Q_OBJECT

public:
    AppContext(std::shared_ptr<const IProcessRunner> runner, AppPaths paths,
               QObject* parent = nullptr, AccountFiles accounts = {});

    const std::shared_ptr<const IProcessRunner> runner;
    AppPaths paths; ///< Follows the ZSH, ZSH_CUSTOM and HISTFILE variables.
    const SystemInfo system;
    ConfigSession session;
    AutostartManager autostart;
    LoginShellManager loginShells;
    HealthChecker health;
    FileWatcher watcher;

    /// Loads ~/.zshrc.
    Status start();

    /// Starts a shell in the background to read the effective state. Runs again
    /// by itself when ~/.zshrc changes, once the first call was made.
    void probe();

    /// Last known state, or nothing before the first probe or after a failure.
    [[nodiscard]] const std::optional<ShellState>& shell() const { return m_shell; }
    [[nodiscard]] bool isProbing() const { return m_probing; }
    [[nodiscard]] const QString& probeError() const { return m_probeError; }

    /// Plugins that will be active with the pending changes.
    [[nodiscard]] QStringList plugins() const;

signals:
    void shellChanged();
    /// ~/.zshrc was modified by another program.
    void externalChange();
    void configurationError(const zshmgr::Error& error);

private:
    void onFileChanged();
    void updatePaths();

    std::optional<ShellState> m_shell;
    QString m_probeError;
    QTimer m_probeDelay;
    bool m_probing{false};
    bool m_probeAgain{false};
    bool m_probeEnabled{false};
};

} // namespace zshmgr
