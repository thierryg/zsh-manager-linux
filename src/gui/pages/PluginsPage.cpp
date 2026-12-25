#include "gui/pages/PluginsPage.h"

#include "gui/Async.h"
#include "gui/widgets/AddonList.h"
#include "gui/widgets/Widgets.h"

#include <QDesktopServices>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QTextBrowser>

namespace zshmgr {

PluginsPage::PluginsPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("plugins"), tr("Plugins"),
           tr("Plugins add aliases, completions and functions. Each one makes the shell start a "
              "little slower."),
           parent)
{
    auto* tools = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search by name or description"));
    m_search->setClearButtonEnabled(true);
    m_filter = new CalmComboBox;
    m_filter->addItems({tr("All plugins"), tr("Active"), tr("Not active"), tr("Ready to use"),
                        tr("Program missing"), tr("Custom")});
    m_filter->setItemData(3, tr("Not active, and every program they need is installed"), Qt::ToolTipRole);
    tools->addWidget(m_search, 1);
    tools->addWidget(m_filter);
    content()->addLayout(tools);

    auto* bulk = new QHBoxLayout;
    m_summary = mutedLabel({});
    auto* enableAll = new QPushButton(tr("Enable all shown"));
    auto* disableAll = new QPushButton(tr("Disable all shown"));
    bulk->addWidget(m_summary, 1);
    bulk->addWidget(enableAll);
    bulk->addWidget(disableAll);
    content()->addLayout(bulk);

    m_table = makeTable({tr("Plugin"), tr("Description"), tr("Needs")}, 360);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->setColumnWidth(0, 210);
    m_table->setColumnWidth(2, 130);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    content()->addWidget(m_table);

    auto* details = new Card(tr("Documentation"));
    m_details = new QTextBrowser;
    m_details->setOpenLinks(false);
    m_details->setMinimumHeight(300);
    m_details->setPlaceholderText(tr("Select a plugin to read its documentation and its aliases."));
    details->body()->addWidget(m_details);
    content()->addWidget(details);

    auto* external = new Card(tr("External plugins"),
                              tr("Popular plugins that are not part of Oh My Zsh. They are cloned with Git "
                                 "in the custom directory."));
    m_addons = new AddonList(context, Addon::Type::Plugin);
    external->body()->addWidget(m_addons);
    content()->addWidget(external);
    content()->addStretch();

    connect(m_search, &QLineEdit::textChanged, this, &PluginsPage::applyFilter);
    connect(m_filter, &QComboBox::activated, this, &PluginsPage::applyFilter);
    connect(enableAll, &QPushButton::clicked, this, [this] { setVisiblePlugins(true); });
    connect(disableAll, &QPushButton::clicked, this, [this] { setVisiblePlugins(false); });
    connect(m_table, &QTableWidget::itemChanged, this, [this](const QTableWidgetItem* item) {
        if (item->column() == 0) {
            setPlugins({item->text()}, item->checkState() == Qt::Checked);
        }
    });
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row) { showPlugin(row); });
    connect(m_details, &QTextBrowser::anchorClicked, this, [](const QUrl& url) {
        if (url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http")) {
            QDesktopServices::openUrl(url);
        }
    });
    connect(m_addons, &AddonList::changed, this, [this] {
        m_directory.clear();
        refresh();
    });
    connect(m_addons, &AddonList::messageRequested, this, &Page::messageRequested);
    connect(m_addons, &AddonList::activationRequested, this,
            [this](const Addon& addon) { setPlugins({addon.name}, true); });
}

void PluginsPage::refresh()
{
    const QString directory = m_context.paths.omzDirectory + QLatin1Char('\n') + m_context.paths.customDirectory;
    if (directory != m_directory) {
        m_directory = directory;
        m_addons->refresh();
        load();
        return;
    }
    const QSignalBlocker blocker(m_table);
    const auto enabled = m_context.plugins();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto* item = m_table->item(row, 0);
        item->setCheckState(enabled.contains(item->text()) ? Qt::Checked : Qt::Unchecked);
    }
    updateSummary();
}

void PluginsPage::load()
{
    m_summary->setText(tr("Reading the plugins…"));
    struct Row
    {
        PluginInfo plugin;
        QStringList missing;
    };
    runAsync(
        this,
        [paths = m_context.paths, runner = m_context.runner] {
            QList<Row> rows;
            for (const auto& plugin : PluginRepository(paths).list()) {
                Row row{plugin, {}};
                for (const auto& program : plugin.requiredPrograms) {
                    if (runner->findExecutable(program).isEmpty()) {
                        row.missing.append(program);
                    }
                }
                rows.append(row);
            }
            return rows;
        },
        [this](const QList<Row>& rows) {
            {
                const QSignalBlocker blocker(m_table);
                const auto enabled = m_context.plugins();
                m_plugins.clear();
                m_table->setRowCount(static_cast<int>(rows.size()));
                for (int i = 0; i < rows.size(); ++i) {
                    const auto& [plugin, missing] = rows.at(i);
                    m_plugins.append(plugin);
                    m_table->setItem(i, 0, makeCheckCell(plugin.name, enabled.contains(plugin.name)));
                    m_table->setItem(i, 1, makeCell(plugin.description));
                    auto* needs = makeCell(missing.join(QStringLiteral(", ")));
                    if (!missing.isEmpty()) {
                        const auto command = m_context.system.installCommand(
                            {m_context.system.packageFor(missing.first())});
                        needs->setToolTip(tr("Not installed: %1. To install it: %2")
                                              .arg(missing.join(QStringLiteral(", ")), command.join(QLatin1Char(' '))));
                    }
                    m_table->setItem(i, 2, needs);
                }
            }
            applyFilter();
            if (!m_pendingSelection.isEmpty()) {
                select(std::exchange(m_pendingSelection, {}));
            }
        });
}

