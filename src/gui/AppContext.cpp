#include "gui/AppContext.h"

#include "core/Plugins.h"
#include "gui/Async.h"

namespace zshmgr {

using namespace std::chrono_literals;

AppContext::AppContext(std::shared_ptr<const IProcessRunner> processRunner, AppPaths appPaths,
                       QObject* parent, AccountFiles accounts)
    : QObject(parent), runner(std::move(processRunner)), paths(std::move(appPaths)),
      system(SystemInfo::detect()),
      session(paths.zshrc(), runner, BackupManager(paths.backupsDirectory())), autostart(paths),
      loginShells(runner, paths.dataDirectory + QStringLiteral("/login-shells.json"), std::move(accounts)),
      watcher(paths.zshrc())
{
    m_probeDelay.setSingleShot(true);
    m_probeDelay.setInterval(300ms);
    connect(&m_probeDelay, &QTimer::timeout, this, &AppContext::probe);
    connect(&watcher, &FileWatcher::fileChanged, this, &AppContext::onFileChanged);
    connect(&session, &ConfigSession::saved, this, [this] {
        updatePaths();
        if (m_probeEnabled) {
            m_probeDelay.start();
        }
    });
}

Status AppContext::start()
{
    const auto status = session.reload();
    updatePaths();
    return status;
}

void AppContext::updatePaths()
{
    paths.readFrom(session.stored());
}

void AppContext::onFileChanged()
{
    const QString before = session.stored().text();
    if (auto status = session.reload(); !status) {
        emit configurationError(status.error());
        return;
    }
    if (session.stored().text() == before) {
        return; // The notification of our own write.
    }
    updatePaths();
    emit externalChange();
    if (m_probeEnabled) {
        m_probeDelay.start();
    }
}

void AppContext::probe()
{
    m_probeEnabled = true;
    if (m_probing) {
        m_probeAgain = true; // The running shell may have read the old file.
        return;
    }
    m_probing = true;
    runAsync(
        this, [runner = runner, paths = paths] { return ShellProbe(runner, paths).run(); },
        [this](const Result<ShellState>& state) {
            m_probing = false;
            if (state) {
                m_shell = *state;
                m_probeError.clear();
                // The configuration can compute these locations.
                const auto adopt = [](QString& path, const QString& value) {
                    if (value.startsWith(QLatin1Char('/'))) {
                        path = value;
                    }
                };
                adopt(paths.omzDirectory, state->omzDirectory);
                adopt(paths.customDirectory, state->customDirectory);
                adopt(paths.historyFile, state->historyFile);
            } else {
                m_shell.reset();
                m_probeError = state.error().fullText();
            }
            emit shellChanged();
            if (std::exchange(m_probeAgain, false)) {
                probe();
            }
        });
}

QStringList AppContext::plugins() const
{
    return enabledPlugins(session.stored(), session.working(), m_shell);
}

} // namespace zshmgr
