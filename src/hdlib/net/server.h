#pragma once

// 主机侧联机：监听端口、管理客户端、握手、广播快照、接收客户端指令。
// 只经 net/protocol 与外界交换数据，不感知领域模型细节。

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include "domain/command.h"
#include "domain/snapshot.h"
#include "net/protocol.h"

class QTcpServer;
class QTcpSocket;

class GameServer : public QObject {
    Q_OBJECT

public:
    explicit GameServer(QObject *parent = nullptr);
    ~GameServer() override;

    // 开始监听。port 传 0 表示由系统分配，实际端口用 serverPort() 取。
    bool listen(quint16 port = 0);
    void close();
    bool isListening() const;

    quint16 serverPort() const;
    int clientCount() const;

    // 向全部已握手的客户端广播一步快照。
    void broadcastSnapshot(const Snapshot &snapshot);

    // 向全部客户端广播一条指令回执。
    void broadcastReceipt(const CommandReceipt &receipt);

signals:
    // 收到客户端指令。阵营已于握手阶段确定并要求一致。
    void commandReceived(const Command &command);

    // 收到客户端手动部署列表（蓝方单位数组）；主机收到后才能开战。
    void deployReceived(const QJsonArray &units);

    void clientCountChanged(int count);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();

private:
    void handleHello(QTcpSocket *socket, const QJsonObject &payload);
    void sendFrame(QTcpSocket *socket, protocol::MessageType type, const QJsonObject &payload);
    void sendWelcome(QTcpSocket *socket, bool accepted, const QString &reason);

    QTcpServer *m_server = nullptr;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    QHash<QTcpSocket *, Side> m_sides;
};
