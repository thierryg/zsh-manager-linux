/// @file SingleInstance.h
#pragma once

#include <QLocalServer>
#include <QObject>

namespace zshmgr {

/// Ensures that one instance runs per user. A second start activates the first.
class SingleInstance final : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(const QString& name, QObject* parent = nullptr);

    /// Becomes the primary instance. Returns false when another one is running;
    /// that instance is then asked to show its window if `activate` is true.
    [[nodiscard]] bool acquire(bool activate);

signals:
    void activationRequested();

private:
    QString m_name;
    QLocalServer m_server;
};

} // namespace zshmgr
