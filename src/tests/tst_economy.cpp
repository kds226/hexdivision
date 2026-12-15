// 经济系统的单元测试：采矿车、矿场收入与战斗中增援。

#include "tst_economy.h"

#include <QtTest>

#include "domain/battlefield.h"
#include "domain/weapon.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"

namespace {

// 只在指定位置放一处矿场的战场。
Battlefield fieldWithMine(const Vec2 &center, double radius) {
    Battlefield f(2000.0, 2000.0);
    MineField mine;
    mine.center = center;
    mine.radius = radius;
    QVector<MineField> mines;
    mines.push_back(mine);
    f.setMineFields(mines);
    return f;
}

LoadResult scriptFrom(const char *json, const Battlefield &f) {
    return ScriptLoader::parse(QByteArray(json), f);
}

// 一辆红方采矿车，正压在矿场中心。
const char *kMinerInMine = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "miner", "model": "standard", "x": 250, "y": 1000, "heading": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1100, "heading": 180}
  ]
})";

// 一辆红方采矿车，离矿场很远。
const char *kMinerAway = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "miner", "model": "standard", "x": 600, "y": 300, "heading": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1100, "heading": 180}
  ]
})";

}  // namespace

// 采矿车的参数：造价、生命、速度取中型，火力与步枪兵一致。
void TestEconomy::minerSpec() {
    const ModelSpec *miner = WeaponRegistry::instance().find(QStringLiteral("miner"),
                                                             QStringLiteral("standard"));
    QVERIFY(miner != nullptr);
    // 采矿队：固定配发、不占预算，只能采矿，无战斗力，视野极小。
    QCOMPARE(miner->cost, 0);
    QCOMPARE(miner->maxHp, 110);
    QCOMPARE(miner->maxSpeed, 3.0);
    QCOMPARE(miner->attack, 0);
    QCOMPARE(miner->range, 0.0);
    QCOMPARE(miner->maxAmmo, 0);
    QCOMPARE(miner->sight, 50.0);
    QCOMPARE(miner->kind, AttackKind::None);
}

// 采矿车停在矿场里，每秒产 kMineIncomePerSecond 金；4 步为 1 秒。
void TestEconomy::incomeAccruesInMine() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(kMinerInMine, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    QCOMPARE(runner.incomePerSecond(Side::Red), StepRunner::kMineIncomePerSecond);

    for (int i = 0; i < 4; ++i) {
        runner.step();
    }
    // 4 步 = 1 秒，收入为 kMineIncomePerSecond
    QCOMPARE(runner.cash(Side::Red), StepRunner::kMineIncomePerSecond);
    QCOMPARE(runner.snapshot().redCash, StepRunner::kMineIncomePerSecond);
    QCOMPARE(runner.snapshot().redIncome, StepRunner::kMineIncomePerSecond);
}

// 不在矿场里就没有产出。
void TestEconomy::noIncomeOutsideMine() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(kMinerAway, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    for (int i = 0; i < 4; ++i) {
        runner.step();
    }
    QCOMPARE(runner.cash(Side::Red), 0);
    QCOMPARE(runner.snapshot().redIncome, 0);
}

// 别的兵种停在矿场里不产钱，只有采矿车算。
void TestEconomy::nonMinerGivesNoIncome() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "infantry", "model": "rifle", "x": 250, "y": 1000, "heading": 0},
        {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1100, "heading": 180}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    for (int i = 0; i < 4; ++i) {
        runner.step();
    }
    QCOMPARE(runner.cash(Side::Red), 0);
}

// 采矿车的 AI 会自己走到矿场里，到位后开始产钱。
void TestEconomy::minerWalksToMine() {
    const Battlefield f = fieldWithMine(Vec2{1000.0, 600.0}, 110.0);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "miner", "model": "standard", "x": 300, "y": 300, "heading": 45},
        {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1100, "heading": 180}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    QCOMPARE(runner.incomePerSecond(Side::Red), 0);

    for (int i = 0; i < 400 && !runner.finished(); ++i) {
        runner.step();
    }
    // 走到矿场里停下，开始按每矿每秒 kMineIncomePerSecond 产金
    QCOMPARE(runner.incomePerSecond(Side::Red), StepRunner::kMineIncomePerSecond);
    QVERIFY(runner.cash(Side::Red) > 0);
}

