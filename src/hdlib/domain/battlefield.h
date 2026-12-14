#pragma once

// 战场：矩形区域的尺寸、障碍物、半场判定与坐标换算。
// 只做战场语义判定，几何计算一律委托 domain/geometry。

#include <QVector>

#include "domain/geometry.h"
#include "domain/types.h"
#include "domain/unit.h"  // TerrainProbe

// 干扰区：圆形范围，区内协同类修正失效。
struct JamZone {
    Vec2 center;
    double radius = 0.0;
    Side owner = Side::Red;  // 施放方；只压制对方
};

// 工事：矩形范围，区内本方单元获得防御加成。
struct Facility {
    Rect area;
    int defenseBonus = 5;
    Side owner = Side::Red;
};

// 矿场：圆形范围，本阵营的采矿车停在区内即可持续产出资源。
struct MineField {
    Vec2 center;
    double radius = 100.0;
};

// 基地：本方角落的圆形范围。弹药打光的单位开回区内即可补满（见 StepRunner）。
struct BaseArea {
    Vec2 center;
    double radius = 200.0;
    Side owner = Side::Red;
};

// 密林：圆形区域，林内单位默认不可被锁定，需要雷达/无人机或极近距离发现。
struct ForestZone {
    Vec2 center;
    double radius = 100.0;
};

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

    void setJamZones(const QVector<JamZone> &zones) { m_jamZones = zones; }
    const QVector<JamZone> &jamZones() const { return m_jamZones; }

    // 该阵营的单元在给定点是否处于敌方干扰区内。
    bool jammedAt(Side side, const Vec2 &p) const;

    void setFacilities(const QVector<Facility> &facilities) { m_facilities = facilities; }
    const QVector<Facility> &facilities() const { return m_facilities; }

    // 给定点处该阵营可获得的工事防御加成，无工事返回 0。
    int fortificationBonus(Side side, const Vec2 &p) const;

    void setMineFields(const QVector<MineField> &mines) { m_mineFields = mines; }

    void setForestZones(const QVector<ForestZone> &forests) { m_forests = forests; }
    const QVector<ForestZone> &forestZones() const { return m_forests; }
    bool inDenseForest(const Vec2 &p) const;
    const QVector<MineField> &mineFields() const { return m_mineFields; }

    // 点是否落在任一矿场内（矿场中立，不区分阵营）。
    bool isInMineField(const Vec2 &p) const;

    void setBaseAreas(const QVector<BaseArea> &bases) { m_bases = bases; }
    // 便捷接口：按阵营设一块基地，重复设置覆盖旧的。
    void setBaseArea(Side side, const Vec2 &center, double radius) {
        for (BaseArea &base : m_bases) {
            if (base.owner == side) {
                base.center = center;
                base.radius = radius;
                return;
            }
        }
        BaseArea fresh;
        fresh.center = center;
        fresh.radius = radius;
        fresh.owner = side;
        m_bases.push_back(fresh);
    }
    const QVector<BaseArea> &baseAreas() const { return m_bases; }

    // 点是否落在该阵营自己的基地范围内（没有配基地时返回 false）。
    bool inOwnBase(Side side, const Vec2 &p) const;

private:
    double m_width;
    double m_height;
    QVector<Rect> m_obstacles;
    QVector<JamZone> m_jamZones;
    QVector<Facility> m_facilities;
    QVector<MineField> m_mineFields;
    QVector<ForestZone> m_forests;
    QVector<BaseArea> m_bases;
};
