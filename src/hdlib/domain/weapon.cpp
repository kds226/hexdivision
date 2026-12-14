#include "domain/weapon.h"

#include <QHash>

namespace {

// 型号表的下标。顺序必须与 specTable() 中的行一一对应，单元测试会校验。
enum SpecIndex {
    kTankLight = 0,
    kTankMedium,
    kTankHeavy,
    kArmorScout,
    kArmorIfv,
    kArmorHeavy,
    kArtilleryLight,
    kArtilleryMedium,
    kArtilleryHeavy,
    kArtilleryRocket,
    kMissileShort,
    kMissileMedium,
    kMissileLong,
    kAtgmPortable,
    kAtgmVehicle,
    kAtgmHeavy,
    kInfantryRifle,
    kInfantryMg,
    kInfantryRocket,
    kRadarShort,
    kRadarMedium,
    kRadarLong,
    kAircraftAttacker,
    kAircraftBomber,
    kAircraftUav,
    kAntiAirPortable,
    kAntiAirSpaag,
    kAntiAirArea,
    kEngineerCombat,
    kEngineerBridge,
    kEngineerFortify,
    kMinerStandard,
    kSupplyTruck,
    kSpecCount,
};

const ModelSpec *specTable() {
    static const ModelSpec kSpecs[kSpecCount] = {
        // 类型        型号        显示名            造价 生命 速度 攻 防 射程  弹药 视野
        // 分档规则：坦克/装甲越重→血越高（坦克 160/260/380、装甲 100/170/240，能顶住导弹车）、越慢、伤害越高、射程同档不变；
        // 导弹车越重→血越少、越慢、伤害越高、射程统一 240（比坦克 190 长一小段），视野低于射程需侦察点亮；
        // 雷达三档同血（50）、越重越慢、视野越大；上述四类均越高级越贵。
        {QStringLiteral("tank"), QStringLiteral("light"),
         QString::fromUtf8("轻型坦克"), 170, 160, 3.0, 18, 12, 190.0, 8, 180.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("tank"), QStringLiteral("medium"),
         QString::fromUtf8("中型坦克"), 280, 260, 2.4, 26, 18, 190.0, 8, 215.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("tank"), QStringLiteral("heavy"),
         QString::fromUtf8("重型坦克"), 420, 380, 1.7, 36, 26, 190.0, 6, 240.0,
         AttackKind::Direct, UnitDomain::Ground},

        {QStringLiteral("armor"), QStringLiteral("scout"),
         QString::fromUtf8("侦察车"), 100, 100, 4.8, 10, 8, 130.0, 6, 170.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("armor"), QStringLiteral("ifv"),
         QString::fromUtf8("步兵战车"), 190, 170, 3.8, 16, 12, 130.0, 8, 150.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("armor"), QStringLiteral("heavy"),
         QString::fromUtf8("重型装甲车"), 250, 240, 3.1, 20, 16, 130.0, 8, 160.0,
         AttackKind::Direct, UnitDomain::Ground},

        {QStringLiteral("artillery"), QStringLiteral("light"),
         QString::fromUtf8("轻型自行炮"), 250, 90, 2.4, 22, 8, 360.0, 6, 180.0,
         AttackKind::Indirect, UnitDomain::Ground},
        {QStringLiteral("artillery"), QStringLiteral("medium"),
         QString::fromUtf8("中型自行炮"), 350, 130, 2.0, 30, 11, 430.0, 5, 200.0,
         AttackKind::Indirect, UnitDomain::Ground},
        {QStringLiteral("artillery"), QStringLiteral("heavy"),
         QString::fromUtf8("重型自行炮"), 460, 170, 1.6, 40, 14, 490.0, 4, 220.0,
         AttackKind::Indirect, UnitDomain::Ground},

        // 固定火箭炮：四发打完不补、1000 射程（能覆盖中央矿但打不到角落矿/敌方基地）、不能自己提供视野。
// 自行炮/导弹车不再“高射程+高视野”：视野压到 180/200/220（同坦克/装甲车一档），射程不变；
// 远距离打击必须靠雷达车 240~320 或无人机 200 提供目标点亮；固定火箭炮 0 视野。
        {QStringLiteral("artillery"), QStringLiteral("rocket"),
         QString::fromUtf8("固定火箭炮"), 380, 120, 0.0, 60, 8, 1000.0, 4, 0.0,
         AttackKind::Indirect, UnitDomain::Ground, true},

        {QStringLiteral("missile"), QStringLiteral("short"),
         QString::fromUtf8("近程导弹车"), 310, 80, 2.6, 34, 7, 240.0, 3, 180.0,
         AttackKind::Indirect, UnitDomain::Ground},
        {QStringLiteral("missile"), QStringLiteral("medium"),
         QString::fromUtf8("中程导弹车"), 410, 70, 2.3, 44, 9, 240.0, 2, 200.0,
         AttackKind::Indirect, UnitDomain::Ground},
        {QStringLiteral("missile"), QStringLiteral("long"),
         QString::fromUtf8("远程导弹车"), 520, 60, 1.8, 56, 11, 240.0, 2, 220.0,
         AttackKind::Indirect, UnitDomain::Ground},

        {QStringLiteral("atgm"), QStringLiteral("portable"),
         QString::fromUtf8("便携反坦克"), 110, 45, 3.4, 30, 5, 150.0, 4, 170.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("atgm"), QStringLiteral("vehicle"),
         QString::fromUtf8("车载反坦克"), 190, 80, 2.9, 38, 9, 200.0, 5, 220.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("atgm"), QStringLiteral("heavy"),
         QString::fromUtf8("重型反坦克"), 270, 110, 2.4, 48, 12, 230.0, 4, 250.0,
         AttackKind::Direct, UnitDomain::Ground},

        {QStringLiteral("infantry"), QStringLiteral("rifle"),
         QString::fromUtf8("步枪兵"), 60, 40, 2.4, 8, 4, 90.0, 12, 110.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("infantry"), QStringLiteral("mg"),
         QString::fromUtf8("机枪兵"), 80, 50, 2.2, 12, 5, 110.0, 14, 130.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("infantry"), QStringLiteral("rocket"),
         QString::fromUtf8("火箭筒兵"), 100, 45, 2.2, 20, 4, 130.0, 6, 150.0,
         AttackKind::Direct, UnitDomain::Ground},

        {QStringLiteral("radar"), QStringLiteral("short"),
         QString::fromUtf8("近程雷达"), 140, 50, 1.8, 0, 3, 0.0, 0, 240.0,
         AttackKind::None, UnitDomain::Ground},
        {QStringLiteral("radar"), QStringLiteral("medium"),
         QString::fromUtf8("中程雷达"), 220, 50, 1.4, 0, 4, 0.0, 0, 280.0,
         AttackKind::None, UnitDomain::Ground},
        {QStringLiteral("radar"), QStringLiteral("long"),
         QString::fromUtf8("远程雷达"), 320, 50, 1.2, 0, 5, 0.0, 0, 320.0,
         AttackKind::None, UnitDomain::Ground},

        {QStringLiteral("aircraft"), QStringLiteral("attacker"),
         QString::fromUtf8("攻击机"), 360, 90, 6.0, 34, 10, 120.0, 5, 140.0,
         AttackKind::Direct, UnitDomain::Air},
        {QStringLiteral("aircraft"), QStringLiteral("bomber"),
         QString::fromUtf8("战斗轰炸机"), 460, 120, 5.2, 44, 14, 140.0, 4, 160.0,
         AttackKind::Direct, UnitDomain::Air},
        {QStringLiteral("aircraft"), QStringLiteral("uav"),
         QString::fromUtf8("无人机"), 120, 50, 5.5, 0, 5, 0.0, 0, 200.0,
         AttackKind::None, UnitDomain::Air},

        {QStringLiteral("antiair"), QStringLiteral("portable"),
         QString::fromUtf8("便携防空"), 130, 50, 2.6, 22, 5, 150.0, 6, 170.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("antiair"), QStringLiteral("spaag"),
         QString::fromUtf8("自行高炮"), 230, 110, 2.9, 16, 10, 180.0, 10, 200.0,
         AttackKind::Direct, UnitDomain::Ground},
        {QStringLiteral("antiair"), QStringLiteral("area"),
         QString::fromUtf8("区域防空"), 380, 140, 1.9, 28, 12, 320.0, 4, 350.0,
         AttackKind::Direct, UnitDomain::Ground},

        {QStringLiteral("engineer"), QStringLiteral("combat"),
         QString::fromUtf8("工程兵"), 80, 60, 2.4, 0, 6, 0.0, 0, 100.0,
         AttackKind::None, UnitDomain::Ground},
        {QStringLiteral("engineer"), QStringLiteral("bridge"),
         QString::fromUtf8("架桥兵"), 110, 70, 2.2, 0, 6, 0.0, 0, 100.0,
         AttackKind::None, UnitDomain::Ground},
        {QStringLiteral("engineer"), QStringLiteral("fortify"),
         QString::fromUtf8("筑城兵"), 140, 80, 1.9, 0, 8, 0.0, 0, 100.0,
         AttackKind::None, UnitDomain::Ground},

        // 采矿队：开局固定配发、不占预算、不能部署/增援；只能采矿，无战斗力，视野极小（50）。
        {QStringLiteral("miner"), QStringLiteral("standard"),
         QString::fromUtf8("采矿队"), 0, 110, 3.0, 0, 6, 0.0, 0, 50.0,
         AttackKind::None, UnitDomain::Ground},

        // 补给车：不带武器，自带 4 次补给；指定友军后靠近，进入绿圈补满其弹药，之后冷却 10 秒；
        // 弹药打完回本方基地自动补满补给次数（结算在 StepRunner::resupplyPass）。
        {QStringLiteral("supply"), QStringLiteral("truck"),
         QString::fromUtf8("补给车"), 100, 90, 3.6, 0, 4, 0.0, 4, 120.0,
         AttackKind::None, UnitDomain::Ground},
    };
    return kSpecs;
}

using Factory = std::unique_ptr<Troops> (*)();

// 造型号的工厂。下标与型号表一致。
const Factory *factoryTable() {
    static const Factory kFactories[kSpecCount] = {
        [] { return std::unique_ptr<Troops>(new TankLight); },
        [] { return std::unique_ptr<Troops>(new TankMedium); },
        [] { return std::unique_ptr<Troops>(new TankHeavy); },
        [] { return std::unique_ptr<Troops>(new ArmorScout); },
        [] { return std::unique_ptr<Troops>(new ArmorIfv); },
        [] { return std::unique_ptr<Troops>(new ArmorHeavy); },
        [] { return std::unique_ptr<Troops>(new ArtilleryLight); },
        [] { return std::unique_ptr<Troops>(new ArtilleryMedium); },
        [] { return std::unique_ptr<Troops>(new ArtilleryHeavy); },
        [] { return std::unique_ptr<Troops>(new ArtilleryRocket); },
        [] { return std::unique_ptr<Troops>(new MissileShort); },
        [] { return std::unique_ptr<Troops>(new MissileMedium); },
        [] { return std::unique_ptr<Troops>(new MissileLong); },
        [] { return std::unique_ptr<Troops>(new AtgmPortable); },
        [] { return std::unique_ptr<Troops>(new AtgmVehicle); },
        [] { return std::unique_ptr<Troops>(new AtgmHeavy); },
        [] { return std::unique_ptr<Troops>(new InfantryRifle); },
        [] { return std::unique_ptr<Troops>(new InfantryMg); },
        [] { return std::unique_ptr<Troops>(new InfantryRocket); },
        [] { return std::unique_ptr<Troops>(new RadarShort); },
        [] { return std::unique_ptr<Troops>(new RadarMedium); },
        [] { return std::unique_ptr<Troops>(new RadarLong); },
        [] { return std::unique_ptr<Troops>(new AircraftAttacker); },
        [] { return std::unique_ptr<Troops>(new AircraftBomber); },
        [] { return std::unique_ptr<Troops>(new AircraftUav); },
        [] { return std::unique_ptr<Troops>(new AntiAirPortable); },
        [] { return std::unique_ptr<Troops>(new AntiAirSpaag); },
        [] { return std::unique_ptr<Troops>(new AntiAirArea); },
        [] { return std::unique_ptr<Troops>(new EngineerCombat); },
        [] { return std::unique_ptr<Troops>(new EngineerBridge); },
        [] { return std::unique_ptr<Troops>(new EngineerFortify); },
        [] { return std::unique_ptr<Troops>(new MinerStandard); },
        [] { return std::unique_ptr<Troops>(new SupplyTruck); },
    };
    return kFactories;
}

QString keyOf(const QString &type, const QString &model) {
    return type + QLatin1Char('/') + model;
}

}  // namespace

