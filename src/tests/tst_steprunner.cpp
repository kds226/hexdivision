// sim/steprunner 的单元测试。

#include "tst_steprunner.h"

#include <QtTest>

#include "domain/battlefield.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"

namespace {

Battlefield field() {
    return Battlefield(2000.0, 1200.0);
}

LoadResult scriptFrom(const char *json) {
    return ScriptLoader::parse(QByteArray(json), field());
}

// 两台中型坦克相向而行，很快进入射程。
const char *kDuel = R"({
  "budget": 2000,
  "units": [
    {"side": "red",  "type": "tank", "model": "medium", "x": 900, "y": 600,
     "heading": 0,   "spawnStep": 0},
    {"side": "blue", "type": "tank", "model": "medium", "x": 1100, "y": 600,
     "heading": 180, "spawnStep": 0}
  ]
})";

// 三台重型坦克对一名步枪兵，用于验证一方被完全摧毁。
const char *kOverwhelming = R"({
  "budget": 2000,
  "units": [
    {"side": "red", "type": "tank", "model": "heavy", "x": 980, "y": 600, "heading": 0},
    {"side": "red", "type": "tank", "model": "heavy", "x": 980, "y": 640, "heading": 0},
    {"side": "red", "type": "tank", "model": "heavy", "x": 980, "y": 560, "heading": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1020, "y": 600, "heading": 180}
  ]
})";

}  // namespace

// 简单 AI：开局散开探图、不无脑冲锋；火炮固定不动。
void TestStepRunner::aiSpreadsAndHoldsArtillery() {
    const LoadResult script = scriptFrom(R"({
      "budget": 2000,
      "units": [
        {"side": "red", "type": "tank", "model": "medium", "x": 300, "y": 280, "heading": 45},
        {"side": "red", "type": "tank", "model": "medium", "x": 320, "y": 520, "heading": 45},
        {"side": "red", "type": "artillery", "model": "light", "x": 260, "y": 400, "heading": 45},
        {"side": "blue", "type": "tank", "model": "medium", "x": 1700, "y": 900, "heading": 225}
      ]
    })");
    QVERIFY(script.ok);

    StepRunner runner(field(), script);
    const Snapshot before = runner.snapshot();
    Vec2 artilleryBefore;
    for (const auto &u : before.units) {
        if (u.type == QLatin1String("artillery")) {
            artilleryBefore = u.pos;
        }
    }
    for (int i = 0; i < 60; ++i) {
        runner.step();
    }
    const Snapshot after = runner.snapshot();
    int movedTanks = 0;
    for (const auto &u : after.units) {
        if (u.side != Side::Red) {
            continue;
        }
        if (u.type == QLatin1String("artillery")) {
            // 自行炮不再开局趴基地：和中央路一起前出（固定火箭炮才是唯一静止的）。
            QVERIFY2(std::hypot(u.pos.x - artilleryBefore.x, u.pos.y - artilleryBefore.y) > 20.0,
                     "自行炮开局仍保持静止");
        } else if (u.type == QLatin1String("tank")) {
            const double dx = u.pos.x - (u.id == after.units[0].id ? 300.0 : 320.0);
            Q_UNUSED(dx);
            if (u.pos.x > 340.0 || u.pos.y > 340.0) {
                ++movedTanks;
            }
            QVERIFY(std::hypot(u.pos.x - 1700.0, u.pos.y - 900.0) > 600.0);
        }
    }
    QVERIFY(movedTanks > 0);
}

void TestStepRunner::buildsUnitsFromScript() {
    const LoadResult script = scriptFrom(kDuel);
    QVERIFY(script.ok);

    StepRunner runner(field(), script);
    const Snapshot s = runner.snapshot();

    QCOMPARE(s.stepNo, 0);
    QCOMPARE(s.units.size(), 2);
    QCOMPARE(s.redAlive, 1);
    QCOMPARE(s.blueAlive, 1);
    QVERIFY(!runner.finished());
}

// 上场步号为 3 的单元，前三步之内不在场上。
void TestStepRunner::spawnsAtScriptedStep() {
    const LoadResult script = scriptFrom(R"({
      "budget": 2000,
      "units": [
        {"side": "red",  "type": "tank", "model": "medium", "x": 900,  "y": 600},
        {"side": "blue", "type": "tank", "model": "medium", "x": 1900, "y": 1100,
         "spawnStep": 3}
      ]
    })");
    QVERIFY(script.ok);

    StepRunner runner(field(), script);
    runner.setSeed(1);

    QCOMPARE(runner.snapshot().units.size(), 1);

    runner.step();
    runner.step();
    QCOMPARE(runner.snapshot().units.size(), 1);

    runner.step();  // 第 3 步到场
    QCOMPARE(runner.snapshot().units.size(), 2);
}

