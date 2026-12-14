#pragma once

// 客户端侧联机：连接主机、握手、上传指令、接收快照。
// 客户端不本地计算推演，只渲染主机下发的快照。

#include <QByteArray>
#include <QJsonArray>
#include <QObject>
#include <QString>

#include "domain/command.h"
#include "domain/snapshot.h"
#include "net/protocol.h"

class QTcpSocket;

class GameClient : public QObject {
    Q_OBJECT

public:
    explicit GameClient(QObject *parent = nullptr);
    ~GameClient() override;

    // 连接主机并自动发送握手。阵营由调用方指定。
    void connectTo(const QString &host, quint16 port, Side side = Side::Blue);
    void disconnectFromHost();

    bool isConnected() const;
    bool isAccepted() const { return m_accepted; }
    Side side() const { return m_side; }

    // 上传一条指令。未握手完成时不发送。
    void sendCommand(const Command &command);

    // 上传本端手动部署列表（蓝方），由主机合入开局想定后开战。
    void sendDeploy(const QJsonArray &units);

    // 上传脚本与想定 JSON 原文（帧层自动带 CRC 校验）。未握手完成时不发送。
    // 返回 false 仅表示当前未连接/未握手。
    bool sendScript(const QByteArray &scriptJson);
    // 取最近一次握手时主机下发的脚本原文（用于回放上传与核对）。
    QByteArray scriptJson() const { return m_script; }

signals:
    void accepted();
    void rejected(const QString &reason);
    void disconnected();
    void snapshotReceived(const Snapshot &snapshot);
    void receiptReceived(const CommandReceipt &receipt);
    // 主机下发的脚本/想定原文（来自主机或其它客户端修改后的同步）
    void scriptReceived(const QByteArray &scriptJson);
    // 收到的帧损坏（CRC 不符/截断/非法长度/版本不匹配）时发出
    void protocolError(const QString &message);
    void errorOccurred(const QString &message);

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();

private:
    void sendFrame(protocol::MessageType type, const QJsonObject &payload);

    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    QByteArray m_script;
    Side m_side = Side::Blue;
    bool m_accepted = false;
};