// ===== 基类的默认行为 =====

bool Troops::requiresLineOfSight() const {
    return spec().kind == AttackKind::Direct;
}

bool Troops::canEngage(UnitDomain target) const {
    return target == UnitDomain::Ground;
}

bool Infantry::canEngage(UnitDomain target) const {
    // 步兵可以用轻武器打低空无人机；其他地面兵种默认不打空中目标。
    return target == UnitDomain::Ground || target == UnitDomain::Air;
}

bool Troops::ignoresObstacles() const {
    return false;
}

bool Troops::isCombatant() const {
    return spec().kind != AttackKind::None;
}

// ===== 攻击入口：军种层实现 fight() =====

AttackOutcome Troops::basicFight(const AttackRequest &req) const {
    AttackOutcome out;
    if (!isCombatant()) {
        out.reason = QStringLiteral("该型号不参与攻击");
        return out;
    }
    if (!req.targetAlive) {
        out.reason = QStringLiteral("目标已失效");
        return out;
    }
    if (req.ammo <= 0) {
        out.reason = QStringLiteral("无弹药");
        return out;
    }
    if (!canEngage(req.targetAir ? UnitDomain::Air : UnitDomain::Ground)) {
        out.reason = QStringLiteral("目标领域不可打");
        return out;
    }
    if (req.distance > spec().range) {
        out.reason = QStringLiteral("超出射程");
        return out;
    }
    out.fired = true;
    out.baseDamage = spec().attack;
    return out;
}

