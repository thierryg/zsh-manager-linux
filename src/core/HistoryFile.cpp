#include "core/HistoryFile.h"

#include "core/FileStore.h"
#include "core/SecretScanner.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSysInfo>
#include <QThread>

#include <algorithm>
#include <cerrno>
#include <unistd.h>

namespace zshmgr {
namespace {

constexpr char kMeta = '\x83';

/// Lock compatible with zsh: a symbolic link named after the history file.
class HistoryLock
{
public:
    explicit HistoryLock(const QString& path) : m_path(QFile::encodeName(path + QStringLiteral(".LOCK")))
    {
        const QByteArray owner = QByteArray("/pid-") + QByteArray::number(::getpid()) + "/host-" +
                                 QSysInfo::machineHostName().toUtf8();
        constexpr int attempts = 30;
        for (int i = 0; i < attempts && !m_acquired; ++i) {
            m_acquired = ::symlink(owner.constData(), m_path.constData()) == 0;
            if (!m_acquired) {
                if (errno != EEXIST) {
                    return;
                }
                QThread::msleep(100);
            }
        }
    }
    ~HistoryLock()
    {
        if (m_acquired) {
            ::unlink(m_path.constData());
        }
    }
    HistoryLock(const HistoryLock&) = delete;
    HistoryLock& operator=(const HistoryLock&) = delete;

    [[nodiscard]] bool acquired() const { return m_acquired; }

private:
    QByteArray m_path;
    bool m_acquired{false};
};

} // namespace

QByteArray HistoryFile::unmetafy(const QByteArray& text)
{
    QByteArray result;
    result.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == kMeta && i + 1 < text.size()) {
            result.append(static_cast<char>(text.at(++i) ^ 0x20));
        } else {
            result.append(text.at(i));
        }
    }
    return result;
}

QString HistoryEntry::text() const
{
    return QString::fromUtf8(HistoryFile::unmetafy(command)).replace(QStringLiteral("\\\n"),
                                                                     QStringLiteral("\n"));
}

QList<HistoryEntry> HistoryFile::parse(const QByteArray& content)
{
    QList<HistoryEntry> entries;
    qsizetype position = 0;
    while (position < content.size()) {
        // A backslash at the end of a line continues the entry.
        auto end = position;
        for (;;) {
            end = content.indexOf('\n', end);
            if (end < 0) {
                end = content.size();
                break;
            }
            if (end > position && content.at(end - 1) == '\\') {
                ++end;
                continue;
            }
            break;
        }
        const QByteArray line = content.mid(position, end - position);
        position = end + 1;
        if (line.isEmpty()) {
            continue;
        }
        HistoryEntry entry;
        entry.command = line;
        // Format of EXTENDED_HISTORY: ": <start>:<duration>;<command>"
        if (line.startsWith(": ")) {
            const auto colon = line.indexOf(':', 2);
            const auto semicolon = line.indexOf(';', colon);
            bool validTime = false;
            bool validDuration = false;
            if (colon > 0 && semicolon > 0) {
                const qint64 time = line.mid(2, colon - 2).trimmed().toLongLong(&validTime);
                const qint64 duration =
                    line.mid(colon + 1, semicolon - colon - 1).toLongLong(&validDuration);
                if (validTime && validDuration) {
                    entry = {true, time, duration, line.mid(semicolon + 1)};
                }
            }
        }
        entries.append(entry);
    }
    return entries;
}

QByteArray HistoryFile::serialize(const QList<HistoryEntry>& entries)
{
    QByteArray content;
    for (const auto& entry : entries) {
        if (entry.stamped) {
            content += ": " + QByteArray::number(entry.time) + ':' +
                       QByteArray::number(entry.duration) + ';';
        }
        content += entry.command + '\n';
    }
    return content;
}

