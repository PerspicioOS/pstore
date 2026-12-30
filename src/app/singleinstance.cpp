// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "singleinstance.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>

#include <memory>
#include <unistd.h>

namespace {
constexpr int kMaxMessage = 64 * 1024;
}

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
{
}

SingleInstance::~SingleInstance()
{
    if (m_server)
        m_server->close();
}

QString SingleInstance::socketPath()
{
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty() || !QDir(dir).exists())
        dir = QDir::tempPath();
    return dir + QStringLiteral("/pstore-%1.socket").arg(::getuid());
}

bool SingleInstance::sendToRunning(const QString &importPath, const QString &runId, const QString &appKey)
{
    QLocalSocket socket;
    socket.connectToServer(socketPath());
    if (!socket.waitForConnected(1000))
        return false;
    QJsonObject msg;
    msg.insert(QStringLiteral("import"), importPath);
    msg.insert(QStringLiteral("run"), runId);
    msg.insert(QStringLiteral("app"), appKey);
    socket.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
    if (!socket.waitForBytesWritten(2000))
        return false;
    // Confirmação de recebimento
    QByteArray reply;
    while (!reply.contains('\n')) {
        if (!socket.waitForReadyRead(5000))
            return false;
        reply += socket.readAll();
    }
    return reply.startsWith("ok");
}

bool SingleInstance::listen()
{
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    const QString path = socketPath();
    if (!m_server->listen(path)) {
        // Arquivo de soquete que sobrou de uma falha: ninguém respondeu, então pode apagar
        QLocalServer::removeServer(path);
        if (!m_server->listen(path))
            return false;
    }
    connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::onConnection);
    return true;
}

void SingleInstance::onConnection()
{
    while (QLocalSocket *socket = m_server->nextPendingConnection()) {
        auto buffer = std::make_shared<QByteArray>();
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket, buffer] {
            *buffer += socket->readAll();
            if (buffer->size() > kMaxMessage) {
                socket->abort();
                return;
            }
            const int nl = buffer->indexOf('\n');
            if (nl < 0)
                return;
            const QJsonObject msg = QJsonDocument::fromJson(buffer->left(nl)).object();
            buffer->clear();
            QString path = msg.value(QStringLiteral("import")).toString();
            if (!QDir::isAbsolutePath(path))
                path.clear();
            const QString run = msg.value(QStringLiteral("run")).toString();
            const QString app = msg.value(QStringLiteral("app")).toString().left(256);
            socket->write("ok\n");
            socket->flush();
            emit requested(path, run, app);
            socket->disconnectFromServer();
        });
    }
}
