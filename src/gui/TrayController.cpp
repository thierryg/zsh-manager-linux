#include "gui/TrayController.h"

#include "core/OmzManager.h"
#include "gui/Async.h"
#include "gui/MainWindow.h"

#include <QApplication>

namespace zshmgr {

using namespace std::chrono_literals;

TrayController::TrayController(AppContext& context, MainWindow& window, QObject* parent)
    : QObject(parent), m_context(context), m_window(window)
{
    const auto addPage = [this](const QString& text, const QString& page) {
        auto* action = m_menu.addAction(text);
        connect(action, &QAction::triggered, this, [this, page] {
            m_window.showPage(page);
            m_window.present();
        });
        return action;
    };
    addPage(tr("Open Zsh Manager"), QStringLiteral("overview"));
    m_menu.addSeparator();
    m_theme = addPage({}, QStringLiteral("themes"));
    m_updates = addPage({}, QStringLiteral("updates"));
    m_menu.addSeparator();
    addPage(tr("Plugins"), QStringLiteral("plugins"));
    addPage(tr("Modules"), QStringLiteral("modules"));
    addPage(tr("Aliases"), QStringLiteral("aliases"));
    addPage(tr("Settings"), QStringLiteral("settings"));
    addPage(tr("History"), QStringLiteral("history"));
    addPage(tr("Sanity check"), QStringLiteral("health"));
    m_menu.addSeparator();
    connect(m_menu.addAction(tr("About")), &QAction::triggered, this, [this] {
        m_window.present();
        m_window.openAbout();
    });
    connect(m_menu.addAction(tr("Quit")), &QAction::triggered, qApp, &QCoreApplication::quit);

    m_icon.setIcon(QApplication::windowIcon());
    m_icon.setContextMenu(&m_menu);
    connect(&m_icon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            m_window.present();
        }
    });
    connect(&m_icon, &QSystemTrayIcon::messageClicked, this, [this] { m_window.present(); });
    connect(&context, &AppContext::externalChange, this, [this] {
        updateState();
        // The new content is verified at once: a mistake breaks every new terminal.
        runAsync(
            this,
            [runner = m_context.runner, text = m_context.session.stored().text()] {
                return checkSyntax(*runner, text, QStringLiteral(".zshrc"));
            },
            [this](const Status& status) {
                notify(status ? tr("~/.zshrc was modified by another program.")
                              : tr("~/.zshrc was modified and contains an error: %1").arg(status.error().details));
            });
    });
    connect(&context.session, &ConfigSession::changed, this, &TrayController::updateState);
    connect(&context, &AppContext::shellChanged, this, &TrayController::updateState);
    connect(&m_updateTimer, &QTimer::timeout, this, &TrayController::checkUpdates);
    m_updateTimer.start(1h);
    updateState();
    checkUpdates();
}

/// Reads the local state only: the network is used when the user asks.
void TrayController::checkUpdates()
{
    runAsync(
        this, [omz = OmzManager(m_context.runner, m_context.paths)] { return omz.status().behind; },
        [this](int behind) {
            if (behind > m_behind) {
                notify(tr("Oh My Zsh: %1 changes are available.").arg(behind));
            }
            m_behind = behind;
            updateState();
        });
}

void TrayController::updateState()
{
    const auto variable = m_context.session.stored().variable(QStringLiteral("ZSH_THEME"));
    const QString theme = m_context.shell() ? m_context.shell()->theme : variable ? variable->value : QString();
    m_theme->setText(tr("Theme: %1").arg(theme.isEmpty() ? tr("none") : theme));
    m_updates->setText(m_behind == 0 ? tr("Oh My Zsh: up to date") : tr("Oh My Zsh: %1 changes available").arg(m_behind));
    m_icon.setToolTip(tr("Zsh Manager") + QLatin1Char('\n') + m_theme->text());
}

void TrayController::notify(const QString& text)
{
    if (m_icon.isVisible()) {
        m_icon.showMessage(tr("Zsh Manager"), text, QApplication::windowIcon(), 6000);
    }
}

} // namespace zshmgr
