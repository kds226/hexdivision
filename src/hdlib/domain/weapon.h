#pragma once

// 武器类型与型号。三层继承：WeaponType（抽象）→ 10 个类型（抽象）→ 30 个型号（具体）。
// 类型层的差异由虚函数表达（直射/曲射、对空、越障）；型号层的差异只是参数，取自型号表。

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
};

// 所有武器类型的基类。
class WeaponType {
public:
    virtual ~WeaponType() = default;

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
};

// ===== 第二层：10 个类型 =====

// 坦克：直射。
class Tank : public WeaponType {};

// 装甲车：直射。
class Armor : public WeaponType {};

// 自行火炮：曲射，不做视线判定。
class Artillery : public WeaponType {};

// 导弹发射车：曲射，不做视线判定。
class MissileLauncher : public WeaponType {};

// 反坦克导弹：直射。
class Atgm : public WeaponType {};

// 单兵：直射。
class Infantry : public WeaponType {};

// 雷达：不参与攻击。
class Radar : public WeaponType {};

// 飞机：直射，越障飞行。
class Aircraft : public WeaponType {
public:
    bool ignoresObstacles() const override;
};

// 防空武器：只对空中目标，不做视线判定。
class AntiAir : public WeaponType {
public:
    bool canEngage(UnitDomain target) const override;
    bool requiresLineOfSight() const override;
};

// 工兵：不参与攻击。
class Engineer : public WeaponType {};

// ===== 第三层：30 个型号 =====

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

// 型号表与工厂。按「类型 + 型号」查参数、造型号对象。
class WeaponRegistry {
public:
    static const WeaponRegistry &instance();

    // 查型号参数；不存在返回 nullptr。
    const ModelSpec *find(const QString &type, const QString &model) const;

    // 造型号对象；不存在返回空指针。调用方负责释放。
    std::unique_ptr<WeaponType> create(const QString &type, const QString &model) const;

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
