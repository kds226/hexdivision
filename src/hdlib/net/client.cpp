#include "net/client.h"

#include <QJsonObject>
#include <QTcpSocket>

GameClient::GameClient(QObject *parent) : QObject(parent) {
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &GameClient::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &GameClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &GameClient::onDisconnected);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const auto errorSignal = &QAbstractSocket::errorOccurred;
#else
    const auto errorSignal = QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error);
#endif
    connect(m_socket, errorSignal, this, [this](QAbstractSocket::SocketError) {
        emit errorOccurred(m_socket->errorString());
    });
}

GameClient::~GameClient() {
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
}

void GameClient::connectTo(const QString &host, quint16 port, Side side) {
    m_side = side;
    m_accepted = false;
    m_buffer.clear();
    m_socket->connectToHost(host, port);
}

void GameClient::disconnectFromHost() {
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        sendFrame(protocol::MessageType::Bye, QJsonObject());
    }
    m_socket->disconnectFromHost();
}

bool GameClient::isConnected() const {
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void GameClient::onConnected() {
    QJsonObject hello;
    hello.insert(QStringLiteral("side"),
                 m_side == Side::Red ? QStringLiteral("red") : QStringLiteral("blue"));
    sendFrame(protocol::MessageType::Hello, hello);
}

void GameClient::onReadyRead() {
    m_buffer.append(m_socket->readAll());

    protocol::MessageType type;
    QJsonObject payload;
    while (protocol::takeFrame(&m_buffer, &type, &payload)) {
        switch (type) {
        case protocol::MessageType::Welcome: {
            // 局部变量不能与信号同名，否则 emit accepted() 会解析到变量上
            const bool ok = payload.value(QStringLiteral("accepted")).toBool();
            m_accepted = ok;
            if (ok) {
                emit accepted();
            } else {
                emit rejected(payload.value(QStringLiteral("reason")).toString());
            }
            break;
        }

        case protocol::MessageType::Snapshot: {
            Snapshot snapshot;
            if (protocol::jsonToSnapshot(payload, &snapshot)) {
                emit snapshotReceived(snapshot);
            }
            break;
        }

        case protocol::MessageType::Ack: {
            CommandReceipt receipt;
            if (protocol::jsonToReceipt(payload, &receipt)) {
                emit receiptReceived(receipt);
            }
            break;
        }

        case protocol::MessageType::Bye:
            m_socket->disconnectFromHost();
            break;

        default:
            break;
        }
    }
}

void GameClient::onDisconnected() {
    m_accepted = false;
    emit disconnected();
}

void GameClient::sendCommand(const Command &command) {
    if (!m_accepted) {
        return;
    }
    sendFrame(protocol::MessageType::Command, protocol::commandToJson(command));
}

void GameClient::sendDeploy(const QJsonArray &units) {
    if (!m_accepted) {
        return;
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("units"), units);
    sendFrame(protocol::MessageType::Deploy, payload);
}

void GameClient::sendFrame(protocol::MessageType type, const QJsonObject &payload) {
    if (m_socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    m_socket->write(protocol::encodeFrame(type, payload));
}
