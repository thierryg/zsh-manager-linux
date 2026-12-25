#include "gui/widgets/Widgets.h"

#include "gui/Theme.h"

#include <QFontDatabase>
#include <QHeaderView>
#include <QMessageBox>
#include <QResizeEvent>
#include <QStyle>
#include <QTextBlock>

#include <algorithm>

namespace zshmgr {

Card::Card(const QString& title, const QString& description, QWidget* parent)
    : QFrame(parent), m_body(new QVBoxLayout(this))
{
    setObjectName(QStringLiteral("card"));
    m_body->setContentsMargins(16, 14, 16, 14);
    m_body->setSpacing(8);
    if (!title.isEmpty()) {
        auto* label = textLabel(title);
        label->setObjectName(QStringLiteral("cardTitle"));
        m_body->addWidget(label);
    }
    if (!description.isEmpty()) {
        m_body->addWidget(mutedLabel(description));
    }
}

ResponsiveGrid::ResponsiveGrid(int minimumColumnWidth, QWidget* parent)
    : QWidget(parent), m_grid(new QGridLayout(this)), m_minimumColumnWidth(minimumColumnWidth)
{
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(12);
    // The widget must be able to shrink below the width of its current columns.
    m_grid->setSizeConstraint(QLayout::SetNoConstraint);
}

void ResponsiveGrid::addWidget(QWidget* widget)
{
    m_widgets.append(widget);
    m_visible.append(widget);
    arrange(std::max(1, m_columns));
}

void ResponsiveGrid::clear()
{
    for (auto* widget : std::exchange(m_widgets, {})) {
        widget->hide();
        widget->deleteLater();
    }
    m_visible.clear();
    arrange(std::max(1, m_columns));
}

void ResponsiveGrid::filter(const std::function<bool(QWidget*)>& accepts)
{
    m_visible.clear();
    for (auto* widget : std::as_const(m_widgets)) {
        const bool visible = accepts(widget);
        widget->setVisible(visible);
        if (visible) {
            m_visible.append(widget);
        }
    }
    arrange(std::max(1, m_columns));
}

QSize ResponsiveGrid::minimumSizeHint() const
{
    return {m_minimumColumnWidth, m_grid->minimumSize().height()};
}

void ResponsiveGrid::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int count = std::max(1, static_cast<int>(m_widgets.size()));
    const int columns = std::clamp((event->size().width() + m_grid->spacing()) /
                                       (m_minimumColumnWidth + m_grid->spacing()),
                                   1, count);
    if (columns != m_columns) {
        arrange(columns);
    }
}

void ResponsiveGrid::arrange(int columns)
{
    m_columns = columns;
    while (auto* item = m_grid->takeAt(0)) {
        delete item; // Only the layout item: the widget is added again below.
    }
    for (int column = 0; column < m_grid->columnCount(); ++column) {
        m_grid->setColumnStretch(column, column < columns ? 1 : 0);
    }
    for (int i = 0; i < m_visible.size(); ++i) {
        m_grid->addWidget(m_visible.at(i), i / columns, i % columns);
        m_grid->setColumnStretch(i % columns, 1);
    }
    updateGeometry();
}

DiffView::DiffView(QWidget* parent) : QPlainTextEdit(parent)
{
    setReadOnly(true);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setLineWrapMode(QPlainTextEdit::NoWrap);
}

void DiffView::setTexts(const QString& before, const QString& after)
{
    setLines(diffLines(before, after));
}

void DiffView::setLines(const QList<DiffLine>& lines)
{
    clear();
    QTextCursor cursor(document());
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const auto& line = lines.at(i);
        QTextCharFormat format;
        QString prefix = QStringLiteral("  ");
        if (line.kind == DiffLine::Kind::Added) {
            format.setForeground(Theme::colors().success);
            prefix = QStringLiteral("+ ");
        } else if (line.kind == DiffLine::Kind::Removed) {
            format.setForeground(Theme::colors().error);
            prefix = QStringLiteral("- ");
        } else {
            format.setForeground(Theme::colors().muted);
        }
        if (i > 0) {
            cursor.insertBlock();
        }
        cursor.insertText(prefix + line.text, format);
    }
    moveCursor(QTextCursor::Start);
}

QLabel* textLabel(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QLabel* mutedLabel(const QString& text, QWidget* parent)
{
    auto* label = textLabel(text, parent);
    label->setObjectName(QStringLiteral("muted"));
    return label;
}

QPushButton* primaryButton(const QString& text, QWidget* parent)
{
    auto* button = new QPushButton(text, parent);
    button->setProperty("primary", true);
    return button;
}

QLabel* severityLabel(Severity severity, QWidget* parent)
{
    const auto& colors = Theme::colors();
    const QColor color = severity == Severity::Error     ? colors.error
                         : severity == Severity::Warning ? colors.warning
                         : severity == Severity::Info    ? colors.info
                                                         : colors.success;
    auto* label = new QLabel(severityName(severity), parent);
    label->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(color.name()));
    label->setFixedWidth(76);
    label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    return label;
}

void setStyleProperty(QWidget* widget, const char* name, bool value)
{
    if (widget->property(name).toBool() != value) {
        widget->setProperty(name, value);
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
    }
}

void showError(QWidget* parent, const Error& error)
{
    QMessageBox box(QMessageBox::Warning, QObject::tr("Zsh Manager"), error.message,
                    QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(error.details);
    box.exec();
}

QTableWidget* makeTable(const QStringList& headers, int minimumHeight)
{
    auto* table = new QTableWidget(0, static_cast<int>(headers.size()));
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->setWordWrap(false);
    table->setMinimumHeight(minimumHeight);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return table;
}

QTableWidgetItem* makeCell(const QString& text)
{
    auto* item = new QTableWidgetItem(text);
    item->setToolTip(text);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return item;
}

QTableWidgetItem* makeCheckCell(const QString& text, bool checked)
{
    auto* item = makeCell(text);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    return item;
}

void clearLayout(QLayout* layout)
{
    while (auto* item = layout->takeAt(0)) {
        if (auto* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        } else if (auto* child = item->layout()) {
            clearLayout(child);
        }
        delete item;
    }
}

} // namespace zshmgr
