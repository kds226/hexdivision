#include "net/protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>

namespace protocol {

namespace {

constexpr int kHeaderSize = 8;  // 4 字节长度 + 4 字节 CRC32
constexpr quint32 kMaxFrameBytes = 8u * 1024u * 1024u;

// 标准 CRC32（多项式 0xEDB88320），用来发现被篡改或截断的帧。
quint32 crc32(const QByteArray &data) {
    quint32 crc = 0xFFFFFFFFu;
    for (int i = 0; i < data.size(); ++i) {
        crc ^= static_cast<unsigned char>(data.at(i));
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1u) ? (0xEDB88320u ^ (crc >> 1)) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

QString sideToText(Side side) {
    return side == Side::Red ? QStringLiteral("red") : QStringLiteral("blue");
}

Side sideFromText(const QString &text) {
    return text == QLatin1String("blue") ? Side::Blue : Side::Red;
}

QString stateToText(UnitState state) {
    switch (state) {
    case UnitState::Waiting:
        return QStringLiteral("waiting");
    case UnitState::Moving:
        return QStringLiteral("moving");
    case UnitState::Engaging:
        return QStringLiteral("engaging");
    case UnitState::Stopped:
        return QStringLiteral("stopped");
    case UnitState::Dead:
        return QStringLiteral("dead");
    }
    return QStringLiteral("waiting");
}

UnitState stateFromText(const QString &text) {
    if (text == QLatin1String("moving")) {
        return UnitState::Moving;
    }
    if (text == QLatin1String("engaging")) {
        return UnitState::Engaging;
    }
    if (text == QLatin1String("stopped")) {
        return UnitState::Stopped;
    }
    if (text == QLatin1String("dead")) {
        return UnitState::Dead;
    }
    return UnitState::Waiting;
}

QString causeToText(DeathCause cause) {
    switch (cause) {
    case DeathCause::None:
        return QStringLiteral("none");
    case DeathCause::Destroyed:
        return QStringLiteral("destroyed");
    case DeathCause::OutOfBounds:
        return QStringLiteral("outOfBounds");
    case DeathCause::Retired:
        return QStringLiteral("retired");
    }
    return QStringLiteral("none");
}

DeathCause causeFromText(const QString &text) {
    if (text == QLatin1String("destroyed")) {
        return DeathCause::Destroyed;
    }
    if (text == QLatin1String("outOfBounds")) {
        return DeathCause::OutOfBounds;
    }
    if (text == QLatin1String("retired")) {
        return DeathCause::Retired;
    }
    return DeathCause::None;
}

QString resultToText(Result result) {
    switch (result) {
    case Result::RedWin:
        return QStringLiteral("redWin");
    case Result::BlueWin:
        return QStringLiteral("blueWin");
    case Result::Draw:
        return QStringLiteral("draw");
    case Result::None:
        return QStringLiteral("none");
    }
    return QStringLiteral("none");
}

Result resultFromText(const QString &text) {
    if (text == QLatin1String("redWin")) {
        return Result::RedWin;
    }
    if (text == QLatin1String("blueWin")) {
        return Result::BlueWin;
    }
    if (text == QLatin1String("draw")) {
        return Result::Draw;
    }
    return Result::None;
}

QString cmdTypeToText(CmdType type) {
    switch (type) {
    case CmdType::SetHeading:
        return QStringLiteral("setHeading");
    case CmdType::SetTarget:
        return QStringLiteral("setTarget");
    case CmdType::Hold:
        return QStringLiteral("hold");
    case CmdType::ClearOverride:
        return QStringLiteral("clearOverride");
    case CmdType::MoveTo:
        return QStringLiteral("moveTo");
    case CmdType::Airstrike:
        return QStringLiteral("airstrike");
    }
    return QStringLiteral("hold");
}

CmdType cmdTypeFromText(const QString &text) {
    if (text == QLatin1String("setHeading")) {
        return CmdType::SetHeading;
    }
    if (text == QLatin1String("setTarget")) {
        return CmdType::SetTarget;
    }
    if (text == QLatin1String("clearOverride")) {
        return CmdType::ClearOverride;
    }
    if (text == QLatin1String("moveTo")) {
        return CmdType::MoveTo;
    }
    return CmdType::Hold;
}

}  // namespace

quint32 checksumOf(const QByteArray &data) {
    return crc32(data);
}

QByteArray encodeFrame(MessageType type, const QJsonObject &payload) {
    QJsonObject body = payload;
    body.insert(QStringLiteral("type"), typeName(type));
    body.insert(QStringLiteral("version"), kVersion);

    const QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
    const quint32 checksum = crc32(json);

    QByteArray frame;
    frame.resize(kHeaderSize);
    const quint32 length = static_cast<quint32>(json.size());
    frame[0] = static_cast<char>((length >> 24) & 0xFF);
    frame[1] = static_cast<char>((length >> 16) & 0xFF);
    frame[2] = static_cast<char>((length >> 8) & 0xFF);
    frame[3] = static_cast<char>(length & 0xFF);
    frame[4] = static_cast<char>((checksum >> 24) & 0xFF);
    frame[5] = static_cast<char>((checksum >> 16) & 0xFF);
    frame[6] = static_cast<char>((checksum >> 8) & 0xFF);
    frame[7] = static_cast<char>(checksum & 0xFF);
    frame.append(json);
    return frame;
}

bool takeFrame(QByteArray *buffer, MessageType *type, QJsonObject *payload, QString *error) {
    if (error != nullptr) {
        error->clear();
    }
    if (buffer == nullptr || buffer->size() < kHeaderSize) {
        return false;
    }

    const auto byte = [buffer](int index) {
        return static_cast<quint32>(static_cast<unsigned char>(buffer->at(index)));
    };
    const quint32 length = (byte(0) << 24) | (byte(1) << 16) | (byte(2) << 8) | byte(3);
    if (length == 0 || length > kMaxFrameBytes) {
        buffer->clear();
        if (error != nullptr) {
            *error = QString::fromUtf8("数据帧长度非法（%1 字节），判定为损坏").arg(length);
        }
        return false;
    }
    if (static_cast<quint32>(buffer->size()) < kHeaderSize + length) {
        return false;  // 数据还没收齐，保留缓冲等下一包
    }

    const quint32 expectedCrc = (byte(4) << 24) | (byte(5) << 16) | (byte(6) << 8) | byte(7);
    const QByteArray json = buffer->mid(kHeaderSize, static_cast<int>(length));
    buffer->remove(0, kHeaderSize + static_cast<int>(length));

    if (crc32(json) != expectedCrc) {
        if (error != nullptr) {
            *error = QString::fromUtf8("数据帧校验失败，内容可能被篡改或截断，已丢弃");
        }
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error != nullptr) {
            *error = QString::fromUtf8("数据帧 JSON 不完整或已损坏，已丢弃");
        }
        return false;
    }

