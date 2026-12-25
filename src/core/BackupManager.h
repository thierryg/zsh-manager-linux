/// @file BackupManager.h
/// Timestamped copies of the files that the application changes (Memento pattern).
#pragma once

#include "core/Result.h"

#include <QDateTime>
#include <QList>

namespace zshmgr {

/// One saved state of a file.
struct Backup
{
    QString path;
    QString file; ///< Name of the original without its leading dot, for example "zshrc".
    QDateTime created;
    QString reason;
    qint64 size{0};
};

/// Creates, lists and prunes backups.
class BackupManager
{
public:
    /// Keeps at most `keep` backups of each file.
    explicit BackupManager(QString directory, int keep = 30);

    /// Saves a copy of a content. Only the owner can read the copy.
    [[nodiscard]] Result<Backup> create(const QString& originalPath, const QByteArray& content,
                                        const QString& reason) const;

    /// Existing backups, most recent first; an empty name lists every file.
    [[nodiscard]] QList<Backup> list(const QString& file = {}) const;

    [[nodiscard]] Result<QByteArray> read(const Backup& backup) const;
    [[nodiscard]] Status remove(const Backup& backup) const;

    /// Name of a file inside the backup directory.
    [[nodiscard]] static QString fileKey(const QString& originalPath);

private:
    void prune(const QString& file) const;

    QString m_directory;
    int m_keep;
};

} // namespace zshmgr
