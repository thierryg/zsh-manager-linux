#include "core/AppPaths.h"

#include "core/ZshrcDocument.h"

#include <QDir>
#include <QRegularExpression>

namespace zshmgr {
namespace {

QString absoluteOr(const char* variable, const QString& fallback)
{
    // The XDG specification requires relative values to be ignored.
    const QString value = qEnvironmentVariable(variable);
    return QDir::isAbsolutePath(value) ? QDir::cleanPath(value) : fallback;
}

} // namespace

void AppPaths::setOmzDirectory(const QString& path)
{
    omzDirectory = path;
    customDirectory = path + QStringLiteral("/custom");
    cacheDirectory = path + QStringLiteral("/cache");
}

AppPaths AppPaths::forHome(const QString& home)
{
    AppPaths paths;
    paths.home = home;
    paths.zdotdir = home;
    paths.setOmzDirectory(home + QStringLiteral("/.oh-my-zsh"));
    paths.historyFile = home + QStringLiteral("/.zsh_history");
    paths.configHome = home + QStringLiteral("/.config");
    paths.dataDirectory = home + QStringLiteral("/.local/share/zsh-manager-linux");
    return paths;
}

AppPaths AppPaths::fromEnvironment()
{
    AppPaths paths = forHome(QDir::homePath());
    // ZSH, ZSH_CUSTOM and HISTFILE are not read here: a parent shell can export
    // them although the configuration being edited uses other values.
    paths.zdotdir = absoluteOr("ZDOTDIR", paths.home);
    paths.historyFile = paths.zdotdir + QStringLiteral("/.zsh_history");
    paths.configHome = absoluteOr("XDG_CONFIG_HOME", paths.configHome);
    paths.dataDirectory = absoluteOr("XDG_DATA_HOME", paths.home + QStringLiteral("/.local/share")) +
                          QStringLiteral("/zsh-manager-linux");
    return paths;
}

void AppPaths::readFrom(const ZshrcDocument& document)
{
    const auto resolved = [&](const char* name) {
        const auto variable = document.variable(QString::fromLatin1(name));
        const QString path = variable ? expand(variable->value) : QString();
        return QDir::isAbsolutePath(path) && !path.contains(QLatin1Char('$'))
                   ? QDir::cleanPath(path)
                   : QString();
    };
    if (const QString path = resolved("ZSH"); !path.isEmpty()) {
        setOmzDirectory(path);
    }
    if (const QString path = resolved("ZSH_CUSTOM"); !path.isEmpty()) {
        customDirectory = path;
    }
    if (const QString path = resolved("ZSH_CACHE_DIR"); !path.isEmpty()) {
        cacheDirectory = path;
    }
    if (const QString path = resolved("HISTFILE"); !path.isEmpty()) {
        historyFile = path;
    }
}

QString AppPaths::zshrc() const
{
    return zdotdir + QStringLiteral("/.zshrc");
}

QString AppPaths::backupsDirectory() const
{
    return dataDirectory + QStringLiteral("/backups");
}

QString AppPaths::autostartFile() const
{
    return configHome + QStringLiteral("/autostart/zsh-manager.desktop");
}

QString AppPaths::expand(const QString& path) const
{
    QString result = path;
    if (result == QLatin1String("~") || result.startsWith(QLatin1String("~/"))) {
        result = home + result.mid(1);
    }
    const auto replace = [&](const char* name, const QString& value) {
        const QRegularExpression pattern(
            QStringLiteral(R"(\$(?:\{%1\}|%1(?![A-Za-z0-9_])))").arg(QLatin1String(name)));
        QString escaped = value;
        result.replace(pattern, escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\")));
    };
    replace("HOME", home);
    replace("ZDOTDIR", zdotdir);
    replace("ZSH_CUSTOM", customDirectory);
    replace("ZSH", omzDirectory);
    replace("XDG_CONFIG_HOME", configHome);
    return result;
}

QString AppPaths::contract(const QString& path) const
{
    if (path == home) {
        return QStringLiteral("~");
    }
    return path.startsWith(home + QLatin1Char('/')) ? QStringLiteral("~") + path.mid(home.size())
                                                    : path;
}

} // namespace zshmgr
