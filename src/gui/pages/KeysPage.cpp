#include "gui/pages/KeysPage.h"

#include "core/AliasCatalog.h"
#include "core/ModuleCatalog.h"
#include "core/SettingsCatalog.h"
#include "gui/widgets/KeyCaptureEdit.h"
#include "gui/widgets/SettingRow.h"
#include "gui/widgets/Widgets.h"

#include <QSignalBlocker>

#include <algorithm>

namespace zshmgr {
namespace {

/// Binds a key. A function of zsh is first declared as an editor command.
Status bind(ZshrcDocument& document, const QString& sequence, const QString& widget)
{
    for (const auto& function : ModuleCatalog::functions()) {
        if (function.widget && function.name == widget) {
            document.setFunctionAutoloaded(widget, true, true);
        }
    }
    return document.setKeyBinding(sequence, widget);
}

} // namespace

KeysPage::KeysPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("keys"), tr("Keys"),
           tr("Keys of the command line, and the editor command that each one runs."), parent)
{
    auto* mode = new Card(tr("Editing mode"));
    auto* rows = new QVBoxLayout;
    rows->setSpacing(0);
    mode->body()->addLayout(rows);
    m_rows = SettingRow::fill(rows, SettingsCatalog::inGroup(QStringLiteral("Key bindings")), context.session);
    for (auto* row : std::as_const(m_rows)) {
        connect(row, &SettingRow::helpRequested, this, &Page::helpKeyRequested);
    }
    content()->addWidget(mode);

    auto* mine = new Card(tr("Your key bindings"));
    m_table = makeTable({tr("Key"), tr("Sequence"), tr("Command"), tr("Keymap")});
    m_table->setColumnWidth(0, 160);
    m_table->setColumnWidth(1, 140);
    m_table->setColumnWidth(2, 280);
    mine->body()->addWidget(m_table);
    auto* editor = new QHBoxLayout;
    m_sequence = new KeyCaptureEdit;
    m_sequence->setMaximumWidth(230);
    m_widget = new CalmComboBox;
    m_widget->setEditable(true);
    m_widget->setInsertPolicy(QComboBox::NoInsert);
    m_widget->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (const auto& widget : AliasCatalog::widgets()) {
        m_widget->addItem(widget.name);
        m_widget->setItemData(m_widget->count() - 1, widget.description, Qt::ToolTipRole);
    }
    for (const auto& function : ModuleCatalog::functions()) {
        if (function.widget && m_widget->findText(function.name) < 0) {
            m_widget->addItem(function.name);
            m_widget->setItemData(m_widget->count() - 1, function.description, Qt::ToolTipRole);
        }
    }
    auto* save = primaryButton(tr("Save key"));
    auto* remove = new QPushButton(tr("Delete"));
    remove->setEnabled(false);
    editor->addWidget(m_sequence);
    editor->addWidget(m_widget, 1);
    editor->addWidget(save);
    editor->addWidget(remove);
    mine->body()->addLayout(editor);
    content()->addWidget(mine);

    auto* suggested = new Card(tr("Suggested keys"));
    m_suggestions = makeTable({tr("Key"), tr("Sequence"), tr("Command"), tr("Purpose")}, 300);
    m_suggestions->setSelectionMode(QAbstractItemView::NoSelection);
    m_suggestions->setColumnWidth(0, 160);
    m_suggestions->setColumnWidth(1, 110);
    m_suggestions->setColumnWidth(2, 260);
    suggested->body()->addWidget(m_suggestions);
    m_add = primaryButton(tr("Add selected"));
    suggested->body()->addWidget(m_add, 0, Qt::AlignLeft);
    content()->addWidget(suggested);
    content()->addStretch();

    connect(save, &QPushButton::clicked, this, [this] {
        const QString sequence = m_sequence->text();
        const QString widget = m_widget->currentText().trimmed();
        if (stage(tr("Key %1: %2").arg(sequence, widget),
                  [sequence, widget](ZshrcDocument& document) { return bind(document, sequence, widget); })) {
            m_sequence->clear();
        }
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        QStringList sequences;
        for (const auto& index : m_table->selectionModel()->selectedRows()) {
            sequences.append(m_table->item(index.row(), 1)->text());
        }
        stage(tr("Delete %1 keys").arg(sequences.size()), [sequences](ZshrcDocument& document) -> Status {
            for (const auto& sequence : sequences) {
                document.removeKeyBinding(sequence);
            }
            return {};
        });
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this, remove] {
        const auto selected = m_table->selectionModel()->selectedRows();
        remove->setEnabled(!selected.isEmpty());
        if (selected.size() == 1) {
            m_sequence->setText(m_table->item(selected.first().row(), 1)->text());
            m_widget->setCurrentText(m_table->item(selected.first().row(), 2)->text());
        }
    });
    connect(m_suggestions, &QTableWidget::itemChanged, this, [this] {
        bool any = false;
        for (int row = 0; row < m_suggestions->rowCount(); ++row) {
            const auto* item = m_suggestions->item(row, 0);
            any = any || (item && item->checkState() == Qt::Checked);
        }
        m_add->setEnabled(any);
    });
    connect(m_add, &QPushButton::clicked, this, [this] {
        QList<QPair<QString, QString>> selected;
        for (int row = 0; row < m_suggestions->rowCount(); ++row) {
            if (m_suggestions->item(row, 0)->checkState() == Qt::Checked) {
                selected.append({m_suggestions->item(row, 1)->text(), m_suggestions->item(row, 2)->text()});
            }
        }
        stage(tr("Add %1 keys").arg(selected.size()), [selected](ZshrcDocument& document) -> Status {
            for (const auto& [sequence, widget] : selected) {
                if (auto status = bind(document, sequence, widget); !status) {
                    return status;
                }
            }
            return {};
        });
    });
}

void KeysPage::refresh()
{
    for (auto* row : std::as_const(m_rows)) {
        row->refresh();
    }
    const auto bindings = m_context.session.working().keyBindings();
    m_table->setRowCount(static_cast<int>(bindings.size()));
    for (int row = 0; row < bindings.size(); ++row) {
        const auto& binding = bindings.at(row);
        m_table->setItem(row, 0, makeCell(KeyCaptureEdit::nameOf(binding.sequence)));
        m_table->setItem(row, 1, makeCell(binding.sequence));
        m_table->setItem(row, 2, makeCell(binding.widget));
        m_table->setItem(row, 3, makeCell(binding.keymap));
    }
    m_table->clearSelection();
    refreshSuggestions();
}

void KeysPage::refreshSuggestions()
{
    const QSignalBlocker blocker(m_suggestions);
    const auto bindings = m_context.session.working().keyBindings();
    m_suggestions->setRowCount(0);
    for (const auto& key : AliasCatalog::keySuggestions()) {
        if (std::any_of(bindings.cbegin(), bindings.cend(),
                        [&](const auto& binding) { return binding.sequence == key.sequence; })) {
            continue;
        }
        const int row = m_suggestions->rowCount();
        m_suggestions->insertRow(row);
        m_suggestions->setItem(row, 0, makeCheckCell(key.keys, false));
        m_suggestions->setItem(row, 1, makeCell(key.sequence));
        m_suggestions->setItem(row, 2, makeCell(key.widget));
        m_suggestions->setItem(row, 3, makeCell(key.description));
    }
    m_add->setEnabled(false);
}

} // namespace zshmgr
