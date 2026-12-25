/// @file AnsiText.h
/// Text with terminal colors.
#pragma once

#include <QList>
#include <QString>

namespace zshmgr {

/// Terminal color: default, one of the 256 indexed colors, or a 24-bit value.
struct AnsiColor
{
    enum class Kind { Default, Indexed, Rgb };

    Kind kind{Kind::Default};
    quint32 value{0};

    bool operator==(const AnsiColor&) const = default;
};

struct AnsiStyle
{
    AnsiColor foreground{};
    AnsiColor background{};
    bool bold{false};
    bool italic{false};
    bool underline{false};
    bool inverse{false};

    bool operator==(const AnsiStyle&) const = default;
};

/// Characters that share a style.
struct AnsiSpan
{
    QString text;
    AnsiStyle style{};
};

using AnsiLine = QList<AnsiSpan>;

/// Interprets the color sequences of a text. Titles, cursor movements and other
/// sequences are ignored. The line-drawing character set is converted.
[[nodiscard]] QList<AnsiLine> parseAnsi(const QString& text);

/// Converts a line back to text with color sequences, for a terminal.
[[nodiscard]] QString toAnsi(const AnsiLine& line);

/// Text of a line without its colors.
[[nodiscard]] QString plainText(const AnsiLine& line);

} // namespace zshmgr
