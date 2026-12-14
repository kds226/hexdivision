#include "domain/battlefield.h"

#include "domain/geometry.h"

Vec2 ViewTransform::toPixel(const Vec2 &world) const {
    return Vec2{(world.x - origin.x) * scale, (world.y - origin.y) * scale};
}

Vec2 ViewTransform::toWorld(const Vec2 &pixel) const {
    if (scale == 0.0) {
        return Vec2{};
    }
    return Vec2{pixel.x / scale + origin.x, pixel.y / scale + origin.y};
}

Battlefield::Battlefield(double width, double height) : m_width(width), m_height(height) {}

bool Battlefield::isInOwnHalf(Side side, const Vec2 &p) const {
    const double mid = m_width / 2.0;
    // 中线归红方：红方含中线，蓝方不含
    if (side == Side::Red) {
        return p.x >= 0.0 && p.x <= mid;
    }
    return p.x > mid && p.x <= m_width;
}

bool Battlefield::contains(const Vec2 &p) const {
    return p.x >= 0.0 && p.x <= m_width && p.y >= 0.0 && p.y <= m_height;
}

bool Battlefield::blocked(const Vec2 &p) const {
    for (const Rect &r : m_obstacles) {
        if (geometry::rectContains(r, p)) {
            return true;
        }
    }
    return false;
}

bool Battlefield::blockedSegment(const Vec2 &a, const Vec2 &b) const {
    for (const Rect &r : m_obstacles) {
        if (geometry::segmentHitsRect(a, b, r)) {
            return true;
        }
    }
    return false;
}

bool Battlefield::jammedAt(Side side, const Vec2 &p) const {
    for (const JamZone &zone : m_jamZones) {
        // 干扰区只压制对方
        if (zone.owner == side) {
            continue;
        }
        if (geometry::withinRange(zone.center, p, zone.radius)) {
            return true;
        }
    }
    return false;
}

int Battlefield::fortificationBonus(Side side, const Vec2 &p) const {
    for (const Facility &facility : m_facilities) {
        if (facility.owner != side) {
            continue;
        }
        if (geometry::rectContains(facility.area, p)) {
            return facility.defenseBonus;
        }
    }
    return 0;
}

bool Battlefield::inDenseForest(const Vec2 &p) const {
    for (const ForestZone &f : m_forests) {
        if (geometry::withinRange(f.center, p, f.radius)) {
            return true;
        }
    }
    return false;
}

bool Battlefield::isInMineField(const Vec2 &p) const {
    for (const MineField &mine : m_mineFields) {
        if (geometry::withinRange(mine.center, p, mine.radius)) {
            return true;
        }
    }
    return false;
}

bool Battlefield::inOwnBase(Side side, const Vec2 &p) const {
    for (const BaseArea &base : m_bases) {
        if (base.owner == side && geometry::withinRange(base.center, p, base.radius)) {
            return true;
        }
    }
    return false;
}
