/// @file BackupsPage.h
#pragma once

#include "core/BackupManager.h"
#include "gui/pages/Page.h"

class QLabel;
class QPushButton;
class QTableWidget;

namespace zshmgr {

class DiffView;

/// Saved versions of the files, with comparison and restoration.
class BackupsPage final : public Page
{
    Q_OBJECT

public:
    explicit BackupsPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    [[nodiscard]] const Backup* current() const;
    void compare();
    void restore();

    QTableWidget* m_table;
    DiffView* m_diff;
    QLabel* m_note;
    QPushButton* m_restore;
    QPushButton* m_delete;
    QList<Backup> m_backups;
};

} // namespace zshmgr