AttackOutcome Army::fight(const AttackRequest &req) const {
    AttackOutcome out = basicFight(req);
    // 陆上直射武器要求视线通畅；曲射武器 requiresLineOfSight() 为假，不受遮挡影响。
    if (out.fired && requiresLineOfSight() && !req.lineOfSight) {
        out.fired = false;
        out.baseDamage = 0;
        out.reason = QStringLiteral("视线被遮挡");
    }
    return out;
}

AttackOutcome Airforce::fight(const AttackRequest &req) const {
    // 空中装备越障飞行，攻击不做地形视线判定。
    return basicFight(req);
}

// ===== 类型层的行为差异 =====

bool Aircraft::ignoresObstacles() const {
    return true;
}

bool AntiAir::canEngage(UnitDomain target) const {
    return target == UnitDomain::Air;
}

bool AntiAir::requiresLineOfSight() const {
    // 对空射击不做地面视线判定
    return false;
}

// ===== 型号层：各自返回型号表中对应的那一行 =====

const ModelSpec &TankLight::spec() const { return specTable()[kTankLight]; }
const ModelSpec &TankMedium::spec() const { return specTable()[kTankMedium]; }
const ModelSpec &TankHeavy::spec() const { return specTable()[kTankHeavy]; }
const ModelSpec &ArmorScout::spec() const { return specTable()[kArmorScout]; }
const ModelSpec &ArmorIfv::spec() const { return specTable()[kArmorIfv]; }
const ModelSpec &ArmorHeavy::spec() const { return specTable()[kArmorHeavy]; }
const ModelSpec &ArtilleryLight::spec() const { return specTable()[kArtilleryLight]; }
const ModelSpec &ArtilleryMedium::spec() const { return specTable()[kArtilleryMedium]; }
const ModelSpec &ArtilleryHeavy::spec() const { return specTable()[kArtilleryHeavy]; }
const ModelSpec &ArtilleryRocket::spec() const { return specTable()[kArtilleryRocket]; }
const ModelSpec &MissileShort::spec() const { return specTable()[kMissileShort]; }
const ModelSpec &MissileMedium::spec() const { return specTable()[kMissileMedium]; }
const ModelSpec &MissileLong::spec() const { return specTable()[kMissileLong]; }
const ModelSpec &AtgmPortable::spec() const { return specTable()[kAtgmPortable]; }
const ModelSpec &AtgmVehicle::spec() const { return specTable()[kAtgmVehicle]; }
const ModelSpec &AtgmHeavy::spec() const { return specTable()[kAtgmHeavy]; }
const ModelSpec &InfantryRifle::spec() const { return specTable()[kInfantryRifle]; }
const ModelSpec &InfantryMg::spec() const { return specTable()[kInfantryMg]; }
const ModelSpec &InfantryRocket::spec() const { return specTable()[kInfantryRocket]; }
const ModelSpec &RadarShort::spec() const { return specTable()[kRadarShort]; }
const ModelSpec &RadarMedium::spec() const { return specTable()[kRadarMedium]; }
const ModelSpec &RadarLong::spec() const { return specTable()[kRadarLong]; }
const ModelSpec &AircraftAttacker::spec() const { return specTable()[kAircraftAttacker]; }
const ModelSpec &AircraftBomber::spec() const { return specTable()[kAircraftBomber]; }
const ModelSpec &AircraftUav::spec() const { return specTable()[kAircraftUav]; }
const ModelSpec &AntiAirPortable::spec() const { return specTable()[kAntiAirPortable]; }
const ModelSpec &AntiAirSpaag::spec() const { return specTable()[kAntiAirSpaag]; }
const ModelSpec &AntiAirArea::spec() const { return specTable()[kAntiAirArea]; }
const ModelSpec &EngineerCombat::spec() const { return specTable()[kEngineerCombat]; }
const ModelSpec &EngineerBridge::spec() const { return specTable()[kEngineerBridge]; }
const ModelSpec &EngineerFortify::spec() const { return specTable()[kEngineerFortify]; }
const ModelSpec &MinerStandard::spec() const { return specTable()[kMinerStandard]; }
const ModelSpec &SupplyTruck::spec() const { return specTable()[kSupplyTruck]; }

