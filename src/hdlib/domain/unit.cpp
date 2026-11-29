#include "domain/unit.h"

#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSpeedLossAtDeath = 0.5;  // 生命值归零时速度降为初始速度的一半

double normalizeHeading(double degrees) {
    double d = std::fmod(degrees, 360.0);
    if (d < 0.0) {
        d += 360.0;
    }
    return d;
}

}  // namespace

Unit::Unit(const QString &id, Side side, int spawnStep, const WeaponType *weapon)
    : m_id(id),
      m_side(side),
      m_spawnStep(spawnStep),
      m_weapon(weapon),
      m_baseSpeed(weapon ? weapon->spec().maxSpeed : 0.0),
      m_hp(weapon ? weapon->spec().maxHp : 0),
      m_ammo(weapon ? weapon->spec().maxAmmo : 0) {}

void Unit::setHeading(double degrees) {
    m_heading = normalizeHeading(degrees);
}

void Unit::setBaseSpeed(double speed) {
    m_baseSpeed = speed < 0.0 ? 0.0 : speed;
}

double Unit::currentSpeed() const {
    const int full = maxHp();
    if (full <= 0) {
        return 0.0;
    }
    // 满血为初始速度，生命值归零时降为一半
    const double ratio = static_cast<double>(m_hp) / static_cast<double>(full);
    return m_baseSpeed * (kSpeedLossAtDeath + (1.0 - kSpeedLossAtDeath) * ratio);
}

void Unit::applyDamage(int damage) {
    if (damage <= 0 || !isAlive()) {
        return;
    }
    m_hp -= damage;
    if (m_hp <= 0) {
        m_hp = 0;
        m_state = UnitState::Dead;
        m_deathCause = DeathCause::Destroyed;
        m_targetId.clear();
        m_overrideTarget.clear();
        m_holding = false;
    }
}

bool Unit::consumeAmmo() {
    if (m_ammo <= 0) {
        return false;
    }
    --m_ammo;
    return true;
}

void Unit::activate() {
    if (m_state == UnitState::Waiting) {
        m_state = UnitState::Moving;
    }
}

void Unit::setEngaging(bool engaging) {
    if (!isAlive()) {
        return;
    }
    if (engaging && m_state == UnitState::Moving) {
        m_state = UnitState::Engaging;
    } else if (!engaging && m_state == UnitState::Engaging) {
        m_state = UnitState::Moving;
    }
}

void Unit::retire(DeathCause cause) {
    if (!isAlive()) {
        return;
    }
    m_state = UnitState::Dead;
    m_deathCause = cause;
    m_targetId.clear();
    m_overrideTarget.clear();
}

void Unit::update(double dt, const TerrainProbe &probe) {
    if (!isAlive() || m_state == UnitState::Waiting) {
        return;
    }

    // 待命：不位移，但保持存活并可交战
    if (m_holding) {
        if (m_state == UnitState::Moving) {
            m_state = UnitState::Stopped;
        }
        return;
    }

    const double step = currentSpeed() * dt;
    if (step <= 0.0) {
        m_state = UnitState::Stopped;
        return;
    }

    if (m_hasMoveTo) {
        const double dx = m_moveTo.x - m_pos.x;
        const double dy = m_moveTo.y - m_pos.y;
        const double dist = std::sqrt(dx * dx + dy * dy);
        if (dist <= step + 0.01 || dist < 0.5) {
            if (!probe.blocked(m_moveTo)) {
                m_pos = m_moveTo;
            }
            m_hasMoveTo = false;
            m_holding = true;
            m_state = UnitState::Stopped;
            return;
        }
        setHeading(std::atan2(dy, dx) * 180.0 / kPi);
    }

    const double radians = m_heading * kPi / 180.0;
    const Vec2 next{m_pos.x + std::cos(radians) * step, m_pos.y + std::sin(radians) * step};

    // 被阻挡时停在原地，不移动；下次转向后由 update 恢复为 Moving
    if (probe.blocked(next)) {
        m_state = UnitState::Stopped;
        return;
    }

    m_pos = next;
    if (m_state == UnitState::Stopped) {
        m_state = UnitState::Moving;
    }
}

UnitSnapshot Unit::snapshot() const {
    UnitSnapshot s;
    s.id = m_id;
    s.type = m_weapon->spec().type;
    s.model = m_weapon->spec().model;
    s.side = m_side;
    s.pos = m_pos;
    s.speed = currentSpeed();
    s.heading = m_heading;
    s.hp = m_hp;
    s.maxHp = maxHp();
    s.ammo = m_ammo;
    s.maxAmmo = maxAmmo();
    s.targetId = m_targetId;
    s.state = m_state;
    s.deathCause = m_deathCause;
    s.spawnStep = m_spawnStep;
    return s;
}