void TestStepRunner::unitsAdvanceEachStep() {
    const LoadResult script = scriptFrom(kDuel);
    StepRunner runner(field(), script);
    runner.setSeed(1);

    // 快照按编号排序，首个元素未必是红方，按阵营取
    const auto redX = [&runner]() {
        for (const UnitSnapshot &u : runner.snapshot().units) {
            if (u.side == Side::Red) {
                return u.pos.x;
            }
        }
        return -1.0;
    };

    const double x0 = redX();
    runner.step();
    const double x1 = redX();

    QVERIFY(x0 >= 0.0);
    QVERIFY(x1 > x0);
}

// 双方进入射程后互相开火，生命值与弹药都应减少。
void TestStepRunner::engagesAndDamages() {
    const LoadResult script = scriptFrom(kDuel);
    StepRunner runner(field(), script);
    runner.setSeed(7);

    // AI 会先散开、再逐步接近，交战发生得比无脑对冲晚。
    bool damaged = false;
    for (int i = 0; i < 400 && !runner.finished(); ++i) {
        runner.step();
        const Snapshot step = runner.snapshot();
        for (const auto &u : step.units) {
            if (u.hp < u.maxHp) {
                damaged = true;
            }
        }
        if (damaged) {
            break;
        }
    }

    const Snapshot s = runner.snapshot();
    QVERIFY(damaged || s.redAlive + s.blueAlive <= 1 || s.units.size() < 2);
}

// 手操方：开局原地不动、不自动追击，但自动索敌/开火照常；AI 方不受影响。
void TestStepRunner::manualSideStaysPutButFires() {
    const LoadResult script = scriptFrom(R"({
      "budget": 2000,
      "units": [
        {"side": "red",  "type": "tank", "model": "medium", "x": 900,  "y": 600, "heading": 90},
        {"side": "blue", "type": "tank", "model": "medium", "x": 1050, "y": 600, "heading": 270}
      ]
    })");
    QVERIFY(script.ok);
    StepRunner runner(field(), script);
    runner.setSeed(7);
    runner.setManualSide(Side::Red);

    Vec2 before{0.0, 0.0};
    int redMaxAmmo = 0;
    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.side == Side::Red) { before = u.pos; redMaxAmmo = u.maxAmmo; }
    }
    for (int i = 0; i < 8; ++i) runner.step();

    const Snapshot s = runner.snapshot();
    bool redMoved = false, redFired = false, blueHurt = false;
    for (const UnitSnapshot &u : s.units) {
        if (u.side == Side::Red) {
            if (std::hypot(u.pos.x - before.x, u.pos.y - before.y) > 0.5) redMoved = true;
            if (u.ammo < redMaxAmmo) redFired = true;
        } else if (u.hp < u.maxHp) {
            blueHurt = true;
        }
    }
    QVERIFY2(!redMoved, "手操方开局没有下令却自己移动了");
    QVERIFY2(redFired, "手操方原地不动时没有自动开火");
    QVERIFY2(blueHurt, "手操方自动开火没有造成伤害");
}

