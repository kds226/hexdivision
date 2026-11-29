// domain/battlefield 的单元测试。

#include "tst_battlefield.h"

#include <QtTest>

#include "domain/battlefield.h"
#include "domain/unit.h"

namespace {

// 默认战场 200 宽 100 高，中线在 x=100。放一个障碍物在左半区。
Battlefield makeField() {
    Battlefield f(200.0, 100.0);
    f.setObstacles({Rect{40.0, 20.0, 20.0, 20.0}});  // x∈[40,60]，y∈[20,40]
    return f;
}

}  // namespace

// 红方占左半区，蓝方占右半区，中线归红方。
void TestBattlefield::halfAssignment() {
    const Battlefield f = makeField();

    QVERIFY(f.isInOwnHalf(Side::Red, Vec2{10.0, 50.0}));
    QVERIFY(f.isInOwnHalf(Side::Red, Vec2{100.0, 50.0}));   // 中线归红方
    QVERIFY(!f.isInOwnHalf(Side::Red, Vec2{101.0, 50.0}));

    QVERIFY(f.isInOwnHalf(Side::Blue, Vec2{190.0, 50.0}));
    QVERIFY(f.isInOwnHalf(Side::Blue, Vec2{101.0, 50.0}));
    QVERIFY(!f.isInOwnHalf(Side::Blue, Vec2{100.0, 50.0}));  // 中线不归蓝方
    QVERIFY(!f.isInOwnHalf(Side::Blue, Vec2{50.0, 50.0}));
}

void TestBattlefield::bounds() {
    const Battlefield f = makeField();

    QVERIFY(f.contains(Vec2{0.0, 0.0}));
    QVERIFY(f.contains(Vec2{200.0, 100.0}));
    QVERIFY(f.contains(Vec2{100.0, 50.0}));
    QVERIFY(!f.contains(Vec2{-0.1, 50.0}));
    QVERIFY(!f.contains(Vec2{50.0, 100.1}));
}

// 点落在障碍物矩形内即被阻挡，边界算作在内。
void TestBattlefield::blockedPoint() {
    const Battlefield f = makeField();

    QVERIFY(f.blocked(Vec2{50.0, 30.0}));    // 内部
    QVERIFY(f.blocked(Vec2{40.0, 20.0}));    // 左上角
    QVERIFY(f.blocked(Vec2{60.0, 40.0}));    // 右下角
    QVERIFY(!f.blocked(Vec2{39.9, 30.0}));   // 左侧外
    QVERIFY(!f.blocked(Vec2{50.0, 40.1}));   // 下方外
}

// 线段穿过任一障碍物即被阻挡。
void TestBattlefield::blockedSegment() {
    const Battlefield f = makeField();

    QVERIFY(f.blockedSegment(Vec2{10.0, 30.0}, Vec2{90.0, 30.0}));    // 横穿
    QVERIFY(f.blockedSegment(Vec2{50.0, 10.0}, Vec2{50.0, 60.0}));    // 竖穿
    QVERIFY(!f.blockedSegment(Vec2{10.0, 50.0}, Vec2{90.0, 50.0}));   // 从下方绕过
    QVERIFY(!f.blockedSegment(Vec2{100.0, 30.0}, Vec2{150.0, 30.0})); // 完全在右半区
}

// 战场可直接作为 TerrainProbe 传给单元，单元据此判断能否前进。
void TestBattlefield::integrallyActsAsTerrainProbe() {
    Battlefield f(200.0, 100.0);
    f.setObstacles({Rect{40.0, 20.0, 20.0, 20.0}});

    TerrainProbe &probe = f;
    QVERIFY(probe.blocked(Vec2{50.0, 30.0}));
    QVERIFY(!probe.blocked(Vec2{10.0, 30.0}));
}

void TestBattlefield::viewTransform() {
    ViewTransform vt;
    vt.scale = 2.0;
    vt.origin = Vec2{10.0, 20.0};

    const Vec2 pixel = vt.toPixel(Vec2{110.0, 120.0});
    QCOMPARE(pixel.x, 200.0);
    QCOMPARE(pixel.y, 200.0);

    const Vec2 world = vt.toWorld(pixel);
    QVERIFY(qAbs(world.x - 110.0) < 1e-9);
    QVERIFY(qAbs(world.y - 120.0) < 1e-9);

    // scale 为 0 时不做除零，返回原点
    ViewTransform zero;
    zero.scale = 0.0;
    const Vec2 safe = zero.toWorld(Vec2{5.0, 5.0});
    QCOMPARE(safe.x, 0.0);
    QCOMPARE(safe.y, 0.0);
}
