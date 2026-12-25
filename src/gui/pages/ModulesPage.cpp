#include "gui/pages/ModulesPage.h"

#include "gui/Async.h"
#include "gui/widgets/Widgets.h"

#include <QHeaderView>
#include <QLineEdit>
#include <QSignalBlocker>

namespace zshmgr {

ModulesPage::ModulesPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("modules"), tr("Modules"),
           tr("Modules are the compiled extensions of zsh. On demand means that a module is loaded "
              "when you use one of its commands, so the start stays fast."),
           parent)
{
    auto* card = new Card(tr("zsh modules"));
    auto* tools = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search by name, command or purpose"));
    m_search->setClearButtonEnabled(true);
    m_category = new CalmComboBox;
    tools->addWidget(m_search, 1);
    tools->addWidget(m_category);
    card->body()->addLayout(tools);

    auto* bulk = new ResponsiveGrid(170);
    auto* demand = primaryButton(tr("All on demand"));
    demand->setToolTip(tr("Selects On demand for every module in the list"));
    auto* startup = new QPushButton(tr("All at startup"));
    auto* off = new QPushButton(tr("None"));
    for (auto* button : {demand, startup, off}) {
        bulk->addWidget(button);
    }
    card->body()->addWidget(bulk);
    m_summary = mutedLabel({});
    card->body()->addWidget(m_summary);

    m_table = makeTable({tr("Module"), tr("Loading"), tr("Purpose"), tr("Provides")}, 420);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setColumnWidth(0, 160);
    m_table->setColumnWidth(1, 140);
    m_table->setColumnWidth(2, 320);
    card->body()->addWidget(m_table);
    content()->addWidget(card);

    auto* functions = new Card(tr("Functions distributed with zsh"),
                               tr("autoload makes a function available, and reads its file at the first call."));
    auto* functionTools = new QHBoxLayout;
    auto* all = new QPushButton(tr("Select all"));
    auto* none = new QPushButton(tr("Select none"));
    functionTools->addWidget(all);
    functionTools->addWidget(none);
    functionTools->addStretch();
    functions->body()->addLayout(functionTools);
    m_functions = makeTable({tr("Function"), tr("Purpose")}, 320);
    m_functions->setSelectionMode(QAbstractItemView::NoSelection);
    m_functions->setColumnWidth(0, 230);
    functions->body()->addWidget(m_functions);
    content()->addWidget(functions);
    content()->addStretch();

    connect(m_search, &QLineEdit::textChanged, this, &ModulesPage::applyFilter);
    connect(m_category, &QComboBox::activated, this, &ModulesPage::applyFilter);
    connect(demand, &QPushButton::clicked, this, [this] { setAllShown(ModuleMode::OnDemand); });
    connect(startup, &QPushButton::clicked, this, [this] { setAllShown(ModuleMode::Startup); });
    connect(off, &QPushButton::clicked, this, [this] { setAllShown(ModuleMode::Off); });
    connect(all, &QPushButton::clicked, this, [this] { setAllFunctions(true); });
    connect(none, &QPushButton::clicked, this, [this] { setAllFunctions(false); });
    connect(m_functions, &QTableWidget::itemChanged, this, [this](const QTableWidgetItem* item) {
        if (item->column() == 0) {
            const auto& function = ModuleCatalog::functions().at(item->row());
            const bool enabled = item->checkState() == Qt::Checked;
            stage(tr("Function %1").arg(function.name), [function, enabled](ZshrcDocument& document) -> Status {
                document.setFunctionAutoloaded(function.name, enabled, function.widget);
                return {};
            });
        }
    });

    m_modules = ModuleCatalog::modules();
    rebuild();
    runAsync(
        this, [runner = context.runner] { return ModuleCatalog::installed(*runner); },
        [this](const QStringList& installed) {
            if (!installed.isEmpty()) {
                m_installed = installed;
                m_modules = ModuleCatalog::withInstalled(installed);
                rebuild();
                refresh();
            }
        });
}

void ModulesPage::rebuild()
{
    m_combos.clear();
    m_table->setRowCount(0);
    m_table->setRowCount(static_cast<int>(m_modules.size()));
    QStringList categories;
    for (int row = 0; row < m_modules.size(); ++row) {
        const auto& module = m_modules.at(row);
        if (!categories.contains(module.category)) {
            categories.append(module.category);
        }
        const bool available = m_installed.isEmpty() || m_installed.contains(module.name);
        m_table->setItem(row, 0, makeCell(module.name));
        auto* combo = new CalmComboBox;
        combo->addItem(tr("Off"), static_cast<int>(ModuleMode::Off));
        combo->addItem(tr("At startup"), static_cast<int>(ModuleMode::Startup));
        if (!module.onDemandLines.isEmpty()) {
            combo->addItem(tr("On demand"), static_cast<int>(ModuleMode::OnDemand));
        }
        combo->setEnabled(available);
        combo->setAccessibleName(module.name);
        combo->setToolTip(available ? module.note : tr("This module is not installed."));
        connect(combo, &QComboBox::activated, this, [this, module, combo] {
            setModes({module}, static_cast<ModuleMode>(combo->currentData().toInt()));
        });
        m_table->setCellWidget(row, 1, combo);
        m_combos.append(combo);
        m_table->setItem(row, 2, makeCell(module.description +
                                          (module.note.isEmpty() ? QString() : QLatin1Char(' ') + module.note)));
        m_table->setItem(row, 3, makeCell(module.features.join(QStringLiteral(", "))));
    }
    m_table->verticalHeader()->setDefaultSectionSize(38);

    m_category->clear();
    m_category->addItem(tr("All categories"));
    m_category->addItems(categories);

    const QSignalBlocker blocker(m_functions);
    const auto& functions = ModuleCatalog::functions();
    m_functions->setRowCount(static_cast<int>(functions.size()));
    for (int row = 0; row < functions.size(); ++row) {
        const auto& function = functions.at(row);
        m_functions->setItem(row, 0, makeCheckCell(function.name, false));
        m_functions->setItem(row, 1, makeCell(function.description +
                                              (function.widget ? tr(" Bind it to a key in the Keys page.") : QString())));
    }
    applyFilter();
}

