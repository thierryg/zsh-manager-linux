#include "core/AnsiText.h"

#include <QHash>
#include <QStringList>

#include <algorithm>

namespace zshmgr {
namespace {

/// Applies the parameters of an SGR sequence to a style.
void applySgr(const QString& parameters, AnsiStyle& style)
{
    QString normalized = parameters;
    const auto codes = normalized.replace(QLatin1Char(':'), QLatin1Char(';')).split(QLatin1Char(';'));
    for (qsizetype i = 0; i < codes.size(); ++i) {
        const int code = codes.at(i).toInt(); // An empty parameter means 0.
        const auto indexed = [](int value) {
            return AnsiColor{AnsiColor::Kind::Indexed, static_cast<quint32>(value)};
        };
        if (code == 0) {
            style = {};
        } else if (code == 1) {
            style.bold = true;
        } else if (code == 3) {
            style.italic = true;
        } else if (code == 4) {
            style.underline = true;
        } else if (code == 7) {
            style.inverse = true;
        } else if (code == 22) {
            style.bold = false;
        } else if (code == 23) {
            style.italic = false;
        } else if (code == 24) {
            style.underline = false;
        } else if (code == 27) {
            style.inverse = false;
        } else if (code >= 30 && code <= 37) {
            style.foreground = indexed(code - 30);
        } else if (code >= 40 && code <= 47) {
            style.background = indexed(code - 40);
        } else if (code >= 90 && code <= 97) {
            style.foreground = indexed(code - 90 + 8);
        } else if (code >= 100 && code <= 107) {
            style.background = indexed(code - 100 + 8);
        } else if (code == 39) {
            style.foreground = {};
        } else if (code == 49) {
            style.background = {};
        } else if (code == 38 || code == 48) {
            AnsiColor color;
            const int mode = codes.value(i + 1).toInt();
            if (mode == 5) {
                color = indexed(std::clamp(codes.value(i + 2).toInt(), 0, 255));
                i += 2;
            } else if (mode == 2) {
                const auto channel = [&](qsizetype offset) {
                    return static_cast<quint32>(std::clamp(codes.value(i + offset).toInt(), 0, 255));
                };
                color = {AnsiColor::Kind::Rgb, channel(2) << 16 | channel(3) << 8 | channel(4)};
                i += 4;
            }
            (code == 38 ? style.foreground : style.background) = color;
        }
    }
}

QChar lineDrawing(QChar c)
{
    static const QHash<QChar, QChar> map{
        {QLatin1Char('j'), QChar(0x2518)}, {QLatin1Char('k'), QChar(0x2510)},
        {QLatin1Char('l'), QChar(0x250c)}, {QLatin1Char('m'), QChar(0x2514)},
        {QLatin1Char('n'), QChar(0x253c)}, {QLatin1Char('q'), QChar(0x2500)},
        {QLatin1Char('t'), QChar(0x251c)}, {QLatin1Char('u'), QChar(0x2524)},
        {QLatin1Char('v'), QChar(0x2534)}, {QLatin1Char('w'), QChar(0x252c)},
        {QLatin1Char('x'), QChar(0x2502)}};
    return map.value(c, c);
}

} // namespace

QList<AnsiLine> parseAnsi(const QString& text)
{
    constexpr QChar escape(0x1b);
    QList<AnsiLine> lines{AnsiLine{}};
    AnsiStyle style;
    bool drawing = false;
    const auto append = [&](QChar c) {
        auto& line = lines.last();
        if (line.isEmpty() || !(line.last().style == style)) {
            line.append({QString(), style});
        }
        line.last().text += c;
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('\n')) {
            lines.append(AnsiLine{});
        } else if (c == QLatin1Char('\t')) {
            append(QLatin1Char(' '));
        } else if (c == QChar(0x0e)) {
            drawing = true;
        } else if (c == QChar(0x0f)) {
            drawing = false;
        } else if (c != escape) {
            if (c.unicode() >= 0x20 && c.unicode() != 0x7f) {
                append(drawing ? lineDrawing(c) : c);
            }
        } else if (i + 1 >= text.size()) {
            break;
        } else if (text.at(i + 1) == QLatin1Char('[')) {
            auto end = i + 2;
            while (end < text.size() && (text.at(end) < QLatin1Char('@') || text.at(end) > QLatin1Char('~'))) {
                ++end;
            }
            if (end < text.size() && text.at(end) == QLatin1Char('m')) {
                applySgr(text.mid(i + 2, end - i - 2), style);
            }
            i = end;
        } else if (text.at(i + 1) == QLatin1Char(']')) {
            // Title or directory report, ended by BEL or by ESC and a backslash.
            auto end = i + 2;
            while (end < text.size() && text.at(end) != QChar(0x07) && text.at(end) != escape) {
                ++end;
            }
            i = end < text.size() && text.at(end) == escape ? end + 1 : end;
        } else if (text.at(i + 1) == QLatin1Char('(') || text.at(i + 1) == QLatin1Char(')')) {
            if (text.at(i + 1) == QLatin1Char('(')) {
                drawing = i + 2 < text.size() && text.at(i + 2) == QLatin1Char('0');
            }
            i += 2;
        } else {
            ++i;
        }
    }
    return lines;
}

QString plainText(const AnsiLine& line)
{
    QString text;
    for (const auto& span : line) {
        text += span.text;
    }
    return text;
}

QString toAnsi(const AnsiLine& line)
{
    const auto color = [](const AnsiColor& value, int base) {
        switch (value.kind) {
        case AnsiColor::Kind::Default: return QString();
        case AnsiColor::Kind::Indexed: return QStringLiteral(";%1;5;%2").arg(base).arg(value.value);
        case AnsiColor::Kind::Rgb:
            return QStringLiteral(";%1;2;%2;%3;%4")
                .arg(base)
                .arg((value.value >> 16) & 0xff)
                .arg((value.value >> 8) & 0xff)
                .arg(value.value & 0xff);
        }
        return QString();
    };
    QString text;
    for (const auto& span : line) {
        QString codes = QStringLiteral("0");
        codes += span.style.bold ? QStringLiteral(";1") : QString();
        codes += span.style.italic ? QStringLiteral(";3") : QString();
        codes += span.style.underline ? QStringLiteral(";4") : QString();
        codes += span.style.inverse ? QStringLiteral(";7") : QString();
        codes += color(span.style.foreground, 38) + color(span.style.background, 48);
        text += QStringLiteral("\x1b[%1m%2").arg(codes, span.text);
    }
    return text + QStringLiteral("\x1b[0m");
}

} // namespace zshmgr
