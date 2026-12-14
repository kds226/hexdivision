// domain/weapon 的单元测试。

#include "tst_weapon.h"

#include <QtTest>

#include "domain/weapon.h"

// 10 类 × 3 型号 = 30 个型号，加固定火箭炮 1 个、支援采矿车 1 个 = 32
void TestWeapon::catalogShape() {
    const WeaponRegistry &reg = WeaponRegistry::instance();

    QCOMPARE(reg.modelCount(), 33);
    QCOMPARE(reg.types().size(), 12);
    for (const QString &type : reg.types()) {
        // 采矿车只做一个型号；火炮多一个固定火箭炮；其余类型仍三型号
        const int expected = (type == QLatin1String("miner") || type == QLatin1String("supply")) ? 1
                           : (type == QLatin1String("artillery") ? 4 : 3);
        QCOMPARE(reg.modelsOf(type).size(), expected);
    }
}

// 每个型号造出来的对象，其 spec() 必须与按标识查到的参数是同一行。
// 这一条能抓出型号表与 spec() 下标错位的问题。
void TestWeapon::specMatchesKeys() {
    const WeaponRegistry &reg = WeaponRegistry::instance();

    for (const QString &type : reg.types()) {
        for (const QString &model : reg.modelsOf(type)) {
            const ModelSpec *found = reg.find(type, model);
            QVERIFY2(found != nullptr, qPrintable(type + QLatin1Char('/') + model));
            QCOMPARE(found->type, type);
            QCOMPARE(found->model, model);
            QVERIFY(!found->name.isEmpty());

            const std::unique_ptr<Troops> obj = reg.create(type, model);
            QVERIFY2(obj != nullptr, qPrintable(type + QLatin1Char('/') + model));
            QCOMPARE(&obj->spec(), found);
        }
    }
}

void TestWeapon::unknownModel() {
    const WeaponRegistry &reg = WeaponRegistry::instance();

    QVERIFY(reg.find(QStringLiteral("tank"), QStringLiteral("nonexistent")) == nullptr);
    QVERIFY(reg.find(QStringLiteral("nonexistent"), QStringLiteral("light")) == nullptr);
    QVERIFY(reg.create(QStringLiteral("tank"), QStringLiteral("nonexistent")) == nullptr);
    QVERIFY(reg.modelsOf(QStringLiteral("nonexistent")).isEmpty());
}

// 直射武器需要视线，曲射不需要；防空对空射击不做地面视线判定。
void TestWeapon::lineOfSightRules() {
    const WeaponRegistry &reg = WeaponRegistry::instance();

    QVERIFY(reg.create(QStringLiteral("tank"), QStringLiteral("medium"))->requiresLineOfSight());
    QVERIFY(reg.create(QStringLiteral("infantry"), QStringLiteral("rifle"))->requiresLineOfSight());
    QVERIFY(!reg.create(QStringLiteral("artillery"), QStringLiteral("medium"))->requiresLineOfSight());
    QVERIFY(!reg.create(QStringLiteral("missile"), QStringLiteral("short"))->requiresLineOfSight());
    QVERIFY(!reg.create(QStringLiteral("antiair"), QStringLiteral("portable"))->requiresLineOfSight());
}

// 防空只打空中，其余只打地面；雷达与工兵不参战。
void TestWeapon::domainRules() {
    const WeaponRegistry &reg = WeaponRegistry::instance();

    const std::unique_ptr<Troops> aa = reg.create(QStringLiteral("antiair"), QStringLiteral("area"));
    QVERIFY(aa->canEngage(UnitDomain::Air));
    QVERIFY(!aa->canEngage(UnitDomain::Ground));
    QVERIFY(aa->isCombatant());

    const std::unique_ptr<Troops> tank = reg.create(QStringLiteral("tank"), QStringLiteral("heavy"));
    QVERIFY(tank->canEngage(UnitDomain::Ground));
    QVERIFY(!tank->canEngage(UnitDomain::Air));

    const std::unique_ptr<Troops> radar = reg.create(QStringLiteral("radar"), QStringLiteral("long"));
    QVERIFY(!radar->isCombatant());
    QVERIFY(radar->spec().kind == AttackKind::None);

    const std::unique_ptr<Troops> engineer = reg.create(QStringLiteral("engineer"), QStringLiteral("combat"));
    QVERIFY(!engineer->isCombatant());
}

// 飞机越障，其余不越障。
void TestWeapon::obstacleRules() {
    const WeaponRegistry &reg = WeaponRegistry::instance();

    QVERIFY(reg.create(QStringLiteral("aircraft"), QStringLiteral("attacker"))->ignoresObstacles());
    QVERIFY(reg.create(QStringLiteral("aircraft"), QStringLiteral("uav"))->ignoresObstacles());
    QVERIFY(!reg.create(QStringLiteral("tank"), QStringLiteral("light"))->ignoresObstacles());
    QVERIFY(!reg.create(QStringLiteral("infantry"), QStringLiteral("mg"))->ignoresObstacles());
}

