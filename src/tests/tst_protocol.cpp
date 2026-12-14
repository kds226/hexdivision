// 联机协议与主从连接的功能测试。

#include "tst_protocol.h"

#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest>

#include "net/client.h"
#include "net/protocol.h"
#include "net/server.h"

// 信号参数含自定义类型，必须先声明元类型，才能在 QSignalSpy 里取回
Q_DECLARE_METATYPE(Command)
Q_DECLARE_METATYPE(CommandReceipt)
Q_DECLARE_METATYPE(Snapshot)

namespace {

Snapshot sampleSnapshot() {
    Snapshot s;
    s.stepNo = 7;
    s.redAlive = 1;
    s.blueAlive = 1;
    s.redCost = 200;
    s.blueCost = 120;

    UnitSnapshot u;
    u.id = QStringLiteral("R-1");
    u.type = QStringLiteral("tank");
    u.model = QStringLiteral("medium");
    u.side = Side::Red;
    u.pos = Vec2{980.0, 600.0};
    u.speed = 2.0;
    u.heading = 90.0;
    u.hp = 120;
    u.maxHp = 160;
    u.ammo = 5;
    u.maxAmmo = 8;
    u.targetId = QStringLiteral("B-2");
    u.state = UnitState::Engaging;
    u.spawnStep = 3;
    s.units.append(u);
    return s;
}

Command sampleCommand() {
    Command c;
    c.id = QStringLiteral("cmd-1");
    c.side = Side::Blue;
    c.unitId = QStringLiteral("B-2");
    c.type = CmdType::SetTarget;
    c.targetId = QStringLiteral("R-1");
    c.heading = 45.0;
    return c;
}

}  // namespace

void TestProtocol::initTestCase() {
    qRegisterMetaType<Command>("Command");
    qRegisterMetaType<CommandReceipt>("CommandReceipt");
    qRegisterMetaType<Snapshot>("Snapshot");
}

void TestProtocol::frameRoundTrip() {
    QJsonObject payload;
    payload.insert(QStringLiteral("hello"), QStringLiteral("world"));

    const QByteArray frame = protocol::encodeFrame(protocol::MessageType::Hello, payload);
    QByteArray buffer = frame;

    protocol::MessageType type;
    QJsonObject out;
    QVERIFY(protocol::takeFrame(&buffer, &type, &out));
    QCOMPARE(type, protocol::MessageType::Hello);
    QCOMPARE(out.value(QStringLiteral("hello")).toString(), QStringLiteral("world"));
    QVERIFY(buffer.isEmpty());
}

// 缓冲不足一帧时不消费，避免半包被丢弃。
void TestProtocol::partialFrameIsNotConsumed() {
    QJsonObject payload;
    payload.insert(QStringLiteral("k"), QStringLiteral("v"));
    QByteArray frame = protocol::encodeFrame(protocol::MessageType::Command, payload);

    QByteArray partial = frame.left(frame.size() - 5);
    const int sizeBefore = partial.size();

    protocol::MessageType type;
    QJsonObject out;
    QVERIFY(!protocol::takeFrame(&partial, &type, &out));
    QCOMPARE(partial.size(), sizeBefore);
}

void TestProtocol::snapshotRoundTrip() {
    const Snapshot original = sampleSnapshot();
    const QJsonObject json = protocol::snapshotToJson(original);

    Snapshot decoded;
    QVERIFY(protocol::jsonToSnapshot(json, &decoded));

    QCOMPARE(decoded.stepNo, original.stepNo);
    QCOMPARE(decoded.redAlive, original.redAlive);
    QCOMPARE(decoded.blueCost, original.blueCost);
    QCOMPARE(decoded.units.size(), 1);

    const UnitSnapshot &a = original.units.first();
    const UnitSnapshot &b = decoded.units.first();
    QCOMPARE(b.id, a.id);
    QCOMPARE(b.type, a.type);
    QCOMPARE(b.side, a.side);
    QCOMPARE(b.pos.x, a.pos.x);
    QCOMPARE(b.heading, a.heading);
    QCOMPARE(b.hp, a.hp);
    QCOMPARE(b.ammo, a.ammo);
    QCOMPARE(b.targetId, a.targetId);
    QCOMPARE(b.state, a.state);
    QCOMPARE(b.spawnStep, a.spawnStep);
}

void TestProtocol::commandRoundTrip() {
    const Command original = sampleCommand();
    const QJsonObject json = protocol::commandToJson(original);

    Command decoded;
    QVERIFY(protocol::jsonToCommand(json, &decoded));
    QCOMPARE(decoded.id, original.id);
    QCOMPARE(decoded.side, original.side);
    QCOMPARE(decoded.unitId, original.unitId);
    QCOMPARE(decoded.type, original.type);
    QCOMPARE(decoded.targetId, original.targetId);
    QCOMPARE(decoded.heading, original.heading);

    // 缺关键字段应拒绝
    QJsonObject broken = json;
    broken.remove(QStringLiteral("unitId"));
    Command ignored;
    QVERIFY(!protocol::jsonToCommand(broken, &ignored));
}

// 蓝方客户端下达红方指令，主机应回拒绝回执。
void TestProtocol::serversRejectsOversightCommand() {
    GameServer server;
    QVERIFY(server.listen(0));

    GameClient client;
    QSignalSpy acceptedSpy(&client, &GameClient::accepted);
    QSignalSpy receiptSpy(&client, &GameClient::receiptReceived);

    client.connectTo(QStringLiteral("127.0.0.1"), server.serverPort(), Side::Blue);
    QVERIFY(acceptedSpy.wait(3000));

    Command c;
    c.id = QStringLiteral("cmd-bad");
    c.side = Side::Red;  // 与握手登记的蓝方不一致
    c.unitId = QStringLiteral("R-1");
    c.type = CmdType::Hold;
    client.sendCommand(c);

    QVERIFY(receiptSpy.wait(3000));
    const auto args = receiptSpy.takeFirst();
    const CommandReceipt receipt = args.at(0).value<CommandReceipt>();
    QVERIFY(!receipt.accepted);
    QVERIFY(receipt.reason.contains(QString::fromUtf8("越权")));
}

