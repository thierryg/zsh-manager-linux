/// @file OverviewPage.h
#pragma once

#include "gui/pages/Page.h"

class QLabel;

namespace zshmgr {

class TerminalView;

/// Summary of the configuration, with shortcuts to the other pages.
class OverviewPage final : public Page
{
    Q_OBJECT

public:
    explicit OverviewPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void updateTheme();
    void updateHealth();
    void updateHistory();

    TerminalView* m_prompt;
    QLabel* m_theme;
    QLabel* m_score{nullptr};
    QLabel* m_scoreDetail{nullptr};
    QLabel* m_plugins{nullptr};
    QLabel* m_pluginsDetail{nullptr};
    QLabel* m_startup{nullptr};
    QLabel* m_startupDetail{nullptr};
    QLabel* m_history{nullptr};
    QLabel* m_historyDetail{nullptr};
    QLabel* m_update{nullptr};
    QLabel* m_updateDetail{nullptr};
    QLabel* m_login{nullptr};
    QLabel* m_loginDetail{nullptr};
    QLabel* m_file;
    QLabel* m_system;
    QString m_shownTheme;
    int m_generation{0};
};

} // namespace zshmgr
