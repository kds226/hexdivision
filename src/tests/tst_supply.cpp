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
    QVERIFY(truck->maxAmmo == 0);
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