    const QJsonObject object = doc.object();
    if (object.value(QStringLiteral("version")).toInt(-1) != kVersion) {
        if (error != nullptr) {
            *error = QString::fromUtf8("协议版本不匹配（收到 %1，本端 %2）")
                         .arg(object.value(QStringLiteral("version")).toInt(-1))
                         .arg(kVersion);
        }
        return false;
    }
    if (!typeFromName(object.value(QStringLiteral("type")).toString(), type)) {
        if (error != nullptr) {
            *error = QString::fromUtf8("未知消息类型，已丢弃该帧");
        }
        return false;
    }
    if (payload != nullptr) {
        *payload = object;
    }
    return true;
}

QString typeName(MessageType type) {
    switch (type) {
    case MessageType::Hello:
        return QStringLiteral("hello");
    case MessageType::Welcome:
        return QStringLiteral("welcome");
    case MessageType::Snapshot:
        return QStringLiteral("snapshot");
    case MessageType::Command:
        return QStringLiteral("command");
    case MessageType::Ack:
        return QStringLiteral("ack");
    case MessageType::Script:
        return QStringLiteral("script");
    case MessageType::Deploy:
        return QStringLiteral("deploy");
    case MessageType::Bye:
        return QStringLiteral("bye");
    }
    return QStringLiteral("bye");
}

bool typeFromName(const QString &name, MessageType *type) {
    if (type == nullptr) {
        return false;
    }
    if (name == QLatin1String("hello")) {
        *type = MessageType::Hello;
    } else if (name == QLatin1String("welcome")) {
        *type = MessageType::Welcome;
    } else if (name == QLatin1String("snapshot")) {
        *type = MessageType::Snapshot;
    } else if (name == QLatin1String("command")) {
        *type = MessageType::Command;
    } else if (name == QLatin1String("ack")) {
        *type = MessageType::Ack;
    } else if (name == QLatin1String("script")) {
        *type = MessageType::Script;
    } else if (name == QLatin1String("deploy")) {
        *type = MessageType::Deploy;
    } else if (name == QLatin1String("bye")) {
        *type = MessageType::Bye;
    } else {
        return false;
    }
    return true;
}

QJsonObject snapshotToJson(const Snapshot &snapshot) {
    QJsonArray units;
    for (const UnitSnapshot &u : snapshot.units) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), u.id);
        o.insert(QStringLiteral("type"), u.type);
        o.insert(QStringLiteral("model"), u.model);
        o.insert(QStringLiteral("side"), sideToText(u.side));
        o.insert(QStringLiteral("x"), u.pos.x);
        o.insert(QStringLiteral("y"), u.pos.y);
        o.insert(QStringLiteral("speed"), u.speed);
        o.insert(QStringLiteral("heading"), u.heading);
        o.insert(QStringLiteral("hp"), u.hp);
        o.insert(QStringLiteral("maxHp"), u.maxHp);
        o.insert(QStringLiteral("ammo"), u.ammo);
        o.insert(QStringLiteral("maxAmmo"), u.maxAmmo);
        o.insert(QStringLiteral("targetId"), u.targetId);
        o.insert(QStringLiteral("state"), stateToText(u.state));
        o.insert(QStringLiteral("deathCause"), causeToText(u.deathCause));
        o.insert(QStringLiteral("spawnStep"), u.spawnStep);
        o.insert(QStringLiteral("shotsFired"), u.shotsFired);
        if (u.hasTargetPos) {
            o.insert(QStringLiteral("targetX"), u.targetX);
            o.insert(QStringLiteral("targetY"), u.targetY);
        }
        units.append(o);
    }

    QJsonObject root;
    root.insert(QStringLiteral("stepNo"), snapshot.stepNo);
    root.insert(QStringLiteral("elapsedMs"), static_cast<double>(snapshot.elapsedMs));
    root.insert(QStringLiteral("units"), units);
    root.insert(QStringLiteral("redAlive"), snapshot.redAlive);
    root.insert(QStringLiteral("blueAlive"), snapshot.blueAlive);
    root.insert(QStringLiteral("redCost"), snapshot.redCost);
    root.insert(QStringLiteral("blueCost"), snapshot.blueCost);
    root.insert(QStringLiteral("redCash"), snapshot.redCash);
    root.insert(QStringLiteral("blueCash"), snapshot.blueCash);
    root.insert(QStringLiteral("redIncome"), snapshot.redIncome);
    root.insert(QStringLiteral("blueIncome"), snapshot.blueIncome);
    root.insert(QStringLiteral("redMines"), snapshot.redMines);
    root.insert(QStringLiteral("blueMines"), snapshot.blueMines);
    root.insert(QStringLiteral("redScore"), snapshot.redScore);
    root.insert(QStringLiteral("hasAirstrike"), snapshot.hasAirstrike);
    root.insert(QStringLiteral("airstrikeFromX"), snapshot.airstrikeFromX);
    root.insert(QStringLiteral("airstrikeFromY"), snapshot.airstrikeFromY);
    root.insert(QStringLiteral("airstrikeToX"), snapshot.airstrikeToX);
    root.insert(QStringLiteral("airstrikeToY"), snapshot.airstrikeToY);
    root.insert(QStringLiteral("blueScore"), snapshot.blueScore);
    root.insert(QStringLiteral("finished"), snapshot.finished);
    root.insert(QStringLiteral("result"), resultToText(snapshot.result));
    return root;
}

