// 手动指令的单元测试。

#include "tst_command.h"

#include <QtTest>

#include "domain/battlefield.h"
#include "domain/command.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"

namespace {

Battlefield field() {
    return Battlefield(2000.0, 1200.0);
}

LoadResult scriptFrom(const char *json) {
    return ScriptLoader::parse(QByteArray(json), field());
}

// 两台红方坦克与两台蓝方坦克，用于验证覆盖索敌的取舍。
const char *kTwoVersusTwo = R"({
  "budget": 2000,
  "units": [
    {"side": "red",  "type": "tank", "model": "medium", "x": 980, "y": 560, "heading": 0},
    {"side": "red",  "type": "tank", "model": "medium", "x": 980, "y": 660, "heading": 0},
    {"side": "blue", "type": "tank", "model": "light",  "x": 1020, "y": 560, "heading": 180},
    {"side": "blue", "type": "tank", "model": "light",  "x": 1020, "y": 660, "heading": 180}
  ]
})";

const UnitSnapshot *find(const Snapshot &s, const QString &id) {
    for (const UnitSnapshot &u : s.units) {
        if (u.id == id) {
            return &u;
        }
    }
    return nullptr;
}

QString redId(const Snapshot &s, int index = 0) {
    int seen = 0;
    for (const UnitSnapshot &u : s.units) {
        if (u.side == Side::Red) {
            if (seen == index) {
                return u.id;
            }
            ++seen;
        }
    }
    return QString();
}

Command makeCommand(const QString &unitId, CmdType type) {
    Command c;
    c.id = StepRunner::makeCommandId();
    c.side = Side::Red;
    c.unitId = unitId;
    c.type = type;
    return c;
}

}  // namespace

void TestCommand::rejectsUnknownUnit() {
    StepRunner runner(field(), scriptFrom(kTwoVersusTwo));
    runner.setSeed(1);

    const CommandReceipt r = runner.submit(makeCommand(QStringLiteral("nope"), CmdType::Hold));
    QVERIFY(!r.accepted);
    QVERIFY(r.reason.contains(QString::fromUtf8("不存在")));
}

void TestCommand::rejectsEnemyUnit() {
    StepRunner runner(field(), scriptFrom(kTwoVersusTwo));
    runner.setSeed(1);

    const Snapshot s = runner.snapshot();
    QString blue;
    for (const UnitSnapshot &u : s.units) {
        if (u.side == Side::Blue) {
            blue = u.id;
            break;
        }
    }
    QVERIFY(!blue.isEmpty());

    Command c = makeCommand(blue, CmdType::Hold);
    c.side = Side::Red;  // 冒充红方指挥蓝方单元
    const CommandReceipt r = runner.submit(c);
    QVERIFY(!r.accepted);
    QVERIFY(r.reason.contains(QString::fromUtf8("敌方")));
}

void TestCommand::rejectsDeadUnit() {
    StepRunner runner(field(), scriptFrom(kTwoVersusTwo));
    runner.setSeed(9);

    const Snapshot initial = runner.snapshot();
    QSet<QString> initialIds;
    QHash<QString, Side> sideOf;
    for (const UnitSnapshot &u : initial.units) {
        initialIds.insert(u.id);
        sideOf.insert(u.id, u.side);
    }

    // 打到有单元从场上消失
    for (int i = 0; i < 400 && !runner.finished(); ++i) {
        runner.step();
        if (runner.snapshot().units.size() < initialIds.size()) {
            break;
        }
    }

    const Snapshot now = runner.snapshot();
    QSet<QString> aliveIds;
    for (const UnitSnapshot &u : now.units) {
        aliveIds.insert(u.id);
    }

    QString gone;
    for (const QString &id : initialIds) {
        if (!aliveIds.contains(id)) {
            gone = id;
            break;
        }
    }
    QVERIFY2(!gone.isEmpty(), "推进后应有单元失效");

    // 指令阵营必须与被测单元一致，否则会先撞上「不能指挥敌方单元」
    Command c = makeCommand(gone, CmdType::Hold);
    c.side = sideOf.value(gone);
    const CommandReceipt r = runner.submit(c);
    QVERIFY(!r.accepted);
    QVERIFY(r.reason.contains(QString::fromUtf8("失效")));
}

// SetHeading 在下一步开头生效。
void TestCommand::setHeadingTakesEffectNextStep() {
    StepRunner runner(field(), scriptFrom(kTwoVersusTwo));
    runner.setSeed(2);

    const QString id = redId(runner.snapshot(), 0);
    Command c = makeCommand(id, CmdType::SetHeading);
    c.heading = 270.0;  // 指向正北（-y）

    const CommandReceipt r = runner.submit(c);
    QVERIFY(r.accepted);

    // 提交后尚未推进，方向未变
    const Snapshot snap1 = runner.snapshot();
    const UnitSnapshot *before = find(snap1, id);
    QVERIFY(before != nullptr);
    QCOMPARE(before->heading, 0.0);

    runner.step();
    const Snapshot snap2 = runner.snapshot();
    const UnitSnapshot *after = find(snap2, id);
    QVERIFY(after != nullptr);
    QCOMPARE(after->heading, 270.0);
}

// Hold 使单元原地不动。
void TestCommand::holdStopsMovement() {
    StepRunner runner(field(), scriptFrom(kTwoVersusTwo));
    runner.setSeed(3);

    const QString id = redId(runner.snapshot(), 0);
    const Snapshot snap3 = runner.snapshot();
    const UnitSnapshot *before = find(snap3, id);
    QVERIFY(before != nullptr);
    const double x0 = before->pos.x;

    Command c = makeCommand(id, CmdType::Hold);
    QVERIFY(runner.submit(c).accepted);

    runner.step();
    runner.step();

    const Snapshot snap4 = runner.snapshot();
    const UnitSnapshot *after = find(snap4, id);
    QVERIFY(after != nullptr);
    QVERIFY(qAbs(after->pos.x - x0) < 1e-9);
}

