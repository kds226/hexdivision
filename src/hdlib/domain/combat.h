#pragma once

// 交战裁决：按修正项链计算双方强度，再按指数公式结算伤害，并给出可解释的修正明细。
// 修正项通过接口注入，新增修正项不改本模块。

#include <QString>
#include <QVector>

#include "domain/unit.h"
#include "domain/weapon.h"

// 一次裁决用到的上下文。随机系数由推演层按自身种子生成后传入，本模块不持有随机源。
struct CombatContext {
    QString attackerType;             // 攻方型号的类型标识，用于克制判定
    QString defenderType;
    int flankCount = 0;               // 目标附近的近战友军数
    bool defenderInFortification = false;
    bool attackerJammed = false;      // 攻方处于敌方干扰区内
    int attackerHpLossPercent = 0;    // 攻方已损失的生命值百分比，0~100
    int defenderHpLossPercent = 0;
    double randomFactor = 1.0;        // [0.75, 1.25]
};

// 修正项链中的一项。对攻方强度或守方强度贡献增量。
class DamageModifier {
public:
    virtual ~DamageModifier() = default;

    virtual QString name() const = 0;

    // 对攻方强度的增量，默认不加成。
    virtual int attackerBonus(const CombatContext &ctx) const;

    // 对守方强度的增量，默认不加成。
    virtual int defenderBonus(const CombatContext &ctx) const;
};

// 克制关系：攻方型号类型命中克制表时加成。
class TypeCounterModifier : public DamageModifier {
public:
    QString name() const override;
    int attackerBonus(const CombatContext &ctx) const override;
};

// 地形与工事：守方位于工事内时加成。
class FortificationModifier : public DamageModifier {
public:
    QString name() const override;
    int defenderBonus(const CombatContext &ctx) const override;
};

// 侧翼：目标附近的近战友军达到两个以上时，攻方加成。
class FlankModifier : public DamageModifier {
public:
    QString name() const override;
    int attackerBonus(const CombatContext &ctx) const override;
};

// 失血：双方各自按已损失生命值折减强度。
class AttritionModifier : public DamageModifier {
public:
    QString name() const override;
    int attackerBonus(const CombatContext &ctx) const override;
    int defenderBonus(const CombatContext &ctx) const override;
};

// 干扰：攻方处于干扰区内时，协同类加成归零。
class JamModifier : public DamageModifier {
public:
    QString name() const override;
    int attackerBonus(const CombatContext &ctx) const override;
};

// 修正项链。按加入顺序累加；顺序固定便于复盘。不持有修正项的所有权。
class ModifierChain {
public:
    void add(const DamageModifier *modifier) { m_items.append(modifier); }

    // 攻方强度的修正合计。
    int attackerTotal(const CombatContext &ctx) const;

    // 守方强度的修正合计。
    int defenderTotal(const CombatContext &ctx) const;

    // 明细，供界面展示「为什么打出这个数」。
    struct Item {
        QString name;
        int attackerBonus = 0;
        int defenderBonus = 0;
    };
    QVector<Item> items(const CombatContext &ctx) const;

    // 默认项链：克制 → 工事 → 侧翼 → 失血 → 干扰，顺序固定。
    static const ModifierChain &standard();

private:
    QVector<const DamageModifier *> m_items;
};

// 一次裁决的结果。含最终伤害与各中间量，便于解释与测试。
struct Damage {
    int value = 0;               // 实际扣减的生命值
    int baseDamage = 0;          // 攻方型号攻击力
    int attackerStrength = 0;    // 攻击力 + 攻方修正
    int defenderStrength = 0;    // 防御力 + 守方修正
    double randomFactor = 1.0;
    QVector<ModifierChain::Item> items;
};

class CombatResolver {
public:
    // 结算一次攻击：消耗攻方一发弹药、扣减守方生命值、返回裁决结果。
    // 攻方无法开火时返回全零结果，不扣弹药也不扣血。
    static Damage resolve(Unit &attacker, Unit &defender, const ModifierChain &chain,
                          const CombatContext &ctx);
    // 只算伤害、不扣弹药不扣血：供延迟命中（导弹/火箭/炮弹落地时）在命中时点重新裁决。
    static Damage compute(const ModelSpec &attackerSpec, const ModelSpec &defenderSpec,
                          const ModifierChain &chain, const CombatContext &ctx, int defenderHp);
};
