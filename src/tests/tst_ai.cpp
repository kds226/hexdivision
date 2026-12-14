// 战术 AI 的行为回归：残血脱战回基地、远程单位被贴脸时拉距离、雷达前出到中线观测位。

#include "tst_ai.h"

#include "domain/geometry.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"

#include <QtTest>

#include <cmath>

namespace {

LoadResult parse(const char *json, const Battlefield &f) {
    return ScriptLoader::parse(QByteArray(json), f);
}

Battlefield fieldWithRedBase() {
    Battlefield f(2000.0, 2000.0);
    f.setBaseArea(Side::Red, Vec2{300.0, 300.0}, 240.0);
    // 蓝方基地也铺上，免得 AI 的基地相关分支遇到空指针时行为不一致
    f.setBaseArea(Side::Blue, Vec2{1700.0, 1700.0}, 240.0);
    return f;
}

// 红方轻坦在开图中间，蓝方雷达在侧前方——看得见、算敌人，但没有枪，不会把坦克磨死。
const char *kTankFacingInfantry = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "tank", "model": "light", "x": 900, "y": 900, "heading": 0},
    {"side": "blue", "type": "radar", "model": "short", "x": 1050, "y": 950, "heading": 180}
  ]
})";

// 红方自行炮，蓝方步兵贴到 90 米——远小于火炮射程，应该往后拉。
const char *kArtilleryCrowded = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "artillery", "model": "light", "x": 1000, "y": 1000, "heading": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1090, "y": 1000, "heading": 180}
  ]
})";

// 红方雷达 + 一个远处步兵：雷达没有枪，应该前出到中线附近当眼睛。
const char *kLoneRadar = R"({
  "budget": 4000,
  "units": [
    {"side": "red", "type": "radar", "model": "short", "x": 200, "y": 200, "heading": 0},
    {"side": "blue", "type": "infantry", "model": "rifle", "x": 1900, "y": 1900, "heading": 180}
  ]
})";

double distanceTo(const Vec2 &a, const Vec2 &b) {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

// 取指定类型单位的快照副本（不保留指向临时对象的指针）。
bool grab(const Snapshot &snap, const char *type, UnitSnapshot *out) {
    for (const UnitSnapshot &u : snap.units) {
        if (u.type == QLatin1String(type)) {
            *out = u;
            return true;
        }
    }
    return false;
}

}  // namespace

// 残血脱战：把血量压到 20% 之后，AI 应该把行进点指向本方基地，而不是继续往前顶。
void TestAi::lowHpTankRetreatsToBase() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(kTankFacingInfantry, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setEconomyEnabled(false);

    UnitSnapshot tank;
    QVERIFY(grab(runner.snapshot(), "tank", &tank));
    const double startDist = distanceTo(tank.pos, Vec2{300.0, 300.0});

    // 直接记一笔伤害：不走战斗判定，避免被一次齐射直接打死，测的只是「受伤后的决策」。
    QVERIFY(runner.damageUnit(tank.id, tank.maxHp * 4 / 5));
    runner.step();

    QVERIFY(grab(runner.snapshot(), "tank", &tank));
    QVERIFY2(tank.hp * 10 <= tank.maxHp * 3, "伤害没生效，场景不成立");
    QVERIFY2(tank.hasMoveTo, "残血坦克没有下达行进指令");
    const double goalDist = distanceTo(Vec2{tank.moveToX, tank.moveToY}, Vec2{300.0, 300.0});

    // 撤 60 步就够看出趋势：步兵会一路追着打，跑太久坦克会被磨死。
    for (int i = 0; i < 150 && !runner.finished(); ++i) {
        runner.step();
    }

    QVERIFY2(grab(runner.snapshot(), "tank", &tank), "坦克在撤退途中被打死了");
    const double endDist = distanceTo(tank.pos, Vec2{300.0, 300.0});
    QVERIFY2(goalDist < startDist - 300.0,
             qPrintable(QStringLiteral("行进点没指向基地：%1").arg(goalDist)));
    QVERIFY2(endDist < startDist - 120.0,
             qPrintable(QStringLiteral("残血坦克没有撤离：%1 -> %2").arg(startDist).arg(endDist)));
}

// 对照组：满血时行进点不该指向基地方向。
void TestAi::healthyTankStaysInFight() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(kTankFacingInfantry, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setEconomyEnabled(false);

    UnitSnapshot tank;
    QVERIFY(grab(runner.snapshot(), "tank", &tank));
    const double startDist = distanceTo(tank.pos, Vec2{300.0, 300.0});

    runner.step();
    QVERIFY(grab(runner.snapshot(), "tank", &tank));
    const double goalDist = tank.hasMoveTo
                                ? distanceTo(Vec2{tank.moveToX, tank.moveToY}, Vec2{300.0, 300.0})
                                : 1e9;
    QVERIFY2(goalDist > startDist - 100.0,
             qPrintable(QStringLiteral("健康坦克的行进点朝家里跑了：%1").arg(goalDist)));
}

// 自行炮被贴脸：行进点应该落在远离敌人的一侧。
void TestAi::artilleryBacksOffWhenCrowded() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(kArtilleryCrowded, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setEconomyEnabled(false);

    UnitSnapshot gun;
    UnitSnapshot foe;
    QVERIFY(grab(runner.snapshot(), "artillery", &gun));
    QVERIFY(grab(runner.snapshot(), "infantry", &foe));
    const double startGap = distanceTo(gun.pos, foe.pos);

    const Vec2 foePos = foe.pos;   // 步兵可能在本步就被一炮打死，位置先存下来
    runner.step();
    QVERIFY(grab(runner.snapshot(), "artillery", &gun));
    QVERIFY2(gun.hasMoveTo, "贴脸的火炮没有下达后撤指令");

    const Vec2 goal{gun.moveToX, gun.moveToY};
    const double goalGap = distanceTo(goal, foePos);
    QVERIFY2(goalGap > startGap + 60.0,
             qPrintable(QStringLiteral("火炮的行进点没有拉开距离：%1 -> %2")
                            .arg(startGap)
                            .arg(goalGap)));
}

// 雷达前出：从角落往中线推，但越界就被拦在观测线上。
void TestAi::radarPushesToMidfield() {
    const Battlefield f = fieldWithRedBase();
    const LoadResult script = parse(kLoneRadar, f);
    QVERIFY(script.ok);

    StepRunner runner(f, script);
    runner.setEconomyEnabled(false);

    UnitSnapshot radar;
    QVERIFY(grab(runner.snapshot(), "radar", &radar));
    const double startX = radar.pos.x;

    for (int i = 0; i < 400 && !runner.finished(); ++i) {
        runner.step();
    }

    QVERIFY(grab(runner.snapshot(), "radar", &radar));
    QVERIFY2(radar.pos.x > startX + 300.0,
             qPrintable(QStringLiteral("雷达没有前出：%1 -> %2").arg(startX).arg(radar.pos.x)));
    QVERIFY2(radar.pos.x <= 1250.0,
             qPrintable(QStringLiteral("雷达冲过中线太远：%1").arg(radar.pos.x)));
}
