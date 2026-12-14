#pragma once

// 武器装备类层次。四层继承（对应课程第 3 章 p26 的武器指控系统示例）：
//   Troops（抽象，fight() 为纯虚函数）
//     ├── Army（陆军，陆上装备）      └── Airforce（空军，空中装备）
//           └── 10 个武器类型 → 30 个具体型号
// 型号层只提供参数；差异由虚函数表达：直射/曲射、对空、越障、以及 fight() 的判定规则。
// 攻击一次走 Troops::fight()，由 Army / Airforce 覆盖：陆军直射要视线，空军越障不判视线。

#include <QString>
#include <QStringList>

#include <memory>

// 攻击方式。直射需要视线通畅，曲射不需要；None 表示不参与攻击。
enum class AttackKind {
    Direct,
    Indirect,
    None,
};

// 单元所在领域。防空武器只打 Air，其余默认打 Ground。
enum class UnitDomain {
    Ground,
    Air,
};

// 一个型号的静态参数。只在型号表中存在一份，单元持有其指针，不复制、不修改。
struct ModelSpec {
    QString type;
    QString model;
    QString name;
    int cost = 0;
    int maxHp = 0;
    double maxSpeed = 0.0;
    int attack = 0;
    int defense = 0;
    double range = 0.0;
    int maxAmmo = 0;
    double sight = 0.0;
    AttackKind kind = AttackKind::None;
    UnitDomain domain = UnitDomain::Ground;
    // 只接受玩家手动指定目标；自动索敌不接管。
    bool manualTarget = false;

    // 射击间隔与补给周期，单位都是步。表里的弹药是「一个基数」：打空后等补给周期
    // 补满再打下一轮。不加这两项的话，每个单元每步都开火，几秒就把弹药打光，
    // 之后整场再无交火——观感上就是「战斗轻飘飘」。
    int fireInterval() const;
    int resupplySteps() const;
};

// 一次攻击请求。只含裁决需要的事实，避免领域层反向依赖推演层与单元。
struct AttackRequest {
    int ammo = 0;             // 攻方剩余弹药
    double distance = 0.0;    // 攻方到目标的距离
    bool targetAir = false;   // 目标是否在空中
    bool lineOfSight = true;  // 攻方到目标的视线是否通畅
    bool targetAlive = true;  // 目标是否仍有效
};

// fight() 的结果：是否开火、本次攻击的基础伤害，以及未开火的原因。
struct AttackOutcome {
    bool fired = false;
    int baseDamage = 0;
    QString reason;
};

// ===== 第一层：Troops（抽象基类）=====
class Troops {
public:
    virtual ~Troops() = default;

    // 型号参数，由具体型号返回。
    virtual const ModelSpec &spec() const = 0;

    // 直射需要视线通畅，曲射与不攻击的型号不需要。防空武器覆盖为不做视线判定。
    virtual bool requiresLineOfSight() const;

    // 能否对给定领域的目标发起攻击。默认只打地面，防空武器覆盖为只打空中。
    virtual bool canEngage(UnitDomain target) const;

    // 是否越障飞行。飞机覆盖为 true。
    virtual bool ignoresObstacles() const;

    // 是否参与攻击。雷达与工兵为 false，不进入索敌流程。
    bool isCombatant() const;

    // 攻击入口（纯虚函数）。判断能否开火并给出基础伤害，规则由军种层覆盖。
    virtual AttackOutcome fight(const AttackRequest &req) const = 0;

protected:
    // 军种层共用的前置判定：参战、目标有效、弹药、领域、射程。
    AttackOutcome basicFight(const AttackRequest &req) const;
};

// ===== 第二层：军种 =====

// 陆军。陆上装备：直射武器要求视线通畅，曲射武器不判视线。
class Army : public Troops {
public:
    AttackOutcome fight(const AttackRequest &req) const override;
};

// 空军。空中装备越障飞行，攻击不做地形视线判定。
class Airforce : public Troops {
public:
    AttackOutcome fight(const AttackRequest &req) const override;
};

// ===== 第三层：10 个武器类型 =====

// 坦克：直射，陆上。
class Tank : public Army {};

// 装甲车：直射，陆上。
class Armor : public Army {};

// 自行火炮：曲射，不做视线判定。
class Artillery : public Army {};

// 导弹发射车：曲射，不做视线判定。
class MissileLauncher : public Army {};

// 反坦克导弹：直射。
class Atgm : public Army {};

// 单兵：直射。
class Infantry : public Army {
public:
    bool canEngage(UnitDomain target) const override;
};

// 雷达：不参与攻击。
class Radar : public Army {};

// 飞机：直射，越障飞行，空军。
class Aircraft : public Airforce {
public:
    bool ignoresObstacles() const override;
};