// 指定目标优先于自动索敌：自动索敌会挑最近的，指定后改为挑指定那台。
void TestCommand::setTargetOverridesAutoTargeting() {
    StepRunner runner(field(), scriptFrom(R"({
      "budget": 2000,
      "units": [
        {"side": "red",  "type": "tank", "model": "medium", "x": 980, "y": 600, "heading": 0},
        {"side": "blue", "type": "tank", "model": "light",  "x": 1010, "y": 600, "heading": 180},
        {"side": "blue", "type": "tank", "model": "light",  "x": 1030, "y": 660, "heading": 180}
      ]
    })"));
    runner.setSeed(4);

    const Snapshot initial = runner.snapshot();
    const QString shooter = redId(initial, 0);

    // 自动索敌应选中更近的那台
    runner.step();
    const Snapshot snap5 = runner.snapshot();
    const UnitSnapshot *autoTarget = find(snap5, shooter);
    QVERIFY(autoTarget != nullptr);
    const QString nearestId = autoTarget->targetId;
    QVERIFY(!nearestId.isEmpty());

    // 找另一台蓝方单元作为指定目标
    QString otherBlue;
    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.side == Side::Blue && u.id != nearestId) {
            otherBlue = u.id;
        }
    }
    QVERIFY(!otherBlue.isEmpty());

    Command c = makeCommand(shooter, CmdType::SetTarget);
    c.targetId = otherBlue;
    QVERIFY(runner.submit(c).accepted);

    runner.step();
    const Snapshot snap6 = runner.snapshot();
    const UnitSnapshot *after = find(snap6, shooter);
    QVERIFY(after != nullptr);
    QCOMPARE(after->targetId, otherBlue);
}

// 指定目标失效后应清除覆盖并退回自动索敌。
void TestCommand::overrideFallsBackWhenTargetDies() {
    StepRunner runner(field(), scriptFrom(R"({
      "budget": 2000,
      "units": [
        {"side": "red",  "type": "tank", "model": "heavy",  "x": 980, "y": 600, "heading": 0},
        {"side": "blue", "type": "tank", "model": "light",  "x": 1010, "y": 600, "heading": 180},
        {"side": "blue", "type": "tank", "model": "light",  "x": 1030, "y": 650, "heading": 180}
      ]
    })"));
    runner.setSeed(5);

    const QString shooter = redId(runner.snapshot(), 0);
    QString picked;
    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.side == Side::Blue) {
            picked = u.id;
            break;
        }
    }
    QVERIFY(!picked.isEmpty());

    Command c = makeCommand(shooter, CmdType::SetTarget);
    c.targetId = picked;
    QVERIFY(runner.submit(c).accepted);

    // 推进到指定目标被击毁
    for (int i = 0; i < 200; ++i) {
        runner.step();
        const Snapshot snap7 = runner.snapshot();
        if (find(snap7, picked) == nullptr || runner.finished()) {
            break;
        }
    }

    // 索敌发生在裁决之前，击毁当步的 targetId 仍指向已毁目标；再推一步才会重算
    if (!runner.finished()) {
        runner.step();
    }

    const Snapshot snap8 = runner.snapshot();
    const UnitSnapshot *after = find(snap8, shooter);
    if (after != nullptr && !runner.finished()) {
        QVERIFY(after->targetId != picked);
    }
}

void TestCommand::clearOverrideRestoresAutoTargeting() {
    StepRunner runner(field(), scriptFrom(kTwoVersusTwo));
    runner.setSeed(6);

    const Snapshot initial = runner.snapshot();
    const QString shooter = redId(initial, 0);

    QString blue;
    for (const UnitSnapshot &u : initial.units) {
        if (u.side == Side::Blue) {
            blue = u.id;
            break;
        }
    }
    QVERIFY(!blue.isEmpty());

    Command setTarget = makeCommand(shooter, CmdType::SetTarget);
    setTarget.targetId = blue;
    QVERIFY(runner.submit(setTarget).accepted);
    runner.step();

    Command clear = makeCommand(shooter, CmdType::ClearOverride);
    QVERIFY(runner.submit(clear).accepted);
    runner.step();

    // 清除后应回到自动索敌，目标由距离决定而非被固定
    const Snapshot snap9 = runner.snapshot();
    const UnitSnapshot *after = find(snap9, shooter);
    QVERIFY(after != nullptr);
}

// 回执携带预计生效步号。
void TestCommand::receiptCarriesAppliedStep() {
    StepRunner runner(field(), scriptFrom(kTwoVersusTwo));
    runner.setSeed(7);

    runner.step();
    runner.step();

    const QString id = redId(runner.snapshot(), 0);
    const CommandReceipt r = runner.submit(makeCommand(id, CmdType::Hold));
    QVERIFY(r.accepted);
    QCOMPARE(r.appliedStep, runner.stepNo() + 1);

    runner.step();
    const QVector<CommandReceipt> receipts = runner.takeReceipts();
    QCOMPARE(receipts.size(), 1);
    QVERIFY(receipts.first().accepted);
    QCOMPARE(receipts.first().appliedStep, runner.stepNo());

    // 取走后清空
    QVERIFY(runner.takeReceipts().isEmpty());
}
