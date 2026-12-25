#include "gui/pages/EnvironmentPage.h"

#include "core/SecretScanner.h"
#include "gui/widgets/Widgets.h"

#include <QAction>
#include <QFileDialog>
#include <QLineEdit>
#include <QListWidget>

namespace zshmgr {

EnvironmentPage::EnvironmentPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("environment"), tr("Environment"),
           tr("Directories searched for programs, variables passed to programs, and directory names."),
           parent)
{
    content()->addWidget(createPathCard());
    content()->addWidget(createVariablesCard());
    content()->addWidget(createDirectoriesCard());
    content()->addStretch();
}

QWidget* EnvironmentPage::createPathCard()
{
    auto* card = new Card(tr("Directories added to PATH"), tr("They are searched first, in this order."));
    m_entries = new QListWidget;
    m_entries->setFixedHeight(130);
    m_entries->setAccessibleName(tr("Directories added to PATH"));
    card->body()->addWidget(m_entries);
    auto* editor = new QHBoxLayout;
    m_entry = new QLineEdit;
    m_entry->setPlaceholderText(tr("Directory, for example ~/.local/bin"));
    auto* browse = new QPushButton(tr("Browse…"));
    auto* add = primaryButton(tr("Add"));
    auto* up = new QPushButton(tr("Move up"));
    auto* remove = new QPushButton(tr("Remove"));
    editor->addWidget(m_entry, 1);
    for (auto* button : {browse, add, up, remove}) {
        editor->addWidget(button);
    }
    card->body()->addLayout(editor);
    card->body()->addWidget(mutedLabel(tr("PATH in a new shell")));
    m_path = makeTable({tr("Directory"), tr("State")}, 200);
    m_path->setSelectionMode(QAbstractItemView::NoSelection);
    m_path->setColumnWidth(0, 420);
    card->body()->addWidget(m_path);

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(this, tr("Directory"));
        if (!path.isEmpty()) {
            m_entry->setText(m_context.paths.contract(path));
        }
    });
    const auto addEntry = [this] {
        const QString path = m_entry->text().trimmed();
        // A relative entry would run programs of the current directory.
        if (!path.startsWith(QLatin1Char('/')) && !path.startsWith(QLatin1Char('~')) && !path.startsWith(QLatin1Char('$'))) {
            showError(this, Error{ErrorCode::InvalidArgument, tr("Enter an absolute directory."), {}});
            return;
        }
        if (path.contains(QLatin1Char(':'))) {
            showError(this, Error{ErrorCode::InvalidArgument, tr("Add one directory at a time."), {}});
            return;
        }
        auto entries = m_context.session.working().pathEntries();
        entries.append(path);
        entries.removeDuplicates();
        m_entry->clear();
        setEntries(entries);
    };
    connect(add, &QPushButton::clicked, this, addEntry);
    connect(m_entry, &QLineEdit::returnPressed, this, addEntry);
    connect(up, &QPushButton::clicked, this, [this] {
        const int row = m_entries->currentRow();
        if (row > 0) {
            auto entries = m_context.session.working().pathEntries();
            entries.swapItemsAt(row, row - 1);
            setEntries(entries);
            m_entries->setCurrentRow(row - 1);
        }
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = m_entries->currentRow();
        auto entries = m_context.session.working().pathEntries();
        if (row >= 0 && row < entries.size()) {
            entries.removeAt(row);
            setEntries(entries);
        }
    });
    return card;
}

QWidget* EnvironmentPage::createVariablesCard()
{
    auto* card = new Card(tr("Exported variables"),
                          tr("Values that seem to be secrets are hidden. Do not store secrets in this file."));
    m_variables = makeTable({tr("Name"), tr("Line"), tr("Value")});
    m_variables->setSelectionMode(QAbstractItemView::SingleSelection);
    m_variables->setColumnWidth(0, 220);
    card->body()->addWidget(m_variables);
    auto* editor = new QHBoxLayout;
    m_name = new QLineEdit;
    m_name->setPlaceholderText(tr("Name"));
    m_name->setMaximumWidth(200);
    m_value = new QLineEdit;
    m_value->setPlaceholderText(tr("Value"));
    auto* save = primaryButton(tr("Save variable"));
    auto* remove = new QPushButton(tr("Delete"));
    editor->addWidget(m_name);
    editor->addWidget(m_value, 1);
    editor->addWidget(save);
    editor->addWidget(remove);
    card->body()->addLayout(editor);
    connect(m_variables, &QTableWidget::itemSelectionChanged, this, [this] {
        const auto rows = m_variables->selectionModel()->selectedRows();
        if (!rows.isEmpty()) {
            m_name->setText(m_variables->item(rows.first().row(), 0)->text());
            const bool hidden = m_variables->item(rows.first().row(), 2)->data(Qt::UserRole).toBool();
            m_value->setText(hidden ? QString() : m_variables->item(rows.first().row(), 2)->text());
        }
    });
    connect(save, &QPushButton::clicked, this, [this] {
        const QString name = m_name->text().trimmed();
        const QString value = m_value->text();
        if (stage(tr("Variable %1").arg(name), [name, value](ZshrcDocument& document) {
                return document.setVariable(name, value, Placement::AfterOmz, true);
            })) {
            m_name->clear();
            m_value->clear();
        }
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const QString name = m_name->text().trimmed();
        stage(tr("Delete variable %1").arg(name), [name](ZshrcDocument& document) -> Status {
            document.unsetVariable(name);
            return {};
        });
    });
    return card;
}