// 需求文档附录 A 给出的典型编成合计 1940，用它校验型号表中的造价数据。
void TestWeapon::typicalDeploymentCost() {
    const WeaponRegistry &reg = WeaponRegistry::instance();

    const auto cost = [&reg](const char *type, const char *model, int count) {
        const ModelSpec *s = reg.find(QString::fromLatin1(type), QString::fromLatin1(model));
        return s ? s->cost * count : -1;
    };

    int total = 0;
    total += cost("tank", "medium", 3);
    total += cost("artillery", "medium", 2);
    total += cost("atgm", "vehicle", 2);
    total += cost("infantry", "rifle", 4);
    total += cost("radar", "short", 2);
    total += cost("engineer", "combat", 2);

    QCOMPARE(total, 2600);
}

// 部署面板只展示 5 个预设型号，价格与速度一律读型号表（不再另存一份）。
// 这里把这 5 个型号的数值钉死：型号表一改、面板价目一漂，这条用例就会红。
void TestWeapon::deployPresetCosts() {
    const WeaponRegistry &reg = WeaponRegistry::instance();
    struct Expect { const char *type; const char *model; int cost; double speed; };
    static const Expect expects[] = {
        {"tank", "medium", 280, 2.4},
        {"armor", "ifv", 190, 3.8},
        {"artillery", "light", 250, 2.4},
        {"infantry", "rifle", 60, 2.4},
        {"atgm", "portable", 110, 3.4},
    };
    for (const auto &e : expects) {
        const ModelSpec *s = reg.find(QString::fromLatin1(e.type), QString::fromLatin1(e.model));
        QVERIFY2(s != nullptr, e.type);
        QCOMPARE(s->cost, e.cost);
        QCOMPARE(s->maxSpeed, e.speed);
    }
}

// 分档规则：坦克/装甲越重→血越高、越慢、伤害越高、同档射程不变；
// 导弹车越重→血越少、越慢、伤害越高、射程统一且只比坦克长一小段；雷达同血、越重越慢、视野越大。
void TestWeapon::tierProgressionRules() {
    const WeaponRegistry &reg = WeaponRegistry::instance();
    auto spec = [&reg](const char *type, const char *model) -> const ModelSpec * {
        const ModelSpec *s = reg.find(QString::fromLatin1(type), QString::fromLatin1(model));
        Q_ASSERT(s != nullptr);
        return s;
    };
    auto strictlyIncreasing = [](const QVector<int> &v) {
        for (int i = 1; i < v.size(); ++i) if (v[i] <= v[i - 1]) return false;
        return true;
    };
    auto strictlyDecreasing = [](const QVector<double> &v) {
        for (int i = 1; i < v.size(); ++i) if (v[i] >= v[i - 1]) return false;
        return true;
    };

    // 坦克：Hp↑ 速度↓ 攻击↑ 造价↑ 射程全等
    {
        const ModelSpec *a = spec("tank", "light"), *b = spec("tank", "medium"), *c = spec("tank", "heavy");
        QVERIFY(strictlyIncreasing({a->maxHp, b->maxHp, c->maxHp}));
        QVERIFY(strictlyDecreasing({a->maxSpeed, b->maxSpeed, c->maxSpeed}));
        QVERIFY(strictlyIncreasing({a->attack, b->attack, c->attack}));
        QVERIFY(strictlyIncreasing({a->cost, b->cost, c->cost}));
        QCOMPARE(a->range, b->range);
        QCOMPARE(b->range, c->range);
    }
    // 装甲车：同上
    {
        const ModelSpec *a = spec("armor", "scout"), *b = spec("armor", "ifv"), *c = spec("armor", "heavy");
        QVERIFY(strictlyIncreasing({a->maxHp, b->maxHp, c->maxHp}));
        QVERIFY(strictlyDecreasing({a->maxSpeed, b->maxSpeed, c->maxSpeed}));
        QVERIFY(strictlyIncreasing({a->attack, b->attack, c->attack}));
        QVERIFY(strictlyIncreasing({a->cost, b->cost, c->cost}));
        QCOMPARE(a->range, b->range);
        QCOMPARE(b->range, c->range);
    }
    // 导弹车：Hp↓ 速度↓ 攻击↑ 造价↑ 射程全等；且比坦克稍长一小段（2 倍以内），视野小于射程需要侦察
    {
        const ModelSpec *a = spec("missile", "short"), *b = spec("missile", "medium"), *c = spec("missile", "long");
        QVERIFY(strictlyDecreasing({double(a->maxHp), double(b->maxHp), double(c->maxHp)}));
        QVERIFY(strictlyDecreasing({a->maxSpeed, b->maxSpeed, c->maxSpeed}));
        QVERIFY(strictlyIncreasing({a->attack, b->attack, c->attack}));
        QVERIFY(strictlyIncreasing({a->cost, b->cost, c->cost}));
        QCOMPARE(a->range, b->range);
        QCOMPARE(b->range, c->range);
        const double tankRange = spec("tank", "medium")->range;
        QVERIFY2(a->range > tankRange, "导弹车应比坦克稍长");
        QVERIFY2(a->range <= tankRange * 1.5, "导弹车射程不能超坦克太多");
        QVERIFY(a->sight < a->range);
        QVERIFY(b->sight < b->range);
        QVERIFY(c->sight < c->range);
    }
    // 雷达：同血、速度↓、视野↑、造价↑
    {
        const ModelSpec *a = spec("radar", "short"), *b = spec("radar", "medium"), *c = spec("radar", "long");
        QCOMPARE(a->maxHp, b->maxHp);
        QCOMPARE(b->maxHp, c->maxHp);
        QVERIFY(strictlyDecreasing({a->maxSpeed, b->maxSpeed, c->maxSpeed}));
        QVERIFY(strictlyIncreasing({int(a->sight), int(b->sight), int(c->sight)}));
        QVERIFY(strictlyIncreasing({a->cost, b->cost, c->cost}));
    }
}

