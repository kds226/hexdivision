#include "domain/geometry.h"

#include <algorithm>

namespace geometry {

double distanceSquared(const Vec2 &a, const Vec2 &b) {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return dx * dx + dy * dy;
}

bool withinRange(const Vec2 &a, const Vec2 &b, double range) {
    if (range < 0.0) {
        return false;
    }
    return distanceSquared(a, b) <= range * range;
}

bool rectContains(const Rect &r, const Vec2 &p) {
    return p.x >= r.x && p.x <= r.x + r.w && p.y >= r.y && p.y <= r.y + r.h;
}

namespace {

// Liang-Barsky 裁剪：以参数 u∈[0,1] 表示线段上的点，逐边收窄可行区间。
// 返回 true 表示线段与矩形有交集。边界值相等（擦过顶点）判为相交。
bool clipSegment(const Vec2 &a, const Vec2 &b, const Rect &r) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;

    const double p[4] = {-dx, dx, -dy, dy};
    const double q[4] = {a.x - r.x, r.x + r.w - a.x, a.y - r.y, r.y + r.h - a.y};

    double u1 = 0.0;
    double u2 = 1.0;

    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.0) {
            // 线段与该边平行：若起点已在外侧则无交
            if (q[i] < 0.0) {
                return false;
            }
            continue;
        }
        const double t = q[i] / p[i];
        if (p[i] < 0.0) {
            if (t > u2) {
                return false;
            }
            u1 = std::max(u1, t);
        } else {
            if (t < u1) {
                return false;
            }
            u2 = std::min(u2, t);
        }
    }
    return u1 <= u2;
}

}  // namespace

bool segmentHitsRect(const Vec2 &a, const Vec2 &b, const Rect &r) {
    if (rectContains(r, a) || rectContains(r, b)) {
        return true;
    }
    return clipSegment(a, b, r);
}

}  // namespace geometry
