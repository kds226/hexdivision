// domain/geometry 的单元测试。用例对应《详细设计说明书》§9 的几何部分。

#include <QtTest>

#include "domain/geometry.h"

class TestGeometry : public QObject {
    Q_OBJECT

private slots:
    void distanceSquared();
    void withinRange();
    void rectContains();
    void segmentHitsRect();
};

void TestGeometry::distanceSquared() {
    const Vec2 origin{0.0, 0.0};

    QCOMPARE(geometry::distanceSquared(origin, Vec2{0.0, 0.0}), 0.0);
    QCOMPARE(geometry::distanceSquared(origin, Vec2{30.0, 0.0}), 900.0);
    QCOMPARE(geometry::distanceSquared(origin, Vec2{30.0, 40.0}), 2500.0);
    // 交换两点顺序，结果不变
    QCOMPARE(geometry::distanceSquared(Vec2{30.0, 40.0}, origin), 2500.0);
}

void TestGeometry::withinRange() {
    const Vec2 origin{0.0, 0.0};
    const Vec2 target{30.0, 40.0};  // 距离恰为 50

    // 边界值：距离等于射程算作在射程内
    QVERIFY(geometry::withinRange(origin, target, 50.0));
    QVERIFY(geometry::withinRange(origin, target, 50.001));
    QVERIFY(!geometry::withinRange(origin, target, 49.999));
    // 距离为零
    QVERIFY(geometry::withinRange(origin, origin, 0.0));
    // 负射程一律不在射程内
    QVERIFY(!geometry::withinRange(origin, target, -1.0));
}

void TestGeometry::rectContains() {
    const Rect r{10.0, 20.0, 100.0, 40.0};  // x∈[10,110]，y∈[20,60]

    QVERIFY(geometry::rectContains(r, Vec2{50.0, 40.0}));    // 内部
    QVERIFY(geometry::rectContains(r, Vec2{10.0, 20.0}));    // 左上角
    QVERIFY(geometry::rectContains(r, Vec2{110.0, 60.0}));   // 右下角
    QVERIFY(geometry::rectContains(r, Vec2{10.0, 40.0}));    // 左边上
    QVERIFY(!geometry::rectContains(r, Vec2{9.999, 40.0}));  // 左侧外
    QVERIFY(!geometry::rectContains(r, Vec2{50.0, 60.001})); // 下方外
}

void TestGeometry::segmentHitsRect() {
    const Rect r{10.0, 20.0, 100.0, 40.0};

    // 穿过：两端在矩形左右两侧
    QVERIFY(geometry::segmentHitsRect(Vec2{0.0, 40.0}, Vec2{200.0, 40.0}, r));
    // 穿过：竖直方向
    QVERIFY(geometry::segmentHitsRect(Vec2{50.0, 0.0}, Vec2{50.0, 100.0}, r));
    // 端点落在矩形内
    QVERIFY(geometry::segmentHitsRect(Vec2{50.0, 40.0}, Vec2{500.0, 500.0}, r));
    // 完全在外：整体在矩形上方，与该边平行
    QVERIFY(!geometry::segmentHitsRect(Vec2{0.0, 5.0}, Vec2{200.0, 5.0}, r));
    // 完全在外：斜线绕过
    QVERIFY(!geometry::segmentHitsRect(Vec2{0.0, 0.0}, Vec2{5.0, 5.0}, r));
    // 端点落在左上角顶点上
    QVERIFY(geometry::segmentHitsRect(Vec2{0.0, 30.0}, Vec2{10.0, 20.0}, r));
    // 只擦过左上角顶点：两侧端点均在矩形外，线段仅在 (10,20) 处相切
    QVERIFY(geometry::segmentHitsRect(Vec2{0.0, 30.0}, Vec2{20.0, 10.0}, r));
    // 与切线平行、向外平移，擦不到角点
    QVERIFY(!geometry::segmentHitsRect(Vec2{-5.0, 25.0}, Vec2{15.0, 5.0}, r));
}

QTEST_APPLESS_MAIN(TestGeometry)

#include "tst_geometry.moc"
