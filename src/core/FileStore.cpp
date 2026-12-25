#include "core/FileStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace zshmgr {

Result<QByteArray> readFile(const QString& path)
{
    QFile file(path);
    if (!file.exists()) {
        return QByteArray{};
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot read %1.").arg(path), file.errorString());
    }
    return file.readAll();
}

Status writeFile(const QString& path, const QByteArray& content)
{
    const QString directory = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(directory)) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot create %1.").arg(directory));
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() ||
        !file.commit()) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot write %1.").arg(path), file.errorString());
    }
    return {};
}

} // namespace zshmgr