// 一个矿场里不能同时有双方采矿：两边都在场就是争夺中，谁都产不出钱。
void TestEconomy::contestedMineGivesNoIncome() {
    const Battlefield f = fieldWithMine(Vec2{1000.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "miner", "model": "standard", "x": 980, "y": 980, "heading": 45},
        {"side": "blue", "type": "miner", "model": "standard", "x": 1020, "y": 1020, "heading": 225}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    QCOMPARE(runner.incomePerSecond(Side::Red), 0);
    QCOMPARE(runner.incomePerSecond(Side::Blue), 0);

    for (int i = 0; i < 20; ++i) {
        runner.step();
    }
    QCOMPARE(runner.cash(Side::Red), 0);
    QCOMPARE(runner.cash(Side::Blue), 0);
    const Snapshot snap = runner.snapshot();
    QCOMPARE(snap.redMines, 0);
    QCOMPARE(snap.blueMines, 0);
}

// 只有一方在矿场里时，那个矿场就归他，另一方没有收入。
void TestEconomy::oneSidedMineIsOwned() {
    const Battlefield f = fieldWithMine(Vec2{1000.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "miner", "model": "standard", "x": 990, "y": 990, "heading": 45},
        {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1900, "heading": 225}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    for (int i = 0; i < 4; ++i) {
        runner.step();
    }
    const Snapshot snap = runner.snapshot();
    QCOMPARE(snap.redMines, 1);
    QCOMPARE(snap.blueMines, 0);
    QCOMPARE(snap.redIncome, StepRunner::kMineIncomePerSecond);
    QCOMPARE(runner.cash(Side::Red), StepRunner::kMineIncomePerSecond);
}

// 采矿队波次：三路各一支；阵亡后该路冷却 10 秒（40 步）补一支；不花钱、不重复生成。
void TestEconomy::minerWavesRespawnPerLane() {
    Battlefield f(2000.0, 2000.0);
    QVector<MineField> mines;
    for (const Vec2 &c : {Vec2{1800.0, 200.0}, Vec2{200.0, 1800.0}, Vec2{1000.0, 1000.0}}) {
        MineField m; m.center = c; m.radius = 100.0; mines.push_back(m);
    }
    f.setMineFields(mines);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "miner", "model": "standard", "x": 260, "y": 260, "heading": 0},
        {"side": "red", "type": "miner", "model": "standard", "x": 340, "y": 260, "heading": 0},
        {"side": "red", "type": "miner", "model": "standard", "x": 420, "y": 260, "heading": 0},
        {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1900, "heading": 180}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setSeed(11);
    runner.setStartingCash(100, 100);
    runner.setMinerWavesEnabled(true);

    const auto redMiners = [&runner]() {
        int n = 0;
        for (const UnitSnapshot &u : runner.snapshot().units) {
            if (u.side == Side::Red && u.type == QLatin1String("miner")) ++n;
        }
        return n;
    };
    QCOMPARE(redMiners(), 3);
    for (int i = 0; i < 60; ++i) runner.step();
    QCOMPARE(redMiners(), 3);   // 三路各一支，不会重复生成

    QString victim;
    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.side == Side::Red && u.type == QLatin1String("miner")) { victim = u.id; break; }
    }
    QVERIFY(!victim.isEmpty());
    QVERIFY(runner.damageUnit(victim, 999));
    runner.step();              // 该步登记冷却
    QCOMPARE(redMiners(), 2);
    for (int i = 0; i < StepRunner::kMinerRespawnSteps - 2; ++i) runner.step();
    QCOMPARE(redMiners(), 2);   // 冷却期间不补
    runner.step();
    QCOMPARE(redMiners(), 2);
    runner.step();              // 到点：该路补一支
    QCOMPARE(redMiners(), 3);
    QCOMPARE(runner.cash(Side::Red), 100);   // 补采矿队不花经济
    for (int i = 0; i < 40; ++i) runner.step();
    QCOMPARE(redMiners(), 3);   // 每路最多一支，不会多补
}

// 增援要花钱：钱不够就拒绝，钱够就扣款并给出单元编号。
void TestEconomy::reinforcementCostsCash() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "tank", "model": "medium", "x": 300, "y": 300, "heading": 45}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(100, 0);

    // 轻型坦克 170 金，只有 100 金
    const StepRunner::ReinforcementResult poor =
        runner.requestReinforcement(Side::Red, QStringLiteral("tank"), QStringLiteral("light"),
                                    Vec2{400.0, 400.0});
    QVERIFY(!poor.ok);
    QVERIFY(poor.reason.contains(QString::fromUtf8("金钱不足")));
    QCOMPARE(runner.cash(Side::Red), 100);

    runner.setStartingCash(200, 0);
    const StepRunner::ReinforcementResult ok =
        runner.requestReinforcement(Side::Red, QStringLiteral("tank"), QStringLiteral("light"),
                                    Vec2{400.0, 400.0});
    QVERIFY(ok.ok);
    QVERIFY(!ok.unitId.isEmpty());
    QCOMPARE(runner.cash(Side::Red), 200 - 170);
}