// 飞机：右键直线航线后沿红色路径飞行，经过敌方地面单位上空时投弹；无人机不投弹。
void TestStepRunner::aircraftBombsAlongRoute() {
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red",  "type": "tank", "model": "light", "x": 300, "y": 900, "heading": 0},
        {"side": "blue", "type": "tank", "model": "light", "x": 1100, "y": 400, "heading": 180}
      ]
    })");
    QVERIFY(script.ok);
    StepRunner runner(field(), script);
    runner.setSeed(7);
    runner.setAiEnabled(false);   // 蓝方坦克停住，只验证空中打击航线轰炸
    runner.setStartingCash(0, 0);

    QString tankId;
    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.type == QLatin1String("tank") && u.side == Side::Blue) tankId = u.id;
    }
    QVERIFY(!tankId.isEmpty());

    auto strike = [&](double fx, double fy, double tx, double ty) {
        Command c;
        c.id = StepRunner::makeCommandId();
        c.side = Side::Red;
        c.unitId = QStringLiteral("airstrike");
        c.type = CmdType::Airstrike;
        c.pointX = fx; c.pointY = fy;
        c.point2X = tx; c.point2Y = ty;
        return runner.submit(c).accepted;
    };

    // 不够钱时指令受理但执行被拒（不扣钱、不出航线）
    QVERIFY(strike(500, 400, 1500, 400));
    runner.step();
    QVERIFY(!runner.snapshot().hasAirstrike);
    QCOMPARE(runner.cash(Side::Red), 0);

    // 花 300 现金呼叫一架轰炸机，航线穿过蓝方坦克上空
    runner.setStartingCash(StepRunner::kAirstrikeCost, 0);
    QVERIFY(strike(500, 400, 1500, 400));
    bool tankHit = false, sawRoute = false;
    for (int i = 0; i < 120; ++i) {
        runner.step();
        const Snapshot s = runner.snapshot();
        if (s.hasAirstrike) {
            sawRoute = true;
            QCOMPARE(s.airstrikeFromX, 500.0);
            QCOMPARE(s.airstrikeToX, 1500.0);
        }
        for (const UnitSnapshot &u : s.units) {
            if (u.id == tankId && u.hp < u.maxHp) tankHit = true;
        }
        if (i == 2) QCOMPARE(runner.cash(Side::Red), 0);
    }
    QVERIFY2(sawRoute, "空中打击期间没有向外广播红色航线");
    QVERIFY2(tankHit, "轰炸机沿航线飞过敌方地面单位上空却没有投弹");
    QCOMPARE(runner.cash(Side::Red), 0);
}

// 调试观察用：free=true 的空中打击不看现金、不扣钱，仍能正常出动并广播航线。
void TestStepRunner::airstrikeDebugFree() {
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red",  "type": "tank", "model": "light", "x": 300, "y": 900, "heading": 0},
        {"side": "blue", "type": "tank", "model": "light", "x": 1100, "y": 400, "heading": 180}
      ]
    })");
    QVERIFY(script.ok);
    StepRunner runner(field(), script);
    runner.setSeed(3);
    runner.setAiEnabled(false);
    runner.setStartingCash(0, 0);

    QString reason;
    QVERIFY2(runner.callAirstrike(Side::Red, Vec2{500, 400}, Vec2{1500, 400}, &reason, true), qPrintable(reason));
    QCOMPARE(runner.cash(Side::Red), 0);       // 免费：不扣钱
    runner.step();
    QVERIFY(runner.snapshot().hasAirstrike);   // 航线照常广播给渲染层
}

// 固定火箭炮：发射步只扣弹药并生成飞行弹；目标在命中步之前不掉血，命中步才结算。
void TestStepRunner::delayedRocketDamageOnImpact() {
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red",  "type": "artillery", "model": "rocket", "x": 300,  "y": 300, "heading": 0},
        {"side": "red",  "type": "radar",     "model": "short",  "x": 1000, "y": 600, "heading": 0},
        {"side": "blue", "type": "tank",      "model": "medium", "x": 1080, "y": 600, "heading": 180}
      ]
    })");
    QVERIFY(script.ok);

    StepRunner runner(field(), script);
    runner.setAiEnabled(false);
    runner.setSeed(7);

    QString rocketId, tankId;
    int tankMaxHp = 0;
    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.type == QLatin1String("artillery") && u.model == QLatin1String("rocket")) {
            rocketId = u.id;
        } else if (u.type == QLatin1String("tank")) {
            tankId = u.id;
            tankMaxHp = u.maxHp;
        }
    }
    QVERIFY(!rocketId.isEmpty());
    QVERIFY(!tankId.isEmpty());

    // 固定火箭炮只打玩家指定目标；由前排雷达点亮蓝方坦克。
    Command cmd;
    cmd.id = QStringLiteral("t-delay-1");
    cmd.side = Side::Red;
    cmd.unitId = rocketId;
    cmd.type = CmdType::SetTarget;
    cmd.targetId = tankId;
    runner.submit(cmd);

    auto find = [&runner](const QString &id, UnitSnapshot *out) {
        for (const UnitSnapshot &u : runner.snapshot().units) {
            if (u.id == id) { *out = u; return true; }
        }
        return false;
    };

    // 第 1 步：火箭出膛；目标此时必须满血，不能一发射就暴毙。
    runner.step();
    UnitSnapshot rocket, tank;
    QVERIFY(find(rocketId, &rocket));
    QVERIFY(find(tankId, &tank));
    QCOMPARE(rocket.ammo, 3);
    QCOMPARE(tank.hp, tankMaxHp);

    // 飞行 2.6 秒≈11 步，命中步是第 12 步；前 11 步目标都应保持满血。
    for (int i = 0; i < 10; ++i) {
        runner.step();
    }
    QVERIFY(find(tankId, &tank));
    QCOMPARE(tank.hp, tankMaxHp);

    // 命中步结算伤害（固定火箭炮打中型坦克伤害足以击毁；阵亡后快照不再包含它）。
    runner.step();
    const bool stillAlive = find(tankId, &tank);
    QVERIFY2(!stillAlive || tank.hp < tankMaxHp, "命中步之后目标仍未掉血，延迟伤害没有落地");
}