void ModulesPage::refresh()
{
    const auto& document = m_context.session.working();
    int demand = 0;
    int startup = 0;
    for (int row = 0; row < m_modules.size(); ++row) {
        const auto mode = document.moduleMode(m_modules.at(row).name);
        demand += mode == ModuleMode::OnDemand ? 1 : 0;
        startup += mode == ModuleMode::Startup ? 1 : 0;
        auto* combo = m_combos.at(row);
        combo->setCurrentIndex(std::max(0, combo->findData(static_cast<int>(mode))));
    }
    QString text = tr("On demand: %1. At startup: %2.").arg(demand).arg(startup);
    if (m_context.shell()) {
        text += QLatin1Char(' ') + tr("Loaded in a new shell, zsh itself included: %1.").arg(m_context.shell()->modules.size());
    }
    m_summary->setText(text);

    const QSignalBlocker blocker(m_functions);
    const auto autoloaded = document.autoloadedFunctions();
    for (int row = 0; row < m_functions->rowCount(); ++row) {
        auto* item = m_functions->item(row, 0);
        item->setCheckState(autoloaded.contains(item->text()) ? Qt::Checked : Qt::Unchecked);
    }
}

void ModulesPage::applyFilter()
{
    const QString text = m_search->text().trimmed();
    for (int row = 0; row < m_modules.size(); ++row) {
        const auto& module = m_modules.at(row);
        const QString all = module.name + module.description + module.features.join(QLatin1Char(' '));
        const bool category = m_category->currentIndex() <= 0 || module.category == m_category->currentText();
        m_table->setRowHidden(row, !category || !all.contains(text, Qt::CaseInsensitive));
    }
}

void ModulesPage::setAllShown(ModuleMode mode)
{
    QList<ZshModule> modules;
    for (int row = 0; row < m_modules.size(); ++row) {
        const auto& module = m_modules.at(row);
        const bool possible = mode != ModuleMode::OnDemand || !module.onDemandLines.isEmpty();
        if (!m_table->isRowHidden(row) && m_combos.at(row)->isEnabled() && possible &&
            m_context.session.working().moduleMode(module.name) != mode) {
            modules.append(module);
        }
    }
    setModes(modules, mode);
}

void ModulesPage::setModes(const QList<ZshModule>& modules, ModuleMode mode)
{
    if (modules.isEmpty()) {
        return;
    }
    struct Outcome
    {
        QList<ZshModule> working;
        QStringList problems;
    };
    m_summary->setText(tr("Trying the modules in a separate shell…"));
    runAsync(
        this,
        [runner = m_context.runner, modules, mode] {
            Outcome outcome;
            for (const auto& module : modules) {
                if (auto status = ModuleCatalog::verify(*runner, module, mode); status) {
                    outcome.working.append(module);
                } else {
                    outcome.problems.append(status.error().fullText());
                }
            }
            return outcome;
        },
        [this, mode](const Outcome& outcome) {
            if (!outcome.working.isEmpty()) {
                const QString subject = outcome.working.size() == 1 ? outcome.working.first().name
                                                                    : tr("%1 modules").arg(outcome.working.size());
                const QString state = mode == ModuleMode::Off       ? tr("off")
                                      : mode == ModuleMode::Startup ? tr("at startup")
                                                                    : tr("on demand");
                stage(tr("%1: %2").arg(subject, state), [modules = outcome.working, mode](ZshrcDocument& document) -> Status {
                    for (const auto& module : modules) {
                        if (auto status = ModuleCatalog::setMode(document, module, mode); !status) {
                            return status;
                        }
                    }
                    return {};
                });
            }
            refresh();
            if (!outcome.problems.isEmpty()) {
                showError(this, Error{ErrorCode::Process,
                                      tr("%1 modules were left unchanged, because they do not work on this computer.")
                                          .arg(outcome.problems.size()),
                                      outcome.problems.join(QStringLiteral("\n\n"))});
            }
        });
}

void ModulesPage::setAllFunctions(bool enabled)
{
    stage(enabled ? tr("All zsh functions") : tr("No zsh function"), [enabled](ZshrcDocument& document) -> Status {
        for (const auto& function : ModuleCatalog::functions()) {
            document.setFunctionAutoloaded(function.name, enabled, function.widget);
        }
        return {};
    });
}

} // namespace zshmgr
