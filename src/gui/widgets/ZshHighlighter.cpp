#include "gui/widgets/ZshHighlighter.h"

#include "gui/Theme.h"

#include <QRegularExpression>

namespace zshmgr {

void ZshHighlighter::highlightBlock(const QString& text)
{
    enum State { Normal = 0, Single = 1, Double = 2 };
    static const QRegularExpression keywords(QStringLiteral(
        "\\b(?:if|then|elif|else|fi|for|in|do|done|while|until|case|esac|function|return|local|export|"
        "typeset|alias|unalias|setopt|unsetopt|zstyle|autoload|bindkey|zmodload|source|plugins|eval|zle)\\b"));
    static const QRegularExpression variables(QStringLiteral("\\$(?:\\{[^}]*\\}?|[A-Za-z_][A-Za-z0-9_]*|[0-9#?@*$!-])"));
    const auto& colors = Theme::colors();
    for (auto it = keywords.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(static_cast<int>(match.capturedStart()), static_cast<int>(match.capturedLength()), colors.accent);
    }

    // Strings can continue on the next line, so the state is kept.
    int state = std::max(0, previousBlockState());
    int start = 0;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (state == Normal) {
            if (c == QLatin1Char('\\')) {
                ++i;
            } else if (c == QLatin1Char('#') && (i == 0 || text.at(i - 1).isSpace())) {
                setFormat(i, static_cast<int>(text.size()) - i, colors.muted);
                setCurrentBlockState(Normal);
                return;
            } else if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
                state = c == QLatin1Char('"') ? Double : Single;
                start = i;
            }
        } else if (state == Double && c == QLatin1Char('\\')) {
            ++i;
        } else if ((state == Single && c == QLatin1Char('\'')) || (state == Double && c == QLatin1Char('"'))) {
            setFormat(start, i - start + 1, colors.success);
            state = Normal;
        }
    }
    if (state != Normal) {
        setFormat(start, static_cast<int>(text.size()) - start, colors.success);
    }
    setCurrentBlockState(state);
    for (auto it = variables.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(static_cast<int>(match.capturedStart()), static_cast<int>(match.capturedLength()), colors.info);
    }
}

} // namespace zshmgr
