/// @file PreferencesPage.h
#pragma once

#include "gui/pages/Page.h"

class QCheckBox;

namespace zshmgr {

/// Preferences of the application itself.
class PreferencesPage final : public Page
{
    Q_OBJECT

public:
    explicit PreferencesPage(AppContext& context, QWidget* parent = nullptr);
    void refresh() override;

signals:
    void themeChanged();

private:
    QCheckBox* m_autostart;
    QCheckBox* m_closeToTray;
};

} // namespace zshmgr
