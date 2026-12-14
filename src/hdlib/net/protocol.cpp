#include "net/protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>

namespace protocol {

namespace {

constexpr int kHeaderSize = 4;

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

QByteArray encodeFrame(MessageType type, const QJsonObject &payload) {
    QJsonObject body = payload;
    body.insert(QStringLiteral("type"), typeName(type));
    body.insert(QStringLiteral("version"), kVersion);

    const QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);

    QByteArray frame;
    frame.resize(kHeaderSize);
    const quint32 length = static_cast<quint32>(json.size());
    frame[0] = static_cast<char>((length >> 24) & 0xFF);
    frame[1] = static_cast<char>((length >> 16) & 0xFF);
    frame[2] = static_cast<char>((length >> 8) & 0xFF);
    frame[3] = static_cast<char>(length & 0xFF);
    frame.append(json);
    return frame;
}

bool takeFrame(QByteArray *buffer, MessageType *type, QJsonObject *payload) {
    if (buffer == nullptr || buffer->size() < kHeaderSize) {
        return false;
    }

    const auto byte = [buffer](int index) {
        return static_cast<quint32>(static_cast<unsigned char>(buffer->at(index)));
    };
    const quint32 length = (byte(0) << 24) | (byte(1) << 16) | (byte(2) << 8) | byte(3);

    if (static_cast<quint32>(buffer->size()) < kHeaderSize + length) {
        return false;
    }

    const QByteArray json = buffer->mid(kHeaderSize, static_cast<int>(length));
    buffer->remove(0, kHeaderSize + static_cast<int>(length));

    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    const QJsonObject object = doc.object();
    if (!typeFromName(object.value(QStringLiteral("type")).toString(), type)) {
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
    root.insert(QStringLiteral("blueScore"), snapshot.blueScore);
    root.insert(QStringLiteral("finished"), snapshot.finished);
    root.insert(QStringLiteral("result"), resultToText(snapshot.result));
    return root;
}

bool jsonToSnapshot(const QJsonObject &object, Snapshot *snapshot) {
    if (snapshot == nullptr) {
        return false;
    }
    if (!object.value(QStringLiteral("units")).isArray()) {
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
    s.finished = object.value(QStringLiteral("finished")).toBool();
    s.result = resultFromText(object.value(QStringLiteral("result")).toString());

    const QJsonArray units = object.value(QStringLiteral("units")).toArray();
    for (const QJsonValue &value : units) {
        if (!value.isObject()) {
            return false;
        }
        const QJsonObject o = value.toObject();
        UnitSnapshot u;
        u.id = o.value(QStringLiteral("id")).toString();
        u.type = o.value(QStringLiteral("type")).toString();
        u.model = o.value(QStringLiteral("model")).toString();
        u.side = sideFromText(o.value(QStringLiteral("side")).toString());
        u.pos = Vec2{o.value(QStringLiteral("x")).toDouble(), o.value(QStringLiteral("y")).toDouble()};
        u.speed = o.value(QStringLiteral("speed")).toDouble();
        u.heading = o.value(QStringLiteral("heading")).toDouble();
        u.hp = o.value(QStringLiteral("hp")).toInt();
        u.maxHp = o.value(QStringLiteral("maxHp")).toInt();
        u.ammo = o.value(QStringLiteral("ammo")).toInt();
        u.maxAmmo = o.value(QStringLiteral("maxAmmo")).toInt();
        u.targetId = o.value(QStringLiteral("targetId")).toString();
        u.state = stateFromText(o.value(QStringLiteral("state")).toString());
        u.deathCause = causeFromText(o.value(QStringLiteral("deathCause")).toString());
        u.spawnStep = o.value(QStringLiteral("spawnStep")).toInt();
        u.shotsFired = o.value(QStringLiteral("shotsFired")).toInt();
        u.targetX = o.value(QStringLiteral("targetX")).toDouble();
        u.targetY = o.value(QStringLiteral("targetY")).toDouble();
        u.hasTargetPos = o.contains(QStringLiteral("targetX"));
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
    return o;
}

bool jsonToCommand(const QJsonObject &object, Command *command) {
    if (command == nullptr) {
        return false;
    }
    Command c;
    c.id = object.value(QStringLiteral("id")).toString();
    c.side = sideFromText(object.value(QStringLiteral("side")).toString());
    c.unitId = object.value(QStringLiteral("unitId")).toString();
    c.type = cmdTypeFromText(object.value(QStringLiteral("cmdType")).toString());
    c.heading = object.value(QStringLiteral("heading")).toDouble();
    c.targetId = object.value(QStringLiteral("targetId")).toString();
    c.pointX = object.value(QStringLiteral("pointX")).toDouble();
    c.pointY = object.value(QStringLiteral("pointY")).toDouble();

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
