/// @file MainWindow.h
#pragma once

#include "gui/AppContext.h"

#include <QMainWindow>

class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QToolButton;

namespace zshmgr {

class HelpPanel;
class Page;

/// Main window: navigation, pages, notices, pending changes and help.
class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(AppContext& context, QWidget* parent = nullptr);

    /// Shows a page by identifier.
    void showPage(const QString& id);
    [[nodiscard]] QStringList pageIds() const;
    [[nodiscard]] Page* page(const QString& id) const;

    /// Shows the window and starts reading the state of the shell.
    void present();

    /// Set to false to quit when the window closes.
    void setHideOnClose(bool hide) { m_hideOnClose = hide; }

public slots:
    void openAbout();
    void toggleHelp();
    void showMessage(const QString& text);

signals:
    void themeChanged();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* createSidebar();
    QWidget* createBanner();
    QWidget* createPendingBar();
    void addPage(Page* page);
    void updatePending();
    void showBanner(const QString& text);
    void applyPending();
    void refreshCurrentPage();
    void setCompact(bool compact);

    AppContext& m_context;
    QWidget* m_sidebar{nullptr};
    QLabel* m_brand{nullptr};
    QListWidget* m_navigation{nullptr};
    QToolButton* m_helpButton{nullptr};
    QToolButton* m_aboutButton{nullptr};
    QStackedWidget* m_stack{nullptr};
    QWidget* m_banner{nullptr};
    QLabel* m_bannerText{nullptr};
    QWidget* m_pendingBar{nullptr};
    QLabel* m_pendingText{nullptr};
    QPushButton* m_discard{nullptr};
    QPushButton* m_save{nullptr};
    QLabel* m_message{nullptr};
    HelpPanel* m_help{nullptr};
    QList<Page*> m_pages;
    bool m_hideOnClose{false};
};

} // namespace zshmgr
