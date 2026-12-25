/// @file ModulesPage.h
#pragma once

#include "core/ModuleCatalog.h"
#include "gui/pages/Page.h"

#include <QMap>

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace zshmgr {

/// Selection of the binary modules of zsh and of its optional functions.
class ModulesPage final : public Page
{
    Q_OBJECT

public:
    explicit ModulesPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

private:
    void rebuild();
    void applyFilter();

    /// Tries the modules in a disposable shell, then stages those that work.
    void setModes(const QList<ZshModule>& modules, ModuleMode mode);
    void setAllShown(ModuleMode mode);
    void setAllFunctions(bool enabled);

    QLineEdit* m_search;
    QComboBox* m_category;
    QLabel* m_summary;
    QTableWidget* m_table;
    QTableWidget* m_functions;
    QList<ZshModule> m_modules;
    QStringList m_installed;
    QList<QComboBox*> m_combos;
};

} // namespace zshmgr
