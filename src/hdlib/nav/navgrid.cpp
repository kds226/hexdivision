#include "nav/navgrid.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <utility>

NavGrid::NavGrid(const Battlefield &field, double cellSize, double inflate)
{
    build(field, cellSize, inflate);
}

void NavGrid::build(const Battlefield &field, double cellSize, double inflate)
{
    m_field = &field;
    m_cell = std::max(8.0, cellSize);
    m_cols = std::max(1, int(std::ceil(field.width() / m_cell)));
    m_rows = std::max(1, int(std::ceil(field.height() / m_cell)));
    m_minX = 0.0;
    m_minY = 0.0;
    m_blocked.assign(size_t(m_cols) * size_t(m_rows), 0);

    for (const Rect &ob : field.obstacles()) {
        const Rect r{ob.x - inflate, ob.y - inflate, ob.w + 2.0 * inflate, ob.h + 2.0 * inflate};
        const int x0 = std::max(0, int(std::floor((r.x - m_minX) / m_cell)));
        const int y0 = std::max(0, int(std::floor((r.y - m_minY) / m_cell)));
        const int x1 = std::min(m_cols - 1, int(std::floor((r.x + r.w - m_minX) / m_cell)));
        const int y1 = std::min(m_rows - 1, int(std::floor((r.y + r.h - m_minY) / m_cell)));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                m_blocked[size_t(y) * size_t(m_cols) + size_t(x)] = 1;
            }
        }
    }
}

bool NavGrid::traversable(int cx, int cy) const
{
    if (cx < 0 || cy < 0 || cx >= m_cols || cy >= m_rows) {
        return false;
    }
    return m_blocked[size_t(cy) * size_t(m_cols) + size_t(cx)] == 0;
}

int NavGrid::cellIndex(const Vec2 &p) const
{
    const int cx = int(std::floor((p.x - m_minX) / m_cell));
    const int cy = int(std::floor((p.y - m_minY) / m_cell));
    return cy * m_cols + cx;
}

Vec2 NavGrid::cellCenter(int cx, int cy) const
{
    return Vec2{m_minX + (double(cx) + 0.5) * m_cell, m_minY + (double(cy) + 0.5) * m_cell};
}

bool NavGrid::nearestFree(const Vec2 &p, int &cx, int &cy) const
{
    int x = int(std::floor((p.x - m_minX) / m_cell));
    int y = int(std::floor((p.y - m_minY) / m_cell));
    if (traversable(x, y)) {
        cx = x;
        cy = y;
        return true;
    }
    for (int r = 1; r <= 6; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::abs(dx) != r && std::abs(dy) != r) {
                    continue;
                }
                if (traversable(x + dx, y + dy)) {
                    cx = x + dx;
                    cy = y + dy;
                    return true;
                }
            }
        }
    }
    return false;
}

bool NavGrid::findPath(const Vec2 &start, const Vec2 &goal, std::vector<Vec2> &out) const
{
    out.clear();
    if (m_blocked.empty() || m_field == nullptr) {
        return false;
    }
    int sx = 0, sy = 0, gx = 0, gy = 0;
    if (!nearestFree(start, sx, sy) || !nearestFree(goal, gx, gy)) {
        return false;
    }
    const int n = m_cols * m_rows;
    const int sIdx = sy * m_cols + sx;
    const int gIdx = gy * m_cols + gx;
    if (sIdx == gIdx) {
        out.push_back(goal);
        return true;
    }

    const double diag = std::sqrt(2.0);
    auto heuristic = [&](int idx) {
        const int x = idx % m_cols;
        const int y = idx / m_cols;
        const double dx = std::abs(x - gx);
        const double dy = std::abs(y - gy);
        return (dx + dy) + (diag - 2.0) * std::min(dx, dy);
    };

    std::vector<double> gScore(size_t(n), 1e18);
    std::vector<int> parent(size_t(n), -1);
    std::vector<unsigned char> closed(size_t(n), 0);
    using Node = std::pair<double, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

    gScore[size_t(sIdx)] = 0.0;
    open.push({heuristic(sIdx), sIdx});

    static const int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static const int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};

    bool found = false;
    while (!open.empty()) {
        const int cur = open.top().second;
        open.pop();
        if (closed[size_t(cur)] != 0) {
            continue;
        }
        if (cur == gIdx) {
            found = true;
            break;
        }
        closed[size_t(cur)] = 1;
        const int cx = cur % m_cols;
        const int cy = cur / m_cols;
        for (int k = 0; k < 8; ++k) {
            const int nx = cx + kDx[k];
            const int ny = cy + kDy[k];
            if (!traversable(nx, ny)) {
                continue;
            }
            if (k >= 4) {  // 斜向不允许穿墙角
                if (!traversable(cx + kDx[k], cy) || !traversable(cx, cy + kDy[k])) {
                    continue;
                }
            }
            const int nIdx = ny * m_cols + nx;
            const double step = (k >= 4) ? diag : 1.0;
            const double tentative = gScore[size_t(cur)] + step;
            if (tentative + 1e-9 < gScore[size_t(nIdx)]) {
                gScore[size_t(nIdx)] = tentative;
                parent[size_t(nIdx)] = cur;
                open.push({tentative + heuristic(nIdx), nIdx});
            }
        }
    }
    if (!found) {
        return false;
    }

    std::vector<Vec2> raw;
    for (int idx = gIdx; idx != -1 && idx != sIdx; idx = parent[size_t(idx)]) {
        raw.push_back(cellCenter(idx % m_cols, idx / m_cols));
    }
    std::reverse(raw.begin(), raw.end());
    if (raw.empty()) {
        out.push_back(goal);
        return true;
    }

    // 视线平滑：从当前位置出发，尽量跳过中间点。
    std::vector<Vec2> smooth;
    Vec2 anchor = start;
    size_t i = 0;
    while (i < raw.size()) {
        size_t best = i;
        for (size_t j = raw.size(); j > i; --j) {
            if (!m_field->blockedSegment(anchor, raw[j - 1])) {
                best = j - 1;
                break;
            }
        }
        smooth.push_back(raw[best]);
        anchor = raw[best];
        i = best + 1;
    }
    if (!smooth.empty()) {
        if (!m_field->blockedSegment(anchor, goal)) {
            smooth.back() = goal;
        } else {
            smooth.push_back(goal);
        }
    }
    out = smooth;
    return !out.empty();
}
