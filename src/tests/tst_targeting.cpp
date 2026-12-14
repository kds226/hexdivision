// domain/targeting 的单元测试。

#include "tst_targeting.h"

#include <QtTest>

#include <memory>
#include <vector>

#include "domain/battlefield.h"
#include "domain/targeting.h"
#include "domain/unit.h"
#include "domain/weapon.h"

namespace {

// 型号对象只造一次并长期持有。QHash 存裸指针，所有权在 owned 里。
const Troops *weaponOf(const char *type, const char *model) {
    struct Cache {
        std::vector<std::unique_ptr<Troops>> owned;
        QHash<QString, const Troops *> byKey;
    };
    static Cache cache;

    const QString key = QString::fromLatin1(type) + QLatin1Char('/') + QString::fromLatin1(model);
    const auto it = cache.byKey.constFind(key);
    if (it != cache.byKey.constEnd()) {
        return it.value();
    }

    std::unique_ptr<Troops> obj = WeaponRegistry::instance().create(
        QString::fromLatin1(type), QString::fromLatin1(model));
    const Troops *raw = obj.get();
    cache.owned.push_back(std::move(obj));
    cache.byKey.insert(key, raw);
    return raw;
}

// 造一个已上场、位置给定的单元。
std::unique_ptr<Unit> makeUnit(const QString &id, Side side, const char *type, const char *model,
                               double x, double y) {
    auto u = std::unique_ptr<Unit>(new Unit(id, side, 0, weaponOf(type, model)));
    u->activate();
    u->setPosition(Vec2{x, y});
    return u;
}

Battlefield emptyField() {
    return Battlefield(1000.0, 1000.0);
}

AlwaysVisible visible;

}  // namespace

void TestTargeting::emptyCandidateList() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    const QVector<Unit *> all{self.get()};
    const Battlefield field = emptyField();

    QVERIFY(TargetSelector::nearest(*self, all, field, visible) == nullptr);
}

void TestTargeting::ignoresSameSide() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    auto friend1 = makeUnit(QStringLiteral("r2"), Side::Red, "tank", "light", 120.0, 100.0);
    const QVector<Unit *> all{self.get(), friend1.get()};
    const Battlefield field = emptyField();

    QVERIFY(TargetSelector::nearest(*self, all, field, visible) == nullptr);
}

void TestTargeting::ignoresDeadAndWaiting() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);

    auto dead = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 120.0, 100.0);
    dead->applyDamage(100000);

    auto waiting = std::unique_ptr<Unit>(new Unit(QStringLiteral("b2"), Side::Blue, 9,
                                                 weaponOf("tank", "light")));
    waiting->setPosition(Vec2{110.0, 100.0});  // 未 activate，仍在 Waiting

    const QVector<Unit *> all{self.get(), dead.get(), waiting.get()};
    const Battlefield field = emptyField();

    QVERIFY(TargetSelector::nearest(*self, all, field, visible) == nullptr);
}

void TestTargeting::respectsRange() {
    // 按当前型号射程取边界，避免改平衡后测试写死数字
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    const double range = self->spec().range;
    auto far = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 100.0 + range + 10.0, 100.0);
    const QVector<Unit *> all{self.get(), far.get()};
    const Battlefield field = emptyField();

    QVERIFY(TargetSelector::nearest(*self, all, field, visible) == nullptr);

    // 移进射程边界内即被选中
    far->setPosition(Vec2{100.0 + range - 1.0, 100.0});
    QCOMPARE(TargetSelector::nearest(*self, all, field, visible), far.get());
}

void TestTargeting::picksNearest() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    auto near1 = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 150.0, 100.0);
    auto far1 = makeUnit(QStringLiteral("b2"), Side::Blue, "tank", "light", 190.0, 100.0);
    const QVector<Unit *> all{self.get(), far1.get(), near1.get()};
    const Battlefield field = emptyField();

    QCOMPARE(TargetSelector::nearest(*self, all, field, visible), near1.get());
}

// 两个目标距离完全相同，取编号字典序较小者，保证结果确定。
void TestTargeting::breaksTieById() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    auto bLater = makeUnit(QStringLiteral("b9"), Side::Blue, "tank", "light", 140.0, 100.0);
    auto bEarlier = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 60.0, 100.0);
    const QVector<Unit *> all{self.get(), bLater.get(), bEarlier.get()};
    const Battlefield field = emptyField();

    QCOMPARE(TargetSelector::nearest(*self, all, field, visible), bEarlier.get());
}

// 防空只打空中目标，无法选中地面单元。
void TestTargeting::antiAirOnlySeesAir() {
    auto aa = makeUnit(QStringLiteral("r1"), Side::Red, "antiair", "area", 100.0, 100.0);
    auto ground = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 120.0, 100.0);
    auto air = makeUnit(QStringLiteral("b2"), Side::Blue, "aircraft", "attacker", 130.0, 100.0);

    const QVector<Unit *> all{aa.get(), ground.get(), air.get()};
    const Battlefield field = emptyField();

    QCOMPARE(TargetSelector::nearest(*aa, all, field, visible), air.get());
}

