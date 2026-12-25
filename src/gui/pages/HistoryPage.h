/// @file HistoryPage.h
#pragma once

#include "core/HistoryFile.h"
#include "gui/pages/Page.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace zshmgr {

class SettingRow;

/// Settings of the history, repair of the file and search in the commands.
class HistoryPage final : public Page
{
    Q_OBJECT

public:
    explicit HistoryPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void load();
    void display();
    void change(Result<qsizetype> (HistoryFile::*operation)() const, const QString& message);
    [[nodiscard]] HistoryFile file() const
    {
        return {m_context.paths.historyFile, m_context.session.backups()};
    }

    QLabel* m_summary;
    QLabel* m_details;
    QPushButton* m_stamp;
    QPushButton* m_clean;
    QTableWidget* m_top;
    QLineEdit* m_search;
    QTableWidget* m_commands;
    QList<SettingRow*> m_rows;
    QList<HistoryEntry> m_entries;
    int m_generation{0};
};

} // namespace zshmgr
