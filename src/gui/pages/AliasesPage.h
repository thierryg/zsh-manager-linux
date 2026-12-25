/// @file AliasesPage.h
#pragma once

#include "gui/pages/Page.h"

class QComboBox;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace zshmgr {

/// Aliases of the file, suggestions, and aliases that come from plugins.
class AliasesPage final : public Page
{
    Q_OBJECT

public:
    explicit AliasesPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void refreshSuggestions();
    void refreshInherited();
    void saveAlias();
    void removeSelected();
    void addSuggestions();

    QTableWidget* m_table;
    QComboBox* m_kind;
    QLineEdit* m_name;
    QLineEdit* m_command;
    QTableWidget* m_suggestions;
    QPushButton* m_add;
    QLineEdit* m_search;
    QTableWidget* m_inherited;
};

} // namespace zshmgr
