// domain/unit 的单元测试。

#include "tst_unit.h"

#include <QtTest>

#include <memory>

#include "domain/unit.h"
#include "domain/weapon.h"

namespace {

// 假的战场：x 超过 100 视为被阻挡，用于验证推进的阻挡截断。
class FakeProbe : public TerrainProbe {
public:
    bool blocked(const Vec2 &point) const override { return point.x > 100.0; }
};

// 空战场：任何点都可通行，用于验证路径跟随。
class ClearProbe : public TerrainProbe {
public:
    bool blocked(const Vec2 &) const override { return false; }
};

// 取一个已知型号，避免测试依赖型号表的全部内容。
const WeaponType *mediumTank() {
    static const std::unique_ptr<WeaponType> obj =
        WeaponRegistry::instance().create(QStringLiteral("tank"), QStringLiteral("medium"));
    return obj.get();
}

const WeaponType *shortRadar() {
    static const std::unique_ptr<WeaponType> obj =
        WeaponRegistry::instance().create(QStringLiteral("radar"), QStringLiteral("short"));
    return obj.get();
}

}  // namespace

void TestUnit::initialValues() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());

    QCOMPARE(u.id(), QStringLiteral("r1"));
    QCOMPARE(u.side(), Side::Red);
    QCOMPARE(u.state(), UnitState::Waiting);
    QVERIFY(u.isAlive());
    QCOMPARE(u.currentHp(), mediumTank()->spec().maxHp);
    QCOMPARE(u.ammo(), mediumTank()->spec().maxAmmo);
    QCOMPARE(u.baseSpeed(), mediumTank()->spec().maxSpeed);
    QVERIFY(u.targetId().isEmpty());
}

// 速度随生命值线性折减：满血为初始速度，生命值归零时降为一半。
void TestUnit::speedDegradesWithHp() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    const double base = u.baseSpeed();
    const int full = u.maxHp();

    QCOMPARE(u.currentSpeed(), base);

    u.applyDamage(full / 4);
    QVERIFY(qAbs(u.currentSpeed() - base * 0.875) < 1e-9);

    u.applyDamage(full / 4);
    QVERIFY(qAbs(u.currentSpeed() - base * 0.75) < 1e-9);

    // 只剩 1 点生命值时略高于一半
    u.applyDamage(full / 2 - 1);
    QCOMPARE(u.currentHp(), 1);
    QVERIFY(qAbs(u.currentSpeed() - base * (0.5 + 0.5 / full)) < 1e-9);

    // 生命值归零时恰为一半
    u.applyDamage(1);
    QCOMPARE(u.currentHp(), 0);
    QVERIFY(qAbs(u.currentSpeed() - base * 0.5) < 1e-9);
}

void TestUnit::movesAlongHeading() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    u.activate();
    u.setPosition(Vec2{10.0, 10.0});
    u.setHeading(0.0);  // +x 方向

    FakeProbe probe;
    const double step = u.currentSpeed();
    u.update(1.0, probe);

    QVERIFY(qAbs(u.position().x - (10.0 + step)) < 1e-9);
    QVERIFY(qAbs(u.position().y - 10.0) < 1e-9);
    QCOMPARE(u.state(), UnitState::Moving);

    // 方向改为 +y
    u.setHeading(90.0);
    const double before = u.position().y;
    u.update(1.0, probe);
    QVERIFY(qAbs(u.position().y - (before + step)) < 1e-9);
}

// 目标点被阻挡时停在原地，不推进。
void TestUnit::blockedByTerrain() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    u.activate();
    u.setPosition(Vec2{99.0, 10.0});
    u.setHeading(0.0);

    FakeProbe probe;  // x > 100 被阻挡
    u.update(1.0, probe);

    // 正面被挡时按左右转向绕行：不进入障碍，且产生侧向位移。
    QCOMPARE(u.state(), UnitState::Moving);
    QVERIFY(u.position().x <= 100.0 + 1e-9);
    QVERIFY(std::fabs(u.position().y - 10.0) > 1e-6);
}

