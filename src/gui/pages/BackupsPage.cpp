#include "gui/pages/BackupsPage.h"

#include "core/FileStore.h"
#include "core/StartupFiles.h"
#include "gui/widgets/Widgets.h"

#include <QMessageBox>

namespace zshmgr {

BackupsPage::BackupsPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("backups"), tr("Backups"),
           tr("Zsh Manager saves a copy of a file before each change. The last 30 copies of each file are kept."),
           parent)
{
    m_table = makeTable({tr("Date"), tr("File"), tr("Reason"), tr("Size")}, 240);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setColumnWidth(0, 180);
    m_table->setColumnWidth(1, 180);
    m_table->setColumnWidth(2, 200);
    content()->addWidget(m_table);
    auto* buttons = new QHBoxLayout;
    m_restore = primaryButton(tr("Restore this version"));
    m_delete = new QPushButton(tr("Delete"));
    buttons->addWidget(m_restore);
    buttons->addWidget(m_delete);
    buttons->addStretch();
    content()->addLayout(buttons);
    auto* card = new Card(tr("Effect of the restoration"));
    m_note = mutedLabel({});
    card->body()->addWidget(m_note);
    m_diff = new DiffView;
    m_diff->setMinimumHeight(300);
    card->body()->addWidget(m_diff, 1);
    content()->addWidget(card, 1);

    connect(m_table, &QTableWidget::itemSelectionChanged, this, &BackupsPage::compare);
    connect(m_restore, &QPushButton::clicked, this, &BackupsPage::restore);
    connect(m_delete, &QPushButton::clicked, this, [this] {
        const auto* backup = current();
        if (backup && QMessageBox::question(this, tr("Delete backup"), tr("Delete this backup permanently?")) == QMessageBox::Yes) {
            check(m_context.session.backups().remove(*backup));
            refresh();
        }
    });
}

void BackupsPage::refresh()
{
    const auto* selected = current();
    const QString path = selected ? selected->path : QString();
    m_backups = m_context.session.backups().list();
    const QLocale locale;
    m_table->setRowCount(static_cast<int>(m_backups.size()));
    int row = 0;
    for (int i = 0; i < m_backups.size(); ++i) {
        const auto& backup = m_backups.at(i);
        m_table->setItem(i, 0, makeCell(backup.created.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
        m_table->setItem(i, 1, makeCell(backup.file));
        m_table->setItem(i, 2, makeCell(backup.reason));
        m_table->setItem(i, 3, makeCell(locale.formattedDataSize(backup.size)));
        if (backup.path == path) {
            row = i;
        }
    }
    if (!m_backups.isEmpty()) {
        m_table->selectRow(row);
    }
    compare();
}

const Backup* BackupsPage::current() const
{
    const auto rows = m_table->selectionModel()->selectedRows();
    return rows.isEmpty() || rows.first().row() >= m_backups.size() ? nullptr : &m_backups.at(rows.first().row());
}

void BackupsPage::compare()
{
    const auto* backup = current();
    m_diff->clear();
    m_restore->setEnabled(false);
    m_delete->setEnabled(backup != nullptr);
    if (!backup) {
        m_note->setText(tr("No backup is selected."));
        return;
    }
    const auto file = StartupFiles(m_context.runner, m_context.paths).fileOf(*backup);
    if (!file) {
        m_note->setText(tr("The original file no longer exists. The copy is in %1.").arg(m_context.paths.contract(backup->path)));
        return;
    }
    const auto content = m_context.session.backups().read(*backup);
    const auto now = readFile(file->path);
    if (!content || !now) {
        m_note->setText((content ? now.error() : content.error()).fullText());
        return;
    }
    m_restore->setEnabled(*content != *now);
    if (!file->script) {
        m_note->setText(tr("The history is not displayed, because it can contain private data."));
        return;
    }
    m_note->setText(*content == *now ? tr("This version is identical to the current file.")
                                     : tr("Lines that will change in %1:").arg(m_context.paths.contract(file->path)));
    m_diff->setTexts(QString::fromUtf8(*now), QString::fromUtf8(*content));
}

void BackupsPage::restore()
{
    const auto* backup = current();
    if (!backup || QMessageBox::question(this, tr("Restore this version"),
                                         tr("Replace the current file? It is saved as a backup first.")) != QMessageBox::Yes) {
        return;
    }
    const StartupFiles files(m_context.runner, m_context.paths);
    const auto file = files.fileOf(*backup);
    const auto content = m_context.session.backups().read(*backup);
    if (!file || !content) {
        return;
    }
    const QString reason = QStringLiteral("before restore");
    const bool main = file->path == m_context.session.path();
    if (check(main ? m_context.session.replaceContent(*content, reason) : files.save(*file, *content, reason))) {
        emit messageRequested(tr("%1 was restored.").arg(file->name));
    }
    refresh();
}

} // namespace zshmgr
