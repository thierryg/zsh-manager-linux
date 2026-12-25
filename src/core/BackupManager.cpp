#include "core/BackupManager.h"

#include "core/FileStore.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace zshmgr {
namespace {

const QString kTimestamp = QStringLiteral("yyyyMMdd-HHmmss-zzz");

QString slug(const QString& text, const QString& fallback)
{
    QString result = text.toLower();
    result.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
    while (result.startsWith(QLatin1Char('-'))) {
        result.remove(0, 1);
    }
    result = result.left(40);
    while (result.endsWith(QLatin1Char('-'))) {
        result.chop(1);
    }
    return result.isEmpty() ? fallback : result;
}

} // namespace

BackupManager::BackupManager(QString directory, int keep)
    : m_directory(std::move(directory)), m_keep(keep)
{
}

QString BackupManager::fileKey(const QString& originalPath)
{
    return slug(originalPath.section(QLatin1Char('/'), -1), QStringLiteral("file"));
}

Result<Backup> BackupManager::create(const QString& originalPath, const QByteArray& content,
                                     const QString& reason) const
{
    if (!QDir().mkpath(m_directory)) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot create %1.").arg(m_directory));
    }
    QFile::setPermissions(m_directory, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    const QString name = fileKey(originalPath);
    auto created = QDateTime::currentDateTime();
    QFile file;
    do { // Two backups within one millisecond must not overwrite each other.
        file.setFileName(QStringLiteral("%1/%2_%3_%4.bak")
                             .arg(m_directory, created.toString(kTimestamp), name,
                                  slug(reason, QStringLiteral("change"))));
        created = created.addMSecs(1);
    } while (file.exists());

    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot create a backup."), file.errorString());
    }
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    if (file.write(content) != content.size() || !file.flush()) {
        const QString details = file.errorString();
        file.remove();
        return fail(ErrorCode::Io, QStringLiteral("Cannot write the backup."), details);
    }
    file.close();
    prune(name);
    return Backup{file.fileName(), name, created.addMSecs(-1),
                  slug(reason, QStringLiteral("change")), content.size()};
}

QList<Backup> BackupManager::list(const QString& file) const
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(\A(\d{8}-\d{6}-\d{3})_([a-z0-9-]+)_([a-z0-9-]+)\.bak\z)"));
    QList<Backup> backups;
    const auto files = QDir(m_directory).entryInfoList({QStringLiteral("*.bak")}, QDir::Files,
                                                       QDir::Name | QDir::Reversed);
    for (const auto& info : files) {
        const auto match = pattern.match(info.fileName());
        if (match.hasMatch() && (file.isEmpty() || match.captured(2) == file)) {
            backups.append({info.absoluteFilePath(), match.captured(2),
                            QDateTime::fromString(match.captured(1), kTimestamp),
                            match.captured(3), info.size()});
        }
    }
    return backups;
}

Result<QByteArray> BackupManager::read(const Backup& backup) const
{
    if (!QFile::exists(backup.path)) {
        return fail(ErrorCode::NotFound, QStringLiteral("The backup no longer exists."));
    }
    return readFile(backup.path);
}

Status BackupManager::remove(const Backup& backup) const
{
    QFile file(backup.path);
    if (!file.remove()) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot delete the backup."), file.errorString());
    }
    return {};
}

void BackupManager::prune(const QString& file) const
{
    const auto backups = list(file);
    for (qsizetype i = m_keep; i < backups.size(); ++i) {
        QFile::remove(backups.at(i).path);
    }
}

} // namespace zshmgr
