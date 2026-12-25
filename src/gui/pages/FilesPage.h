/// @file FilesPage.h
#pragma once

#include "core/StartupFiles.h"
#include "gui/pages/Page.h"

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace zshmgr {

/// Text editor for the startup files and the scripts of the custom directory.
class FilesPage final : public Page
{
    Q_OBJECT

public:
    explicit FilesPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void open(int index);
    void save();
    void create();
    [[nodiscard]] StartupFiles files() const { return {m_context.runner, m_context.paths}; }
    [[nodiscard]] bool confirmLoss();

    QComboBox* m_choice;
    QLabel* m_description;
    QPlainTextEdit* m_editor;
    QLabel* m_result;
    QPushButton* m_save;
    QList<StartupFile> m_files;
    int m_current{0};
};

} // namespace zshmgr
