/// @file ShellPage.h
#pragma once

#include "gui/pages/Page.h"

class QLabel;
class QPushButton;
class QTableWidget;

namespace zshmgr {

/// Default shell of the current user and of the other users.
class ShellPage final : public Page
{
    Q_OBJECT

public:
    explicit ShellPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void updateButtons();
    [[nodiscard]] QStringList selected() const;
    void change(const QStringList& users, bool enable);

    QLabel* m_state;
    QPushButton* m_mine;
    QTableWidget* m_table;
    QPushButton* m_enable;
    QPushButton* m_restore;
    bool m_busy{false};
};

} // namespace zshmgr
