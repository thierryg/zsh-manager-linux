#include "gui/widgets/TerminalView.h"

#include <QFontDatabase>
#include <QPainter>
#include <QSettings>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <array>
#include <cmath>

namespace zshmgr {
namespace {

constexpr int kMargin = 10;
bool g_dark = true;

QColor background()
{
    return g_dark ? QColor(0x14171c) : QColor(0xfbfbfa);
}

QColor foreground()
{
    return g_dark ? QColor(0xd8dce3) : QColor(0x24292f);
}

/// Usual palette of the terminal emulators.
QColor indexed(quint32 index)
{
    static constexpr std::array<QRgb, 16> basic{0x2e3436, 0xcc3333, 0x4e9a06, 0xc4a000,
                                                0x3b74c4, 0x8f5fa8, 0x06989a, 0xc6cac4,
                                                0x6b706c, 0xef4b4b, 0x7fd13b, 0xe8d44d,
                                                0x6fa3e0, 0xb484c0, 0x34d8d8, 0xeeeeec};
    if (index < basic.size()) {
        return QColor(basic.at(index));
    }
    if (index >= 232) {
        const int gray = 8 + static_cast<int>(index - 232) * 10;
        return {gray, gray, gray};
    }
    const auto level = [](quint32 value) { return value == 0 ? 0 : 55 + static_cast<int>(value) * 40; };
    const quint32 cube = index - 16;
    return {level(cube / 36), level(cube / 6 % 6), level(cube % 6)};
}

QColor resolve(const AnsiColor& color, const QColor& fallback, bool bold)
{
    switch (color.kind) {
    case AnsiColor::Kind::Default: return fallback;
    case AnsiColor::Kind::Indexed: return indexed(bold && color.value < 8 ? color.value + 8 : color.value);
    case AnsiColor::Kind::Rgb: return QColor(static_cast<QRgb>(color.value));
    }
    return fallback;
}

/// Columns used by a character: 2 for wide symbols, 0 for combining marks.
int columnsOf(const QString& cluster)
{
    const auto points = cluster.toUcs4();
    if (points.isEmpty()) {
        return 0;
    }
    const uint code = points.first();
    const bool wide = (code >= 0x1100 && code <= 0x115f) || (code >= 0x2e80 && code <= 0xa4cf) ||
                      (code >= 0xac00 && code <= 0xd7a3) || (code >= 0xf900 && code <= 0xfaff) ||
                      (code >= 0xfe30 && code <= 0xfe6f) || (code >= 0xff00 && code <= 0xff60) ||
                      (code >= 0x1f300 && code <= 0x1faff);
    return wide ? 2 : 1;
}

/// Draws U+E0B0 to U+E0B3. Returns false for another character.
bool paintSeparator(QPainter& painter, char16_t code, const QRectF& cell, const QColor& color)
{
    if (code < 0xe0b0 || code > 0xe0b3) {
        return false;
    }
    const bool right = code < 0xe0b2;
    const QPointF tip(right ? cell.right() : cell.left(), cell.center().y());
    const qreal base = right ? cell.left() : cell.right();
    const QPolygonF shape{QPointF(base, cell.top()), tip, QPointF(base, cell.bottom())};
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    if (code == 0xe0b0 || code == 0xe0b2) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(shape);
    } else {
        painter.setPen(QPen(color, 1));
        painter.drawPolyline(shape);
    }
    painter.restore();
    return true;
}

} // namespace

TerminalView::TerminalView(QWidget* parent) : QWidget(parent)
{
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    static const bool initialized = [] {
        g_dark = QSettings().value(QStringLiteral("darkTerminal"), true).toBool();
        return true;
    }();
    Q_UNUSED(initialized)
}

void TerminalView::setDarkBackground(bool dark)
{
    g_dark = dark;
    QSettings().setValue(QStringLiteral("darkTerminal"), dark);
}

bool TerminalView::hasDarkBackground()
{
    return g_dark;
}

void TerminalView::setPreview(const ThemePreview& preview)
{
    m_preview = preview;
    m_message.clear();
    setAccessibleName(text());
    updateGeometry();
    update();
}

void TerminalView::setMessage(const QString& text)
{
    m_message = text;
    m_preview = {};
    setAccessibleName(text);
    updateGeometry();
    update();
}

