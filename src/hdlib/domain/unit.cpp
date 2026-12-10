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

Unit::Unit(const QString &id, Side side, int spawnStep, const Troops *weapon)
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
    ++m_shotsFired;
    return true;
}

void Unit::activate() {
    if (m_state == UnitState::Waiting) {
        m_state = UnitState::Moving;
    }
}

void Unit::setPath(const std::vector<Vec2> &path, const Vec2 &goal) {
    m_path = path;
    m_pathIndex = 0;
    m_hasPath = !m_path.empty();
    m_moveTo = goal;
    m_hasMoveTo = true;
    m_holding = false;
}

void Unit::clearPath() {
    m_path.clear();
    m_pathIndex = 0;
    m_hasPath = false;
}

void Unit::setEngaging(bool engaging) {
    m_engaging = engaging;
    if (!isAlive()) {
        return;
    }
    if (engaging) {
        m_state = UnitState::Engaging;
    } else if (m_state == UnitState::Engaging) {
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

    // 交战：目标在射程内时停车开火，不位移。
    if (m_engaging) {
        m_state = UnitState::Engaging;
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

    // 行进目标方向：MoveTo 时朝目标点，否则维持当前方向。
    double desired = m_heading;
    if (m_hasPath) {
        // 沿路径点逐段行驶，到达当前点后切换到下一个。
        while (m_pathIndex < m_path.size()) {
            const Vec2 &wp = m_path[m_pathIndex];
            const double dx = wp.x - m_pos.x;
            const double dy = wp.y - m_pos.y;
            const double dist = std::sqrt(dx * dx + dy * dy);
            if (dist <= step + 4.0) {
                ++m_pathIndex;
                continue;
            }
            desired = std::atan2(dy, dx) * 180.0 / kPi;
            break;
        }
        if (m_pathIndex >= m_path.size()) {
            if (!probe.blocked(m_moveTo)) {
                m_pos = m_moveTo;
            }
            clearPath();
            m_hasMoveTo = false;
            m_holding = true;
            m_state = UnitState::Stopped;
            return;
        }
    } else if (m_hasMoveTo) {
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
        desired = std::atan2(dy, dx) * 180.0 / kPi;
    }

    // 车体转向：按最大转向角速度逼近目标方向（最短转角）。
    double delta = desired - m_heading;
    while (delta > 180.0) { delta -= 360.0; }
    while (delta < -180.0) { delta += 360.0; }
    const double maxTurn = m_turnRate * dt;
    if (std::fabs(delta) <= maxTurn) {
        m_heading = desired;
    } else {
        m_heading += (delta > 0.0 ? maxTurn : -maxTurn);
    }
    while (m_heading < 0.0) { m_heading += 360.0; }
    while (m_heading >= 360.0) { m_heading -= 360.0; }

    // 沿车头方向前进；正面被挡时依次尝试左右转向绕行。
    auto stepTowards = [&](double headingDeg, Vec2 *out) {
        const double rad = headingDeg * kPi / 180.0;
        const Vec2 next{m_pos.x + std::cos(rad) * step, m_pos.y + std::sin(rad) * step};
        if (probe.blocked(next)) {
            return false;
        }
        *out = next;
        return true;
    };

    Vec2 next;
    if (stepTowards(m_heading, &next)) {
        m_pos = next;
        m_state = UnitState::Moving;
        return;
    }

    static const double kAvoidOffsets[] = {35.0, -35.0, 70.0, -70.0, 100.0, -100.0, 140.0, -140.0};
    for (double offset : kAvoidOffsets) {
        const double candidate = m_heading + offset;
        if (stepTowards(candidate, &next)) {
            m_heading = candidate;
            while (m_heading < 0.0) { m_heading += 360.0; }
            while (m_heading >= 360.0) { m_heading -= 360.0; }
            m_pos = next;
            m_state = UnitState::Moving;
            return;
        }
    }

    m_state = UnitState::Stopped;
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
    s.shotsFired = m_shotsFired;
    return s;
}
