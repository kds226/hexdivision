#include "domain/combat.h"

#include <cmath>

namespace {

// 强度差的指数系数：每 25 点强度差约合 e 倍。
constexpr double kStrengthScale = 25.0;

int counterBonusBetween(const QString &attackerType, const QString &defenderType) {
    // 克制表取自需求文档附录 A。
    if (attackerType == QLatin1String("atgm") &&
        (defenderType == QLatin1String("tank") || defenderType == QLatin1String("armor"))) {
        return 15;
    }
    if (attackerType == QLatin1String("tank") &&
        (defenderType == QLatin1String("armor") || defenderType == QLatin1String("infantry"))) {
        return 10;
    }
    if ((attackerType == QLatin1String("artillery") || attackerType == QLatin1String("missile")) &&
        (defenderType == QLatin1String("radar") || defenderType == QLatin1String("engineer"))) {
        return 10;
    }
    if (attackerType == QLatin1String("antiair") && defenderType == QLatin1String("aircraft")) {
        return 20;
    }
    if (attackerType == QLatin1String("aircraft") &&
        (defenderType == QLatin1String("tank") || defenderType == QLatin1String("artillery"))) {
        return 10;
    }
    return 0;
}

}  // namespace

// ===== 修正项 =====

int DamageModifier::attackerBonus(const CombatContext &ctx) const {
    Q_UNUSED(ctx)
    return 0;
}

int DamageModifier::defenderBonus(const CombatContext &ctx) const {
    Q_UNUSED(ctx)
    return 0;
}

QString TypeCounterModifier::name() const {
    return QString::fromUtf8("克制");
}

int TypeCounterModifier::attackerBonus(const CombatContext &ctx) const {
    if (ctx.attackerType.isEmpty() || ctx.defenderType.isEmpty()) {
        return 0;
    }
    return counterBonusBetween(ctx.attackerType, ctx.defenderType);
}

QString FortificationModifier::name() const {
    return QString::fromUtf8("工事");
}

int FortificationModifier::defenderBonus(const CombatContext &ctx) const {
    return ctx.defenderInFortification ? 5 : 0;
}

QString FlankModifier::name() const {
    return QString::fromUtf8("侧翼");
}

int FlankModifier::attackerBonus(const CombatContext &ctx) const {
    // 干扰区内协同失效：侧翼这类依赖通信的加成归零
    if (ctx.attackerJammed) {
        return 0;
    }
    // 目标附近近战友军达到两个以上才形成侧翼，每多一个加 2
    if (ctx.flankCount < 2) {
        return 0;
    }
    return (ctx.flankCount - 1) * 2;
}

QString AttritionModifier::name() const {
    return QString::fromUtf8("失血");
}

int AttritionModifier::attackerBonus(const CombatContext &ctx) const {
    return -(ctx.attackerHpLossPercent / 10);
}

int AttritionModifier::defenderBonus(const CombatContext &ctx) const {
    return -(ctx.defenderHpLossPercent / 10);
}

QString JamModifier::name() const {
    return QString::fromUtf8("干扰");
}

int JamModifier::attackerBonus(const CombatContext &ctx) const {
    // 处于干扰区内时协同类加成归零：此处体现为侧翼加成的抵消由调用方保证，
    // 本项自身只标记状态，不额外加减。
    Q_UNUSED(ctx)
    return 0;
}

// ===== 修正项链 =====

int ModifierChain::attackerTotal(const CombatContext &ctx) const {
    int total = 0;
    for (const DamageModifier *m : m_items) {
        total += m->attackerBonus(ctx);
    }
    return total;
}

int ModifierChain::defenderTotal(const CombatContext &ctx) const {
    int total = 0;
    for (const DamageModifier *m : m_items) {
        total += m->defenderBonus(ctx);
    }
    return total;
}

QVector<ModifierChain::Item> ModifierChain::items(const CombatContext &ctx) const {
    QVector<Item> list;
    list.reserve(m_items.size());
    for (const DamageModifier *m : m_items) {
        Item item;
        item.name = m->name();
        item.attackerBonus = m->attackerBonus(ctx);
        item.defenderBonus = m->defenderBonus(ctx);
        list.append(item);
    }
    return list;
}

const ModifierChain &ModifierChain::standard() {
    static const TypeCounterModifier counter;
    static const FortificationModifier fortification;
    static const FlankModifier flank;
    static const AttritionModifier attrition;
    static const JamModifier jam;

    static const ModifierChain chain = [] {
        ModifierChain c;
        c.add(&counter);
        c.add(&fortification);
        c.add(&flank);
        c.add(&attrition);
        c.add(&jam);
        return c;
    }();
    return chain;
}

// ===== 裁决 =====

Damage CombatResolver::compute(const ModelSpec &attackerSpec, const ModelSpec &defenderSpec,
                               const ModifierChain &chain, const CombatContext &ctx,
                               int defenderHp) {
    Damage result;
    result.baseDamage = attackerSpec.attack;
    result.attackerStrength = attackerSpec.attack + chain.attackerTotal(ctx);
    result.defenderStrength = defenderSpec.defense + chain.defenderTotal(ctx);
    result.randomFactor = ctx.randomFactor;
    result.items = chain.items(ctx);

    const double diff = static_cast<double>(result.attackerStrength - result.defenderStrength);
    const double raw = static_cast<double>(result.baseDamage) * std::exp(diff / kStrengthScale) *
                       ctx.randomFactor;

    int value = static_cast<int>(std::lround(raw));
    if (value < 0) {
        value = 0;
    }
    if (value > defenderHp) {
        value = defenderHp;
    }
    result.value = value;
    return result;
}

Damage CombatResolver::resolve(Unit &attacker, Unit &defender, const ModifierChain &chain,
                               const CombatContext &ctx) {
    Damage result;
    if (!attacker.canFire() || !defender.isAlive()) {
        return result;
    }

    result = compute(attacker.spec(), defender.spec(), chain, ctx, defender.currentHp());
    attacker.consumeAmmo();
    defender.applyDamage(result.value);
    return result;
}
