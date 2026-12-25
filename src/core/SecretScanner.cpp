#include "core/SecretScanner.h"

#include <QRegularExpression>

namespace zshmgr {
namespace {

const QRegularExpression& tokenPattern()
{
    static const QRegularExpression pattern(QStringLiteral(
        "\\b(?:gh[pousr]_[A-Za-z0-9]{30,}"            // GitHub
        "|github_pat_[A-Za-z0-9_]{30,}"               // GitHub, fine-grained
        "|glpat-[A-Za-z0-9_-]{18,}"                   // GitLab
        "|(?:AKIA|ASIA)[A-Z0-9]{16}"                  // AWS
        "|xox[abprs]-[A-Za-z0-9-]{10,}"               // Slack
        "|sk-[A-Za-z0-9_-]{20,}"                      // OpenAI, Anthropic
        "|hvs\\.[A-Za-z0-9_-]{20,}"                   // HashiCorp Vault
        "|npm_[A-Za-z0-9]{30,}"                       // npm
        "|AIza[A-Za-z0-9_-]{30,}"                     // Google
        "|eyJ[A-Za-z0-9_-]{10,}\\.eyJ[A-Za-z0-9_-]{10,}\\.)" // JSON Web Token
        "|-----BEGIN [A-Z ]*PRIVATE KEY-----"));
    return pattern;
}

} // namespace

bool SecretScanner::containsSecret(const QString& text)
{
    static const QRegularExpression usage(
        // NAME_TOKEN=value, --password value, https://user:password@host, mysql -pvalue
        QStringLiteral(
            "\\b[A-Z0-9_]*(?:TOKEN|SECRET|PASSWORD|PASSWD|API_?KEY)=['\"]?[^\\s'\"$`<]{6,}"
            "|--(?:password|passwd|token|secret|api-key)[= ]['\"]?[^\\s'\"$`<-][^\\s'\"$`<]{5,}"
            "|://[^\\s/:@$]+:[^\\s/@$]{3,}@"
            "|\\bmysql\\b.*\\s-p[^\\s'\"$]{4,}"
            "|\\bsshpass\\s+-p\\s*['\"]?[^\\s'\"$]+"));
    return tokenPattern().match(text).hasMatch() || usage.match(text).hasMatch();
}

bool SecretScanner::isSecretVariable(const QString& name, const QString& value)
{
    static const QRegularExpression names(
        QStringLiteral("(?:TOKEN|SECRET|PASSWORD|PASSWD|API_?KEY|PRIVATE_KEY|ACCESS_KEY)(?:_|\\z)"),
        QRegularExpression::CaseInsensitiveOption);
    if (tokenPattern().match(value).hasMatch()) {
        return true;
    }
    // A reference to another variable, a command or a file is not a secret.
    const bool literal = !value.contains(QLatin1Char('$')) && !value.contains(QLatin1Char('`')) &&
                         !value.startsWith(QLatin1Char('/')) && !value.startsWith(QLatin1Char('~'));
    return literal && value.size() >= 6 && names.match(name).hasMatch();
}

} // namespace zshmgr
