#include "net/server.h"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

GameServer::GameServer(QObject *parent) : QObject(parent) {
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &GameServer::onNewConnection);
}

GameServer::~GameServer() {
    close();
}

bool GameServer::listen(quint16 port) {
    return m_server->listen(QHostAddress::Any, port);
}

void GameServer::close() {
    for (QTcpSocket *socket : m_sides.keys()) {
        socket->disconnectFromHost();
    }
    m_sides.clear();
    m_buffers.clear();
    m_server->close();
}

bool GameServer::isListening() const {
    return m_server->isListening();
}

quint16 GameServer::serverPort() const {
    return m_server->serverPort();
}

int GameServer::clientCount() const {
    return m_sides.size();
}

void GameServer::onNewConnection() {
    while (m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        m_buffers.insert(socket, QByteArray());

        connect(socket, &QTcpSocket::readyRead, this, &GameServer::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &GameServer::onDisconnected);
    }
}

void GameServer::onReadyRead() {
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (socket == nullptr || !m_buffers.contains(socket)) {
        return;
    }

    QByteArray &buffer = m_buffers[socket];
    buffer.append(socket->readAll());

    protocol::MessageType type;
    QJsonObject payload;
    QString error;
    while (protocol::takeFrame(&buffer, &type, &payload, &error)) {
        switch (type) {
        case protocol::MessageType::Hello:
            handleHello(socket, payload);
            break;

        case protocol::MessageType::Command: {
            // 未握手的连接不接受指令
            if (!m_sides.contains(socket)) {
                break;
            }
            Command command;
            if (protocol::jsonToCommand(payload, &command)) {
                // 越权：指令阵营必须与握手时登记的阵营一致
                if (command.side != m_sides.value(socket)) {
                    CommandReceipt receipt;
                    receipt.id = command.id;
                    receipt.accepted = false;
                    receipt.appliedStep = -1;
                    receipt.reason = QString::fromUtf8("越权指令：阵营不一致");
                    sendFrame(socket, protocol::MessageType::Ack,
                              protocol::receiptToJson(receipt));
                    break;
                }
                emit commandReceived(command);
            } else {
                emit protocolError(QString::fromUtf8("指令数据不完整或类型非法，已丢弃"));
            }
            break;
        }

        case protocol::MessageType::Script:
            handleScript(socket, payload);
            break;

        case protocol::MessageType::Deploy: {
            if (!m_sides.contains(socket)) {
                break;
            }
            emit deployReceived(payload.value(QStringLiteral("units")).toArray());
            break;
        }

        case protocol::MessageType::Bye:
            socket->disconnectFromHost();
            break;

        default:
            break;
        }
    }
    if (!error.isEmpty()) {
        emit protocolError(error);
    }
}

void GameServer::handleHello(QTcpSocket *socket, const QJsonObject &payload) {
    const int version = payload.value(QStringLiteral("version")).toInt(-1);
    if (version != protocol::kVersion) {
        sendWelcome(socket, false,
                    QString::fromUtf8("协议版本不一致：主机为 %1").arg(protocol::kVersion));
        socket->disconnectFromHost();
        return;
    }

    Side side = Side::Red;
    if (payload.value(QStringLiteral("side")).toString() == QLatin1String("blue")) {
        side = Side::Blue;
    }
    m_sides.insert(socket, side);
    sendWelcome(socket, true, QString());
    // 新加入的客户端先拿一份当前脚本/想定，保证双方看到的是同一份
    if (!m_script.isEmpty()) {
        sendScriptFrame(socket, m_script);
    }
    emit clientCountChanged(m_sides.size());
}

void GameServer::handleScript(QTcpSocket *socket, const QJsonObject &payload) {
    if (!m_sides.contains(socket)) {
        return;
    }
    const QByteArray script = payload.value(QStringLiteral("script")).toString().toUtf8();
    const quint32 expected = static_cast<quint32>(
        payload.value(QStringLiteral("checksum")).toDouble(-1.0));
    if (script.isEmpty() || protocol::checksumOf(script) != expected) {
        emit protocolError(QString::fromUtf8("客户端上传的想定校验和不符，可能被篡改，已拒绝"));
        return;
    }
    m_script = script;
    // 广播给除上传者外的所有客户端（上传者本地已有）
    for (QTcpSocket *peer : m_sides.keys()) {
        if (peer != socket) {
            sendScriptFrame(peer, m_script);
        }
    }
    emit scriptReceived(m_script);
}

void GameServer::setScript(const QByteArray &scriptJson) {
    if (scriptJson.isEmpty()) {
        return;
    }
    m_script = scriptJson;
    for (QTcpSocket *socket : m_sides.keys()) {
        sendScriptFrame(socket, m_script);
    }
}

void GameServer::sendScriptFrame(QTcpSocket *socket, const QByteArray &scriptJson) {
    QJsonObject payload;
    payload.insert(QStringLiteral("script"), QString::fromUtf8(scriptJson));
    payload.insert(QStringLiteral("checksum"),
                   static_cast<double>(protocol::checksumOf(scriptJson)));
    sendFrame(socket, protocol::MessageType::Script, payload);
}

void GameServer::sendWelcome(QTcpSocket *socket, bool accepted, const QString &reason) {
    QJsonObject payload;
    payload.insert(QStringLiteral("accepted"), accepted);
    payload.insert(QStringLiteral("reason"), reason);
    sendFrame(socket, protocol::MessageType::Welcome, payload);
}

void GameServer::sendFrame(QTcpSocket *socket, protocol::MessageType type,
                           const QJsonObject &payload) {
    if (socket == nullptr || socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    socket->write(protocol::encodeFrame(type, payload));
}

void GameServer::onDisconnected() {
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (socket == nullptr) {
        return;
    }
    const bool wasHandshaken = m_sides.contains(socket);
    m_sides.remove(socket);
    m_buffers.remove(socket);
    socket->deleteLater();

    if (wasHandshaken) {
        emit clientCountChanged(m_sides.size());
    }
}

void GameServer::broadcastSnapshot(const Snapshot &snapshot) {
    const QJsonObject payload = protocol::snapshotToJson(snapshot);
    for (QTcpSocket *socket : m_sides.keys()) {
        sendFrame(socket, protocol::MessageType::Snapshot, payload);
    }
}

void GameServer::broadcastReceipt(const CommandReceipt &receipt) {
    const QJsonObject payload = protocol::receiptToJson(receipt);
    for (QTcpSocket *socket : m_sides.keys()) {
        sendFrame(socket, protocol::MessageType::Ack, payload);
    }
}
