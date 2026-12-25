/// @file TrayController.h
#pragma once

#include "gui/AppContext.h"

#include <QMenu>
#include <QSystemTrayIcon>

namespace zshmgr {

class MainWindow;

/// Tray icon: shortcuts to the pages, quick theme choice and notifications.
class TrayController final : public QObject
{
    Q_OBJECT

public:
    TrayController(AppContext& context, MainWindow& window, QObject* parent = nullptr);

    void show() { m_icon.show(); }
    [[nodiscard]] QMenu& menu() { return m_menu; }

private:
    void updateState();
    void checkUpdates();
    void notify(const QString& text);

    AppContext& m_context;
    MainWindow& m_window;
    QMenu m_menu;
    QAction* m_theme{nullptr};
    QAction* m_updates{nullptr};
    QSystemTrayIcon m_icon;
    QTimer m_updateTimer;
    int m_behind{0};
};

} // namespace zshmgr
