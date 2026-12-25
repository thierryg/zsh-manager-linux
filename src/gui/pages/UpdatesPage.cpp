#include "gui/pages/UpdatesPage.h"

#include "core/SettingsCatalog.h"
#include "gui/Async.h"
#include "gui/widgets/SettingRow.h"
#include "gui/widgets/Widgets.h"

#include <QFontDatabase>
#include <QSpinBox>

namespace zshmgr {

UpdatesPage::UpdatesPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("updates"), tr("Updates"),
           tr("Choose how Oh My Zsh updates itself, or update it now."), parent)
{
    auto* card = new Card(tr("Oh My Zsh"));
    m_state = textLabel(tr("Reading…"));
    m_state->setObjectName(QStringLiteral("figure"));
    m_details = mutedLabel({});
    card->body()->addWidget(m_state);
    card->body()->addWidget(m_details);
    auto* actions = new QHBoxLayout;
    m_check = new QPushButton(tr("Search for updates"));
    m_update = primaryButton(tr("Update now"));
    m_install = primaryButton(tr("Install Oh My Zsh"));
    m_install->hide();
    m_cooldown = new QSpinBox;
    m_cooldown->setRange(0, 90);
    m_cooldown->setSuffix(tr(" days"));
    m_cooldown->setToolTip(tr("Skips the commits that are more recent, which gives the community time to find a bad change."));
    actions->addWidget(m_check);
    actions->addWidget(m_update);
    actions->addWidget(m_install);
    actions->addSpacing(12);
    auto* label = mutedLabel(tr("Wait before installing a commit:"));
    label->setWordWrap(false);
    actions->addWidget(label);
    actions->addWidget(m_cooldown);
    actions->addStretch();
    card->body()->addLayout(actions);
    content()->addWidget(card);

    auto* settings = new Card(tr("Automatic updates"));
    auto* rows = new QVBoxLayout;
    rows->setSpacing(0);
    settings->body()->addLayout(rows);
    m_rows = SettingRow::fill(rows, SettingsCatalog::inGroup(QStringLiteral("Updates")), context.session);
    for (auto* row : std::as_const(m_rows)) {
        connect(row, &SettingRow::helpRequested, this, &Page::helpKeyRequested);
    }
    content()->addWidget(settings);

    auto* changes = new Card(tr("Available changes"));
    m_commits = new QPlainTextEdit;
    m_commits->setReadOnly(true);
    m_commits->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_commits->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_commits->setMinimumHeight(240);
    m_commits->setPlaceholderText(tr("No change is waiting. Use \"Search for updates\" to look again."));
    changes->body()->addWidget(m_commits);
    content()->addWidget(changes);
    content()->addStretch();

    connect(m_check, &QPushButton::clicked, this, [this] {
        run(tr("Searching…"), [omz = manager()]() -> Result<QString> {
            if (auto status = omz.fetch(); !status) {
                return std::unexpected(status.error());
            }
            return tr("The list of updates is current.");
        });
    });
    connect(m_update, &QPushButton::clicked, this, [this] {
        run(tr("Updating…"), [omz = manager(), days = m_cooldown->value()]() -> Result<QString> {
            const auto output = omz.update(days);
            if (!output) {
                return std::unexpected(output.error());
            }
            return tr("Oh My Zsh was updated. Open terminals use it after: exec zsh");
        });
    });
    connect(m_install, &QPushButton::clicked, this, [this] {
        run(tr("Installing…"), [omz = manager()]() -> Result<QString> {
            if (auto status = omz.install(); !status) {
                return std::unexpected(status.error());
            }
            return tr("Oh My Zsh was installed.");
        });
    });
}

void UpdatesPage::refresh()
{
    for (auto* row : std::as_const(m_rows)) {
        row->refresh();
    }
    if (m_busy) {
        return;
    }
    runAsync(
        this, [omz = manager()] { return std::pair{omz.status(), omz.pendingCommits()}; },
        [this](const std::pair<OmzStatus, QStringList>& report) {
            if (!m_busy) {
                showStatus(report.first, report.second);
            }
        });
}

void UpdatesPage::showStatus(const OmzStatus& status, const QStringList& commits)
{
    const QLocale locale;
    m_state->setText(!status.installed    ? tr("Not installed")
                     : !status.repository ? tr("Managed by another tool")
                     : status.behind > 0  ? tr("Updates available: %1").arg(status.behind)
                                          : tr("Up to date"));
    QStringList details;
    if (status.repository) {
        details.append(tr("Version %1 of %2, branch %3.")
                           .arg(status.commit, locale.toString(status.commitDate.date(), QLocale::ShortFormat), status.branch));
        details.append(tr("Source: %1").arg(status.remote));
        details.append(status.lastCheck.isValid()
                           ? tr("Last automatic check: %1.").arg(locale.toString(status.lastCheck.date(), QLocale::ShortFormat))
                           : tr("Oh My Zsh has not checked by itself yet."));
        if (status.modified) {
            details.append(tr("Some of its files were changed locally."));
        }
    } else if (status.installed) {
        details.append(tr("%1 is not a Git repository: update it with the tool that installed it.")
                           .arg(m_context.paths.contract(m_context.paths.omzDirectory)));
    }
    m_details->setText(details.join(QLatin1Char('\n')));
    m_commits->setPlainText(commits.join(QLatin1Char('\n')));
    m_check->setEnabled(status.repository);
    m_update->setEnabled(status.repository);
    m_update->setVisible(status.installed);
    m_check->setVisible(status.installed);
    m_install->setVisible(!status.installed);
    m_install->setEnabled(true);
}

void UpdatesPage::run(const QString& progress, std::function<Result<QString>()> work)
{
    m_busy = true;
    m_state->setText(progress);
    for (auto* button : {m_check, m_update, m_install}) {
        button->setEnabled(false);
    }
    runAsync(this, std::move(work), [this](const Result<QString>& message) {
        m_busy = false;
        if (message) {
            emit messageRequested(*message);
            if (m_context.session.reload()) {
                m_context.probe(); // An installation can create ~/.zshrc.
            }
        } else {
            showError(this, message.error());
        }
        refresh();
    });
}

} // namespace zshmgr