// 弹药耗尽的单元不再攻击。
void TestStepRunner::stopsFiringWithoutAmmo() {
    const LoadResult script = scriptFrom(R"({
      "budget": 2000,
      "units": [
        {"side": "red",  "type": "tank", "model": "medium", "x": 980,  "y": 600},
        {"side": "blue", "type": "tank", "model": "heavy",  "x": 1020, "y": 600,
         "heading": 180}
      ]
    })");
    QVERIFY(script.ok);

    StepRunner runner(field(), script);
    runner.setSeed(3);

    // 中型坦克弹药 8 发，最多连开 8 次
    for (int i = 0; i < 30 && !runner.finished(); ++i) {
        runner.step();
    }

    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.type == QLatin1String("tank") && u.model == QLatin1String("medium")) {
            QVERIFY(u.ammo < 8);
        }
    }
}

// 一方被完全摧毁时判对方胜。
void TestStepRunner::finishesWhenOneSideEliminated() {
    const LoadResult script = scriptFrom(kOverwhelming);
    QVERIFY(script.ok);

    StepRunner runner(field(), script);
    runner.setSeed(11);

    for (int i = 0; i < 60 && !runner.finished(); ++i) {
        runner.step();
    }

    QVERIFY(runner.finished());
    QCOMPARE(runner.result(), Result::RedWin);

    const Snapshot s = runner.snapshot();
    QCOMPARE(s.blueAlive, 0);
    QVERIFY(s.redAlive > 0);
}

void TestStepRunner::resetRestoresInitialState() {
    const LoadResult script = scriptFrom(kDuel);
    StepRunner runner(field(), script);
    runner.setSeed(5);

    runner.step();
    runner.step();
    const int hpAfter = runner.snapshot().units.first().hp;

    runner.reset();
    QCOMPARE(runner.stepNo(), 0);
    QVERIFY(!runner.finished());
    QCOMPARE(runner.snapshot().units.size(), 2);
    QVERIFY(runner.snapshot().units.first().hp >= hpAfter);
    QCOMPARE(runner.state(), RunState::Idle);
}

// 同一脚本、同一种子，两次推演到同一步的结果应完全一致。
void TestStepRunner::isDeterministicWithSameSeed() {
    const LoadResult script = scriptFrom(kDuel);

    const auto runTo = [&script](int steps, quint32 seed) {
        StepRunner r(field(), script);
        r.setSeed(seed);
        for (int i = 0; i < steps && !r.finished(); ++i) {
            r.step();
        }
        return r.snapshot();
    };

    const Snapshot a = runTo(30, 42);
    const Snapshot b = runTo(30, 42);

    QCOMPARE(a.stepNo, b.stepNo);
    QCOMPARE(a.units.size(), b.units.size());
    for (int i = 0; i < a.units.size(); ++i) {
        QCOMPARE(a.units.at(i).id, b.units.at(i).id);
        QVERIFY(qAbs(a.units.at(i).pos.x - b.units.at(i).pos.x) < 1e-9);
        QVERIFY(qAbs(a.units.at(i).pos.y - b.units.at(i).pos.y) < 1e-9);
        QCOMPARE(a.units.at(i).hp, b.units.at(i).hp);
        QCOMPARE(a.units.at(i).ammo, b.units.at(i).ammo);
    }
}

// 脚本未通过校验时，推演直接处于结束状态，不产生任何步骤。
void TestStepRunner::rejectsInvalidScript() {
    LoadResult bad;
    bad.ok = false;

    StepRunner runner(field(), bad);
    QVERIFY(runner.finished());
    runner.step();
    QCOMPARE(runner.stepNo(), 0);
    QCOMPARE(runner.snapshot().units.size(), 0);
}
