#pragma once

// 全局寻路网格：把矩形障碍膨胀成格网，A* 求路径，再用线段可见性平滑。
// 只依赖 domain 的 Battlefield，不引入界面类型。

#include <vector>

#include "domain/battlefield.h"

class NavGrid {
public:
    NavGrid() = default;
    NavGrid(const Battlefield &field, double cellSize = 40.0, double inflate = 10.0);

    void build(const Battlefield &field, double cellSize = 40.0, double inflate = 10.0);

    // 从 start 到 goal 求路径；返回的 waypoints 不含起点，最后一点是 goal（可能被替换为最近可达点）。
    bool findPath(const Vec2 &start, const Vec2 &goal, std::vector<Vec2> &out) const;

    bool empty() const { return m_blocked.empty(); }
    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    double cellSize() const { return m_cell; }

private:
    bool traversable(int cx, int cy) const;
    int cellIndex(const Vec2 &p) const;
    Vec2 cellCenter(int cx, int cy) const;
    bool nearestFree(const Vec2 &p, int &cx, int &cy) const;

    const Battlefield *m_field = nullptr;
    int m_cols = 0;
    int m_rows = 0;
    double m_cell = 40.0;
    double m_minX = 0.0;
    double m_minY = 0.0;
    std::vector<unsigned char> m_blocked;
};
