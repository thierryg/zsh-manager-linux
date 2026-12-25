#include "core/ShellText.h"

#include <QRegularExpression>

namespace zshmgr {

QString quoteLiteral(const QString& text)
{
    static const QRegularExpression safe(QStringLiteral(R"(\A[A-Za-z0-9_@%+:,./-]+\z)"));
    if (safe.match(text).hasMatch()) {
        return text;
    }
    QString escaped = text;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString quoteExpandable(const QString& text)
{
    QString value = text;
    if (value == QLatin1String("~") || value.startsWith(QLatin1String("~/"))) {
        value = QStringLiteral("$HOME") + value.mid(1); // Tilde is literal inside quotes.
    }
    if (!value.contains(QLatin1Char('$'))) {
        return quoteLiteral(value);
    }
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    value.replace(QLatin1Char('`'), QStringLiteral("\\`"));
    value.replace(QStringLiteral("$("), QStringLiteral("\\$("));
    return QLatin1Char('"') + value + QLatin1Char('"');
}

bool isParameterName(const QString& name)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\A[A-Za-z_][A-Za-z0-9_]*\z)"));
    return pattern.match(name).hasMatch();
}

QString normalizedOption(const QString& name)
{
    QString result = name.toLower();
    result.remove(QLatin1Char('_'));
    return result;
}

} // namespace zshmgr
