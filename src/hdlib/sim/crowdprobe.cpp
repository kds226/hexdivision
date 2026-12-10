#include "sim/crowdprobe.h"

CrowdProbe::CrowdProbe(const Battlefield &field,
                       const std::vector<const Unit *> &units,
                       const Unit &self)
    : m_field(field),
      m_units(units),
      m_self(self),
      m_airborne(self.weapon() != nullptr && self.weapon()->ignoresObstacles()),
      m_minDistance2(4.0 * kUnitRadius * kUnitRadius) {}

bool CrowdProbe::occupies(const Unit &unit) {
    return unit.isAlive() &&
           unit.state() != UnitState::Waiting &&
           unit.weapon() != nullptr &&
           !unit.weapon()->ignoresObstacles();
}

bool CrowdProbe::blocked(const Vec2 &point) const {
    if (m_field.blocked(point)) {
        return true;
    }
    if (m_airborne) {
        return false;
    }
    for (const Unit *other : m_units) {
        if (other == nullptr || other == &m_self || !occupies(*other)) {
            continue;
        }
        // 起步就重叠的单元不互相挡：否则两个重叠的单元谁都动不了，会永久僵死。
        if (geometry::distanceSquared(m_self.position(), other->position()) < m_minDistance2) {
            continue;
        }
        if (geometry::distanceSquared(point, other->position()) < m_minDistance2) {
            return true;
        }
    }
    return false;
}
