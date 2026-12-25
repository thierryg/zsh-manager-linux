#include "core/FileWatcher.h"

#include <QFile>
#include <QFileInfo>

#include <sys/inotify.h>
#include <unistd.h>

namespace zshmgr {

using namespace std::chrono_literals;

FileWatcher::FileWatcher(const QString& path, QObject* parent) : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(250ms);
    connect(&m_debounce, &QTimer::timeout, this, &FileWatcher::fileChanged);

    m_descriptor = ::inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    if (m_descriptor < 0) {
        return;
    }
    watch(path);
    const QString target = QFileInfo(path).canonicalFilePath();
    if (!target.isEmpty() && target != path) {
        watch(target);
    }
    m_notifier = std::make_unique<QSocketNotifier>(m_descriptor, QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, &FileWatcher::readEvents);
}

FileWatcher::~FileWatcher()
{
    m_notifier.reset();
    if (m_descriptor >= 0) {
        ::close(m_descriptor);
    }
}

void FileWatcher::watch(const QString& path)
{
    const QFileInfo info(path);
    const int id = ::inotify_add_watch(m_descriptor,
                                       QFile::encodeName(info.absolutePath()).constData(),
                                       IN_CLOSE_WRITE | IN_MOVED_TO | IN_MOVED_FROM | IN_DELETE);
    if (id >= 0) {
        m_names.insert(id, QFile::encodeName(info.fileName()));
    }
}

void FileWatcher::readEvents()
{
    alignas(inotify_event) char buffer[16384];
    bool relevant = false;
    for (;;) {
        const auto count = ::read(m_descriptor, buffer, sizeof(buffer));
        if (count <= 0) {
            break;
        }
        for (const char* position = buffer; position < buffer + count;) {
            const auto* event = reinterpret_cast<const inotify_event*>(position);
            // An overflow means that events were lost: assume a change.
            relevant = relevant || (event->mask & IN_Q_OVERFLOW) != 0 ||
                       (event->len > 0 && m_names.contains(event->wd, QByteArray(event->name)));
            position += sizeof(inotify_event) + event->len;
        }
    }
    if (relevant) {
        m_debounce.start();
    }
}

} // namespace zshmgr
