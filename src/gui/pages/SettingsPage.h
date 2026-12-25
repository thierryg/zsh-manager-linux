/// @file SettingsPage.h
#pragma once

#include "gui/pages/Page.h"

class QComboBox;
class QLineEdit;
class QListWidget;

namespace zshmgr {

class SettingRow;

/// Every setting of the catalog, by group.
class SettingsPage final : public Page
{
    Q_OBJECT

public:
    explicit SettingsPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;
    void search(const QString& text);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void rebuild();

    QLineEdit* m_search;
    QListWidget* m_groups;
    QComboBox* m_compactGroups;
    QVBoxLayout* m_rowsLayout;
    QList<SettingRow*> m_rows;
};

} // namespace zshmgr
