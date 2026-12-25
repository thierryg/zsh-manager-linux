#include "gui/pages/HistoryPage.h"

#include "core/SecretScanner.h"
#include "core/SettingsCatalog.h"
#include "gui/Async.h"
#include "gui/widgets/SettingRow.h"
#include "gui/widgets/Widgets.h"

#include <QLineEdit>
#include <QMessageBox>

namespace zshmgr {

HistoryPage::HistoryPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("history"), tr("History"),
           tr("The commands that zsh remembers, their time, and the rules for saving them."), parent)
{
    auto* card = new Card(tr("History file"));
    m_summary = textLabel(tr("Reading…"));
    m_details = mutedLabel({});
    card->body()->addWidget(m_summary);
    card->body()->addWidget(m_details);
    auto* actions = new QHBoxLayout;
    m_stamp = primaryButton(tr("Add missing times"));
    m_clean = new QPushButton(tr("Delete commands with secrets"));
    actions->addWidget(m_stamp);
    actions->addWidget(m_clean);
    actions->addStretch();
    card->body()->addLayout(actions);
    card->body()->addWidget(mutedLabel(tr(
        "zsh did not record the real time of old commands. The time of the command before is used, so the "
        "order is kept. A backup is saved first. Close the other terminals: a shell that runs during the "
        "change can write its own copy of the history again.")));
    content()->addWidget(card);

    auto* settings = new Card(tr("Rules"));
    auto* rows = new QVBoxLayout;
    rows->setSpacing(0);
    settings->body()->addLayout(rows);
    m_rows = SettingRow::fill(rows, SettingsCatalog::inGroup(QStringLiteral("History")), context.session);
    for (auto* row : std::as_const(m_rows)) {
        connect(row, &SettingRow::helpRequested, this, &Page::helpKeyRequested);
    }
    content()->addWidget(settings);

    auto* top = new Card(tr("Most used commands"));
    m_top = makeTable({tr("Command"), tr("Uses")}, 200);
    m_top->setSelectionMode(QAbstractItemView::NoSelection);
    m_top->setColumnWidth(0, 260);
    top->body()->addWidget(m_top);
    content()->addWidget(top);

    auto* recent = new Card(tr("Search"), tr("The 500 most recent matches. Commands with a secret are hidden."));
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Part of a command"));
    m_search->setClearButtonEnabled(true);
    recent->body()->addWidget(m_search);
    m_commands = makeTable({tr("Time"), tr("Command")}, 300);
    m_commands->setColumnWidth(0, 170);
    recent->body()->addWidget(m_commands);
    content()->addWidget(recent);
    content()->addStretch();

    connect(m_stamp, &QPushButton::clicked, this,
            [this] { change(&HistoryFile::addTimestamps, tr("Commands that received a time: %1.")); });
    connect(m_clean, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Delete commands with secrets"),
                                  tr("Delete these commands from the history? The backup still contains them: "
                                     "delete it too in the Backups page, and change the secrets.")) == QMessageBox::Yes) {
            change(&HistoryFile::removeSecrets, tr("Commands deleted: %1."));
        }
    });
    connect(m_search, &QLineEdit::textChanged, this, &HistoryPage::display);
}

void HistoryPage::refresh()
{
    for (auto* row : std::as_const(m_rows)) {
        row->refresh();
    }
    load();
}

void HistoryPage::load()
{
    struct Report
    {
        QString error;
        QList<HistoryEntry> entries;
        HistoryStatistics statistics;
    };
    const auto generation = ++m_generation;
    runAsync(
        this,
        [history = file()] {
            const auto entries = history.read();
            return entries ? Report{{}, *entries, HistoryFile::statistics(*entries)}
                           : Report{entries.error().fullText(), {}, {}};
        },
        [this, generation](const Report& report) {
            if (generation != m_generation) {
                return;
            }
            m_entries = report.entries;
            const auto& statistics = report.statistics;
            const QLocale locale;
            const auto missing = statistics.total - statistics.stamped;
            m_summary->setText(!report.error.isEmpty() ? report.error
                                                       : tr("%1 commands in %2. Without a time: %3.")
                                                             .arg(locale.toString(statistics.total),
                                                                  m_context.paths.contract(m_context.paths.historyFile),
                                                                  locale.toString(missing)));
            m_details->setText((statistics.first.isValid()
                                    ? tr("From %1 to %2. ")
                                          .arg(locale.toString(statistics.first, QLocale::ShortFormat),
                                               locale.toString(statistics.last, QLocale::ShortFormat))
                                    : QString()) +
                               tr("Commands that seem to contain a secret: %1.").arg(statistics.withSecrets));
            m_stamp->setEnabled(missing > 0);
            m_clean->setEnabled(statistics.withSecrets > 0);
            m_top->setRowCount(static_cast<int>(statistics.topCommands.size()));
            for (int row = 0; row < statistics.topCommands.size(); ++row) {
                m_top->setItem(row, 0, makeCell(statistics.topCommands.at(row).first));
                m_top->setItem(row, 1, makeCell(locale.toString(statistics.topCommands.at(row).second)));
            }
            display();
        });
}

void HistoryPage::display()
{
    constexpr int kMaximum = 500;
    const QString text = m_search->text().trimmed();
    m_commands->setRowCount(0);
    for (auto it = m_entries.crbegin(); it != m_entries.crend() && m_commands->rowCount() < kMaximum; ++it) {
        const QString command = it->text();
        if (!command.contains(text, Qt::CaseInsensitive) || SecretScanner::containsSecret(command)) {
            continue;
        }
        const int row = m_commands->rowCount();
        m_commands->insertRow(row);
        m_commands->setItem(row, 0, makeCell(it->stamped ? QDateTime::fromSecsSinceEpoch(it->time).toString(
                                                               QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                                         : tr("unknown")));
        m_commands->setItem(row, 1, makeCell(command));
    }
}

void HistoryPage::change(Result<qsizetype> (HistoryFile::*operation)() const, const QString& message)
{
    m_stamp->setEnabled(false);
    m_clean->setEnabled(false);
    runAsync(
        this, [history = file(), operation] { return (history.*operation)(); },
        [this, message](const Result<qsizetype>& changed) {
            if (changed) {
                emit messageRequested(message.arg(*changed));
            } else {
                showError(this, changed.error());
            }
            load();
        });
}

} // namespace zshmgr