// ===== 型号表与工厂 =====

struct WeaponRegistry::Impl {
    QHash<QString, int> indexByKey;
    QStringList typeOrder;
    QHash<QString, QStringList> modelsByType;
};

const WeaponRegistry &WeaponRegistry::instance() {
    static const WeaponRegistry registry;
    return registry;
}

WeaponRegistry::WeaponRegistry() : m_impl(new Impl) {
    const ModelSpec *specs = specTable();
    for (int i = 0; i < kSpecCount; ++i) {
        const ModelSpec &s = specs[i];
        m_impl->indexByKey.insert(keyOf(s.type, s.model), i);
        if (!m_impl->typeOrder.contains(s.type)) {
            m_impl->typeOrder.append(s.type);
        }
        m_impl->modelsByType[s.type].append(s.model);
    }
}

const ModelSpec *WeaponRegistry::find(const QString &type, const QString &model) const {
    const auto it = m_impl->indexByKey.constFind(keyOf(type, model));
    if (it == m_impl->indexByKey.constEnd()) {
        return nullptr;
    }
    return &specTable()[it.value()];
}

std::unique_ptr<Troops> WeaponRegistry::create(const QString &type, const QString &model) const {
    const auto it = m_impl->indexByKey.constFind(keyOf(type, model));
    if (it == m_impl->indexByKey.constEnd()) {
        return nullptr;
    }
    return factoryTable()[it.value()]();
}

