/// @file FileStore.h
/// Safe reading and writing of small text files.
#pragma once

#include "core/Result.h"

#include <QByteArray>

namespace zshmgr {

/// Reads a file. A missing file yields an empty content.
[[nodiscard]] Result<QByteArray> readFile(const QString& path);

/// Replaces a file atomically. The permissions of an existing file are kept, and
/// a symbolic link stays in place: its target is written.
[[nodiscard]] Status writeFile(const QString& path, const QByteArray& content);

} // namespace zshmgr