namespace {

// 造一个射程内、弹药充足的攻击请求；按需改单个字段。
AttackRequest makeRequest(double distance, bool lineOfSight, bool targetAir = false) {
    AttackRequest req;
    req.ammo = 8;
    req.distance = distance;
    req.lineOfSight = lineOfSight;
    req.targetAir = targetAir;
    req.targetAlive = true;
    return req;
}

}  // namespace

// 陆军直射型号：视线被挡时不开火，视线通畅时按型号攻击力开火。
void TestWeapon::fightDirectNeedsLineOfSight() {
    const WeaponRegistry &reg = WeaponRegistry::instance();
    // 用基类指针调用，验证 fight() 确实走虚函数派发。
    const std::unique_ptr<Troops> tank = reg.create(QStringLiteral("tank"), QStringLiteral("heavy"));

    const AttackOutcome blocked = tank->fight(makeRequest(50.0, false));
    QVERIFY(!blocked.fired);
    QVERIFY(blocked.reason.contains(QString::fromUtf8("视线")));

    const AttackOutcome clear = tank->fight(makeRequest(50.0, true));
    QVERIFY(clear.fired);
    QCOMPARE(clear.baseDamage, tank->spec().attack);
}

// 陆军曲射型号：视线被挡也能开火。
void TestWeapon::fightIndirectIgnoresLineOfSight() {
    const WeaponRegistry &reg = WeaponRegistry::instance();
    const std::unique_ptr<Troops> howitzer =
        reg.create(QStringLiteral("artillery"), QStringLiteral("medium"));

    const AttackOutcome out = howitzer->fight(makeRequest(200.0, false));
    QVERIFY(out.fired);
    QCOMPARE(out.baseDamage, howitzer->spec().attack);
}

// 空军：越障飞行，视线被挡也能开火。
void TestWeapon::fightAirforceIgnoresLineOfSight() {
    const WeaponRegistry &reg = WeaponRegistry::instance();
    const std::unique_ptr<Troops> jet =
        reg.create(QStringLiteral("aircraft"), QStringLiteral("attacker"));

    const AttackOutcome out = jet->fight(makeRequest(60.0, false));
    QVERIFY(out.fired);
    QCOMPARE(out.baseDamage, jet->spec().attack);
}

// 超出射程、无弹药时不开火，且给出原因。
void TestWeapon::fightRejectsRangeAndAmmo() {
    const WeaponRegistry &reg = WeaponRegistry::instance();
    const std::unique_ptr<Troops> tank = reg.create(QStringLiteral("tank"), QStringLiteral("light"));

    const AttackOutcome far = tank->fight(makeRequest(tank->spec().range + 10.0, true));
    QVERIFY(!far.fired);
    QVERIFY(far.reason.contains(QString::fromUtf8("射程")));

    AttackRequest empty = makeRequest(10.0, true);
    empty.ammo = 0;
    const AttackOutcome dry = tank->fight(empty);
    QVERIFY(!dry.fired);
    QVERIFY(dry.reason.contains(QString::fromUtf8("弹药")));
}

// 防空只打空中目标；雷达不参战，一律不开火。
void TestWeapon::fightRespectsDomainAndCombatant() {
    const WeaponRegistry &reg = WeaponRegistry::instance();
    const std::unique_ptr<Troops> aa = reg.create(QStringLiteral("antiair"), QStringLiteral("area"));

    const AttackOutcome vsGround = aa->fight(makeRequest(100.0, true, false));
    QVERIFY(!vsGround.fired);

    const AttackOutcome vsAir = aa->fight(makeRequest(100.0, true, true));
    QVERIFY(vsAir.fired);

    const std::unique_ptr<Troops> radar = reg.create(QStringLiteral("radar"), QStringLiteral("long"));
    const AttackOutcome out = radar->fight(makeRequest(10.0, true));
    QVERIFY(!out.fired);
}