QStringList WeaponRegistry::types() const {
    return m_impl->typeOrder;
}

QStringList WeaponRegistry::modelsOf(const QString &type) const {
    return m_impl->modelsByType.value(type);
}

int WeaponRegistry::modelCount() const {
    return m_impl->indexByKey.size();
}

// 射速：一步 250 毫秒。步兵连发最密，导弹车一轮齐射之后要长时间再装填。
int ModelSpec::fireInterval() const {
    if (type == QLatin1String("infantry")) return 2;   // 0.5 秒一响，读作连发
    if (type == QLatin1String("armor")) return 3;      // 车载机枪
    if (type == QLatin1String("aircraft")) return 6;
    if (type == QLatin1String("tank")) return 8;       // 2 秒一发
    if (type == QLatin1String("atgm")) return 8;
    if (type == QLatin1String("artillery")) {
        return model == QLatin1String("rocket") ? 24 : 12;
    }
    if (type == QLatin1String("missile")) return 16;   // 4 秒一轮
    return 4;
}

// 补给周期：一个基数打空后等这么久补满。飞机打完就撤，不补给。
int ModelSpec::resupplySteps() const {
    if (type == QLatin1String("infantry")) return 40;
    if (type == QLatin1String("armor")) return 32;
    if (type == QLatin1String("atgm")) return 36;
    if (type == QLatin1String("artillery")) {
        return model == QLatin1String("rocket") ? 60 : 36;
    }
    if (type == QLatin1String("tank")) return 45;
    if (type == QLatin1String("missile")) return 56;
    return 0;
}