qsizetype HistoryFile::estimateTimes(QList<HistoryEntry>& entries, qint64 lastModified)
{
    qsizetype changed = 0;
    qint64 previous = 0;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        auto& entry = entries[i];
        if (!entry.stamped) {
            if (previous == 0) {
                // Before the first known time: use the next one, or the date of the file.
                const auto next = std::find_if(entries.cbegin() + i, entries.cend(),
                                               [](const HistoryEntry& item) { return item.stamped; });
                previous = next == entries.cend() ? lastModified : next->time;
            }
            entry.stamped = true;
            entry.time = previous;
            entry.duration = 0;
            ++changed;
        }
        previous = entry.time;
    }
    return changed;
}

Result<QList<HistoryEntry>> HistoryFile::read() const
{
    const auto content = readFile(m_path);
    if (!content) {
        return std::unexpected(content.error());
    }
    return parse(*content);
}

HistoryStatistics HistoryFile::statistics(const QList<HistoryEntry>& entries)
{
    HistoryStatistics result;
    result.total = entries.size();
    QHash<QString, qsizetype> counts;
    qint64 first = 0;
    qint64 last = 0;
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    for (const auto& entry : entries) {
        if (entry.stamped) {
            ++result.stamped;
            first = first == 0 ? entry.time : std::min(first, entry.time);
            last = std::max(last, entry.time);
        }
        const QString text = entry.text();
        result.withSecrets += SecretScanner::containsSecret(text) ? 1 : 0;
        const auto words = text.split(spaces, Qt::SkipEmptyParts);
        const bool sudo = words.value(0) == QLatin1String("sudo") && words.size() > 1 &&
                          !words.at(1).startsWith(QLatin1Char('-'));
        const QString name = words.value(sudo ? 1 : 0);
        if (!name.isEmpty()) {
            ++counts[name];
        }
    }
    if (last > 0) {
        result.first = QDateTime::fromSecsSinceEpoch(first);
        result.last = QDateTime::fromSecsSinceEpoch(last);
    }
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        result.topCommands.append({it.key(), it.value()});
    }
    std::sort(result.topCommands.begin(), result.topCommands.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    result.topCommands = result.topCommands.mid(0, 10);
    return result;
}

Result<qsizetype> HistoryFile::rewrite(const QString& reason,
                                       const Transformation& transformation) const
{
    if (!QFile::exists(m_path)) {
        return fail(ErrorCode::NotFound, QStringLiteral("%1 does not exist.").arg(m_path));
    }
    const HistoryLock lock(m_path);
    if (!lock.acquired()) {
        return fail(ErrorCode::Locked,
                    QStringLiteral("The history file is locked by a shell. Try again."),
                    QStringLiteral("If no shell is running, delete %1.LOCK.").arg(m_path));
    }
    const auto content = readFile(m_path);
    if (!content) {
        return std::unexpected(content.error());
    }
    auto entries = parse(*content);
    const auto changed = transformation(entries);
    if (changed == 0) {
        return 0;
    }
    if (auto backup = m_backups.create(m_path, *content, reason); !backup) {
        return std::unexpected(backup.error());
    }
    if (auto status = writeFile(m_path, serialize(entries)); !status) {
        return std::unexpected(status.error());
    }
    return changed;
}

Result<qsizetype> HistoryFile::addTimestamps() const
{
    const qint64 modified = QFileInfo(m_path).lastModified().toSecsSinceEpoch();
    return rewrite(QStringLiteral("add timestamps"), [modified](QList<HistoryEntry>& entries) {
        return estimateTimes(entries, modified);
    });
}

Result<qsizetype> HistoryFile::removeSecrets() const
{
    return rewrite(QStringLiteral("remove secrets"), [](QList<HistoryEntry>& entries) {
        const auto before = entries.size();
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [](const HistoryEntry& entry) {
                                         return SecretScanner::containsSecret(entry.text());
                                     }),
                      entries.end());
        return before - entries.size();
    });
}

} // namespace zshmgr
