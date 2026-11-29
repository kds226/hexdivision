#pragma once

// 纯几何运算。不依赖 Qt，不依赖任何业务模块，只做数值计算。
// 坐标系：原点在战场左上角，x 向右，y 向下。长度单位由调用方约定，本模块只做数值处理。

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

// 轴对齐矩形，以左上角与宽高表示。
struct Rect {
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
};

namespace geometry {

// 两点距离的平方。射程与视野判定一律用它，全程不开方。
double distanceSquared(const Vec2 &a, const Vec2 &b);

// 两点距离是否不超过 range。内部比较平方值；range 为负时返回 false。
bool withinRange(const Vec2 &a, const Vec2 &b, double range);

// 点是否落在矩形内，边界算作在内。
bool rectContains(const Rect &r, const Vec2 &p);

// 线段 ab 是否与矩形相交。端点落在矩形内、穿过矩形、擦过顶点均算相交。
bool segmentHitsRect(const Vec2 &a, const Vec2 &b, const Rect &r);

}  // namespace geometry
