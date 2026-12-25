/// @file Async.h
/// Background execution of slow operations.
#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QtConcurrent>

#include <type_traits>
#include <utility>

namespace zshmgr {

/// Runs `work` in the thread pool, then calls `done` with its result in the
/// thread of `context`. Nothing is called if `context` was destroyed meanwhile:
/// the watcher is its child. QFuture::then() is avoided because it aborts in
/// that situation with Qt 6.2.
template <typename Work, typename Done>
void runAsync(QObject* context, Work&& work, Done&& done)
{
    using Value = std::invoke_result_t<std::decay_t<Work>>;
    auto* watcher = new QFutureWatcher<Value>(context);
    QObject::connect(watcher, &QFutureWatcherBase::finished, context,
                     [watcher, callback = std::forward<Done>(done)]() mutable {
                         watcher->deleteLater();
                         callback(watcher->result());
                     });
    watcher->setFuture(QtConcurrent::run(std::forward<Work>(work)));
}

} // namespace zshmgr
