// sim/crowdprobe 的单元测试。

#include "tst_crowd.h"

#include <QtTest>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "domain/battlefield.h"
#include "domain/unit.h"
#include "domain/weapon.h"
#include "sim/crowdprobe.h"

namespace {

const Troops *mediumTank() {
    static const std::unique_ptr<Troops> obj =
        WeaponRegistry::instance().create(QStringLiteral("tank"), QStringLiteral("medium"));
    return obj.get();
}

const Troops *attackerJet() {
    static const std::unique_ptr<Troops> obj =
        WeaponRegistry::instance().create(QStringLiteral("aircraft"), QStringLiteral("attacker"));
    return obj.get();
}

double gap(const Unit &a, const Unit &b) {
    const double dx = a.position().x - b.position().x;
    const double dy = a.position().y - b.position().y;
    return std::sqrt(dx * dx + dy * dy);
}

// 推进若干步，返回过程中两单元的最小间距。
double driveAndTrackGap(Unit &mover, const Unit &other, const Battlefield &field,
                        const std::vector<const Unit *> &units, int steps) {
    double closest = gap(mover, other);
    for (int i = 0; i < steps; ++i) {
        const CrowdProbe probe(field, units, mover);
        mover.update(1.0, probe);
        closest = std::min(closest, gap(mover, other));
    }
    return closest;
}

}  // namespace

// 迎面推进的单元不能穿进对方占位：任何时刻圆心距都不小于两个半径之和。
void TestCrowd::liveUnitBlocks() {
    Battlefield field(800.0, 600.0);
    Unit chaser(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    Unit wall(QStringLiteral("b1"), Side::Blue, 0, mediumTank());
    chaser.setPosition(Vec2{100.0, 300.0});
    wall.setPosition(Vec2{400.0, 300.0});
    chaser.activate();
    wall.activate();
    wall.setHolding(true);

    const std::vector<const Unit *> units{&chaser, &wall};
    const double closest = driveAndTrackGap(chaser, wall, field, units, 400);

    QVERIFY2(closest >= CrowdProbe::kUnitRadius * 2.0,
             qPrintable(QStringLiteral("最小间距 %1 小于占位直径").arg(closest)));
    QVERIFY(chaser.position().x > 100.0);  // 确实在推进，不是原地不动
}

// 失效的单元立刻让位，后来者可以直接碾过它的位置。
void TestCrowd::deadUnitReleases() {
    Battlefield field(800.0, 600.0);
    Unit chaser(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    Unit wall(QStringLiteral("b1"), Side::Blue, 0, mediumTank());
    chaser.setPosition(Vec2{100.0, 300.0});
    wall.setPosition(Vec2{400.0, 300.0});
    chaser.activate();
    wall.activate();
    wall.applyDamage(9999);

    const std::vector<const Unit *> units{&chaser, &wall};
    const double closest = driveAndTrackGap(chaser, wall, field, units, 400);

    QVERIFY(!wall.isAlive());
    QVERIFY2(closest < CrowdProbe::kUnitRadius, "失效单元仍在挡路");
    QVERIFY(chaser.position().x > 420.0);
}

// 空中单元越障飞行：既不挡地面单元，也不被地面单元挡。
void TestCrowd::airborneIgnoresCrowd() {
    Battlefield field(800.0, 600.0);
    Unit ground(QStringLiteral("b1"), Side::Blue, 0, mediumTank());
    Unit jet(QStringLiteral("r1"), Side::Red, 0, attackerJet());
    ground.setPosition(Vec2{300.0, 300.0});
    ground.activate();
    ground.setHolding(true);
    jet.setPosition(Vec2{200.0, 300.0});
    jet.activate();

    const std::vector<const Unit *> units{&ground, &jet};
    const CrowdProbe fromJet(field, units, jet);
    const CrowdProbe fromGround(field, units, ground);

    QVERIFY(!fromJet.blocked(Vec2{300.0, 300.0}));
    QVERIFY(!fromGround.blocked(Vec2{200.0, 300.0}));
}

// 还没到上场步号的单元不占位，避免后续波次把自己人卡在出生点。
void TestCrowd::waitingUnitDoesNotOccupy() {
    Battlefield field(800.0, 600.0);
    Unit mover(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    Unit latent(QStringLiteral("r2"), Side::Red, 99, mediumTank());
    mover.setPosition(Vec2{100.0, 300.0});
    mover.activate();
    latent.setPosition(Vec2{130.0, 300.0});

    const std::vector<const Unit *> units{&mover, &latent};
    const CrowdProbe probe(field, units, mover);

    QCOMPARE(latent.state(), UnitState::Waiting);
    QVERIFY(!CrowdProbe::occupies(latent));
    QVERIFY(!probe.blocked(Vec2{130.0, 300.0}));
}

// 起步就重叠的单元必须能各自离开，不能互相锁死。
void TestCrowd::overlapCanSeparate() {
    Battlefield field(800.0, 600.0);
    Unit left(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    Unit right(QStringLiteral("b1"), Side::Blue, 0, mediumTank());
    left.setPosition(Vec2{200.0, 300.0});
    right.setPosition(Vec2{200.0, 300.0});
    left.activate();
    right.activate();
    right.setHolding(true);
    left.setHeading(180.0);

    const std::vector<const Unit *> units{&left, &right};
    for (int i = 0; i < 60; ++i) {
        const CrowdProbe probe(field, units, left);
        left.update(1.0, probe);
    }

    QVERIFY(gap(left, right) > CrowdProbe::kUnitRadius * 3.0);
}

// 叠加占位不改变地形语义：障碍物照样挡人。
void TestCrowd::terrainStillBlocks() {
    Battlefield field(800.0, 600.0);
    QVector<Rect> obstacles;
    obstacles.append(Rect{250.0, 250.0, 100.0, 100.0});
    field.setObstacles(obstacles);

    Unit mover(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    mover.setPosition(Vec2{100.0, 300.0});
    mover.activate();

    const std::vector<const Unit *> units{&mover};
    const CrowdProbe probe(field, units, mover);

    QVERIFY(probe.blocked(Vec2{300.0, 300.0}));
    QVERIFY(!probe.blocked(Vec2{120.0, 120.0}));
}
