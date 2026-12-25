#include "gui/MainWindow.h"

#include "gui/Theme.h"
#include "gui/dialogs/Dialogs.h"
#include "gui/help/HelpPanel.h"
#include "gui/pages/AliasesPage.h"
#include "gui/pages/BackupsPage.h"
#include "gui/pages/EnvironmentPage.h"
#include "gui/pages/FilesPage.h"
#include "gui/pages/HealthPage.h"
#include "gui/pages/HistoryPage.h"
#include "gui/pages/KeysPage.h"
#include "gui/pages/ModulesPage.h"
#include "gui/pages/OptionsPage.h"
#include "gui/pages/OverviewPage.h"
#include "gui/pages/PluginsPage.h"
#include "gui/pages/PreferencesPage.h"
#include "gui/pages/SettingsPage.h"
#include "gui/pages/ShellPage.h"
#include "gui/pages/ThemesPage.h"
#include "gui/pages/UpdatesPage.h"
#include "gui/widgets/Widgets.h"

#include <QApplication>
#include <QCloseEvent>
#include <QListWidget>
#include <QMessageBox>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>

namespace zshmgr {

using namespace std::chrono_literals;

MainWindow::MainWindow(AppContext& context, QWidget* parent)
    : QMainWindow(parent), m_context(context)
{
    setWindowTitle(tr("Zsh Manager"));
    setMinimumSize(520, 420);

    auto* central = new QWidget;
    auto* columns = new QHBoxLayout(central);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(0);
    m_sidebar = createSidebar();
    columns->addWidget(m_sidebar);

    auto* main = new QVBoxLayout;
    main->setSpacing(0);
    main->addWidget(createBanner());
    m_stack = new QStackedWidget;
    main->addWidget(m_stack, 1);
    main->addWidget(createPendingBar());
    columns->addLayout(main, 1);

    m_help = new HelpPanel;
    m_help->setFixedWidth(340);
    m_help->hide();
    columns->addWidget(m_help);
    setCentralWidget(central);

    addPage(new OverviewPage(context));
    addPage(new ThemesPage(context));
    addPage(new PluginsPage(context));
    addPage(new ModulesPage(context));
    addPage(new AliasesPage(context));
    addPage(new SettingsPage(context));
    addPage(new OptionsPage(context));
    addPage(new HistoryPage(context));
    addPage(new KeysPage(context));
    addPage(new EnvironmentPage(context));
    addPage(new FilesPage(context));
    addPage(new HealthPage(context));
    addPage(new UpdatesPage(context));
    addPage(new ShellPage(context));
    addPage(new BackupsPage(context));
    auto* preferences = new PreferencesPage(context);
    addPage(preferences);
    connect(preferences, &PreferencesPage::themeChanged, this, &MainWindow::themeChanged);

    connect(m_navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0) {
            m_stack->setCurrentIndex(row);
            refreshCurrentPage();
            if (m_help->isVisible()) {
                m_help->showTopic(m_pages.at(row)->id());
            }
        }
    });
    connect(m_help, &HelpPanel::closeRequested, m_help, &QWidget::hide);
    connect(&context.session, &ConfigSession::changed, this, [this] {
        updatePending();
        refreshCurrentPage();
    });
    connect(&context, &AppContext::shellChanged, this, &MainWindow::refreshCurrentPage);
    connect(&context, &AppContext::externalChange, this, [this] {
        showBanner(m_context.session.pending().isEmpty()
                       ? tr("~/.zshrc was modified by another program. The new version is displayed.")
                       : tr("~/.zshrc was modified by another program. Your pending changes now apply to the new version."));
        refreshCurrentPage();
    });
    connect(&context, &AppContext::configurationError, this,
            [this](const Error& error) { showBanner(error.fullText()); });
    connect(new QShortcut(QKeySequence::HelpContents, this), &QShortcut::activated, this,
            &MainWindow::toggleHelp);
    connect(new QShortcut(QKeySequence::Save, this), &QShortcut::activated, this,
            &MainWindow::applyPending);
    connect(new QShortcut(QKeySequence::Undo, this), &QShortcut::activated, this,
            [this] { m_context.session.undo(); });
    connect(new QShortcut(QKeySequence::Quit, this), &QShortcut::activated, qApp,
            &QCoreApplication::quit);

    m_navigation->setCurrentRow(0);
    updatePending();
    m_banner->hide();
    if (!restoreGeometry(QSettings().value(QStringLiteral("geometry")).toByteArray())) {
        resize(1120, 760);
    }
}