void TerminalView::setCommand(const QString& command)
{
    m_command = command;
    update();
}

void TerminalView::setPointSize(qreal size)
{
    QFont adjusted = font();
    adjusted.setPointSizeF(size);
    setFont(adjusted);
    updateGeometry();
}

QString TerminalView::text() const
{
    if (!m_message.isEmpty()) {
        return m_message;
    }
    QStringList lines;
    for (const auto& line : m_preview.prompt) {
        lines.append(plainText(line));
    }
    return lines.join(QLatin1Char('\n'));
}

QSizeF TerminalView::cell() const
{
    const QFontMetricsF metrics(font());
    return {metrics.horizontalAdvance(QLatin1Char('M')), std::ceil(metrics.height() * 1.1)};
}

QSize TerminalView::sizeHint() const
{
    const auto rows = std::max<qsizetype>(2, m_preview.prompt.size());
    return {320, static_cast<int>(cell().height() * static_cast<qreal>(rows)) + 2 * kMargin};
}

QSize TerminalView::minimumSizeHint() const
{
    return {120, sizeHint().height()};
}

int TerminalView::paintLine(QPainter& painter, const AnsiLine& line, int row, int column) const
{
    const QSizeF size = cell();
    const qreal ascent = QFontMetricsF(font()).ascent() + size.height() * 0.05;
    for (const auto& span : line) {
        QColor front = resolve(span.style.foreground, foreground(), span.style.bold);
        QColor back = resolve(span.style.background, background(), false);
        if (span.style.inverse) {
            std::swap(front, back);
        }
        QFont spanFont = font();
        spanFont.setBold(span.style.bold);
        spanFont.setItalic(span.style.italic);
        spanFont.setUnderline(span.style.underline);
        painter.setFont(spanFont);

        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, span.text);
        qsizetype start = 0;
        while (finder.toNextBoundary() > 0) {
            const QString cluster = span.text.mid(start, finder.position() - start);
            start = finder.position();
            const int columns = columnsOf(cluster);
            const QRectF area(kMargin + column * size.width(), kMargin + row * size.height(),
                              columns * size.width(), size.height());
            if (back != background()) {
                // One more pixel hides the seams between fractional cells.
                painter.fillRect(area.adjusted(0, 0, 0.6, 0), back);
            }
            if (!paintSeparator(painter, cluster.at(0).unicode(), area, front)) {
                painter.setPen(front);
                painter.drawText(QPointF(area.left(), area.top() + ascent), cluster);
            }
            column += columns;
        }
    }
    return column;
}

void TerminalView::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background());
    painter.drawRoundedRect(rect(), 6, 6);
    painter.setClipRect(rect().adjusted(kMargin / 2, 0, -kMargin / 2, 0));
    if (!m_message.isEmpty()) {
        painter.setPen(QColor(0x8a93a0));
        painter.setFont(font());
        painter.drawText(rect().adjusted(kMargin, kMargin, -kMargin, -kMargin),
                         static_cast<int>(Qt::TextWordWrap) | static_cast<int>(Qt::AlignTop), m_message);
        return;
    }
    int column = 0;
    int row = 0;
    for (int i = 0; i < m_preview.prompt.size(); ++i) {
        row = i;
        column = paintLine(painter, m_preview.prompt.at(i), i, 0);
    }
    column = paintLine(painter, {AnsiSpan{m_command}}, row, column);
    const QSizeF size = cell();
    painter.fillRect(QRectF(kMargin + column * size.width(), kMargin + row * size.height() + 1,
                            size.width(), size.height() - 2),
                     foreground());

    // zsh hides the right prompt when there is no room for it.
    int width = 0;
    for (const auto& span : m_preview.rightPrompt) {
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, span.text);
        qsizetype start = 0;
        while (finder.toNextBoundary() > 0) {
            width += columnsOf(span.text.mid(start, finder.position() - start));
            start = finder.position();
        }
    }
    const int available = static_cast<int>((this->width() - 2 * kMargin) / size.width());
    if (width > 0 && column + 2 + width <= available) {
        paintLine(painter, m_preview.rightPrompt, row, available - width);
    }
}

} // namespace zshmgr
