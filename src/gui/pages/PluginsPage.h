/// @file PluginsPage.h
#pragma once

#include "core/Plugins.h"
#include "gui/pages/Page.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;
class QTextBrowser;

namespace zshmgr {

class AddonList;

/// Selection of the Oh My Zsh plugins, with their documentation.
class PluginsPage final : public Page
{
    Q_OBJECT

public:
    explicit PluginsPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

    /// Shows the documentation of a plugin.
    void select(const QString& name);

private:
    void load();
    void applyFilter();
    void updateSummary();
    void setVisiblePlugins(bool enabled);
    void setPlugins(const QStringList& names, bool enabled);
    void showPlugin(int row);

    QLineEdit* m_search;
    QComboBox* m_filter;
    QLabel* m_summary;
    QTableWidget* m_table;
    QTextBrowser* m_details;
    AddonList* m_addons;
    QList<PluginInfo> m_plugins;
    QString m_directory;
    QString m_pendingSelection;
};

} // namespace zshmgr
