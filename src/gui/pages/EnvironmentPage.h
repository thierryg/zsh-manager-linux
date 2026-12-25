/// @file EnvironmentPage.h
#pragma once

#include "gui/pages/Page.h"

class QLineEdit;
class QListWidget;
class QTableWidget;

namespace zshmgr {

/// Search path, exported variables and named directories.
class EnvironmentPage final : public Page
{
    Q_OBJECT

public:
    explicit EnvironmentPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    QWidget* createPathCard();
    QWidget* createVariablesCard();
    QWidget* createDirectoriesCard();
    void setEntries(const QStringList& entries);

    QListWidget* m_entries{nullptr};
    QLineEdit* m_entry{nullptr};
    QTableWidget* m_path{nullptr};
    QTableWidget* m_variables{nullptr};
    QLineEdit* m_name{nullptr};
    QLineEdit* m_value{nullptr};
    QTableWidget* m_directories{nullptr};
    QLineEdit* m_directoryName{nullptr};
    QLineEdit* m_directoryPath{nullptr};
};

} // namespace zshmgr
