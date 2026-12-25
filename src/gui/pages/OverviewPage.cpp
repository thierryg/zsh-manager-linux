#include "gui/pages/OverviewPage.h"

#include "core/HistoryFile.h"
#include "core/OmzManager.h"
#include "core/Themes.h"
#include "gui/Async.h"
#include "gui/widgets/TerminalView.h"
#include "gui/widgets/Widgets.h"

#include <algorithm>

namespace zshmgr {

OverviewPage::OverviewPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("overview"), tr("Overview"),
           tr("The state of your zsh configuration."), parent)
{
    auto* promptCard = new Card(tr("Your prompt"));
    m_theme = mutedLabel({});
    promptCard->body()->addWidget(m_theme);
    m_prompt = new TerminalView;
    m_prompt->setCommand(QStringLiteral("ls"));
    promptCard->body()->addWidget(m_prompt);
    auto* change = new QPushButton(tr("Choose a theme"));
    connect(change, &QPushButton::clicked, this, [this] { emit pageRequested(QStringLiteral("themes")); });
    promptCard->body()->addWidget(change, 0, Qt::AlignLeft);
    content()->addWidget(promptCard);

    auto* grid = new ResponsiveGrid(250, this);
    const auto addCard = [&](const QString& title, QLabel*& main, QLabel*& detail,
                             const QString& action, const QString& page) {
        auto* card = new Card(title);
        main = textLabel(tr("…"));
        main->setObjectName(QStringLiteral("figure"));
        detail = mutedLabel({});
        card->body()->addWidget(main);
        card->body()->addWidget(detail);
        card->body()->addStretch();
        auto* button = new QPushButton(action);
        connect(button, &QPushButton::clicked, this, [this, page] { emit pageRequested(page); });
        card->body()->addWidget(button, 0, Qt::AlignLeft);
        grid->addWidget(card);
    };
    addCard(tr("Sanity check"), m_score, m_scoreDetail, tr("View findings"), QStringLiteral("health"));
    addCard(tr("Plugins"), m_plugins, m_pluginsDetail, tr("Manage plugins"), QStringLiteral("plugins"));
    addCard(tr("Startup time"), m_startup, m_startupDetail, tr("Manage modules"), QStringLiteral("modules"));
    addCard(tr("History"), m_history, m_historyDetail, tr("Manage history"), QStringLiteral("history"));
    addCard(tr("Oh My Zsh"), m_update, m_updateDetail, tr("Manage updates"), QStringLiteral("updates"));
    addCard(tr("Default shell"), m_login, m_loginDetail, tr("Change default shell"), QStringLiteral("shell"));
    content()->addWidget(grid);

    auto* details = new Card(tr("Configuration file"));
    m_file = textLabel({});
    m_file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_system = mutedLabel({});
    details->body()->addWidget(m_file);
    details->body()->addWidget(m_system);
    content()->addWidget(details);
    content()->addStretch();
}

void OverviewPage::refresh()
{
    const auto& document = m_context.session.working();
    const auto& shell = m_context.shell();

    const auto plugins = m_context.plugins();
    m_plugins->setText(QString::number(plugins.size()));
    m_pluginsDetail->setText(plugins.isEmpty() ? tr("No plugin is active.")
                                               : plugins.mid(0, 8).join(QStringLiteral(", ")) +
                                                     (plugins.size() > 8 ? tr(" and others") : QString()));
    if (shell) {
        m_startup->setText(tr("%1 ms").arg(shell->startupMilliseconds));
        m_startupDetail->setText(tr("Aliases: %1. Functions: %2. Modules: %3.")
                                     .arg(shell->aliases.size() + shell->globalAliases.size() +
                                          shell->suffixAliases.size())
                                     .arg(shell->functionCount)
                                     .arg(shell->modules.size()));
    } else {
        m_startup->setText(m_context.isProbing() ? tr("Measuring…") : tr("Unknown"));
        m_startupDetail->setText(m_context.probeError().left(300));
    }

    const auto accounts = m_context.loginShells.accounts();
    const auto current = std::find_if(accounts.cbegin(), accounts.cend(),
                                      [](const auto& account) { return account.current; });
    const bool known = current != accounts.cend();
    m_login->setText(!known ? tr("Unknown") : current->shell.section(QLatin1Char('/'), -1));
    m_loginDetail->setText(!known                ? tr("Your account is managed by the network.")
                           : current->usesZsh() ? tr("New terminals start zsh.")
                                                 : tr("New terminals do not start zsh."));

    m_file->setText(m_context.paths.contract(m_context.paths.zshrc()));
    m_system->setText(tr("%1 lines. zsh %2. %3, %4 (%5).")
                          .arg(document.text().count(QLatin1Char('\n')))
                          .arg(shell ? shell->version : tr("(version unknown)"),
                               m_context.system.distribution,
                               m_context.system.desktop.isEmpty() ? tr("unknown desktop")
                                                                  : m_context.system.desktop,
                               m_context.system.session.isEmpty() ? tr("no session")
                                                                  : m_context.system.session));
    updateTheme();
    updateHealth();
    updateHistory();
}