bool jsonToSnapshot(const QJsonObject &object, Snapshot *snapshot) {
    if (snapshot == nullptr) {
        return false;
    }
    const auto hasNumber = [](const QJsonObject &o, const char *key) {
        return o.value(QLatin1String(key)).isDouble();
    };
    if (!object.value(QStringLiteral("units")).isArray()
        || !hasNumber(object, "stepNo") || !hasNumber(object, "elapsedMs")
        || !hasNumber(object, "redAlive") || !hasNumber(object, "blueAlive")
        || !hasNumber(object, "redCost") || !hasNumber(object, "blueCost")
        || !object.value(QStringLiteral("finished")).isBool()
        || !object.value(QStringLiteral("result")).isString()) {
        return false;  // 缺字段 → 数据不完整，整帧丢弃
    }
    const QString resultText = object.value(QStringLiteral("result")).toString();
    if (resultText != QLatin1String("none") && resultText != QLatin1String("redWin")
        && resultText != QLatin1String("blueWin") && resultText != QLatin1String("draw")) {
        return false;
    }

    Snapshot s;
    s.stepNo = object.value(QStringLiteral("stepNo")).toInt();
    s.elapsedMs = static_cast<qint64>(object.value(QStringLiteral("elapsedMs")).toDouble());
    s.redAlive = object.value(QStringLiteral("redAlive")).toInt();
    s.blueAlive = object.value(QStringLiteral("blueAlive")).toInt();
    s.redCost = object.value(QStringLiteral("redCost")).toInt();
    s.blueCost = object.value(QStringLiteral("blueCost")).toInt();
    s.redCash = object.value(QStringLiteral("redCash")).toInt();
    s.blueCash = object.value(QStringLiteral("blueCash")).toInt();
    s.redIncome = object.value(QStringLiteral("redIncome")).toInt();
    s.blueIncome = object.value(QStringLiteral("blueIncome")).toInt();
    s.redMines = object.value(QStringLiteral("redMines")).toInt();
    s.blueMines = object.value(QStringLiteral("blueMines")).toInt();
    s.redScore = object.value(QStringLiteral("redScore")).toInt();
    s.blueScore = object.value(QStringLiteral("blueScore")).toInt();
    s.hasAirstrike = object.value(QStringLiteral("hasAirstrike")).toBool(false);
    s.airstrikeFromX = object.value(QStringLiteral("airstrikeFromX")).toDouble(0.0);
    s.airstrikeFromY = object.value(QStringLiteral("airstrikeFromY")).toDouble(0.0);
    s.airstrikeToX = object.value(QStringLiteral("airstrikeToX")).toDouble(0.0);
    s.airstrikeToY = object.value(QStringLiteral("airstrikeToY")).toDouble(0.0);
    s.finished = object.value(QStringLiteral("finished")).toBool();
    s.result = resultFromText(resultText);

    const QJsonArray units = object.value(QStringLiteral("units")).toArray();
    for (const QJsonValue &value : units) {
        if (!value.isObject()) {
            return false;
        }
        const QJsonObject o = value.toObject();
        static const char *const kNumberKeys[] = {
            "x", "y", "speed", "heading", "hp", "maxHp", "ammo", "maxAmmo"};
        for (const char *key : kNumberKeys) {
            if (!hasNumber(o, key)) {
                return false;
            }
        }
        UnitSnapshot u;
        u.id = o.value(QStringLiteral("id")).toString();
        u.type = o.value(QStringLiteral("type")).toString();
        u.model = o.value(QStringLiteral("model")).toString();
        const QString sideText = o.value(QStringLiteral("side")).toString();
        const QString stateText = o.value(QStringLiteral("state")).toString();
        if (u.id.isEmpty() || u.type.isEmpty() || u.model.isEmpty()
            || (sideText != QLatin1String("red") && sideText != QLatin1String("blue"))
            || (stateText != QLatin1String("waiting") && stateText != QLatin1String("moving")
                && stateText != QLatin1String("engaging") && stateText != QLatin1String("stopped")
                && stateText != QLatin1String("dead"))
            || !o.value(QStringLiteral("deathCause")).isString()
            || !hasNumber(o, "spawnStep") || !hasNumber(o, "shotsFired")) {
            return false;
        }
        u.side = sideFromText(sideText);
        u.pos = Vec2{o.value(QStringLiteral("x")).toDouble(), o.value(QStringLiteral("y")).toDouble()};
        u.speed = o.value(QStringLiteral("speed")).toDouble();
        u.heading = o.value(QStringLiteral("heading")).toDouble();
        u.hp = o.value(QStringLiteral("hp")).toInt();
        u.maxHp = o.value(QStringLiteral("maxHp")).toInt();
        u.ammo = o.value(QStringLiteral("ammo")).toInt();
        u.maxAmmo = o.value(QStringLiteral("maxAmmo")).toInt();
        u.targetId = o.value(QStringLiteral("targetId")).toString();
        u.state = stateFromText(stateText);
        u.deathCause = causeFromText(o.value(QStringLiteral("deathCause")).toString());
        u.spawnStep = o.value(QStringLiteral("spawnStep")).toInt();
        u.shotsFired = o.value(QStringLiteral("shotsFired")).toInt();
        u.hasTargetPos = o.contains(QStringLiteral("targetX")) && o.contains(QStringLiteral("targetY"))
                         && o.value(QStringLiteral("targetX")).isDouble()
                         && o.value(QStringLiteral("targetY")).isDouble();
        if (u.hasTargetPos) {
            u.targetX = o.value(QStringLiteral("targetX")).toDouble();
            u.targetY = o.value(QStringLiteral("targetY")).toDouble();
        }
        s.units.append(u);
    }

    *snapshot = s;
    return true;
}

