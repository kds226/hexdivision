#include "domain/targeting.h"

#include "domain/geometry.h"

#include <cmath>

bool AlwaysVisible::canSee(const Unit &observer, const Unit &target) const {
    Q_UNUSED(observer)
    Q_UNUSED(target)
    return true;
}

bool OccludedVisibility::canSee(const Unit &observer, const Unit &target) const {
    return !m_field.blockedSegment(observer.position(), target.position());
}

Unit *TargetSelector::nearest(Unit &self, const QVector<Unit *> &all, const Battlefield &field,
                              const Visibility &visibility) {
    const Troops *weapon = self.weapon();
    // 不参战、已失效、无弹药的单元不索敌
    if (weapon == nullptr || !weapon->isCombatant() || !self.isAlive() || self.ammo() <= 0) {
        return nullptr;
    }

    const ModelSpec &selfSpec = weapon->spec();

    Unit *best = nullptr;
    double bestDistanceSquared = 0.0;

    for (Unit *candidate : all) {
        if (candidate == nullptr || candidate == &self) {
            continue;
        }
        // 同阵营不打
        if (candidate->side() == self.side()) {
            continue;
        }
        // 已失效或尚未上场的单元不作目标
        if (!candidate->isAlive() || candidate->state() == UnitState::Waiting) {
            continue;
        }
        // 领域兼容：防空只打空中，其余只打地面
        if (!weapon->canEngage(candidate->spec().domain)) {
            continue;
        }
        // 射程判定用平方值
        if (!geometry::withinRange(self.position(), candidate->position(), selfSpec.range)) {
            continue;
        }
        // 直射需要视线通畅，曲射不需要
        if (weapon->requiresLineOfSight() &&
            field.blockedSegment(self.position(), candidate->position())) {
            continue;
        }
        if (!visibility.canSee(self, *candidate)) {
            continue;
        }

        const double d2 = geometry::distanceSquared(self.position(), candidate->position());
        if (best == nullptr || d2 < bestDistanceSquared ||
            (d2 == bestDistanceSquared && candidate->id() < best->id())) {
            best = candidate;
            bestDistanceSquared = d2;
        }
    }

    return best;
}

// 打分：分数越小越优先。距离是最主要项，其余是可解释的加权修正——
// 兵种克制（反坦克打装甲、步兵抓飞机和后勤）、目标价值（造价、残血）、
// 以及「无武装的后勤单位顺手就吃掉」。
double TargetSelector::score(Unit &self, const Unit &candidate, double distance) {
    const ModelSpec &me = self.spec();
    const ModelSpec &foe = candidate.spec();
    const QString &mine = me.type;
    const QString &theirs = foe.type;

    double value = distance;

    const bool armored = theirs == QLatin1String("tank") || theirs == QLatin1String("armor")
                         || theirs == QLatin1String("antiair");
    const bool soft = theirs == QLatin1String("infantry") || theirs == QLatin1String("atgm");
    const bool rear = theirs == QLatin1String("miner") || theirs == QLatin1String("supply")
                      || theirs == QLatin1String("radar") || theirs == QLatin1String("engineer");

    if (mine == QLatin1String("atgm")) {
        if (armored) {
            value -= 240.0;                       // 反坦克弹的本职
        } else if (soft || rear) {
            value += 120.0;                       // 拿穿甲弹打步兵是浪费
        }
    } else if (mine == QLatin1String("tank")) {
        if (theirs == QLatin1String("armor")) {
            value -= 110.0;
        } else if (soft) {
            value -= 70.0;
        } else if (theirs == QLatin1String("tank")) {
            value -= 40.0;                        // 坦克对轰也算正事
        }
    } else if (mine == QLatin1String("artillery") || mine == QLatin1String("missile")) {
        if (soft || rear) {
            value -= 110.0;                       // 面杀伤打密集的软目标
        }
    } else if (mine == QLatin1String("infantry")) {
        if (theirs == QLatin1String("aircraft")) {
            value -= 300.0;                       // 步兵是唯一能打飞机的
        } else if (rear) {
            value -= 150.0;                       // 摸过去拆后勤
        }
    } else if (mine == QLatin1String("antiair")) {
        if (theirs == QLatin1String("aircraft")) {
            value -= 320.0;
        }
    }

    if (candidate.weapon() == nullptr || !candidate.weapon()->isCombatant()) {
        value -= 120.0;                           // 没枪的，能打就打
    }
    if (candidate.currentHp() * 3 <= candidate.maxHp()) {
        value -= 130.0;                           // 残血的先收掉
    }
    value -= double(foe.cost) * 0.12;             // 贵的目标更值得优先处理

    return value;
}

Unit *TargetSelector::smart(Unit &self, const QVector<Unit *> &all, const Battlefield &field,
                            const Visibility &visibility) {
    const Troops *weapon = self.weapon();
    if (weapon == nullptr || !weapon->isCombatant() || !self.isAlive() || self.ammo() <= 0) {
        return nullptr;
    }
    const ModelSpec &selfSpec = weapon->spec();

    Unit *best = nullptr;
    double bestScore = 0.0;

    for (Unit *candidate : all) {
        if (candidate == nullptr || candidate == &self) {
            continue;
        }
        if (candidate->side() == self.side()) {
            continue;
        }
        if (!candidate->isAlive() || candidate->state() == UnitState::Waiting) {
            continue;
        }
        if (!weapon->canEngage(candidate->spec().domain)) {
            continue;
        }
        if (!geometry::withinRange(self.position(), candidate->position(), selfSpec.range)) {
            continue;
        }
        if (weapon->requiresLineOfSight() &&
            field.blockedSegment(self.position(), candidate->position())) {
            continue;
        }
        if (!visibility.canSee(self, *candidate)) {
            continue;
        }

        const double distance = std::sqrt(geometry::distanceSquared(self.position(),
                                                                   candidate->position()));
        const double value = score(self, *candidate, distance);
        if (best == nullptr || value < bestScore
            || (value == bestScore && candidate->id() < best->id())) {
            best = candidate;
            bestScore = value;
        }
    }

    return best;
}
