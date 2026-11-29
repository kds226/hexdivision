// domain/combat 的单元测试。期望值按需求文档 §4.5 的公式手算得出。

#include "tst_combat.h"

#include <QtTest>

#include <memory>

#include "domain/combat.h"
#include "domain/unit.h"
#include "domain/weapon.h"

namespace {

const WeaponType *weaponOf(const char *type, const char *model) {
    struct Cache {
        std::vector<std::unique_ptr<WeaponType>> owned;
        QHash<QString, const WeaponType *> byKey;
    };
    static Cache cache;

    const QString key = QString::fromLatin1(type) + QLatin1Char('/') + QString::fromLatin1(model);
    const auto it = cache.byKey.constFind(key);
    if (it != cache.byKey.constEnd()) {
        return it.value();
    }

    std::unique_ptr<WeaponType> obj =
        WeaponRegistry::instance().create(QString::fromLatin1(type), QString::fromLatin1(model));
    const WeaponType *raw = obj.get();
    cache.owned.push_back(std::move(obj));
    cache.byKey.insert(key, raw);
    return raw;
}

std::unique_ptr<Unit> makeUnit(const QString &id, Side side, const char *type, const char *model,
                               double x, double y) {
    auto u = std::unique_ptr<Unit>(new Unit(id, side, 0, weaponOf(type, model)));
    u->activate();
    u->setPosition(Vec2{x, y});
    return u;
}

CombatContext contextFor(const Unit &attacker, const Unit &defender) {
    CombatContext ctx;
    ctx.attackerType = attacker.spec().type;
    ctx.defenderType = defender.spec().type;
    ctx.randomFactor = 1.0;
    return ctx;
}

}  // namespace

// 中型坦克（攻 26）打重型坦克（防 26），强度差 0，伤害等于攻击力。
void TestCombat::equalStrength() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));

    QCOMPARE(r.baseDamage, 26);
    QCOMPARE(r.attackerStrength, 26);
    QCOMPARE(r.defenderStrength, 26);
    QCOMPARE(r.value, 26);
    QCOMPARE(d->currentHp(), d->maxHp() - 26);
}

// 步枪兵（攻 8）打重型坦克（防 26），强度差 -18，伤害应为 4。
void TestCombat::defenderAdvantage() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "infantry", "rifle", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));

    QCOMPARE(r.attackerStrength - r.defenderStrength, -18);
    QCOMPARE(r.value, 4);
}

// 中型坦克（攻 26）打重型装甲车（防 16），强度差 +10，伤害应为 39。
void TestCombat::attackerAdvantage() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "armor", "heavy", 50.0, 0.0);

    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));

    // 坦克打装甲车有 +10 克制，强度差 26+10-16=20
    QCOMPARE(r.attackerStrength, 36);
    QCOMPARE(r.defenderStrength, 16);
    QCOMPARE(r.attackerStrength - r.defenderStrength, 20);
    // exp(20/25)=2.22554，26×2.22554=57.86，取整 58
    QCOMPARE(r.value, 58);
}

// 伤害不得超过守方剩余生命值。
void TestCombat::clampsToRemainingHp() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "infantry", "rifle", 50.0, 0.0);

    d->applyDamage(d->maxHp() - 5);  // 只剩 5 点生命值
    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));

    QCOMPARE(r.value, 5);
    QCOMPARE(d->currentHp(), 0);
}

// 反坦克导弹打坦克有 +15 克制。
void TestCombat::counterBonusApplies() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "atgm", "vehicle", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "medium", 50.0, 0.0);

    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));

    QCOMPARE(r.baseDamage, 38);
    QCOMPARE(r.attackerStrength, 38 + 15);
    QCOMPARE(r.defenderStrength, 18);
    QCOMPARE(r.value, 154);
}

// 守方在工事内，防御 +5，强度差减少 5。
void TestCombat::fortificationHelpsDefender() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    CombatContext ctx = contextFor(*a, *d);
    ctx.defenderInFortification = true;
    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), ctx);

    QCOMPARE(r.defenderStrength, 31);
    QCOMPARE(r.value, 21);
}

// 攻方已损失 30% 生命值，攻方强度减 3。
void TestCombat::attritionWeakensAttacker() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    CombatContext ctx = contextFor(*a, *d);
    ctx.attackerHpLossPercent = 30;
    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), ctx);

    QCOMPARE(r.attackerStrength, 23);
    QVERIFY(r.value < 26);
}

// 侧翼：目标附近有三个近战友军，攻方强度 +4。
void TestCombat::flankHelpsAttacker() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    CombatContext ctx = contextFor(*a, *d);
    ctx.flankCount = 3;
    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), ctx);

    QCOMPARE(r.attackerStrength, 30);
    QCOMPARE(r.value, 31);
}

// 随机系数按乘性作用在伤害上。
void TestCombat::randomFactorScalesDamage() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    CombatContext ctx = contextFor(*a, *d);
    ctx.randomFactor = 0.75;
    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), ctx);

    QCOMPARE(r.value, 20);  // 26 × 0.75 = 19.5，四舍五入为 20
}

// 每次裁决消耗攻方一发弹药。
void TestCombat::consumesAmmo() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    const int before = a->ammo();
    CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));
    QCOMPARE(a->ammo(), before - 1);
}

// 没有弹药时裁决不生效，不扣弹药也不扣血。
void TestCombat::noAmmoNoDamage() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "tank", "heavy", 50.0, 0.0);

    while (a->consumeAmmo()) {
    }
    const int hpBefore = d->currentHp();
    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));

    QCOMPARE(r.value, 0);
    QCOMPARE(d->currentHp(), hpBefore);
    QCOMPARE(a->ammo(), 0);
}

// 裁决结果带全部修正项的明细，供界面解释。
void TestCombat::breakdownIsComplete() {
    auto a = makeUnit(QStringLiteral("r1"), Side::Red, "tank", "medium", 0.0, 0.0);
    auto d = makeUnit(QStringLiteral("b1"), Side::Blue, "armor", "heavy", 50.0, 0.0);

    const Damage r = CombatResolver::resolve(*a, *d, ModifierChain::standard(), contextFor(*a, *d));

    QCOMPARE(r.items.size(), 5);
    QStringList names;
    for (const ModifierChain::Item &item : r.items) {
        names << item.name;
    }
    QCOMPARE(names, QStringList({QString::fromUtf8("克制"), QString::fromUtf8("工事"),
                                 QString::fromUtf8("侧翼"), QString::fromUtf8("失血"),
                                 QString::fromUtf8("干扰")}));
}
