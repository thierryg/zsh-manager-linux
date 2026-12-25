/// @file KeysPage.h
#pragma once

#include "gui/pages/Page.h"

class QComboBox;
class QPushButton;
class QTableWidget;

namespace zshmgr {

class KeyCaptureEdit;
class SettingRow;

/// Key bindings of the line editor.
class KeysPage final : public Page
{
    Q_OBJECT

public:
    explicit KeysPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void refreshSuggestions();

    QList<SettingRow*> m_rows;
    QTableWidget* m_table;
    KeyCaptureEdit* m_sequence;
    QComboBox* m_widget;
    QTableWidget* m_suggestions;
    QPushButton* m_add;
};

} // namespace zshmgr