// 直射武器要求视线通畅：中间隔一个障碍物就选不中。
void TestTargeting::directWeaponNeedsClearLine() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    auto enemy = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 180.0, 100.0);
    const QVector<Unit *> all{self.get(), enemy.get()};

    Battlefield field(1000.0, 1000.0);
    field.setObstacles({Rect{130.0, 80.0, 20.0, 40.0}});  // 挡在两者之间

    QVERIFY(TargetSelector::nearest(*self, all, field, visible) == nullptr);
}

// 曲射武器不做视线判定，中间有障碍物仍可命中。
void TestTargeting::indirectWeaponIgnoresLine() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "artillery", "light", 100.0, 100.0);
    auto enemy = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 250.0, 100.0);
    const QVector<Unit *> all{self.get(), enemy.get()};

    Battlefield field(1000.0, 1000.0);
    field.setObstacles({Rect{150.0, 80.0, 20.0, 40.0}});

    QCOMPARE(TargetSelector::nearest(*self, all, field, visible), enemy.get());
}

void TestTargeting::noAmmoNoTarget() {
    auto self = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    auto enemy = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 150.0, 100.0);
    const QVector<Unit *> all{self.get(), enemy.get()};
    const Battlefield field = emptyField();

    while (self->consumeAmmo()) {
    }
    QCOMPARE(self->ammo(), 0);
    QVERIFY(TargetSelector::nearest(*self, all, field, visible) == nullptr);
}

void TestTargeting::nonCombatantNeverTargets() {
    auto radar = makeUnit(QStringLiteral("r1"), Side::Red, "radar", "long", 100.0, 100.0);
    auto enemy = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 120.0, 100.0);
    const QVector<Unit *> all{radar.get(), enemy.get()};
    const Battlefield field = emptyField();

    QVERIFY(TargetSelector::nearest(*radar, all, field, visible) == nullptr);
}

// 反坦克导弹车：身边站着步兵、稍远站着装甲，打装甲而不是最近的那个。
void TestTargeting::smartPrefersArmorForAtgm() {
    auto atgm = makeUnit(QStringLiteral("r1"), Side::Red, "atgm", "vehicle", 100.0, 100.0);
    auto infantry = makeUnit(QStringLiteral("b1"), Side::Blue, "infantry", "rifle", 180.0, 100.0);
    auto armor = makeUnit(QStringLiteral("b2"), Side::Blue, "armor", "ifv", 300.0, 100.0);
    const QVector<Unit *> all{atgm.get(), infantry.get(), armor.get()};
    const Battlefield field = emptyField();

    QCOMPARE(TargetSelector::nearest(*atgm, all, field, visible), infantry.get());
    QCOMPARE(TargetSelector::smart(*atgm, all, field, visible), armor.get());
}

// 步枪兵：射程内既有坦克也有飞机时，先打唯一能打下的飞机。
void TestTargeting::smartPrefersAircraftForAntiair() {
    auto aa = makeUnit(QStringLiteral("r1"), Side::Red, "antiair", "portable", 100.0, 100.0);
    auto tank = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "light", 150.0, 100.0);
    auto plane = makeUnit(QStringLiteral("b2"), Side::Blue, "aircraft", "attacker", 200.0, 100.0);
    const QVector<Unit *> all{aa.get(), tank.get(), plane.get()};
    const Battlefield field = emptyField();

    QCOMPARE(TargetSelector::smart(*aa, all, field, visible), plane.get());
}

// 两个同型号目标：残血的那个优先，即便远一点。
void TestTargeting::smartPrefersWeakTarget() {
    auto tank = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    auto near = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "medium", 200.0, 100.0);
    auto far = makeUnit(QStringLiteral("b2"), Side::Blue, "tank", "medium", 260.0, 100.0);
    far->applyDamage(far->maxHp() * 4 / 5);   // 只剩 20%
    const QVector<Unit *> all{tank.get(), near.get(), far.get()};
    const Battlefield field = emptyField();

    QCOMPARE(TargetSelector::smart(*tank, all, field, visible), far.get());
}

// 打分不会绕过射程：远处高分目标宁可放弃。
void TestTargeting::smartStillRespectsRange() {
    auto tank = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 100.0, 100.0);
    auto armor = makeUnit(QStringLiteral("b1"), Side::Blue, "armor", "ifv", 900.0, 100.0);
    const QVector<Unit *> all{tank.get(), armor.get()};
    const Battlefield field = emptyField();

    QVERIFY(TargetSelector::smart(*tank, all, field, visible) == nullptr);
}
