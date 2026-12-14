#pragma once

#include <QObject>

// 联机协议与主从连接的功能测试。
class TestProtocol : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void frameRoundTrip();
    void partialFrameIsNotConsumed();
    void snapshotRoundTrip();
    void commandRoundTrip();
    void serversRejectsOversightCommand();
    void handshakeAndSnapshot();
    void crcDetectsTampering();
    void incompleteSnapshotRejected();
    void scriptSyncsBetweenClients();
};
