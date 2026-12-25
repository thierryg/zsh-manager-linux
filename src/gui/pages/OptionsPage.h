/// @file OptionsPage.h
#pragma once

#include "gui/pages/Page.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace zshmgr {

/// Every shell option of zsh, with its value in the file and in a new shell.
class OptionsPage final : public Page
{
    Q_OBJECT

public:
    explicit OptionsPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;
    void search(const QString& text);

private:
    void applyFilter();

    QLineEdit* m_search;
    QComboBox* m_category;
    QComboBox* m_state;
    QLabel* m_summary;
    QTableWidget* m_table;
    QList<QComboBox*> m_combos;
};

} // namespace zshmgr
