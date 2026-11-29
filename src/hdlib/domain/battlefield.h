#pragma once

// 战场：矩形区域的尺寸、障碍物、半场判定与坐标换算。
// 只做战场语义判定，几何计算一律委托 domain/geometry。

#include <QVector>

#include "domain/geometry.h"
#include "domain/types.h"
#include "domain/unit.h"  // TerrainProbe

// 战场坐标与像素坐标的换算。缩放与平移由界面维护，以值的方式传入，战场本身不持有视图状态。
struct ViewTransform {
    double scale = 1.0;  // 像素 / 长度单位
    Vec2 origin;         // 视图左上角对应的战场坐标

    Vec2 toPixel(const Vec2 &world) const;
    Vec2 toWorld(const Vec2 &pixel) const;
};

// 战场。红方占左半区，蓝方占右半区，中线归红方。
class Battlefield : public TerrainProbe {
public:
    Battlefield(double width, double height);

    double width() const { return m_width; }
    double height() const { return m_height; }

    void setObstacles(const QVector<Rect> &obstacles) { m_obstacles = obstacles; }
    const QVector<Rect> &obstacles() const { return m_obstacles; }

    // 点是否落在给定阵营的半场内。
    bool isInOwnHalf(Side side, const Vec2 &p) const;

    // 点是否在战场范围内。
    bool contains(const Vec2 &p) const;

    // 点是否被障碍物阻挡。实现 TerrainProbe。
    bool blocked(const Vec2 &p) const override;

    // 线段是否被任一障碍物阻挡。
    bool blockedSegment(const Vec2 &a, const Vec2 &b) const;

private:
    double m_width;
    double m_height;
    QVector<Rect> m_obstacles;
};