// 只能往本方半场投：蓝方点到红方半场要被拒。
void TestEconomy::reinforcementRejectsForeignHalf() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "blue", "type": "tank", "model": "medium", "x": 1700, "y": 900, "heading": 225}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 3000);

    const StepRunner::ReinforcementResult bad =
        runner.requestReinforcement(Side::Blue, QStringLiteral("infantry"), QStringLiteral("rifle"),
                                    Vec2{200.0, 300.0});
    QVERIFY(!bad.ok);
    QVERIFY(bad.reason.contains(QString::fromUtf8("本方半场")));
    QCOMPARE(runner.cash(Side::Blue), 3000);
}

// 增援成功后，新单元出现在下一次快照里。
void TestEconomy::reinforcementAddsUnitToBattlefield() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "tank", "model": "medium", "x": 300, "y": 300, "heading": 45}
      ]
    })", f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(1000, 0);
    const int before = runner.snapshot().redAlive;

    const StepRunner::ReinforcementResult r =
        runner.requestReinforcement(Side::Red, QStringLiteral("infantry"), QStringLiteral("rifle"),
                                    Vec2{500.0, 500.0});
    QVERIFY(r.ok);

    const Snapshot snap = runner.snapshot();
    QCOMPARE(snap.redAlive, before + 1);
    bool found = false;
    for (const UnitSnapshot &u : snap.units) {
        if (u.id == r.unitId) {
            found = true;
            QCOMPARE(u.type, QStringLiteral("infantry"));
            QVERIFY(u.state != UnitState::Waiting);
        }
    }
    QVERIFY(found);
}

// 推演结束后不再接受增援。
void TestEconomy::reinforcementRejectedWhenFinished() {
    Battlefield f(2000.0, 2000.0);
    LoadResult bad;
    bad.ok = false;
    StepRunner runner(f, bad);
    QVERIFY(runner.finished());

    const StepRunner::ReinforcementResult r =
        runner.requestReinforcement(Side::Red, QStringLiteral("infantry"), QStringLiteral("rifle"),
                                    Vec2{400.0, 400.0});
    QVERIFY(!r.ok);
    QVERIFY(!r.reason.isEmpty());
}

// 关掉经济：矿场不再产金，采矿车停在原地不往矿场跑。
void TestEconomy::economyDisabledStopsIncome() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(kMinerInMine, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    runner.setEconomyEnabled(false);
    for (int i = 0; i < 8; ++i) {
        runner.step();
    }
    QCOMPARE(runner.cash(Side::Red), 0);
    QCOMPARE(runner.cash(Side::Blue), 0);
    const Snapshot snap = runner.snapshot();
    QCOMPARE(snap.redIncome, 0);
    QCOMPARE(snap.blueIncome, 0);
    QCOMPARE(snap.redMines, 0);
}

// 关掉经济时增援必须被拒，并且拒绝理由要说清楚。
void TestEconomy::economyDisabledRejectsReinforcement() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(kMinerInMine, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(2000, 2000);
    runner.setEconomyEnabled(false);

    const StepRunner::ReinforcementResult r =
        runner.requestReinforcement(Side::Red, QStringLiteral("infantry"), QStringLiteral("rifle"),
                                    Vec2{500.0, 500.0});
    QVERIFY(!r.ok);
    QVERIFY(r.reason.contains(QString::fromUtf8("关闭")));
    // 钱不能白扣
    QCOMPARE(runner.cash(Side::Red), 2000);
}

// 中途切换要立刻生效：先关着跑，再打开，收入从下一步开始算。
void TestEconomy::economyToggleTakesEffectMidRun() {
    const Battlefield f = fieldWithMine(Vec2{250.0, 1000.0}, 100.0);
    const LoadResult script = scriptFrom(kMinerInMine, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setStartingCash(0, 0);
    runner.setEconomyEnabled(false);
    for (int i = 0; i < 4; ++i) {
        runner.step();
    }
    QCOMPARE(runner.cash(Side::Red), 0);

    runner.setEconomyEnabled(true);
    QVERIFY(runner.economyEnabled());
    const int before = runner.cash(Side::Red);
    for (int i = 0; i < 4; ++i) {
        runner.step();
    }
    QCOMPARE(runner.cash(Side::Red) - before, StepRunner::kMineIncomePerSecond);
}