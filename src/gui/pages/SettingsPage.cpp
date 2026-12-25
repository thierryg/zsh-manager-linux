#include "gui/pages/SettingsPage.h"

#include "core/SettingsCatalog.h"
#include "gui/widgets/SettingRow.h"
#include "gui/widgets/Widgets.h"

#include <QLineEdit>
#include <QListWidget>
#include <QResizeEvent>
#include <QSignalBlocker>

#include <algorithm>

namespace zshmgr {

SettingsPage::SettingsPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("settings"), tr("Settings"),
           tr("The most useful settings of zsh and Oh My Zsh. The Options page lists every shell option."),
           parent)
{
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search by name or description"));
    m_search->setClearButtonEnabled(true);
    content()->addWidget(m_search);

    const auto groups = SettingsCatalog::groups();
    m_compactGroups = new CalmComboBox;
    m_compactGroups->addItems(groups);
    m_compactGroups->hide();
    content()->addWidget(m_compactGroups);

    auto* columns = new QHBoxLayout;
    columns->setSpacing(16);
    m_groups = new QListWidget;
    m_groups->setObjectName(QStringLiteral("categories"));
    m_groups->addItems(groups);
    m_groups->setFixedWidth(200);
    m_groups->setFixedHeight(static_cast<int>(groups.size()) * 34 + 8);
    for (int i = 0; i < m_groups->count(); ++i) {
        m_groups->item(i)->setSizeHint({0, 34});
    }
    m_groups->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    columns->addWidget(m_groups, 0, Qt::AlignTop);
    auto* card = new Card;
    m_rowsLayout = new QVBoxLayout;
    m_rowsLayout->setSpacing(0);
    card->body()->addLayout(m_rowsLayout);
    card->body()->addStretch();
    columns->addWidget(card, 1);
    content()->addLayout(columns, 1);

    connect(m_groups, &QListWidget::currentRowChanged, this, [this](int row) {
        const QSignalBlocker blocker(m_compactGroups);
        m_compactGroups->setCurrentIndex(row);
        if (row >= 0) {
            const QSignalBlocker searchBlocker(m_search);
            m_search->clear();
            rebuild();
        }
    });
    connect(m_compactGroups, &QComboBox::activated, this, [this](int index) { m_groups->setCurrentRow(index); });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (text.trimmed().isEmpty()) {
            m_groups->setCurrentRow(std::max(0, m_groups->currentRow()));
        } else {
            const QSignalBlocker blocker(m_groups);
            m_groups->setCurrentRow(-1);
        }
        rebuild();
    });
    m_groups->setCurrentRow(0);
}

void SettingsPage::refresh()
{
    for (auto* row : std::as_const(m_rows)) {
        row->refresh();
    }
}

void SettingsPage::search(const QString& text)
{
    m_search->setText(text);
}

void SettingsPage::resizeEvent(QResizeEvent* event)
{
    Page::resizeEvent(event);
    const bool compact = event->size().width() < 720;
    m_groups->setVisible(!compact);
    m_compactGroups->setVisible(compact);
}

void SettingsPage::rebuild()
{
    m_rows.clear();
    clearLayout(m_rowsLayout);
    const QString text = m_search->text().trimmed();
    QList<Setting> settings;
    if (text.isEmpty()) {
        const int row = std::max(0, m_groups->currentRow());
        settings = SettingsCatalog::inGroup(m_groups->item(row)->text());
    } else {
        for (const auto& setting : SettingsCatalog::all()) {
            const QString all = setting.id + setting.title + setting.description;
            if (all.contains(text, Qt::CaseInsensitive)) {
                settings.append(setting);
            }
        }
    }
    m_rows = SettingRow::fill(m_rowsLayout, settings, m_context.session);
    for (auto* row : std::as_const(m_rows)) {
        connect(row, &SettingRow::helpRequested, this, &Page::helpKeyRequested);
    }
    if (settings.isEmpty()) {
        m_rowsLayout->addWidget(mutedLabel(tr("No setting matches. Try the Options page.")));
    }
}

} // namespace zshmgr
