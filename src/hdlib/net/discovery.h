#pragma once

// 局域网房间信标：主机周期广播房间端口，客户端扫描后在列表里一键加入。
#include <QObject>
#include <QString>
#include <QSet>

class QUdpSocket;
class QTimer;

class LobbyBeacon : public QObject {
    Q_OBJECT
public:
    explicit LobbyBeacon(QObject *parent = nullptr);
    ~LobbyBeacon() override;

    void startAdvertising(quint16 gamePort, const QString &roomName);
    void stopAdvertising();

    void scan(int timeoutMs = 1600);
    void stopScan();

signals:
    void roomFound(const QString &address, quint16 port, const QString &name);
    void scanFinished();

private:
    QUdpSocket *m_socket = nullptr;
    QTimer *m_timer = nullptr;
    QSet<QString> m_seen;
    bool m_advertising = false;
};