QWidget* EnvironmentPage::createDirectoriesCard()
{
    auto* card = new Card(tr("Named directories"),
                          tr("With the name \"logs\" for /var/log, you can type: cd ~logs"));
    m_directories = makeTable({tr("Name"), tr("Directory")}, 150);
    m_directories->setSelectionMode(QAbstractItemView::SingleSelection);
    m_directories->setColumnWidth(0, 200);
    card->body()->addWidget(m_directories);
    auto* editor = new QHBoxLayout;
    m_directoryName = new QLineEdit;
    m_directoryName->setPlaceholderText(tr("Name"));
    m_directoryName->setMaximumWidth(200);
    m_directoryPath = new QLineEdit;
    m_directoryPath->setPlaceholderText(tr("Directory"));
    auto* save = primaryButton(tr("Save name"));
    auto* remove = new QPushButton(tr("Delete"));
    editor->addWidget(m_directoryName);
    editor->addWidget(m_directoryPath, 1);
    editor->addWidget(save);
    editor->addWidget(remove);
    card->body()->addLayout(editor);
    connect(m_directories, &QTableWidget::itemSelectionChanged, this, [this] {
        const auto rows = m_directories->selectionModel()->selectedRows();
        if (!rows.isEmpty()) {
            m_directoryName->setText(m_directories->item(rows.first().row(), 0)->text());
            m_directoryPath->setText(m_directories->item(rows.first().row(), 1)->text());
        }
    });
    connect(save, &QPushButton::clicked, this, [this] {
        const QString name = m_directoryName->text().trimmed();
        const QString path = m_directoryPath->text().trimmed();
        if (stage(tr("Directory ~%1").arg(name),
                  [name, path](ZshrcDocument& document) { return document.setNamedDirectory(name, path); })) {
            m_directoryName->clear();
            m_directoryPath->clear();
        }
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const QString name = m_directoryName->text().trimmed();
        stage(tr("Delete directory ~%1").arg(name), [name](ZshrcDocument& document) -> Status {
            document.removeNamedDirectory(name);
            return {};
        });
    });
    return card;
}

void EnvironmentPage::setEntries(const QStringList& entries)
{
    stage(tr("PATH directories"), [entries](ZshrcDocument& document) -> Status {
        document.setPathEntries(entries);
        return {};
    });
}

void EnvironmentPage::refresh()
{
    const auto& document = m_context.session.working();
    m_entries->clear();
    m_entries->addItems(document.pathEntries());

    const auto path = m_context.shell() ? m_context.shell()->path : QStringList{};
    m_path->setRowCount(static_cast<int>(path.size()));
    for (int row = 0; row < path.size(); ++row) {
        const QString& directory = path.at(row);
        m_path->setItem(row, 0, makeCell(m_context.paths.contract(directory)));
        m_path->setItem(row, 1, makeCell(path.indexOf(directory) < row        ? tr("Duplicate")
                                         : !QFileInfo::exists(directory)     ? tr("Missing")
                                         : QFileInfo(directory).isWritable() ? tr("Yours")
                                                                             : tr("System")));
    }

    const auto variables = document.variables(true);
    m_variables->setRowCount(static_cast<int>(variables.size()));
    for (int row = 0; row < variables.size(); ++row) {
        const auto& variable = variables.at(row);
        const bool secret = SecretScanner::isSecretVariable(variable.name, variable.value);
        m_variables->setItem(row, 0, makeCell(variable.name));
        m_variables->setItem(row, 1, makeCell(QString::number(variable.line) +
                                              (variable.conditional ? tr(" (condition)") : QString())));
        auto* value = makeCell(secret ? QStringLiteral("••••••••") : variable.value);
        value->setData(Qt::UserRole, secret);
        m_variables->setItem(row, 2, value);
    }

    const auto directories = document.namedDirectories();
    m_directories->setRowCount(static_cast<int>(directories.size()));
    for (int row = 0; row < directories.size(); ++row) {
        m_directories->setItem(row, 0, makeCell(directories.at(row).first));
        m_directories->setItem(row, 1, makeCell(directories.at(row).second));
    }
}

} // namespace zshmgr
