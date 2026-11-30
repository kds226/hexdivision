// nav/navgrid 的单元测试。

#include "tst_nav.h"

#include <QtTest>

#include <cmath>

#include "domain/battlefield.h"
#include "nav/navgrid.h"

namespace {

double dist(const Vec2 &a, const Vec2 &b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

// 逐段验证路径不穿障碍。
void verifyClear(const Battlefield &field, const Vec2 &start, const std::vector<Vec2> &path)
{
    Vec2 anchor = start;
    for (const Vec2 &wp : path) {
        QVERIFY(!field.blocked(wp));
        QVERIFY(!field.blockedSegment(anchor, wp));
        anchor = wp;
    }
}

}  // namespace

void TestNav::straightLine()
{
    Battlefield field(2000.0, 1200.0);
    field.setObstacles({});
    NavGrid grid(field);

    std::vector<Vec2> path;
    QVERIFY(grid.findPath(Vec2{100.0, 100.0}, Vec2{900.0, 100.0}, path));
    QVERIFY(!path.empty());
    QVERIFY(dist(path.back(), Vec2{900.0, 100.0}) < 1.0);
    verifyClear(field, Vec2{100.0, 100.0}, path);
}

void TestNav::aroundWall()
{
    Battlefield field(2000.0, 1200.0);
    // 一道从北边垂到 1000 的墙，必须绕南侧通过。
    field.setObstacles({Rect{600.0, 0.0, 80.0, 1000.0}});
    NavGrid grid(field);

    std::vector<Vec2> path;
    QVERIFY(grid.findPath(Vec2{400.0, 500.0}, Vec2{1200.0, 500.0}, path));
    QVERIFY(!path.empty());
    QVERIFY(dist(path.back(), Vec2{1200.0, 500.0}) < 1.0);
    verifyClear(field, Vec2{400.0, 500.0}, path);

    bool detoured = false;
    for (const Vec2 &wp : path) {
        if (std::fabs(wp.y - 500.0) > 60.0) {
            detoured = true;
        }
    }
    QVERIFY(detoured);
}

void TestNav::noPath()
{
    Battlefield field(2000.0, 1200.0);
    // 四面封死的房间，目标在房间内部。
    field.setObstacles({Rect{1500.0, 500.0, 220.0, 24.0}, Rect{1500.0, 676.0, 220.0, 24.0},
                        Rect{1500.0, 524.0, 24.0, 152.0}, Rect{1696.0, 524.0, 24.0, 152.0}});
    NavGrid grid(field);

    std::vector<Vec2> path;
    QVERIFY(!grid.findPath(Vec2{300.0, 600.0}, Vec2{1610.0, 600.0}, path));
}
