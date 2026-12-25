#include "gui/pages/OptionsPage.h"

#include "core/OptionCatalog.h"
#include "core/ShellText.h"
#include "gui/widgets/Widgets.h"

#include <QHeaderView>
#include <QLineEdit>

namespace zshmgr {

OptionsPage::OptionsPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("options"), tr("Options"),
           tr("All the shell options (setopt). Select a row to read its documentation."), parent)
{
    auto* tools = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search by name or description"));
    m_search->setClearButtonEnabled(true);
    m_category = new CalmComboBox;
    m_category->addItem(tr("All categories"));
    m_category->addItems(OptionCatalog::categories());
    m_state = new CalmComboBox;
    m_state->addItems({tr("Any state"), tr("Set in your file"), tr("On in a new shell"),
                       tr("Different from the default")});
    tools->addWidget(m_search, 1);
    tools->addWidget(m_category);
    tools->addWidget(m_state);
    content()->addLayout(tools);
    m_summary = mutedLabel({});
    content()->addWidget(m_summary);

    const auto& options = OptionCatalog::all();
    m_table = makeTable({tr("Option"), tr("Your file"), tr("Default"), tr("New shell"), tr("Description")}, 420);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setRowCount(static_cast<int>(options.size()));
    m_table->verticalHeader()->setDefaultSectionSize(38);
    m_table->setColumnWidth(0, 230);
    m_table->setColumnWidth(1, 120);
    m_table->setColumnWidth(2, 80);
    m_table->setColumnWidth(3, 90);
    for (int row = 0; row < options.size(); ++row) {
        const auto& option = options.at(row);
        m_table->setItem(row, 0, makeCell(option.name));
        auto* combo = new CalmComboBox;
        combo->addItems({tr("Not set"), tr("On"), tr("Off")});
        combo->setAccessibleName(option.name);
        combo->setEnabled(!option.startupOnly);
        if (option.startupOnly) {
            combo->setToolTip(tr("zsh reads this option only from its command line."));
        }
        connect(combo, &QComboBox::activated, this, [this, name = option.name](int index) {
            const auto value = index == 0 ? std::nullopt : std::optional(index == 1);
            stage(tr("%1: %2").arg(name, index == 0 ? tr("not set") : index == 1 ? tr("on") : tr("off")),
                  [name, value](ZshrcDocument& document) -> Status {
                      document.setOption(name, value);
                      return {};
                  });
        });
        m_combos.append(combo);
        m_table->setCellWidget(row, 1, combo);
        m_table->setItem(row, 2, makeCell(option.enabledByDefault ? tr("on") : tr("off")));
        m_table->setItem(row, 3, makeCell({}));
        auto* summary = makeCell(option.summary());
        summary->setToolTip(QStringLiteral("<p>%1</p>").arg(option.description.toHtmlEscaped()));
        m_table->setItem(row, 4, summary);
    }
    content()->addWidget(m_table, 1);

    connect(m_search, &QLineEdit::textChanged, this, &OptionsPage::applyFilter);
    connect(m_category, &QComboBox::activated, this, &OptionsPage::applyFilter);
    connect(m_state, &QComboBox::activated, this, &OptionsPage::applyFilter);
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row) {
        if (row >= 0) {
            emit helpKeyRequested(OptionCatalog::all().at(row).name);
        }
    });
}

void OptionsPage::refresh()
{
    const auto& document = m_context.session.working();
    const auto& options = OptionCatalog::all();
    int configured = 0;
    for (int row = 0; row < options.size(); ++row) {
        const auto value = document.option(options.at(row).name);
        configured += value ? 1 : 0;
        m_combos.at(row)->setCurrentIndex(!value ? 0 : *value ? 1 : 2);
        QString effective = QStringLiteral("—");
        if (m_context.shell()) {
            const auto it = m_context.shell()->options.constFind(normalizedOption(options.at(row).name));
            if (it != m_context.shell()->options.constEnd()) {
                effective = *it ? tr("on") : tr("off");
            }
        }
        auto* cell = m_table->item(row, 3);
        cell->setText(effective);
        cell->setToolTip(tr("Value in a shell that has read the saved configuration"));
        auto font = cell->font();
        font.setBold(effective != m_table->item(row, 2)->text() && effective.size() > 1);
        cell->setFont(font);
    }
    m_summary->setText(tr("Options: %1. Set in your file: %2.").arg(options.size()).arg(configured));
    applyFilter();
}

void OptionsPage::search(const QString& text)
{
    m_search->setText(text);
}

void OptionsPage::applyFilter()
{
    // "auto cd", "auto_cd" and "autocd" are the same option.
    const QString text = m_search->text().trimmed();
    const QString name = normalizedOption(QString(text).remove(QLatin1Char(' ')));
    const auto& options = OptionCatalog::all();
    for (int row = 0; row < options.size(); ++row) {
        const auto& option = options.at(row);
        const bool matches = text.isEmpty() || normalizedOption(option.name).contains(name) ||
                             option.description.contains(text, Qt::CaseInsensitive);
        const bool category = m_category->currentIndex() == 0 || option.category == m_category->currentText();
        const QString effective = m_table->item(row, 3)->text();
        const int state = m_state->currentIndex();
        const bool accepted = state == 0 || (state == 1 && m_combos.at(row)->currentIndex() > 0) ||
                              (state == 2 && effective == tr("on")) ||
                              (state == 3 && effective.size() > 1 && effective != m_table->item(row, 2)->text());
        m_table->setRowHidden(row, !(matches && category && accepted));
    }
}

} // namespace zshmgr
