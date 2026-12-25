#include "core/StartupFiles.h"

#include "core/ConfigSession.h"
#include "core/FileStore.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace zshmgr {

QList<StartupFile> StartupFiles::list() const
{
    const auto file = [&](const char* name, const char* description) {
        return StartupFile{m_paths.zdotdir + QLatin1Char('/') + QLatin1String(name),
                           QString::fromLatin1(name), QString::fromUtf8(description)};
    };
    QList<StartupFile> files{
        file(".zshrc", "Read by each interactive shell. Aliases, options, prompt and plugins."),
        file(".zshenv", "Read by every zsh, scripts included. Keep it short, without output."),
        file(".zprofile", "Read by login shells before .zshrc. Commands for the start of a session."),
        file(".zlogin", "Read by login shells after .zshrc."),
        file(".zlogout", "Read when a login shell ends."),
    };
    const QDir custom(m_paths.customDirectory);
    for (const auto& entry : custom.entryInfoList({QStringLiteral("*.zsh")}, QDir::Files, QDir::Name)) {
        files.append({entry.absoluteFilePath(), QStringLiteral("custom/") + entry.fileName(),
                      QStringLiteral("Loaded by Oh My Zsh after the plugins.")});
    }
    return files;
}

std::optional<StartupFile> StartupFiles::fileOf(const Backup& backup) const
{
    auto files = list();
    files.append({m_paths.historyFile, QFileInfo(m_paths.historyFile).fileName(),
                  QStringLiteral("Command history."), false});
    for (const auto& file : files) {
        if (BackupManager::fileKey(file.path) == backup.file) {
            return file;
        }
    }
    return std::nullopt;
}

Status StartupFiles::save(const StartupFile& file, const QByteArray& content, const QString& reason) const
{
    if (file.script) {
        if (auto status = checkSyntax(*m_runner, QString::fromUtf8(content), file.name); !status) {
            return status;
        }
    }
    const auto previous = readFile(file.path);
    if (!previous) {
        return std::unexpected(previous.error());
    }
    if (!previous->isEmpty()) {
        const BackupManager backups(m_paths.backupsDirectory());
        if (auto backup = backups.create(file.path, *previous, reason); !backup) {
            return std::unexpected(backup.error());
        }
    }
    return writeFile(file.path, content);
}

Result<StartupFile> StartupFiles::newCustomFile(const QString& name) const
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*$"));
    if (!valid.match(name).hasMatch()) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("Use letters, digits, \".\", \"-\" and \"_\"."));
    }
    const QString file = name.endsWith(QLatin1String(".zsh")) ? name : name + QStringLiteral(".zsh");
    const QString path = m_paths.customDirectory + QLatin1Char('/') + file;
    if (QFileInfo::exists(path)) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("%1 already exists.").arg(file));
    }
    return StartupFile{path, QStringLiteral("custom/") + file,
                       QStringLiteral("Loaded by Oh My Zsh after the plugins.")};
}

} // namespace zshmgr