QWidget* MainWindow::createSidebar()
{
    auto* sidebar = new QFrame;
    sidebar->setObjectName(QStringLiteral("sidebar"));
    auto* layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(0, 16, 0, 12);
    m_brand = new QLabel(tr("Zsh Manager"));
    m_brand->setObjectName(QStringLiteral("cardTitle"));
    m_brand->setContentsMargins(20, 0, 0, 8);
    layout->addWidget(m_brand);
    m_navigation = new QListWidget;
    m_navigation->setIconSize({20, 20});
    m_navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_navigation->setAccessibleName(tr("Navigation"));
    layout->addWidget(m_navigation, 1);

    const auto addButton = [&](const QString& icon, const QString& text, const QString& toolTip,
                               auto slot) {
        auto* button = new QToolButton;
        button->setIcon(Theme::icon(icon));
        button->setIconSize({20, 20});
        button->setText(text);
        button->setToolTip(toolTip);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        connect(button, &QToolButton::clicked, this, slot);
        auto* row = new QHBoxLayout;
        row->setContentsMargins(12, 0, 8, 0);
        row->addWidget(button);
        row->addStretch();
        layout->addLayout(row);
        return button;
    };
    m_helpButton = addButton(QStringLiteral("help"), tr("Help"), tr("Show the help (F1)"),
                             &MainWindow::toggleHelp);
    m_aboutButton = addButton(QStringLiteral("about"), tr("About"),
                              tr("Version, license and project page"), &MainWindow::openAbout);
    return sidebar;
}

QWidget* MainWindow::createBanner()
{
    auto* holder = new QWidget;
    auto* holderLayout = new QVBoxLayout(holder);
    holderLayout->setContentsMargins(24, 16, 24, 0);
    auto* banner = new QFrame;
    banner->setObjectName(QStringLiteral("banner"));
    auto* layout = new QHBoxLayout(banner);
    layout->setContentsMargins(14, 8, 8, 8);
    m_bannerText = textLabel({});
    layout->addWidget(m_bannerText, 1);
    auto* close = new QToolButton;
    close->setIcon(Theme::icon(QStringLiteral("close")));
    close->setToolTip(tr("Hide this message"));
    layout->addWidget(close);
    holderLayout->addWidget(banner);
    connect(close, &QToolButton::clicked, holder, &QWidget::hide);
    m_banner = holder;
    return holder;
}

QWidget* MainWindow::createPendingBar()
{
    auto* column = new QWidget;
    auto* layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_message = mutedLabel({});
    m_message->setContentsMargins(24, 6, 24, 6);
    m_message->hide();
    layout->addWidget(m_message);

    m_pendingBar = new QFrame;
    m_pendingBar->setObjectName(QStringLiteral("pendingBar"));
    auto* row = new QHBoxLayout(m_pendingBar);
    row->setContentsMargins(24, 10, 24, 10);
    m_pendingText = textLabel({});
    m_discard = new QPushButton(tr("Discard"));
    m_save = primaryButton(tr("Save…"));
    m_save->setToolTip(tr("Shows the lines that will change, then saves them (Ctrl+S)"));
    row->addWidget(m_pendingText, 1);
    row->addWidget(m_discard);
    row->addWidget(m_save);
    connect(m_discard, &QPushButton::clicked, this, [this] { m_context.session.discard(); });
    connect(m_save, &QPushButton::clicked, this, &MainWindow::applyPending);
    layout->addWidget(m_pendingBar);
    return column;
}