QJsonObject commandToJson(const Command &command) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), command.id);
    o.insert(QStringLiteral("side"), sideToText(command.side));
    o.insert(QStringLiteral("unitId"), command.unitId);
    o.insert(QStringLiteral("cmdType"), cmdTypeToText(command.type));
    o.insert(QStringLiteral("heading"), command.heading);
    o.insert(QStringLiteral("targetId"), command.targetId);
    o.insert(QStringLiteral("pointX"), command.pointX);
    o.insert(QStringLiteral("pointY"), command.pointY);
    o.insert(QStringLiteral("point2X"), command.point2X);
    o.insert(QStringLiteral("point2Y"), command.point2Y);
    return o;
}

bool jsonToCommand(const QJsonObject &object, Command *command) {
    if (command == nullptr) {
        return false;
    }
    const QString sideText = object.value(QStringLiteral("side")).toString();
    const QString cmdText = object.value(QStringLiteral("cmdType")).toString();
    const bool cmdValid = cmdText == QLatin1String("hold")
                          || cmdText == QLatin1String("setHeading")
                          || cmdText == QLatin1String("setTarget")
                          || cmdText == QLatin1String("clearOverride")
                          || cmdText == QLatin1String("moveTo")
                          || cmdText == QLatin1String("airstrike");
    if ((sideText != QLatin1String("red") && sideText != QLatin1String("blue")) || !cmdValid
        || !object.value(QStringLiteral("heading")).isDouble()
        || !object.value(QStringLiteral("pointX")).isDouble()
        || !object.value(QStringLiteral("pointY")).isDouble()) {
        return false;  // 指令缺字段或类型非法
    }
    Command c;
    c.id = object.value(QStringLiteral("id")).toString();
    c.side = sideFromText(sideText);
    c.unitId = object.value(QStringLiteral("unitId")).toString();
    c.type = cmdTypeFromText(cmdText);
    c.heading = object.value(QStringLiteral("heading")).toDouble();
    c.targetId = object.value(QStringLiteral("targetId")).toString();
    c.pointX = object.value(QStringLiteral("pointX")).toDouble();
    c.pointY = object.value(QStringLiteral("pointY")).toDouble();
    c.point2X = object.value(QStringLiteral("point2X")).toDouble();
    c.point2Y = object.value(QStringLiteral("point2Y")).toDouble();

    if (c.id.isEmpty() || c.unitId.isEmpty()) {
        return false;
    }
    *command = c;
    return true;
}

QJsonObject receiptToJson(const CommandReceipt &receipt) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), receipt.id);
    o.insert(QStringLiteral("accepted"), receipt.accepted);
    o.insert(QStringLiteral("appliedStep"), receipt.appliedStep);
    o.insert(QStringLiteral("reason"), receipt.reason);
    return o;
}

bool jsonToReceipt(const QJsonObject &object, CommandReceipt *receipt) {
    if (receipt == nullptr) {
        return false;
    }
    if (!object.value(QStringLiteral("accepted")).isBool()
        || !object.value(QStringLiteral("appliedStep")).isDouble()) {
        return false;
    }
    CommandReceipt r;
    r.id = object.value(QStringLiteral("id")).toString();
    r.accepted = object.value(QStringLiteral("accepted")).toBool();
    r.appliedStep = object.value(QStringLiteral("appliedStep")).toInt();
    r.reason = object.value(QStringLiteral("reason")).toString();
    if (r.id.isEmpty()) {
        return false;
    }
    *receipt = r;
    return true;
}

}  // namespace protocol
