#include "gui/SingleInstance.h"

#include <QLocalSocket>

namespace zshmgr {

SingleInstance::SingleInstance(const QString& name, QObject* parent)
    : QObject(parent), m_name(name)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (auto* socket = m_server.nextPendingConnection()) {
            const auto read = [this, socket] {
                if (socket->readAll().contains("show")) {
                    emit activationRequested();
                }
            };
            connect(socket, &QLocalSocket::readyRead, this, read);
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            if (socket->bytesAvailable() > 0) {
                read();
            }
        }
    });
}

bool SingleInstance::acquire(bool activate)
{
    QLocalSocket socket;
    socket.connectToServer(m_name);
    if (socket.waitForConnected(500)) {
        socket.write(activate ? "show" : "ping");
        socket.waitForBytesWritten(500);
        return false;
    }
    // Nobody answers: a socket left by a crash can be removed safely.
    QLocalServer::removeServer(m_name);
    return m_server.listen(m_name);
}

} // namespace zshmgr