void MainWindow::addPage(Page* page)
{
    auto* item = new QListWidgetItem(Theme::icon(page->id()), page->title(), m_navigation);
    item->setToolTip(page->title());
    m_pages.append(page);
    m_stack->addWidget(page);
    connect(page, &Page::pageRequested, this, &MainWindow::showPage);
    connect(page, &Page::messageRequested, this, &MainWindow::showMessage);
    connect(page, &Page::helpKeyRequested, this, [this](const QString& key) {
        m_help->showEntry(key);
        m_help->show();
    });
}

void MainWindow::showPage(const QString& id)
{
    for (int i = 0; i < m_pages.size(); ++i) {
        if (m_pages.at(i)->id() == id) {
            m_navigation->setCurrentRow(i);
            return;
        }
    }
}

Page* MainWindow::page(const QString& id) const
{
    for (auto* page : m_pages) {
        if (page->id() == id) {
            return page;
        }
    }
    return nullptr;
}

QStringList MainWindow::pageIds() const
{
    QStringList ids;
    for (const auto* page : m_pages) {
        ids.append(page->id());
    }
    return ids;
}

void MainWindow::refreshCurrentPage()
{
    const int index = m_stack->currentIndex();
    if (index >= 0) {
        m_pages.at(index)->refresh();
    }
}

void MainWindow::updatePending()
{
    const auto& pending = m_context.session.pending();
    m_pendingBar->setVisible(!pending.isEmpty());
    if (!pending.isEmpty()) {
        m_pendingText->setText(tr("Pending changes: %1. Last: %2. Nothing is written yet.")
                                   .arg(pending.size())
                                   .arg(pending.last().description));
    }
}

void MainWindow::showBanner(const QString& text)
{
    m_bannerText->setText(text);
    m_banner->show();
}

void MainWindow::applyPending()
{
    if (m_context.session.pending().isEmpty()) {
        return;
    }
    if (ReviewDialog(m_context.session, this).exec() != QDialog::Accepted) {
        return;
    }
    if (const auto status = m_context.session.apply(); !status) {
        showError(this, status.error());
        return;
    }
    showMessage(tr("~/.zshrc was saved, with a backup of the previous version. Open terminals use it after: exec zsh"));
}

void MainWindow::present()
{
    show();
    setWindowState(windowState() & ~Qt::WindowMinimized);
    raise();
    activateWindow();
    if (!m_context.shell() && !m_context.isProbing()) {
        m_context.probe();
    }
}

void MainWindow::openAbout()
{
    AboutDialog(this).exec();
}

void MainWindow::toggleHelp()
{
    if (m_help->isVisible()) {
        m_help->hide();
        return;
    }
    m_help->showTopic(m_pages.at(m_stack->currentIndex())->id());
    m_help->show();
}

void MainWindow::showMessage(const QString& text)
{
    m_message->setText(text);
    m_message->show();
    QTimer::singleShot(8s, m_message, [this, text] {
        if (m_message->text() == text) {
            m_message->hide();
        }
    });
}

void MainWindow::setCompact(bool compact)
{
    m_sidebar->setFixedWidth(compact ? 60 : 230);
    m_brand->setVisible(!compact);
    const auto style = compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon;
    m_helpButton->setToolButtonStyle(style);
    m_aboutButton->setToolButtonStyle(style);
    for (int i = 0; i < m_pages.size(); ++i) {
        m_navigation->item(i)->setText(compact ? QString() : m_pages.at(i)->title());
    }
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    setCompact(event->size().width() < 880);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    QSettings().setValue(QStringLiteral("geometry"), saveGeometry());
    if (m_hideOnClose) {
        // The process stays alive, so pending changes are kept.
        hide();
        event->ignore();
        return;
    }
    if (!m_context.session.pending().isEmpty() &&
        QMessageBox::question(this, tr("Unsaved changes"),
                              tr("Quit without saving the changes?")) !=
            QMessageBox::Yes) {
        event->ignore();
        return;
    }
    event->accept();
    QCoreApplication::quit();
}

} // namespace zshmgr
