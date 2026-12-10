#pragma once

// 单位占位探针：在地形障碍之上叠加场上存活单元的圆形占位。
// 交给 Unit::update() 后，原有的绕障逻辑同时绕开人群，于是"活着占位、失效立刻让位"，
// 单元之间不再互相穿透；空中单元越障飞行，既不挡人也不被挡。

#include <vector>

#include "domain/battlefield.h"
#include "domain/geometry.h"
#include "domain/unit.h"

class CrowdProbe : public TerrainProbe {
public:
    // 单元占位半径，单位：长度单位。两个单元最近可到圆心距的 2 倍。
    static constexpr double kUnitRadius = 18.0;

    // units 为本步在场的全部单元，self 为正在推进的单元；两者都只读，不持有。
    CrowdProbe(const Battlefield &field, const std::vector<const Unit *> &units, const Unit &self);

    // 点是否被地形或他人占位阻挡。实现 TerrainProbe。
    bool blocked(const Vec2 &point) const override;

    // 该单元是否占位：存活、已到场、且不是越障飞行的空中单元。
    static bool occupies(const Unit &unit);

private:
    const Battlefield &m_field;
    const std::vector<const Unit *> &m_units;
    const Unit &m_self;
    bool m_airborne = false;
    double m_minDistance2 = 0.0;
};
