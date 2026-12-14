// 弹药补给：打空回基地、基地圈内补满、补给车优先照顾最缺弹的友军。

#include "tst_supply.h"

#include <QtTest>

#include "domain/battlefield.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"

namespace {

LoadResult parse(const char *json, const Battlefield &f) {
    return ScriptLoader::parse(QByteArray(json), f);
}

// 只在红方左上角放一块基地的战场，蓝方不放。
Battlefield fieldWithRedBase() {
    Battlefield f(2000.0, 2000.0);
    f.setBaseArea(Side::Red, Vec2{300.0, 300.0}, 240.0);
    return f;
}

const char *kEmptyTankFarAway = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "tank", "model": "light", "x": 1000, "y": 1000, "heading": 0, "ammo": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1900, "heading": 180}
  ]
})";

const char *kTankBesideTruck = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "tank", "model": "light", "x": 700, "y": 600, "heading": 0, "ammo": 2},
    {"side": "red", "type": "supply", "model": "truck", "x": 735, "y": 600, "heading": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1900, "heading": 180}
  ]
})";

const char *kTwoThirstyTanks = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "tank", "model": "light", "x": 800, "y": 700, "heading": 0, "ammo": 1},
    {"side": "red", "type": "tank", "model": "light", "x": 900, "y": 600, "heading": 0, "ammo": 6},
    {"side": "red", "type": "supply", "model": "truck", "x": 1000, "y": 1100, "heading": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1900, "heading": 180}
  ]
})";

}  // namespace

// 补给车的参数：不带武器、比采矿车快、视野更远。
void TestSupply::truckSpec() {
    const ModelSpec *truck = WeaponRegistry::instance().find(QStringLiteral("supply"),
                                                             QStringLiteral("truck"));
    QVERIFY(truck != nullptr);
    QCOMPARE(truck->cost, 100);
    QCOMPARE(truck->maxHp, 90);
    QVERIFY(truck->kind == AttackKind::None);
    QCOMPARE(truck->maxAmmo, 4);   // 补给车自带 4 次补给
}

// 打空弹药的坦克会开回基地，进圈后补满。
void TestSupply::emptyAmmoReturnsToBase() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(kEmptyTankFarAway, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setEconomyEnabled(false);

    const UnitSnapshot *tank = nullptr;
    const Snapshot snap1 = runner.snapshot();
    for (const UnitSnapshot &u : snap1.units) {
        if (u.type == QLatin1String("tank")) {
            tank = &u;
        }
    }
    QVERIFY(tank != nullptr);
    QCOMPARE(tank->ammo, 0);

    // 移速提高后 AI 补满弹会继续出基地；这里改为逐帧观察“是否曾在基地圈内补满”，
    // 不再用固定 500 步后的位置做时序假设。
    bool refilledInBase = false;
    for (int i = 0; i < 500 && !runner.finished(); ++i) {
        runner.step();
        const Snapshot snap = runner.snapshot();
        for (const UnitSnapshot &u : snap.units) {
            if (u.type == QLatin1String("tank") && u.ammo >= u.maxAmmo
                && geometry::withinRange(Vec2{300.0, 300.0}, u.pos, 260.0)) {
                refilledInBase = true;
                break;
            }
        }
        if (refilledInBase) break;
    }
    QVERIFY2(refilledInBase, "打空弹药的坦克没有回基地补满");
}