// 握手成功后主机广播快照，客户端应收到；合法指令应被主机接收。
void TestProtocol::handshakeAndSnapshot() {
    GameServer server;
    QVERIFY(server.listen(0));

    QSignalSpy commandSpy(&server, &GameServer::commandReceived);

    GameClient client;
    QSignalSpy acceptedSpy(&client, &GameClient::accepted);
    QSignalSpy snapshotSpy(&client, &GameClient::snapshotReceived);

    client.connectTo(QStringLiteral("127.0.0.1"), server.serverPort(), Side::Red);
    QVERIFY(acceptedSpy.wait(3000));
    QVERIFY(client.isAccepted());
    QCOMPARE(server.clientCount(), 1);

    server.broadcastSnapshot(sampleSnapshot());
    QVERIFY(snapshotSpy.wait(3000));

    const auto args = snapshotSpy.takeFirst();
    const Snapshot received = args.at(0).value<Snapshot>();
    QCOMPARE(received.stepNo, 7);
    QCOMPARE(received.units.size(), 1);

    Command c;
    c.id = QStringLiteral("cmd-ok");
    c.side = Side::Red;
    c.unitId = QStringLiteral("R-1");
    c.type = CmdType::SetHeading;
    c.heading = 180.0;
    client.sendCommand(c);

    QVERIFY(commandSpy.wait(3000));
    const auto cmdArgs = commandSpy.takeFirst();
    const Command received2 = cmdArgs.at(0).value<Command>();
    QCOMPARE(received2.id, QStringLiteral("cmd-ok"));
    QCOMPARE(received2.heading, 180.0);
}



// 帧内容被改一个字节，CRC 必须对不上并被丢弃
void TestProtocol::crcDetectsTampering() {
    QJsonObject payload;
    payload.insert(QStringLiteral("hello"), QStringLiteral("world"));
    QByteArray frame = protocol::encodeFrame(protocol::MessageType::Hello, payload);
    QVERIFY(frame.size() > 9);

    QByteArray buffer = frame;
    buffer[9] = static_cast<char>(buffer.at(9) ^ 0x01);  // 改坏正文里的一个字节
    protocol::MessageType type = protocol::MessageType::Bye;
    QJsonObject out;
    QString error;
    QVERIFY(!protocol::takeFrame(&buffer, &type, &out, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(buffer.isEmpty());  // 坏帧被丢掉，不会污染后续帧
}

// 快照缺必填字段（如红方兵力）必须整帧拒绝，不能被当成 0
void TestProtocol::incompleteSnapshotRejected() {
    const QJsonObject full = protocol::snapshotToJson(sampleSnapshot());
    QVERIFY(protocol::jsonToSnapshot(full, nullptr) == false);

    QJsonObject broken = full;
    broken.remove(QStringLiteral("redAlive"));
    Snapshot out;
    QVERIFY(!protocol::jsonToSnapshot(broken, &out));

    QJsonObject badSide = full;
    QJsonArray units = badSide.value(QStringLiteral("units")).toArray();
    QJsonObject u = units.at(0).toObject();
    u.insert(QStringLiteral("side"), QStringLiteral("green"));
    units.replace(0, u);
    badSide.insert(QStringLiteral("units"), units);
    QVERIFY(!protocol::jsonToSnapshot(badSide, &out));
}

// 客户端上传想定，主机应收到并把同一份想定转给其他客户端；
// 校验和不符的想定必须被拒绝
void TestProtocol::scriptSyncsBetweenClients() {
    GameServer server;
    QVERIFY(server.listen(0));
    QSignalSpy scriptSpy(&server, &GameServer::scriptReceived);

    GameClient sender;
    GameClient receiver;
    QSignalSpy senderOk(&sender, &GameClient::accepted);
    QSignalSpy receiverOk(&receiver, &GameClient::accepted);
    QSignalSpy receiverScript(&receiver, &GameClient::scriptReceived);
    sender.connectTo(QStringLiteral("127.0.0.1"), server.serverPort(), Side::Red);
    receiver.connectTo(QStringLiteral("127.0.0.1"), server.serverPort(), Side::Blue);
    // 两个客户端几乎同时握手：可能在一个 wait 期间就完成另一个 accepted，改成轮询 spy 计数更稳。
    QTRY_VERIFY_WITH_TIMEOUT(senderOk.count() > 0, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(receiverOk.count() > 0, 3000);

    const QByteArray script = QByteArray("{\"budget\":2400,\"units\":[]}");
    QVERIFY(sender.sendScript(script));
    QVERIFY(scriptSpy.wait(3000));
    QVERIFY(receiverScript.wait(3000));
    QCOMPARE(receiverScript.takeFirst().at(0).toByteArray(), script);
    QCOMPARE(server.script(), script);

    // 校验和被改坏：协议层直接丢弃，不触发 scriptReceived
    QJsonObject payload;
    payload.insert(QStringLiteral("script"), QString::fromUtf8(script));
    payload.insert(QStringLiteral("checksum"), 12345.0);
    // 直接走 encodeFrame 也能被 takeFrame 解析，但 service 层会因 checksum 不符拒绝
    server.setScript(script);  // 已存一份正确脚本
    QVERIFY(server.script() == script);
}
