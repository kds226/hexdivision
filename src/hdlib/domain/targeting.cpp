#include "domain/targeting.h"

#include "domain/geometry.h"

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
    const WeaponType *weapon = self.weapon();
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