// 防空武器：只对空中目标，不做视线判定。
class AntiAir : public Army {
public:
    bool canEngage(UnitDomain target) const override;
    bool requiresLineOfSight() const override;
};

// 工兵：不参与攻击。
class Engineer : public Army {};

// 采矿车：支援类，火力等同步枪兵，用于在矿场内开采资源。
class Miner : public Army {};

// 补给车：支援类，不带武器，负责给缺弹药的友军补弹。
class Supply : public Army {};

// ===== 第三层：型号 =====

class TankLight final : public Tank {
public:
    const ModelSpec &spec() const override;
};
class TankMedium final : public Tank {
public:
    const ModelSpec &spec() const override;
};
class TankHeavy final : public Tank {
public:
    const ModelSpec &spec() const override;
};

class ArmorScout final : public Armor {
public:
    const ModelSpec &spec() const override;
};
class ArmorIfv final : public Armor {
public:
    const ModelSpec &spec() const override;
};
class ArmorHeavy final : public Armor {
public:
    const ModelSpec &spec() const override;
};

class ArtilleryLight final : public Artillery {
public:
    const ModelSpec &spec() const override;
};
class ArtilleryMedium final : public Artillery {
public:
    const ModelSpec &spec() const override;
};
class ArtilleryHeavy final : public Artillery {
public:
    const ModelSpec &spec() const override;
};
// 固定火箭炮：不自动索敌，只能由玩家指定目标；4 发一轮。
class ArtilleryRocket final : public Artillery {
public:
    const ModelSpec &spec() const override;
};

class MissileShort final : public MissileLauncher {
public:
    const ModelSpec &spec() const override;
};
class MissileMedium final : public MissileLauncher {
public:
    const ModelSpec &spec() const override;
};
class MissileLong final : public MissileLauncher {
public:
    const ModelSpec &spec() const override;
};

class AtgmPortable final : public Atgm {
public:
    const ModelSpec &spec() const override;
};
class AtgmVehicle final : public Atgm {
public:
    const ModelSpec &spec() const override;
};
class AtgmHeavy final : public Atgm {
public:
    const ModelSpec &spec() const override;
};

class InfantryRifle final : public Infantry {
public:
    const ModelSpec &spec() const override;
};
class InfantryMg final : public Infantry {
public:
    const ModelSpec &spec() const override;
};
class InfantryRocket final : public Infantry {
public:
    const ModelSpec &spec() const override;
};

class RadarShort final : public Radar {
public:
    const ModelSpec &spec() const override;
};
class RadarMedium final : public Radar {
public:
    const ModelSpec &spec() const override;
};
class RadarLong final : public Radar {
public:
    const ModelSpec &spec() const override;
};

class AircraftAttacker final : public Aircraft {
public:
    const ModelSpec &spec() const override;
};
class AircraftBomber final : public Aircraft {
public:
    const ModelSpec &spec() const override;
};
class AircraftUav final : public Aircraft {
public:
    const ModelSpec &spec() const override;
};

class AntiAirPortable final : public AntiAir {
public:
    const ModelSpec &spec() const override;
};
class AntiAirSpaag final : public AntiAir {
public:
    const ModelSpec &spec() const override;
};
class AntiAirArea final : public AntiAir {
public:
    const ModelSpec &spec() const override;
};

class EngineerCombat final : public Engineer {
public:
    const ModelSpec &spec() const override;
};
class EngineerBridge final : public Engineer {
public:
    const ModelSpec &spec() const override;
};
class EngineerFortify final : public Engineer {
public:
    const ModelSpec &spec() const override;
};

// 采矿车只做一个型号：造价、生命、速度均取中位，火力对齐步枪兵。
class MinerStandard final : public Miner {
public:
    const ModelSpec &spec() const override;
};

// 补给车只做一个型号：不带武器、跑得比采矿车快一点，靠得足够近就给友军补弹。
class SupplyTruck final : public Supply {
public:
    const ModelSpec &spec() const override;
};

// 型号表与工厂。按「类型 + 型号」查参数、造型号对象。
class WeaponRegistry {
public:
    static const WeaponRegistry &instance();

    // 查型号参数；不存在返回 nullptr。
    const ModelSpec *find(const QString &type, const QString &model) const;

    // 造型号对象；不存在返回空指针。调用方负责释放。
    std::unique_ptr<Troops> create(const QString &type, const QString &model) const;

    // 全部类型标识，按型号表中的顺序。
    QStringList types() const;

    // 某类型下的型号标识；类型不存在返回空列表。
    QStringList modelsOf(const QString &type) const;

    // 型号总数。
    int modelCount() const;

private:
    WeaponRegistry();
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