void OverviewPage::updateTheme()
{
    const auto variable = m_context.session.working().variable(QStringLiteral("ZSH_THEME"));
    const QString name = variable && variable->literal ? variable->value
                         : m_context.shell()           ? m_context.shell()->theme
                                                       : QString();
    m_theme->setText(name.isEmpty() ? tr("No theme is selected.") : tr("Theme: %1").arg(name));
    if (name == m_shownTheme) {
        return;
    }
    m_shownTheme = name;
    const auto theme = ThemeRepository(m_context.paths).find(name);
    if (!theme) {
        m_prompt->setMessage(tr("No preview is available."));
        return;
    }
    runAsync(
        this,
        [renderer = ThemeRenderer(m_context.runner, m_context.paths), theme = *theme] {
            return renderer.render(theme, PreviewScene::GitRepository);
        },
        [this, name](const Result<ThemePreview>& preview) {
            if (name != m_shownTheme) {
                return;
            }
            if (preview) {
                m_prompt->setPreview(*preview);
            } else {
                m_prompt->setMessage(preview.error().message);
            }
        });
}

void OverviewPage::updateHealth()
{
    struct Report
    {
        QList<Finding> findings;
        OmzStatus omz;
    };
    // Only the most recent run may update the card.
    const auto generation = ++m_generation;
    runAsync(
        this,
        [stored = m_context.session.stored(), paths = m_context.paths, runner = m_context.runner,
         shell = m_context.shell(), checker = m_context.health] {
            return Report{checker.run({stored, paths, *runner, shell}), OmzManager(runner, paths).status()};
        },
        [this, generation](const Report& report) {
            if (generation != m_generation) {
                return;
            }
            const auto count = [&](Severity severity) {
                return std::count_if(report.findings.cbegin(), report.findings.cend(),
                                     [=](const Finding& finding) { return finding.severity == severity; });
            };
            m_score->setText(tr("%1 / 100").arg(HealthChecker::score(report.findings)));
            m_scoreDetail->setText(tr("Errors: %1. Warnings: %2. Suggestions: %3.")
                                       .arg(count(Severity::Error))
                                       .arg(count(Severity::Warning))
                                       .arg(count(Severity::Info)));
            m_update->setText(!report.omz.installed   ? tr("Not installed")
                              : report.omz.behind > 0 ? tr("%1 new").arg(report.omz.behind)
                                                      : tr("Up to date"));
            m_updateDetail->setText(report.omz.commitDate.isValid()
                                        ? tr("Version of %1.").arg(QLocale().toString(report.omz.commitDate.date(), QLocale::ShortFormat))
                                        : QString());
        });
}

void OverviewPage::updateHistory()
{
    runAsync(
        this,
        [path = m_context.paths.historyFile, backups = m_context.session.backups()] {
            const auto entries = HistoryFile(path, backups).read();
            return entries ? HistoryFile::statistics(*entries) : HistoryStatistics{};
        },
        [this](const HistoryStatistics& statistics) {
            m_history->setText(QLocale().toString(statistics.total));
            m_historyDetail->setText(tr("Commands with a time: %1.").arg(QLocale().toString(statistics.stamped)));
        });
}

} // namespace zshmgr
