/// @file HealthPage.h
#pragma once

#include "gui/pages/Page.h"

class QLabel;
class QPushButton;

namespace zshmgr {

/// Result of the sanity check, with corrections.
class HealthPage final : public Page
{
    Q_OBJECT

public:
    explicit HealthPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void display(const QList<Finding>& findings);
    bool fix(const Finding& finding);

    QLabel* m_score;
    QLabel* m_summary;
    QPushButton* m_fixAll;
    QVBoxLayout* m_list;
    QList<Finding> m_findings;
    int m_generation{0};
};

} // namespace zshmgr
