#include "gui/pages/AliasesPage.h"

#include "core/AliasCatalog.h"
#include "gui/widgets/Widgets.h"

#include <QLineEdit>
#include <QSignalBlocker>

#include <algorithm>

namespace zshmgr {

AliasesPage::AliasesPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("aliases"), tr("Aliases"),
           tr("Short names for commands. A global alias works anywhere in a line, and a suffix alias "
              "opens the files that have an extension."),
           parent)
{
    auto* mine = new Card(tr("Your aliases"));
    m_table = makeTable({tr("Name"), tr("Kind"), tr("Line"), tr("Command")});
    m_table->setColumnWidth(0, 160);
    mine->body()->addWidget(m_table);
    auto* editor = new QHBoxLayout;
    m_kind = new CalmComboBox;
    for (const auto kind : {AliasKind::Regular, AliasKind::Global, AliasKind::Suffix}) {
        m_kind->addItem(AliasCatalog::kindName(kind), static_cast<int>(kind));
    }
    m_name = new QLineEdit;
    m_name->setPlaceholderText(tr("Name"));
    m_name->setMaximumWidth(150);
    m_command = new QLineEdit;
    m_command->setPlaceholderText(tr("Command, for example: ls -lh --color=auto"));
    auto* save = primaryButton(tr("Save alias"));
    auto* remove = new QPushButton(tr("Delete"));
    remove->setEnabled(false);
    editor->addWidget(m_kind);
    editor->addWidget(m_name);
    editor->addWidget(m_command, 1);
    editor->addWidget(save);
    editor->addWidget(remove);
    mine->body()->addLayout(editor);
    content()->addWidget(mine);

    auto* suggested = new Card(tr("Suggested aliases"),
                               tr("Select the aliases you want. Those that need a program that is not "
                                  "installed are not shown."));
    m_suggestions = makeTable({tr("Name"), tr("Kind"), tr("Category"), tr("Command"), tr("Purpose")}, 300);
    m_suggestions->setSelectionMode(QAbstractItemView::NoSelection);
    suggested->body()->addWidget(m_suggestions);
    auto* suggestionActions = new QHBoxLayout;
    m_add = primaryButton(tr("Add selected"));
    auto* all = new QPushButton(tr("Select all"));
    suggestionActions->addWidget(m_add);
    suggestionActions->addWidget(all);
    suggestionActions->addStretch();
    suggested->body()->addLayout(suggestionActions);
    content()->addWidget(suggested);

    auto* inherited = new Card(tr("Aliases of plugins and other files"),
                               tr("Aliases that exist in a new shell and are not in ~/.zshrc. Clear a box to "
                                  "disable an alias."));
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search by name or command"));
    m_search->setClearButtonEnabled(true);
    inherited->body()->addWidget(m_search);
    m_inherited = makeTable({tr("Name"), tr("Command")}, 300);
    m_inherited->setSelectionMode(QAbstractItemView::NoSelection);
    m_inherited->setColumnWidth(0, 200);
    inherited->body()->addWidget(m_inherited);
    content()->addWidget(inherited);
    content()->addStretch();

    connect(save, &QPushButton::clicked, this, &AliasesPage::saveAlias);
    connect(m_command, &QLineEdit::returnPressed, this, &AliasesPage::saveAlias);
    connect(remove, &QPushButton::clicked, this, &AliasesPage::removeSelected);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this, remove] {
        const auto rows = m_table->selectionModel()->selectedRows();
        remove->setEnabled(!rows.isEmpty());
        if (rows.size() == 1) {
            const int row = rows.first().row();
            m_name->setText(m_table->item(row, 0)->text());
            m_kind->setCurrentIndex(m_kind->findData(m_table->item(row, 0)->data(Qt::UserRole)));
            m_command->setText(m_table->item(row, 3)->text());
        }
    });
    connect(m_add, &QPushButton::clicked, this, &AliasesPage::addSuggestions);
    connect(all, &QPushButton::clicked, this, [this] {
        for (int row = 0; row < m_suggestions->rowCount(); ++row) {
            m_suggestions->item(row, 0)->setCheckState(Qt::Checked);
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
    connect(m_search, &QLineEdit::textChanged, this, &AliasesPage::refreshInherited);
    connect(m_inherited, &QTableWidget::itemChanged, this, [this](const QTableWidgetItem* item) {
        if (item->column() == 0) {
            const QString name = item->text();
            const bool disabled = item->checkState() != Qt::Checked;
            stage(disabled ? tr("Disable alias %1").arg(name) : tr("Enable alias %1").arg(name),
                  [name, disabled](ZshrcDocument& document) { return document.setAliasDisabled(name, disabled); });
        }
    });
}

void AliasesPage::refresh()
{
    {
        const QSignalBlocker blocker(m_table);
        const auto aliases = m_context.session.working().aliases();
        const auto stored = m_context.session.stored().aliases();
        m_table->setRowCount(static_cast<int>(aliases.size()));
        for (int row = 0; row < aliases.size(); ++row) {
            const auto& alias = aliases.at(row);
            auto* name = makeCell(alias.name);
            name->setData(Qt::UserRole, static_cast<int>(alias.kind));
            const bool saved = std::any_of(stored.cbegin(), stored.cend(), [&](const auto& other) {
                return other.kind == alias.kind && other.name == alias.name && other.value == alias.value;
            });
            if (!saved) {
                auto font = name->font();
                font.setBold(true);
                name->setFont(font);
            }
            m_table->setItem(row, 0, name);
            m_table->setItem(row, 1, makeCell(AliasCatalog::kindName(alias.kind)));
            auto* line = makeCell(QString::number(alias.line) + (alias.conditional ? tr(" (condition)") : QString()));
            if (alias.conditional) {
                line->setToolTip(tr("This alias is set in a condition or a function of your file."));
            }
            m_table->setItem(row, 2, line);
            m_table->setItem(row, 3, makeCell(alias.value));
        }
        m_table->clearSelection();
    }
    refreshSuggestions();
    refreshInherited();
}

void AliasesPage::refreshSuggestions()
{
    const QSignalBlocker blocker(m_suggestions);
    const auto aliases = m_context.session.working().aliases();
    m_suggestions->setRowCount(0);
    for (const auto& suggestion : AliasCatalog::suggestions()) {
        const bool exists = std::any_of(aliases.cbegin(), aliases.cend(), [&](const auto& alias) {
            return alias.kind == suggestion.kind && alias.name == suggestion.name;
        });
        // Only plain program names are tested: "cd .." and "| less" always work.
        const auto words = parseWords(suggestion.command);
        const QString program = words.isEmpty() ? QString() : words.first().text;
        static const QStringList builtins{
            QStringLiteral("cd"), QStringLiteral("print"), QStringLiteral("echo"), QStringLiteral("source"),
            QStringLiteral("exec"), QStringLiteral("history"), QStringLiteral("fc"), QStringLiteral("dirs"),
            QStringLiteral("alias"), QStringLiteral("noglob"), QStringLiteral("nocorrect"), QStringLiteral("builtin"),
            QStringLiteral("command"), QStringLiteral("whence"), QStringLiteral("jobs"), QStringLiteral("rehash"),
            QStringLiteral("omz"), QStringLiteral("type"), QStringLiteral("popd"), QStringLiteral("pushd")};
        const bool plain = suggestion.kind != AliasKind::Global && !program.isEmpty() && program.at(0).isLetter() &&
                           !program.contains(QLatin1Char('=')) && !program.contains(QLatin1Char('$'));
        if (exists || (plain && !builtins.contains(program) && m_context.runner->findExecutable(program).isEmpty())) {
            continue;
        }
        const int row = m_suggestions->rowCount();
        m_suggestions->insertRow(row);
        auto* name = makeCheckCell(suggestion.name, false);
        name->setData(Qt::UserRole, static_cast<int>(suggestion.kind));
        m_suggestions->setItem(row, 0, name);
        m_suggestions->setItem(row, 1, makeCell(AliasCatalog::kindName(suggestion.kind)));
        m_suggestions->setItem(row, 2, makeCell(suggestion.category));
        m_suggestions->setItem(row, 3, makeCell(suggestion.command));
        m_suggestions->setItem(row, 4, makeCell(suggestion.description));
    }
    m_suggestions->resizeColumnsToContents();
    m_suggestions->setColumnWidth(3, std::min(m_suggestions->columnWidth(3), 320));
    m_add->setEnabled(false);
}

void AliasesPage::refreshInherited()
{
    const QSignalBlocker blocker(m_inherited);
    m_inherited->setRowCount(0);
    const auto& document = m_context.session.working();
    const auto disabled = document.disabledAliases();
    QMap<QString, QString> aliases;
    if (m_context.shell()) {
        aliases = m_context.shell()->aliases;
        for (const auto& own : document.aliases()) {
            if (own.kind == AliasKind::Regular) {
                aliases.remove(own.name);
            }
        }
    }
    for (const auto& name : disabled) {
        if (!aliases.contains(name)) {
            aliases.insert(name, tr("Disabled by Zsh Manager"));
        }
    }
    const QString text = m_search->text().trimmed();
    for (auto it = aliases.cbegin(); it != aliases.cend(); ++it) {
        if (!it.key().contains(text, Qt::CaseInsensitive) && !it.value().contains(text, Qt::CaseInsensitive)) {
            continue;
        }
        const int row = m_inherited->rowCount();
        m_inherited->insertRow(row);
        m_inherited->setItem(row, 0, makeCheckCell(it.key(), !disabled.contains(it.key())));
        m_inherited->setItem(row, 1, makeCell(it.value()));
    }
}

void AliasesPage::saveAlias()
{
    const QString name = m_name->text().trimmed();
    const QString command = m_command->text().trimmed();
    const auto kind = static_cast<AliasKind>(m_kind->currentData().toInt());
    if (stage(tr("Alias %1").arg(name), [kind, name, command](ZshrcDocument& document) {
            return document.setAlias(kind, name, command);
        })) {
        m_name->clear();
        m_command->clear();
    }
}

void AliasesPage::removeSelected()
{
    QList<QPair<AliasKind, QString>> aliases;
    for (const auto& index : m_table->selectionModel()->selectedRows()) {
        const auto* item = m_table->item(index.row(), 0);
        aliases.append({static_cast<AliasKind>(item->data(Qt::UserRole).toInt()), item->text()});
    }
    m_name->clear();
    m_command->clear();
    stage(aliases.size() == 1 ? tr("Delete alias %1").arg(aliases.first().second)
                              : tr("Delete %1 aliases").arg(aliases.size()),
          [aliases](ZshrcDocument& document) -> Status {
              for (const auto& [kind, name] : aliases) {
                  document.removeAlias(kind, name);
              }
              return {};
          });
}

void AliasesPage::addSuggestions()
{
    QList<AliasInfo> selected;
    for (int row = 0; row < m_suggestions->rowCount(); ++row) {
        const auto* item = m_suggestions->item(row, 0);
        if (item->checkState() == Qt::Checked) {
            selected.append({static_cast<AliasKind>(item->data(Qt::UserRole).toInt()), item->text(),
                             m_suggestions->item(row, 3)->text()});
        }
    }
    stage(tr("Add %1 aliases").arg(selected.size()), [selected](ZshrcDocument& document) -> Status {
        for (const auto& alias : selected) {
            if (auto status = document.setAlias(alias.kind, alias.name, alias.value); !status) {
                return status;
            }
        }
        return {};
    });
}

} // namespace zshmgr
