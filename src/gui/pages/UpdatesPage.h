/// @file UpdatesPage.h
#pragma once

#include "core/OmzManager.h"
#include "gui/pages/Page.h"

#include <functional>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace zshmgr {

class SettingRow;

/// Automatic and manual updates of Oh My Zsh.
class UpdatesPage final : public Page
{
    Q_OBJECT

public:
    explicit UpdatesPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void showStatus(const OmzStatus& status, const QStringList& commits);
    void run(const QString& progress, std::function<Result<QString>()> work);
    [[nodiscard]] OmzManager manager() const { return {m_context.runner, m_context.paths}; }

    QLabel* m_state;
    QLabel* m_details;
    QPushButton* m_check;
    QPushButton* m_update;
    QPushButton* m_install;
    QSpinBox* m_cooldown;
    QPlainTextEdit* m_commits;
    QList<SettingRow*> m_rows;
    bool m_busy{false};
};

} // namespace zshmgr