void PluginsPage::applyFilter()
{
    const QString text = m_search->text().trimmed();
    const int kind = m_filter->currentIndex();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const bool active = m_table->item(row, 0)->checkState() == Qt::Checked;
        const bool missing = !m_table->item(row, 2)->text().isEmpty();
        const bool matches = m_plugins.at(row).name.contains(text, Qt::CaseInsensitive) ||
                             m_plugins.at(row).description.contains(text, Qt::CaseInsensitive);
        const bool accepted = kind == 0 || (kind == 1 && active) || (kind == 2 && !active) ||
                              (kind == 3 && !active && !missing) || (kind == 4 && missing) ||
                              (kind == 5 && m_plugins.at(row).custom);
        m_table->setRowHidden(row, !(matches && accepted));
    }
    updateSummary();
}

void PluginsPage::updateSummary()
{
    int shown = 0;
    int active = 0;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        shown += m_table->isRowHidden(row) ? 0 : 1;
        active += m_table->item(row, 0)->checkState() == Qt::Checked ? 1 : 0;
    }
    QString text = tr("Shown: %1 of %2. Active: %3.").arg(shown).arg(m_table->rowCount()).arg(active);
    if (m_context.session.working().plugins().dynamic) {
        text += QLatin1Char(' ') +
                (m_context.shell() ? tr("Your ~/.zshrc computes a part of the list.")
                                   : tr("Your ~/.zshrc computes a part of the list: the shell is being read…"));
    }
    m_summary->setText(text);
}

void PluginsPage::setVisiblePlugins(bool enabled)
{
    QStringList names;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const bool active = m_table->item(row, 0)->checkState() == Qt::Checked;
        if (!m_table->isRowHidden(row) && active != enabled) {
            names.append(m_table->item(row, 0)->text());
        }
    }
    if (enabled && names.size() > 20 &&
        QMessageBox::question(this, tr("Enable all shown"),
                              tr("Enable %1 plugins? The shell will start much slower, and some plugins "
                                 "replace the aliases of others.").arg(names.size())) != QMessageBox::Yes) {
        return;
    }
    setPlugins(names, enabled);
}

void PluginsPage::setPlugins(const QStringList& names, bool enabled)
{
    if (names.isEmpty()) {
        return;
    }
    const QString subject = names.size() == 1 ? names.first() : tr("%1 plugins").arg(names.size());
    stage(enabled ? tr("Enable %1").arg(subject) : tr("Disable %1").arg(subject),
          [names, enabled](ZshrcDocument& document) -> Status {
              for (const auto& name : names) {
                  if (!enabled) {
                      document.disablePlugin(name);
                  } else if (auto status = document.enablePlugin(name); !status) {
                      return status;
                  }
              }
              return {};
          });
    refresh();
}

void PluginsPage::select(const QString& name)
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (m_table->item(row, 0)->text() == name) {
            m_table->setCurrentCell(row, 0);
            return;
        }
    }
    m_pendingSelection = name; // The list is not ready yet.
}

void PluginsPage::showPlugin(int row)
{
    if (row < 0 || row >= m_plugins.size()) {
        return;
    }
    const auto& plugin = m_plugins.at(row);
    const PluginRepository repository(m_context.paths);
    const auto aliases = repository.aliases(plugin);
    QString markdown = repository.readme(plugin);
    if (markdown.isEmpty()) {
        markdown = QStringLiteral("# %1\n\n%2\n").arg(plugin.name, tr("This plugin has no documentation."));
    }
    m_details->setMarkdown(markdown);
    if (!aliases.isEmpty()) {
        QString html = QStringLiteral("<h3>%1</h3><table cellpadding=\"3\">").arg(tr("Aliases found in the code"));
        for (const auto& alias : aliases) {
            html += QStringLiteral("<tr><td><code>%1</code></td><td><code>%2</code></td></tr>")
                        .arg(alias.name.toHtmlEscaped(), alias.value.toHtmlEscaped());
        }
        QTextCursor cursor(m_details->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertBlock();
        cursor.insertHtml(html + QStringLiteral("</table>"));
    }
    m_details->moveCursor(QTextCursor::Start);
}

} // namespace zshmgr
