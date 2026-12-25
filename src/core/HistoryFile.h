/// @file HistoryFile.h
/// Reads and repairs the history file of zsh.
#pragma once

#include "core/BackupManager.h"
#include "core/Result.h"

#include <QDateTime>
#include <QList>

#include <functional>

namespace zshmgr {

/// One command of the history. The text keeps the encoding of zsh.
struct HistoryEntry
{
    bool stamped{false};
    qint64 time{0};
    qint64 duration{0};
    QByteArray command{};

    /// Text for display.
    [[nodiscard]] QString text() const;
};

struct HistoryStatistics
{
    qsizetype total{0};
    qsizetype stamped{0};
    qsizetype withSecrets{0}; ///< Entries that seem to contain a password or a token.
    QDateTime first{};
    QDateTime last{};
    QList<QPair<QString, qsizetype>> topCommands{};
};

/// Operations on the history file.
///
/// Changes use the lock of zsh, so that open terminals cannot write at the same
/// time, and they replace the file atomically after a backup.
class HistoryFile
{
public:
    HistoryFile(QString path, BackupManager backups)
        : m_path(std::move(path)), m_backups(std::move(backups))
    {
    }

    [[nodiscard]] const QString& path() const { return m_path; }

    [[nodiscard]] Result<QList<HistoryEntry>> read() const;
    [[nodiscard]] static HistoryStatistics statistics(const QList<HistoryEntry>& entries);

    /// Adds a time to the entries that have none, and returns their number. The
    /// real time is unknown: the time of the previous entry is used.
    [[nodiscard]] Result<qsizetype> addTimestamps() const;

    /// Deletes the entries that seem to contain a secret, and returns their number.
    [[nodiscard]] Result<qsizetype> removeSecrets() const;

    [[nodiscard]] static QList<HistoryEntry> parse(const QByteArray& content);
    [[nodiscard]] static QByteArray serialize(const QList<HistoryEntry>& entries);
    static qsizetype estimateTimes(QList<HistoryEntry>& entries, qint64 lastModified);

    /// Decodes the "meta" bytes that zsh writes for some characters.
    [[nodiscard]] static QByteArray unmetafy(const QByteArray& text);

private:
    using Transformation = std::function<qsizetype(QList<HistoryEntry>&)>;
    [[nodiscard]] Result<qsizetype> rewrite(const QString& reason,
                                            const Transformation& transformation) const;

    QString m_path;
    BackupManager m_backups;
};

} // namespace zshmgr