// 沿全局路径点行驶，到达后清除路径并待命。
void TestUnit::followsPath() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    u.activate();
    u.setPosition(Vec2{100.0, 500.0});
    u.setHeading(0.0);
    std::vector<Vec2> path{{400.0, 500.0}, {700.0, 500.0}, {700.0, 900.0}};
    u.setPath(path, Vec2{700.0, 900.0});
    QVERIFY(u.hasPath());

    ClearProbe probe;
    for (int i = 0; i < 4000 && u.hasPath(); ++i) {
        u.update(1.0, probe);
    }
    QVERIFY(!u.hasPath());
    QVERIFY(std::fabs(u.position().x - 700.0) < 1.0);
    QVERIFY(std::fabs(u.position().y - 900.0) < 1.0);
    QCOMPARE(u.state(), UnitState::Stopped);
}

// 未到上场步号的单元不推进。
void TestUnit::waitsUntilActivated() {
    Unit u(QStringLiteral("r1"), Side::Red, 5, mediumTank());
    u.setPosition(Vec2{10.0, 10.0});
    u.setHeading(0.0);

    FakeProbe probe;
    u.update(1.0, probe);
    QCOMPARE(u.position().x, 10.0);
    QCOMPARE(u.state(), UnitState::Waiting);

    u.activate();
    QCOMPARE(u.state(), UnitState::Moving);
    u.update(1.0, probe);
    QVERIFY(u.position().x > 10.0);
}

void TestUnit::damageKills() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    u.setTargetId(QStringLiteral("b1"));
    const int full = u.maxHp();

    u.applyDamage(full - 1);
    QVERIFY(u.isAlive());
    QCOMPARE(u.currentHp(), 1);

    // 伤害超过剩余生命值，夹取到 0
    u.applyDamage(1000);
    QCOMPARE(u.currentHp(), 0);
    QCOMPARE(u.state(), UnitState::Dead);
    QCOMPARE(u.deathCause(), DeathCause::Destroyed);
    QVERIFY(u.targetId().isEmpty());

    // 已失效的单元不再受伤
    u.applyDamage(10);
    QCOMPARE(u.currentHp(), 0);
}

void TestUnit::ammoLimit() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());
    QVERIFY(u.canFire());

    for (int i = 0; i < u.maxAmmo(); ++i) {
        QVERIFY(u.consumeAmmo());
    }
    QCOMPARE(u.ammo(), 0);
    QVERIFY(!u.canFire());
    QVERIFY(!u.consumeAmmo());

    // 雷达不参战，即使弹药字段为 0 也不能开火
    Unit radar(QStringLiteral("r2"), Side::Red, 0, shortRadar());
    QVERIFY(!radar.canFire());
}

void TestUnit::headingIsNormalized() {
    Unit u(QStringLiteral("r1"), Side::Red, 0, mediumTank());

    u.setHeading(-90.0);
    QCOMPARE(u.heading(), 270.0);

    u.setHeading(450.0);
    QCOMPARE(u.heading(), 90.0);

    u.setHeading(0.0);
    QCOMPARE(u.heading(), 0.0);
}

void TestUnit::snapshotFields() {
    Unit u(QStringLiteral("r1"), Side::Red, 3, mediumTank());
    u.setPosition(Vec2{12.5, 34.5});
    u.setHeading(45.0);
    u.applyDamage(10);
    u.setTargetId(QStringLiteral("b7"));

    const UnitSnapshot s = u.snapshot();
    QCOMPARE(s.id, QStringLiteral("r1"));
    QCOMPARE(s.type, QStringLiteral("tank"));
    QCOMPARE(s.model, QStringLiteral("medium"));
    QCOMPARE(s.side, Side::Red);
    QCOMPARE(s.pos.x, 12.5);
    QCOMPARE(s.pos.y, 34.5);
    QCOMPARE(s.heading, 45.0);
    QCOMPARE(s.hp, u.currentHp());
    QCOMPARE(s.maxHp, u.maxHp());
    QCOMPARE(s.targetId, QStringLiteral("b7"));
    QCOMPARE(s.spawnStep, 3);
    QCOMPARE(s.state, UnitState::Waiting);
    QCOMPARE(s.deathCause, DeathCause::None);
    QVERIFY(qAbs(s.speed - u.currentSpeed()) < 1e-9);
}
