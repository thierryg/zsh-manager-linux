/// @file FileWatcher.h
/// Live notification of changes to a file, based on inotify.
#pragma once

#include <QHash>
#include <QObject>
#include <QSocketNotifier>
#include <QTimer>

#include <memory>

namespace zshmgr {

/// Watches a file through its parent directory. Most editors replace
/// the file with rename(), which would silently end a watch on the file itself.
/// When the file is a symbolic link, the directory of its target is watched too.
class FileWatcher : public QObject
{
    Q_OBJECT

public:
    explicit FileWatcher(const QString& path, QObject* parent = nullptr);
    ~FileWatcher() override;

    /// False when inotify is unavailable, for example when its limits are reached.
    [[nodiscard]] bool isActive() const { return !m_names.isEmpty(); }

signals:
    /// The file was written, replaced, created or deleted. Emitted once per burst.
    void fileChanged();

private:
    void watch(const QString& path);
    void readEvents();

    int m_descriptor{-1};
    QMultiHash<int, QByteArray> m_names; ///< Watch descriptor to file names.
    std::unique_ptr<QSocketNotifier> m_notifier;
    QTimer m_debounce;
};

} // namespace zshmgr