// 手操补给车：先指定友军 → 靠近进绿圈补满 → 冷却期间不能补下一台 → 冷却结束补下一台；每次消耗 1 次库存。
void TestSupply::supplyTargetAndCooldown() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(R"({
      "budget": 4000,
      "units": [
        {"side": "red", "type": "tank", "model": "light", "x": 700, "y": 600, "heading": 0, "ammo": 1},
        {"side": "red", "type": "tank", "model": "light", "x": 760, "y": 600, "heading": 0, "ammo": 1},
        {"side": "red", "type": "supply", "model": "truck", "x": 820, "y": 600, "heading": 0},
        {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1900, "heading": 180}
      ]
    })", f);
    QVERIFY(script.ok);
    StepRunner runner(f, script);
    runner.setSeed(5);
    runner.setEconomyEnabled(false);
    runner.setManualSide(Side::Red);

    QString truckId, tank1, tank2;
    for (const UnitSnapshot &u : runner.snapshot().units) {
        if (u.type == QLatin1String("supply")) truckId = u.id;
        else if (u.type == QLatin1String("tank")) { if (tank1.isEmpty()) tank1 = u.id; else tank2 = u.id; }
    }
    QVERIFY(!truckId.isEmpty() && !tank1.isEmpty() && !tank2.isEmpty());

    auto submitTarget = [&](const QString &targetId) {
        Command c;
        c.id = StepRunner::makeCommandId();
        c.side = Side::Red;
        c.unitId = truckId;
        c.type = CmdType::SetTarget;
        c.targetId = targetId;
        QVERIFY(runner.submit(c).accepted);
    };
    auto unit = [&runner](const QString &id, UnitSnapshot *out) {
        for (const UnitSnapshot &u : runner.snapshot().units) if (u.id == id) { *out = u; return true; }
        return false;
    };
    auto ammoOf = [&](const QString &id) {
        UnitSnapshot u;
        return unit(id, &u) ? u.ammo : -1;
    };
    auto supplyAmmo = [&]() {
        UnitSnapshot t;
        return unit(truckId, &t) ? t.ammo : -1;
    };

    submitTarget(tank1);
    // 补给车掉头需要几秒（18°/步），等它靠近并补满
    for (int i = 0; i < 50 && ammoOf(tank1) < 8; ++i) runner.step();
    QCOMPARE(ammoOf(tank1), 8);         // 第一台补满
    QCOMPARE(supplyAmmo(), 3);          // 消耗 1 次库存
    QCOMPARE(ammoOf(tank2), 1);         // 第二台还没补

    submitTarget(tank2);                // 冷却中指定下一台
    for (int i = 0; i < 8; ++i) runner.step();
    QCOMPARE(ammoOf(tank2), 1);         // 冷却未结束，不能补

    for (int i = 0; i < StepRunner::kSupplyCooldownSteps + 25 && ammoOf(tank2) < 8; ++i) runner.step();
    QCOMPARE(ammoOf(tank2), 8);         // 冷却结束补满
    QCOMPARE(supplyAmmo(), 2);          // 再消耗 1 次
}

// 友军贴着补给车，一步之内就补满。
void TestSupply::truckRefillsNeighbour() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(kTankBesideTruck, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setEconomyEnabled(false);

    for (int i = 0; i < 3; ++i) {
        runner.step();
    }
    const Snapshot snap3 = runner.snapshot();
    for (const UnitSnapshot &u : snap3.units) {
        if (u.type == QLatin1String("tank")) {
            QCOMPARE(u.ammo, u.maxAmmo);
        }
    }
}

// 两台友军都缺弹时，补给车先奔弹药最少的那台。
void TestSupply::truckGoesToNeediest() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(kTwoThirstyTanks, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setEconomyEnabled(false);

    // 记录补给车与最缺弹那台坦克的初始位置（脚本里那台 ammo=1）
    double truckX = 0.0, truckY = 0.0;
    double needyX = 0.0, needyY = 0.0;
    int lowest = 999999;
    {
        const Snapshot snap = runner.snapshot();
        for (const UnitSnapshot &u : snap.units) {
            if (u.type == QLatin1String("supply")) {
                truckX = u.pos.x;
                truckY = u.pos.y;
            }
            if (u.type == QLatin1String("tank") && u.ammo < lowest) {
                lowest = u.ammo;
                needyX = u.pos.x;
                needyY = u.pos.y;
            }
        }
    }
    QVERIFY(truckX != 0.0 || truckY != 0.0);

    const double before = std::hypot(truckX - needyX, truckY - needyY);

    // 60 步足够看出它往哪边走，又不至于让战斗 AI 把坦克带太远
    for (int i = 0; i < 60; ++i) {
        runner.step();
    }

    const Snapshot snap = runner.snapshot();
    const UnitSnapshot *truck = nullptr;
    for (const UnitSnapshot &u : snap.units) {
        if (u.type == QLatin1String("supply")) {
            truck = &u;
        }
    }
    QVERIFY(truck != nullptr);
    const double after = std::hypot(truck->pos.x - needyX, truck->pos.y - needyY);
    QVERIFY2(after < before - 40.0, "补给车没有朝最缺弹的友军靠过去");
}
