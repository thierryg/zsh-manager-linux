#include "gui/Theme.h"

#include <QApplication>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>
#include <QSvgRenderer>

namespace zshmgr {
namespace {

Theme::Colors g_colors;
bool g_dark = false;

Theme::Colors lightColors()
{
    return {QColor(0xf4f5f7), QColor(0xffffff), QColor(0xeceff3), QColor(0xd5dae1),
            QColor(0x1d2430), QColor(0x5b6675), QColor(0x0b6e5f), QColor(0xffffff),
            QColor(0x1f7a45), QColor(0x2563a8), QColor(0x96600a), QColor(0xb3261e)};
}

Theme::Colors darkColors()
{
    return {QColor(0x16191e), QColor(0x1f2329), QColor(0x2a2f37), QColor(0x3a414c),
            QColor(0xe6e9ee), QColor(0x9aa5b4), QColor(0x4fd1b5), QColor(0x0d1b18),
            QColor(0x5fc98a), QColor(0x74b0f0), QColor(0xe5b04f), QColor(0xf2867e)};
}

QString styleSheet(const Theme::Colors& c)
{
    QString sheet = QStringLiteral(R"(
QMainWindow, QDialog, QWizard, QWizardPage, #page, #pageContent { background: @window; }
QToolTip { background: @surface; color: @text; border: 1px solid @border; padding: 4px; }
#sidebar { background: @surface; border: none; border-right: 1px solid @border; }
#sidebar QListWidget { background: transparent; border: none; outline: none; }
#sidebar QListWidget::item { padding: 8px 10px; margin: 1px 8px; border-radius: 6px; }
#sidebar QListWidget::item:hover { background: @raised; }
#sidebar QListWidget::item:selected { background: @raised; color: @accent; }
#card { background: @surface; border: 1px solid @border; border-radius: 8px; }
#cardTitle { font-weight: 600; }
#pageTitle { font-size: 20px; font-weight: 600; }
#muted { color: @muted; }
#mono { font-family: monospace; color: @muted; }
#errorText { color: @error; }
#figure { font-size: 26px; font-weight: 600; }
#banner { background: @surface; border: 1px solid @warning; border-radius: 8px; }
#pendingBar { background: @surface; border-top: 1px solid @border; }
#helpPanel { background: @surface; border-left: 1px solid @border; }
#row { border: none; border-bottom: 1px solid @border; }
#themeCard { background: @surface; border: 1px solid @border; border-radius: 8px; }
#themeCard:hover { border-color: @muted; }
#themeCard[selected="true"] { border: 2px solid @accent; }
#badge { color: @muted; font-size: 11px; }
#row[pending="true"] { border-left: 3px solid @accent; }
QPushButton { background: @raised; border: 1px solid @border; border-radius: 6px;
              padding: 6px 14px; }
QPushButton:hover { border-color: @muted; }
QPushButton:pressed { background: @border; }
QPushButton:focus, QToolButton:focus { border-color: @accent; }
QPushButton:disabled { color: @muted; background: @window; }
QPushButton[primary="true"] { background: @accent; color: @accentText; border-color: @accent;
                              font-weight: 600; }
QPushButton[primary="true"]:disabled { background: @raised; color: @muted;
                                       border-color: @border; }
QToolButton { background: transparent; border: 1px solid transparent; border-radius: 6px;
              padding: 5px; }
QToolButton:hover { background: @raised; }
QLineEdit, QComboBox, QPlainTextEdit, QTextBrowser, QTableWidget, QListWidget {
    background: @surface; border: 1px solid @border; border-radius: 6px;
    selection-background-color: @accent; selection-color: @accentText; }
QLineEdit, QComboBox { padding: 5px 8px; min-height: 20px; }
QLineEdit:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: @accent; }
QLineEdit[invalid="true"] { border-color: @error; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox::down-arrow { image: url(:/zsh-manager/icons/chevron.svg); width: 12px; height: 12px;
    margin-right: 8px; }
QComboBox QAbstractItemView { background: @surface; border: 1px solid @border;
    selection-background-color: @raised; selection-color: @text; outline: none; }
QTableWidget { gridline-color: @border; alternate-background-color: @window; }
QTableWidget::item { padding: 4px 6px; }
QHeaderView::section { background: @raised; color: @muted; border: none;
    border-bottom: 1px solid @border; padding: 6px; font-weight: 600; text-align: left; }
#categories { outline: none; }
#categories::item { padding-left: 10px; margin: 1px 4px; border-radius: 5px; }
#categories::item:selected { background: @raised; color: @accent; }
QTabWidget::pane { border: none; }
QTabBar::tab { padding: 8px 14px; border-bottom: 2px solid transparent; color: @muted; }
QTabBar::tab:selected { color: @text; border-bottom-color: @accent; }
QScrollArea { border: none; background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; }
QScrollBar::handle:vertical { background: @border; border-radius: 5px; min-height: 30px; }
QScrollBar:horizontal { background: transparent; height: 10px; }
QScrollBar::handle:horizontal { background: @border; border-radius: 5px; min-width: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
)");
    const QList<QPair<QString, QColor>> variables{
        {QStringLiteral("@accentText"), c.accentText}, {QStringLiteral("@accent"), c.accent},
        {QStringLiteral("@window"), c.window},         {QStringLiteral("@surface"), c.surface},
        {QStringLiteral("@raised"), c.raised},         {QStringLiteral("@border"), c.border},
        {QStringLiteral("@text"), c.text},             {QStringLiteral("@muted"), c.muted},
        {QStringLiteral("@warning"), c.warning},       {QStringLiteral("@error"), c.error},
    };
    for (const auto& [name, color] : variables) {
        sheet.replace(name, color.name());
    }
    return sheet;
}

/// Original icons on a 24 x 24 grid, drawn with strokes only.
const QHash<QString, QString>& iconShapes()
{
    static const QHash<QString, QString> shapes{
        {QStringLiteral("overview"), QStringLiteral("<rect x='3' y='3' width='8' height='8' rx='1.5'/><rect x='13' y='3' width='8' height='5' rx='1.5'/><rect x='13' y='11' width='8' height='10' rx='1.5'/><rect x='3' y='14' width='8' height='7' rx='1.5'/>")},
        {QStringLiteral("themes"), QStringLiteral("<path d='M12 3a9 9 0 1 0 0 18c1.5 0 2-1 1.6-2.2-.5-1.4.3-2.8 1.9-2.8H18a3 3 0 0 0 3-3c0-5.5-4-10-9-10z'/><circle cx='7.5' cy='11' r='1'/><circle cx='11' cy='7' r='1'/><circle cx='15.5' cy='8.5' r='1'/>")},
        {QStringLiteral("plugins"), QStringLiteral("<path d='M9 3v5M15 3v5M6 8h12v4a6 6 0 0 1-12 0zM12 18v3'/>")},
        {QStringLiteral("modules"), QStringLiteral("<path d='M12 3l8 4.5v9L12 21l-8-4.5v-9zM4 7.5l8 4.5 8-4.5M12 12v9'/>")},
        {QStringLiteral("options"), QStringLiteral("<rect x='3' y='5' width='18' height='6' rx='3'/><circle cx='6.5' cy='8' r='1.2'/><rect x='3' y='14' width='18' height='6' rx='3'/><circle cx='17.5' cy='17' r='1.2'/>")},
        {QStringLiteral("history"), QStringLiteral("<path d='M4 5v5h5M4.5 10a8 8 0 1 1-.5 4M12 8v4.5l3 2'/>")},
        {QStringLiteral("keys"), QStringLiteral("<rect x='2.5' y='6' width='19' height='12' rx='2'/><path d='M6 10h.1M10 10h.1M14 10h.1M18 10h.1M7.5 14h9'/>")},
        {QStringLiteral("environment"), QStringLiteral("<path d='M8 4c-3 0-3 2-3 4s0 4-2 4c2 0 2 2 2 4s0 4 3 4M16 4c3 0 3 2 3 4s0 4 2 4c-2 0-2 2-2 4s0 4-3 4'/>")},
        {QStringLiteral("updates"), QStringLiteral("<path d='M12 3v12M7.5 10.5L12 15l4.5-4.5M4 20h16'/>")},
        {QStringLiteral("shell"), QStringLiteral("<rect x='3' y='4' width='18' height='16' rx='2'/><path d='M7 9l3 3-3 3M12.5 15H17'/>")},
        {QStringLiteral("backups"), QStringLiteral("<rect x='3' y='4' width='18' height='5' rx='1'/><path d='M5 9v11h14V9M10 13h4'/>")},
        {QStringLiteral("settings"), QStringLiteral("<path d='M4 6h9M17 6h3M4 12h3M11 12h9M4 18h11M19 18h1'/><circle cx='15' cy='6' r='2'/><circle cx='9' cy='12' r='2'/><circle cx='17' cy='18' r='2'/>")},
        {QStringLiteral("aliases"), QStringLiteral("<path d='M4 6l5 6-5 6M12 18h8'/>")},
        {QStringLiteral("files"), QStringLiteral("<path d='M6 3h8l4 4v14H6zM14 3v4h4M9 12h6M9 16h6'/>")},
        {QStringLiteral("health"), QStringLiteral("<path d='M12 3l8 3v6c0 4.5-3.2 7.5-8 9-4.8-1.5-8-4.5-8-9V6zM8.5 12l2.5 2.5 4.5-5'/>")},
        {QStringLiteral("preferences"), QStringLiteral("<rect x='3' y='4' width='18' height='13' rx='2'/><path d='M8 21h8M12 17v4'/>")},
        {QStringLiteral("help"), QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M9.5 9.5a2.5 2.5 0 1 1 3.5 2.3c-.7.3-1 .8-1 1.7M12 16.8v.2'/>")},
        {QStringLiteral("about"), QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M12 11v6M12 7.5v.2'/>")},
        {QStringLiteral("reset"), QStringLiteral("<path d='M4 5v5h5M4.5 10a8 8 0 1 1-.5 4'/>")},
        {QStringLiteral("close"), QStringLiteral("<path d='M6 6l12 12M18 6L6 18'/>")},
    };
    return shapes;
}

/// Renders an icon with the current colors each time it is painted.
class ThemeIconEngine final : public QIconEngine
{
public:
    ThemeIconEngine(QString name, QColor Theme::Colors::*color)
        : m_name(std::move(name)), m_color(color)
    {
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override
    {
        QColor Theme::Colors::*role = m_color;
        if (mode == QIcon::Selected) {
            role = &Theme::Colors::accent;
        } else if (mode == QIcon::Disabled) {
            role = &Theme::Colors::border;
        }
        const QString svg =
            QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' "
                           "fill='none' stroke='%1' stroke-width='1.7' stroke-linecap='round' "
                           "stroke-linejoin='round'>%2</svg>")
                .arg((g_colors.*role).name(), iconShapes().value(m_name));
        QSvgRenderer(svg.toUtf8()).render(painter, rect);
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        if (size.isEmpty()) {
            return {};
        }
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }

    QIconEngine* clone() const override { return new ThemeIconEngine(*this); }

private:
    QString m_name;
    QColor Theme::Colors::*m_color;
};

} // namespace

void Theme::apply(QApplication& application, ThemeMode mode)
{
    static const bool systemIsDark =
        QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
    g_dark = mode == ThemeMode::Dark || (mode == ThemeMode::System && systemIsDark);
    g_colors = g_dark ? darkColors() : lightColors();

    QPalette palette;
    palette.setColor(QPalette::Window, g_colors.window);
    palette.setColor(QPalette::WindowText, g_colors.text);
    palette.setColor(QPalette::Base, g_colors.surface);
    palette.setColor(QPalette::AlternateBase, g_colors.window);
    palette.setColor(QPalette::Text, g_colors.text);
    palette.setColor(QPalette::PlaceholderText, g_colors.muted);
    palette.setColor(QPalette::Button, g_colors.raised);
    palette.setColor(QPalette::ButtonText, g_colors.text);
    palette.setColor(QPalette::Highlight, g_colors.accent);
    palette.setColor(QPalette::HighlightedText, g_colors.accentText);
    palette.setColor(QPalette::Link, g_colors.info);
    palette.setColor(QPalette::ToolTipBase, g_colors.surface);
    palette.setColor(QPalette::ToolTipText, g_colors.text);
    palette.setColor(QPalette::Mid, g_colors.border);
    palette.setColor(QPalette::Disabled, QPalette::Text, g_colors.muted);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, g_colors.muted);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, g_colors.muted);
    application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    application.setPalette(palette);
    application.setStyleSheet(styleSheet(g_colors));
}

const Theme::Colors& Theme::colors()
{
    return g_colors;
}

bool Theme::isDark()
{
    return g_dark;
}

ThemeMode Theme::savedMode()
{
    const int value = QSettings().value(QStringLiteral("theme"), 0).toInt();
    return value >= 0 && value <= 2 ? static_cast<ThemeMode>(value) : ThemeMode::System;
}

void Theme::saveMode(ThemeMode mode)
{
    QSettings().setValue(QStringLiteral("theme"), static_cast<int>(mode));
}

QIcon Theme::icon(const QString& name, QColor Colors::*color)
{
    return QIcon(new ThemeIconEngine(name, color));
}

} // namespace zshmgr
