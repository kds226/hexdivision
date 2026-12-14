#include "view/terrain.h"

#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace terrain {
namespace {

constexpr float kPi = 3.14159265358979323846f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstep(float e0, float e1, float x) {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// ---------- 噪声 ----------

inline float hashf(int x, int y) {
    std::uint32_t h = std::uint32_t(x) * 374761393u + std::uint32_t(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) / float(0xFFFFFFu);
}

float vnoise(float x, float z) {
    const int xi = int(std::floor(x));
    const int zi = int(std::floor(z));
    const float fx = x - float(xi);
    const float fz = z - float(zi);
    const float u = fx * fx * (3.0f - 2.0f * fx);
    const float v = fz * fz * (3.0f - 2.0f * fz);
    const float a = hashf(xi, zi);
    const float b = hashf(xi + 1, zi);
    const float c = hashf(xi, zi + 1);
    const float d = hashf(xi + 1, zi + 1);
    return lerpf(lerpf(a, b, u), lerpf(c, d, u), v);
}

float fbm(float x, float z) {
    return 0.55f * vnoise(x, z) + 0.28f * vnoise(x * 2.07f + 13.1f, z * 2.03f + 7.7f) +
           0.17f * vnoise(x * 4.11f + 3.3f, z * 4.07f + 11.2f);
}

// ---------- 布局数据 ----------

struct Hill {
    float x, z, r, amp;
};

const Hill kHills[] = {
    // 东北山前台地（蓝方基地背靠北/东两段山脊）与西南低丘（红方基地后方）
    {292.f, -304.f, 98.f, 11.f}, {362.f, -234.f, 82.f, 9.f}, {204.f, -380.f, 82.f, 9.f},
    {-286.f, 300.f, 96.f, 7.f}, {-356.f, 226.f, 80.f, 6.f}, {-198.f, 368.f, 84.f, 6.f},
    // 河湾两岸缓丘与家矿台地
    {-170.f, 240.f, 74.f, 5.5f}, {170.f, -240.f, 74.f, 5.5f},
    {-70.f, 110.f, 58.f, 3.2f}, {84.f, -96.f, 58.f, 3.2f},
    {-250.f, 30.f, 60.f, 4.f}, {250.f, -30.f, 60.f, 4.f},
};
const int kHillCount = int(sizeof(kHills) / sizeof(kHills[0]));

struct Village {
    float x, z, w, d;
};

const Village kVillages[] = {
    {-264.f, 176.f, 64.f, 38.f},   // 西侧路口村（红方基地外）
    {262.f, 314.f, 62.f, 38.f},    // 东南湖滨村
    {150.f, -182.f, 60.f, 36.f},   // 北侧河湾村
    {-96.f, 188.f, 58.f, 36.f},    // 南岸渡口村
};
const int kVillageCount = int(sizeof(kVillages) / sizeof(kVillages[0]));

struct Field {
    float x, z, w, d;
};

const Field kFields[] = {
    {-310.f, 130.f, 32.f, 20.f}, {-210.f, 150.f, 30.f, 20.f},
    {214.f, 330.f, 32.f, 20.f}, {312.f, 288.f, 28.f, 18.f},
    {96.f, -160.f, 32.f, 20.f}, {196.f, -204.f, 28.f, 18.f},
    {-132.f, 218.f, 30.f, 20.f}, {-46.f, 168.f, 28.f, 18.f},
    {-356.f, 276.f, 20.f, 16.f}, {360.f, -286.f, 20.f, 16.f},
};
const int kFieldCount = int(sizeof(kFields) / sizeof(kFields[0]));

// 林心（世界坐标）：西北/东南基地外沿、中央河谷、东北/西南山脚与两河岸。
const std::vector<ForestArea> gForestAreas = {
    // 红方西南：基地后侧、河湾南岸
    {-340.f, 240.f, 40.f}, {-250.f, 270.f, 36.f}, {-130.f, 290.f, 42.f},
    {-60.f, 250.f, 32.f}, {-300.f, 150.f, 34.f}, {-190.f, 120.f, 38.f},
    // 蓝方东北：基地后侧、河湾北岸
    {340.f, -240.f, 40.f}, {250.f, -270.f, 36.f}, {130.f, -290.f, 42.f},
    {60.f, -250.f, 32.f}, {300.f, -150.f, 34.f}, {190.f, -120.f, 38.f},
    // 河湾两侧与山脚
    {-250.f, 20.f, 32.f}, {250.f, -20.f, 32.f},
    {-120.f, 40.f, 28.f}, {120.f, -40.f, 28.f},
    {-220.f, -240.f, 36.f}, {-130.f, -310.f, 34.f},
    {220.f, 240.f, 36.f}, {130.f, 310.f, 34.f},
    {330.f, 260.f, 28.f}, {400.f, 230.f, 24.f},
};

// 道路：由几段沿谷地和河岸的土路组成，三处过河（西桥、河心洲双桥、东桥）。
struct RoadSeg { float ax, az, bx, bz; };
const RoadSeg kRoads[] = {
    // 红方基地 → 南桥 → 河心洲
    {-315.f, 315.f, -268.f, 276.f}, {-268.f, 276.f, -188.f, 226.f},
    {-188.f, 226.f, -108.f, 166.f}, {-108.f, 166.f, -44.f, 114.f}, {-44.f, 114.f, 0.f, 65.f},
    // 蓝方基地 → 北桥 → 河心洲
    {315.f, -315.f, 268.f, -276.f}, {268.f, -276.f, 188.f, -226.f},
    {188.f, -226.f, 108.f, -166.f}, {108.f, -166.f, 44.f, -114.f}, {44.f, -114.f, 0.f, -65.f},
    // 西线：红方基地 → 西桥 → 北岸山脚 → 蓝方基地
    {-315.f, 315.f, -354.f, 232.f}, {-354.f, 232.f, -372.f, 132.f},
    {-372.f, 132.f, -352.f, 34.f}, {-352.f, 34.f, -326.f, -34.f},
    {-326.f, -34.f, -300.f, -79.f}, {-300.f, -79.f, -274.f, -126.f},
    {-274.f, -126.f, -230.f, -184.f}, {-230.f, -184.f, -172.f, -248.f},
    {-172.f, -248.f, -96.f, -292.f}, {-96.f, -292.f, 10.f, -318.f},
    {10.f, -318.f, 110.f, -326.f}, {110.f, -326.f, 202.f, -324.f},
    {202.f, -324.f, 270.f, -318.f}, {270.f, -318.f, 315.f, -315.f},
    // 东线：蓝方基地 → 东桥 → 南岸湖滨 → 红方基地
    {315.f, -315.f, 366.f, -246.f}, {366.f, -246.f, 392.f, -156.f},
    {392.f, -156.f, 396.f, -62.f}, {396.f, -62.f, 374.f, 34.f},
    {374.f, 34.f, 348.f, 116.f}, {348.f, 116.f, 334.f, 188.f},
    {334.f, 188.f, 330.f, 245.f}, {330.f, 245.f, 314.f, 286.f},
    {314.f, 286.f, 264.f, 318.f}, {264.f, 318.f, 176.f, 334.f},
    {176.f, 334.f, 84.f, 344.f}, {84.f, 344.f, -16.f, 350.f},
    {-16.f, 350.f, -112.f, 354.f}, {-112.f, 354.f, -196.f, 348.f},
    {-196.f, 348.f, -270.f, 334.f}, {-270.f, 334.f, -315.f, 315.f},
};
const int kRoadCount = int(sizeof(kRoads) / sizeof(kRoads[0]));

float pointSegmentDistance(float px, float pz, float ax, float az, float bx, float bz) {
    const float vx = bx - ax, vz = bz - az;
    const float wx = px - ax, wz = pz - az;
    const float len2 = vx * vx + vz * vz;
    const float t = len2 > 0.0f ? clampf((wx * vx + wz * vz) / len2, 0.0f, 1.0f) : 0.0f;
    const float dx = px - (ax + vx * t), dz = pz - (az + vz * t);
    return std::sqrt(dx * dx + dz * dz);
}

float roadDistance(float x, float z) {
    float d = 1e9f;
    for (int i = 0; i < kRoadCount; ++i) {
        const RoadSeg &r = kRoads[i];
        d = std::min(d, pointSegmentDistance(x, z, r.ax, r.az, r.bx, r.bz));
    }
    return d;
}

// ---------- 水系 ----------

// 单条斜贯地图的河：从西北山脚下来，在中央拐出河湾/河心洲，再向东南流入湖。
// 红方在西南岸，蓝方在东北岸；三处过河点把两岸连起来。
struct RiverPt { float x, z; };
const RiverPt kRiverPts[] = {
    {-450.f, -180.f}, {-390.f, -146.f}, {-330.f, -112.f}, {-272.f, -72.f},
    {-220.f, -24.f}, {-170.f, 34.f}, {-118.f, 76.f}, {-58.f, 60.f},
    {0.f, 0.f}, {56.f, -38.f}, {108.f, -26.f}, {156.f, 26.f},
    {208.f, 88.f}, {260.f, 158.f}, {310.f, 220.f}, {360.f, 272.f},
    {410.f, 310.f}, {450.f, 330.f},
};
const int kRiverPtCount = int(sizeof(kRiverPts) / sizeof(kRiverPts[0]));

float riverCenterZ(float x) {
    if (x <= kRiverPts[0].x) return kRiverPts[0].z;
    if (x >= kRiverPts[kRiverPtCount - 1].x) return kRiverPts[kRiverPtCount - 1].z;
    for (int i = 0; i + 1 < kRiverPtCount; ++i) {
        if (x >= kRiverPts[i].x && x <= kRiverPts[i + 1].x) {
            const float t = (x - kRiverPts[i].x) / (kRiverPts[i + 1].x - kRiverPts[i].x);
            return lerpf(kRiverPts[i].z, kRiverPts[i + 1].z, t);
        }
    }
    return 0.0f;
}

float riverBase(float x) { (void)x; return -2.0f; }

// 河宽：普通河段 16~22，河心洲一段扩成宽河湾。
float riverHalfAt(float x) {
    const float base = 15.0f + 6.0f * std::sin(x * 0.017f + 0.8f);
    const float widen = 58.0f * std::exp(-(x * x) / (2.0f * 88.0f * 88.0f));
    return base + widen;
}

// 河心洲：中央矿所在的高台，四面环水，南北各一座桥。
constexpr float kIslandR = 48.0f;
bool isIsland(float x, float z) {
    return std::sqrt(x * x + z * z) < kIslandR;
}

struct LakeDef {
    float x, z, rx, rz, base;
};
// 东南湖，河尾汇入；与红蓝基地距离接近，是南岸的地标。
const LakeDef kLakes[] = {
    {392.f, 330.f, 68.f, 46.f, 0.2f},
};
const int kLakeCount = int(sizeof(kLakes) / sizeof(kLakes[0]));

float lakeRadialAt(float x, float z, const LakeDef &l) {
    const float lx = (x - l.x) / l.rx;
    const float lz = (z - l.z) / l.rz;
    return std::sqrt(lx * lx + lz * lz);
}

float lakeRadial(float x, float z) {
    float r = 1000.0f;
    for (int i = 0; i < kLakeCount; ++i) {
        r = std::min(r, lakeRadialAt(x, z, kLakes[i]));
    }
    return r;
}

// ---------- 高度场 ----------

float rawHeight(float x, float z) {
    float h = 0.0f;
    for (int i = 0; i < kHillCount; ++i) {
        const Hill &k = kHills[i];
        const float dx = (x - k.x) / k.r;
        const float dz = (z - k.z) / k.r;
        h += k.amp * std::exp(-(dx * dx + dz * dz) * 2.4f);
    }
    h += (fbm(x * 0.018f, z * 0.018f) - 0.5f) * 2.6f;
    h += (fbm(x * 0.085f + 5.0f, z * 0.085f + 2.0f) - 0.5f) * 0.7f;
    return h;
}

float villageBase[kVillageCount] = {};
bool gBaseReady = false;

void ensureVillageBase() {
    if (gBaseReady) {
        return;
    }
    for (int i = 0; i < kVillageCount; ++i) {
        villageBase[i] = rawHeight(kVillages[i].x, kVillages[i].z);
    }
    gBaseReady = true;
}

bool inVillageRect(float x, float z, float pad) {
    for (int i = 0; i < kVillageCount; ++i) {
        const Village &v = kVillages[i];
        if (std::fabs(x - v.x) < v.w * 0.5f + pad && std::fabs(z - v.z) < v.d * 0.5f + pad) {
            return true;
        }
    }
    return false;
}

float heightImpl(float x, float z) {
    ensureVillageBase();
    float h = rawHeight(x, z);

    // 村庄地面压平，便于摆放建筑
    for (int i = 0; i < kVillageCount; ++i) {
        const Village &v = kVillages[i];
        const float tx = 1.0f - smoothstep(0.0f, 15.0f, std::fabs(x - v.x) - v.w * 0.5f);
        const float tz = 1.0f - smoothstep(0.0f, 15.0f, std::fabs(z - v.z) - v.d * 0.5f);
        const float w = tx * tz;
        if (w > 0.0f) {
            h = lerpf(h, villageBase[i], w);
        }
    }

    // 主河河湾：压平河谷、下切河床；河心洲在河湾中央抬起
    {
        const float half = riverHalfAt(x);
        const float d = std::fabs(z - riverCenterZ(x));
        const float corridor = 1.0f - smoothstep(half + 12.0f, half + 76.0f, d);
        h = lerpf(h, riverBase(x), corridor * 0.92f);
        const float channel = 1.0f - smoothstep(half * 0.84f, half + 4.0f, d);
        h -= channel * 3.4f;

        const float di = std::sqrt(x * x + z * z);
        if (di < kIslandR + 28.0f) {
            const float t = 1.0f - smoothstep(kIslandR - 5.0f, kIslandR + 24.0f, di);
            h = lerpf(h, 3.4f, t * 0.96f);
        }
    }

    // 东南湖
    for (int i = 0; i < kLakeCount; ++i) {
        const LakeDef &l = kLakes[i];
        const float r = lakeRadialAt(x, z, l);
        const float corridor = 1.0f - smoothstep(0.84f, 1.22f, r);
        h = lerpf(h, l.base, corridor * 0.92f);
        const float depth = 1.0f - smoothstep(0.56f, 1.02f, r);
        h -= depth * 3.0f;
    }

    return h;
}

// ---------- 布景存储 ----------

bool gBuilt = false;
std::vector<Plant> gPlants;
std::vector<PropBox> gBoxes;
std::vector<Mountain> gMountains;
std::vector<Bridge> gBridges;
std::vector<float> gWaterVerts;
std::vector<unsigned int> gWaterIdx;

struct Occupied {
    float x, z, r;
};
std::vector<Occupied> gOccupied;

// 林下阴影：把植被与建筑的遮蔽烘到一张粗网格上，地表采样即可，
// 不需要每帧计算，也不会在移动镜头时闪烁。
constexpr int kShadeW = 160;
constexpr int kShadeH = 160;
std::vector<float> gShade;

inline float shadeAt(float x, float z) {
    if (gShade.empty()) {
        return 0.0f;
    }
    const float fx = (x - kMinX) / (kMaxX - kMinX) * float(kShadeW) - 0.5f;
    const float fz = (z - kMinZ) / (kMaxZ - kMinZ) * float(kShadeH) - 0.5f;
    const int x0 = int(std::floor(fx)), z0 = int(std::floor(fz));
    const float tx = fx - float(x0), tz = fz - float(z0);
    auto at = [](int ix, int iz) {
        ix = std::max(0, std::min(kShadeW - 1, ix));
        iz = std::max(0, std::min(kShadeH - 1, iz));
        return gShade[size_t(iz) * kShadeW + size_t(ix)];
    };
    const float a = lerpf(at(x0, z0), at(x0 + 1, z0), tx);
    const float b = lerpf(at(x0, z0 + 1), at(x0 + 1, z0 + 1), tx);
    return lerpf(a, b, tz);
}

void buildShade() {
    gShade.assign(size_t(kShadeW) * size_t(kShadeH), 0.0f);
    const float cw = (kMaxX - kMinX) / float(kShadeW);
    const float ch = (kMaxZ - kMinZ) / float(kShadeH);
    for (const Plant &p : gPlants) {
        if (p.model == 3 || p.model == 4 || p.model == 7 || p.model == 8 || p.model == 9) {
            continue;
        }
        const float r = p.scale * (p.model == 0 ? 0.55f : 0.9f);
        const float rr = r * r;
        const int x0 = int((p.pos.x() - r - kMinX) / cw);
        const int x1 = int((p.pos.x() + r - kMinX) / cw);
        const int z0 = int((p.pos.z() - r - kMinZ) / ch);
        const int z1 = int((p.pos.z() + r - kMinZ) / ch);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                if (x < 0 || x >= kShadeW || z < 0 || z >= kShadeH) {
                    continue;
                }
                const float wx = kMinX + (float(x) + 0.5f) * cw;
                const float wz = kMinZ + (float(z) + 0.5f) * ch;
                const float dx = wx - p.pos.x(), dz = wz - p.pos.z();
                const float d2 = dx * dx + dz * dz;
                if (d2 >= rr) {
                    continue;
                }
                const float v = 1.0f - std::sqrt(d2) / r;
                float &cell = gShade[size_t(z) * kShadeW + size_t(x)];
                cell = std::max(cell, v);
            }
        }
    }
}

struct House {
    float x, z, w, d, yaw;
};
std::vector<House> gHouses;

struct Rng {
    std::uint32_t s = 0x51ED2701u;
    float next() {
        s = s * 1664525u + 1013904223u;
        return float((s >> 8) & 0xFFFFFFu) / float(0xFFFFFFu);
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

bool spotFree(float x, float z, float radius) {
    for (const Occupied &o : gOccupied) {
        const float dx = x - o.x, dz = z - o.z;
        const float rr = radius + o.r;
        if (dx * dx + dz * dz < rr * rr) {
            return false;
        }
    }
    return true;
}

void occupy(float x, float z, float r) { gOccupied.push_back({x, z, r}); }

bool terrainUsable(float x, float z, float slopeLimit) {
    if (x < kMinX + 4.0f || x > kMaxX - 4.0f || z < kMinZ + 4.0f || z > kMaxZ - 4.0f) {
        return false;
    }
    if (isWater(x, z)) {
        return false;
    }
    const float xr = qBound(kMinX, x, kMaxX);
    const float dRiver = std::fabs(z - riverCenterZ(xr));
    if (dRiver < riverHalfAt(xr) + 5.0f) {
        return false;
    }
    if (lakeRadial(x, z) < 1.14f) {
        return false;
    }
    if (roadDistance(x, z) < 6.0f) {
        return false;
    }
    const QVector3D n = normal(x, z);
    if (1.0f - n.y() > slopeLimit) {
        return false;
    }
    return true;
}

void addHouse(float x, float z, float w, float d, float yaw, int model, float tint) {
    gHouses.push_back({x, z, w, d, yaw});
    Plant p;
    p.model = model;
    p.pos = QVector3D(x, height(x, z) - 0.4f, z);
    p.yaw = yaw;
    p.scale = std::max(w * 0.72f, 6.0f);
    p.tint = tint;
    gPlants.push_back(p);
    occupy(x, z, std::max(w, d) * 0.55f);
}

Bridge makeBridge(float cx, float cz, float dirX, float dirZ, float halfLen, float halfWidth) {
    Bridge b;
    b.center = QVector3D(cx, 0.0f, cz);
    b.dirX = dirX;
    b.dirZ = dirZ;
    b.halfLen = halfLen;
    b.halfWidth = halfWidth;
    const float ex = dirX * halfLen, ez = dirZ * halfLen;
    const float h0 = height(cx + ex, cz + ez);
    const float h1 = height(cx - ex, cz - ez);
    b.top = std::max(h0, h1) + 0.55f;
    b.center.setY(b.top);
    return b;
}

void buildWater() {
    gWaterVerts.clear();
    gWaterIdx.clear();

    auto emitStrip = [&](const std::vector<QVector3D> &pts) {
        const unsigned int base = static_cast<unsigned int>(gWaterVerts.size() / 6);
        for (const QVector3D &p : pts) {
            gWaterVerts.push_back(p.x());
            gWaterVerts.push_back(p.y());
            gWaterVerts.push_back(p.z());
            gWaterVerts.push_back(0.0f);
            gWaterVerts.push_back(1.0f);
            gWaterVerts.push_back(0.0f);
        }
        return base;
    };

    // 主河：沿河湾中心线铺一条宽度随河段变化的带状水面；河心洲下方的水面被洲体遮住
    {
        std::vector<QVector3D> left, right;
        for (float x = kMinX - 14.0f; x <= kMaxX + 14.0f; x += 4.0f) {
            const float xr = qBound(kMinX, x, kMaxX);
            const float z = riverCenterZ(xr);
            const float half = riverHalfAt(xr);
            const float y = riverBase(xr) - 1.15f;
            left.push_back(QVector3D(x, y, z - half + 0.8f));
            right.push_back(QVector3D(x, y, z + half - 0.8f));
        }
        std::vector<QVector3D> pts;
        pts.insert(pts.end(), left.begin(), left.end());
        pts.insert(pts.end(), right.begin(), right.end());
        const unsigned int base = emitStrip(pts);
        const int n = int(left.size());
        for (int i = 0; i < n - 1; ++i) {
            const unsigned int a = base + i, b = base + i + 1;
            const unsigned int c = base + n + i, d = base + n + i + 1;
            gWaterIdx.insert(gWaterIdx.end(), {a, c, b, b, c, d});
        }
    }

    // 东南湖
    for (int li = 0; li < kLakeCount; ++li) {
        const LakeDef &l = kLakes[li];
        const int seg = 40;
        const int rings = 4;
        std::vector<QVector3D> pts;
        const float y = l.base - 1.1f;
        for (int r = 0; r <= rings; ++r) {
            const float k = float(r) / rings;
            for (int i = 0; i < seg; ++i) {
                const float a = float(i) / seg * 2.0f * kPi;
                pts.push_back(QVector3D(l.x + std::cos(a) * l.rx * k * 0.98f, y,
                                        l.z + std::sin(a) * l.rz * k * 0.98f));
            }
        }
        const unsigned int base = emitStrip(pts);
        for (int r = 0; r < rings; ++r) {
            for (int i = 0; i < seg; ++i) {
                const int i2 = (i + 1) % seg;
                const unsigned int a = base + r * seg + i;
                const unsigned int b = base + r * seg + i2;
                const unsigned int c = base + (r + 1) * seg + i;
                const unsigned int d = base + (r + 1) * seg + i2;
                gWaterIdx.insert(gWaterIdx.end(), {a, b, c, b, d, c});
            }
        }
    }
}

}  // namespace

// ---------- 对外接口 ----------

float riverZ(float x) { return riverCenterZ(x); }
float creekZ(float x) { (void)x; return -1000.0f; }

float height(float x, float z) { return heightImpl(x, z); }

QVector3D normal(float x, float z) {
    const float e = 1.1f;
    const float hl = height(x - e, z);
    const float hr = height(x + e, z);
    const float hd = height(x, z - e);
    const float hu = height(x, z + e);
    return QVector3D(hl - hr, 2.0f * e, hd - hu).normalized();
}

bool isWater(float x, float z) {
    const float xr = qBound(kMinX, x, kMaxX);
    if (std::fabs(z - riverCenterZ(xr)) < riverHalfAt(xr) && !isIsland(x, z)) {
        return true;
    }
    for (int i = 0; i < kLakeCount; ++i) {
        if (lakeRadialAt(x, z, kLakes[i]) < 0.98f) {
            return true;
        }
    }
    return false;
}

float waterY(float x, float z) {
    const float xr = qBound(kMinX, x, kMaxX);
    if (std::fabs(z - riverCenterZ(xr)) < riverHalfAt(xr) + 2.0f && !isIsland(x, z)) {
        return riverBase(x) - 1.15f;
    }
    for (int i = 0; i < kLakeCount; ++i) {
        if (lakeRadialAt(x, z, kLakes[i]) < 1.2f) {
            return kLakes[i].base - 1.1f;
        }
    }
    return height(x, z);
}

QVector3D color(float x, float z) {
    const float h = height(x, z);
    const QVector3D n = normal(x, z);
    const float slope = 1.0f - n.y();

    // 三个尺度：大块色斑、中频草簇、高频颗粒。
    const float macro = fbm(x * 0.0085f + 11.0f, z * 0.0085f + 5.0f);
    const float mid = fbm(x * 0.055f + 3.0f, z * 0.055f + 8.0f);
    const float fine = fbm(x * 0.31f + 7.0f, z * 0.31f + 2.0f);

    // 草地：深绿到亮黄绿，保留足够对比度，避免整片发灰。
    QVector3D col(lerpf(0.150f, 0.300f, macro) + 0.055f * mid + 0.020f * fine,
                  lerpf(0.245f, 0.415f, macro) + 0.070f * mid + 0.025f * fine,
                  lerpf(0.070f, 0.150f, macro) + 0.030f * mid + 0.010f * fine);

    // 枯草与裸土斑块
    const float dry = smoothstep(0.60f, 0.84f, mid * 0.62f + macro * 0.48f);
    col += QVector3D(0.150f, 0.125f, 0.035f) * dry * 0.80f;

    // 林下阴翳
    const float shade = smoothstep(0.64f, 0.88f, fbm(x * 0.032f + 21.0f, z * 0.032f + 9.0f));
    col *= (1.0f - 0.22f * shade);

    // 坡面裸岩
    const float rock = smoothstep(0.09f, 0.32f, slope);
    col = QVector3D(lerpf(col.x(), 0.315f + 0.06f * fine, rock),
                    lerpf(col.y(), 0.305f + 0.06f * fine, rock),
                    lerpf(col.z(), 0.275f + 0.05f * fine, rock));

    // 农田：起垄
    for (int i = 0; i < kFieldCount; ++i) {
        const Field &f = kFields[i];
        const float tx = 1.0f - smoothstep(0.0f, 2.2f, std::fabs(x - f.x) - f.w * 0.5f);
        const float tz = 1.0f - smoothstep(0.0f, 2.2f, std::fabs(z - f.z) - f.d * 0.5f);
        const float w = tx * tz;
        if (w <= 0.0f) {
            continue;
        }
        const float rows = 0.5f + 0.5f * std::sin((x + z * 0.35f) * 1.9f);
        const QVector3D fc(lerpf(0.235f, 0.365f, rows), lerpf(0.170f, 0.290f, rows),
                           lerpf(0.085f, 0.160f, rows));
        col = QVector3D(lerpf(col.x(), fc.x(), w * 0.94f), lerpf(col.y(), fc.y(), w * 0.94f),
                        lerpf(col.z(), fc.z(), w * 0.94f));
    }

    // 村庄地面
    float villageW = 0.0f;
    for (int i = 0; i < kVillageCount; ++i) {
        const Village &v = kVillages[i];
        const float tx = 1.0f - smoothstep(0.0f, 4.0f, std::fabs(x - v.x) - v.w * 0.5f);
        const float tz = 1.0f - smoothstep(0.0f, 4.0f, std::fabs(z - v.z) - v.d * 0.5f);
        villageW = std::max(villageW, tx * tz);
    }
    if (villageW > 0.0f) {
        col = QVector3D(lerpf(col.x(), 0.400f, villageW * 0.85f),
                        lerpf(col.y(), 0.355f, villageW * 0.85f),
                        lerpf(col.z(), 0.265f, villageW * 0.85f));
    }

    // 道路：外深内浅，两侧各留一道土肩。
    const float rd = roadDistance(x, z);
    const float roadW = 1.0f - smoothstep(4.2f, 6.2f, rd);
    const float shoulder = 1.0f - smoothstep(6.2f, 9.0f, rd);
    if (shoulder > 0.0f) {
        const QVector3D shoulderCol(0.300f, 0.265f, 0.190f);
        col = QVector3D(lerpf(col.x(), shoulderCol.x(), shoulder * 0.55f),
                        lerpf(col.y(), shoulderCol.y(), shoulder * 0.55f),
                        lerpf(col.z(), shoulderCol.z(), shoulder * 0.55f));
    }
    if (roadW > 0.0f) {
        const float grain = 0.90f + 0.18f * fine;
        const float wheel = smoothstep(1.1f, 2.6f, rd) * (1.0f - smoothstep(2.6f, 3.6f, rd));
        const QVector3D rc(0.330f * grain - 0.05f * wheel, 0.285f * grain - 0.04f * wheel,
                           0.215f * grain - 0.03f * wheel);
        col = QVector3D(lerpf(col.x(), rc.x(), roadW), lerpf(col.y(), rc.y(), roadW),
                        lerpf(col.z(), rc.z(), roadW));
    }

    // 河滩沙地
    const float xr = qBound(kMinX, x, kMaxX);
    const float half = riverHalfAt(xr);
    const float dRiver = std::fabs(z - riverCenterZ(xr));
    const float shore = 1.0f - smoothstep(half + 1.0f, half + 11.0f, dRiver);
    const float lakeShore = 1.0f - smoothstep(0.90f, 1.16f, lakeRadial(x, z));
    const float sand = clampf(std::max(shore * 0.85f, lakeShore * 0.9f), 0.0f, 1.0f);
    if (sand > 0.0f) {
        col = QVector3D(lerpf(col.x(), 0.505f, sand), lerpf(col.y(), 0.455f, sand),
                        lerpf(col.z(), 0.330f, sand));
    }

    // 水下河床
    if (isWater(x, z)) {
        col = QVector3D(0.075f + 0.04f * fine, 0.105f + 0.04f * fine, 0.090f + 0.03f * fine);
    }

    // 高度带来的明暗（大致模拟环境光遮蔽）
    const float ao = clampf(0.78f + 0.22f * smoothstep(-2.5f, 7.0f, h), 0.0f, 1.0f);
    const float castShade = shadeAt(x, z);
    const float k = ao * (1.0f - 0.30f * castShade);
    // 指挥所配色：压低草地的饱和度与亮度，整体偏橄榄/灰绿。
    // 降低绿色通道，整体转橄榄灰，压低玩具感。
    return QVector3D(col.x() * k * 1.45f + 0.025f,
                     col.y() * k * 1.10f + 0.025f,
                     col.z() * k * 1.25f + 0.020f);
}

bool bridgeTop(float x, float z, float &top) {
    for (const Bridge &b : gBridges) {
        const float px = x - b.center.x(), pz = z - b.center.z();
        const float u = px * b.dirX + pz * b.dirZ;
        const float v = -px * b.dirZ + pz * b.dirX;
        if (std::fabs(u) <= b.halfLen && std::fabs(v) <= b.halfWidth) {
            top = b.top;
            return true;
        }
    }
    return false;
}

QVector3D ground(float x, float z) {
    float top = 0.0f;
    if (bridgeTop(x, z, top)) {
        return QVector3D(x, top, z);
    }
    float y = height(x, z);
    if (isWater(x, z)) {
        y = std::max(y, waterY(x, z));
    }
    return QVector3D(x, y, z);
}

const std::vector<Plant> &plants() { return gPlants; }
const std::vector<PropBox> &boxes() { return gBoxes; }
const std::vector<Mountain> &mountains() { return gMountains; }
const std::vector<Bridge> &bridges() { return gBridges; }

QVector<Rect> obstacleRects() {
    QVector<Rect> out;
    const float sx = (kMaxX - kMinX) / float(kDomainW);
    const float sz = (kMaxZ - kMinZ) / float(kDomainH);
    auto addWorldRect = [&out, sx, sz](float cx, float cz, float w, float d) {
        out.append(Rect{(cx - w * 0.5f - kMinX) / sx, (cz - d * 0.5f - kMinZ) / sz,
                        w / sx, d / sz});
    };

    for (const House &h : gHouses) {
        const float c = std::fabs(std::cos(h.yaw)), s = std::fabs(std::sin(h.yaw));
        addWorldRect(h.x, h.z, h.w * c + h.d * s, h.w * s + h.d * c);
    }

    auto nearBridge = [](float x, float z, float radius) {
        for (const Bridge &b : gBridges) {
            const float dx = x - b.center.x(), dz = z - b.center.z();
            if (dx * dx + dz * dz < radius * radius) {
                return true;
            }
        }
        return false;
    };

    // 主河：深水挡路，桥位留出与桥面同宽的缺口；河心洲两侧的水面单独封住
    auto addWaterBand = [&](float x, float cz, float depth) {
        if (depth < 3.0f || nearBridge(x, cz, 17.0f)) return;
        addWorldRect(x, cz, 11.0f, depth + 8.0f);
    };
    for (float x = kMinX + 4.0f; x <= kMaxX - 4.0f; x += 7.0f) {
        const float z = riverCenterZ(x);
        const float half = riverHalfAt(x);
        if (std::fabs(x) < kIslandR) {
            const float edge = std::sqrt(kIslandR * kIslandR - x * x);
            addWaterBand(x, z - (half + edge) * 0.5f, half - edge);
            addWaterBand(x, z + (half + edge) * 0.5f, half - edge);
        } else {
            addWaterBand(x, z, half * 2.0f);
        }
    }
    // 东南湖
    for (int li = 0; li < kLakeCount; ++li) {
        const LakeDef &l = kLakes[li];
        for (float x = l.x - l.rx; x <= l.x + l.rx; x += 9.0f) {
            for (float z = l.z - l.rz; z <= l.z + l.rz; z += 9.0f) {
                if (lakeRadialAt(x, z, l) < 0.82f) addWorldRect(x, z, 9.0f, 9.0f);
            }
        }
    }
    // 北/东与南/西两段山脊：近山山脚不可通行
    for (const Mountain &m : gMountains) {
        if (m.scale >= 62.0f) continue;
        if (m.pos.x() < kMinX + 8.0f || m.pos.x() > kMaxX - 8.0f ||
            m.pos.z() < kMinZ + 8.0f || m.pos.z() > kMaxZ - 8.0f) continue;
        const float r = m.scale * 0.62f;
        addWorldRect(m.pos.x(), m.pos.z(), r, r);
    }
    return out;
}

const std::vector<float> &waterVertices() { return gWaterVerts; }
const std::vector<unsigned int> &waterIndices() { return gWaterIdx; }

const std::vector<ForestArea> &forests() { return gForestAreas; }

void sampleMiniMap(int w, int h, unsigned char *rgb) {
    for (int j = 0; j < h; ++j) {
        const float z = kMinZ + (float(j) + 0.5f) / float(h) * (kMaxZ - kMinZ);
        for (int i = 0; i < w; ++i) {
            const float x = kMinX + (float(i) + 0.5f) / float(w) * (kMaxX - kMinX);
            QVector3D c;
            if (isWater(x, z)) {
                c = QVector3D(0.13f, 0.30f, 0.42f);
            } else {
                c = color(x, z);
                const float shade = clampf(0.62f + 0.38f * normal(x, z).y(), 0.0f, 1.0f);
                c *= shade;
            }
            const int o = (j * w + i) * 3;
            rgb[o + 0] = (unsigned char)clampf(c.x() * 255.0f, 0.0f, 255.0f);
            rgb[o + 1] = (unsigned char)clampf(c.y() * 255.0f, 0.0f, 255.0f);
            rgb[o + 2] = (unsigned char)clampf(c.z() * 255.0f, 0.0f, 255.0f);
        }
    }
}

void build() {
    if (gBuilt) {
        return;
    }
    gBuilt = true;
    ensureVillageBase();

    Rng rng;

    // 桥：中央河心洲南北两座短桥 + 西线桥 + 东线桥（桥轴垂直于河向）
    auto addRiverBridge = [&](float x, float halfLen) {
        const float z = riverCenterZ(x);
        const float slope = (riverCenterZ(x + 2.0f) - riverCenterZ(x - 2.0f)) / 4.0f;
        const float len = std::sqrt(1.0f + slope * slope);
        gBridges.push_back(makeBridge(x, z, -slope / len, 1.0f / len, halfLen, 9.5f));
    };
    addRiverBridge(-300.0f, 27.0f);   // 西线桥
    addRiverBridge(330.0f, 30.0f);    // 东线桥
    gBridges.push_back(makeBridge(0.0f, -65.0f, 0.0f, 1.0f, 20.0f, 9.5f));  // 河心洲北桥
    gBridges.push_back(makeBridge(0.0f, 65.0f, 0.0f, 1.0f, 20.0f, 9.5f));   // 河心洲南桥

    // 桥梁桥面与栏杆
    for (const Bridge &b : gBridges) {
        const float deckLen = b.halfLen * 2.0f;
        const float deckWide = b.halfWidth * 2.0f;
        gBoxes.push_back(PropBox{QVector3D(b.center.x(), b.top - 0.85f, b.center.z()),
                                 QVector3D(deckLen, 0.85f, deckWide), std::atan2(b.dirX, b.dirZ),
                                 QVector3D(0.44f, 0.36f, 0.25f)});
        for (int side = -1; side <= 1; side += 2) {
            const float ox = -b.dirZ * b.halfWidth * side;
            const float oz = b.dirX * b.halfWidth * side;
            gBoxes.push_back(PropBox{QVector3D(b.center.x() + ox, b.top - 0.15f, b.center.z() + oz),
                                     QVector3D(deckLen, 1.5f, 0.55f), std::atan2(b.dirX, b.dirZ),
                                     QVector3D(0.32f, 0.26f, 0.19f)});
        }
    }

    // 村庄：十字街，房屋退到街道两侧
    for (int vi = 0; vi < kVillageCount; ++vi) {
        const Village &v = kVillages[vi];
        const int modelSet[3] = {2, 5, 6};

        const int cols = int(v.w / 17.0f);
        for (int i = 0; i < cols; ++i) {
            const float x = v.x - v.w * 0.5f + 9.0f + float(i) * 17.0f;
            if (std::fabs(x - v.x) < 15.0f) {
                continue;
            }
            for (int side = -1; side <= 1; side += 2) {
                const float z = v.z + side * 14.0f;
                addHouse(x + rng.range(-1.2f, 1.2f), z, 10.0f + rng.range(0.0f, 3.0f),
                         7.5f + rng.range(0.0f, 2.0f), side > 0 ? kPi : 0.0f,
                         modelSet[int(rng.range(0.0f, 2.99f))], 0.9f + rng.range(0.0f, 0.2f));
                if (rng.next() < 0.55f) {
                    gPlants.push_back(Plant{7, QVector3D(x + 6.0f, height(x + 6.0f, z + 3.0f), z + 3.0f),
                                            rng.range(0.0f, 6.28f), 1.6f, 1.0f});
                    occupy(x + 6.0f, z + 3.0f, 1.4f);
                }
                if (rng.next() < 0.4f) {
                    gPlants.push_back(Plant{8, QVector3D(x - 6.0f, height(x - 6.0f, z - 3.0f), z - 3.0f),
                                            rng.range(0.0f, 6.28f), 1.4f, 1.0f});
                    occupy(x - 6.0f, z - 3.0f, 1.2f);
                }
            }
        }

        const int rows = int(v.d / 17.0f);
        for (int j = 0; j < rows; ++j) {
            const float z = v.z - v.d * 0.5f + 9.0f + float(j) * 17.0f;
            if (std::fabs(z - v.z) < 15.0f) {
                continue;
            }
            for (int side = -1; side <= 1; side += 2) {
                const float x = v.x + side * 15.0f;
                addHouse(x, z + rng.range(-1.2f, 1.2f), 9.0f + rng.range(0.0f, 2.5f),
                         7.5f + rng.range(0.0f, 2.0f), side > 0 ? -kPi * 0.5f : kPi * 0.5f,
                         modelSet[int(rng.range(0.0f, 2.99f))], 0.88f + rng.range(0.0f, 0.22f));
            }
        }

        // 村口栅栏
        for (int side = 0; side < 4; ++side) {
            const bool alongX = side < 2;
            const float fixed = alongX ? (v.z + (side == 0 ? -v.d * 0.5f : v.d * 0.5f))
                                       : (v.x + (side == 2 ? -v.w * 0.5f : v.w * 0.5f));
            const float from = alongX ? v.x - v.w * 0.5f : v.z - v.d * 0.5f;
            const float to = alongX ? v.x + v.w * 0.5f : v.z + v.d * 0.5f;
            for (float t = from; t <= to; t += 7.0f) {
                const float x = alongX ? t : fixed;
                const float z = alongX ? fixed : t;
                if (std::fabs(x - v.x) < 12.0f || std::fabs(z - v.z) < 12.0f) {
                    continue;
                }
                if (!spotFree(x, z, 1.0f)) {
                    continue;
                }
                gPlants.push_back(Plant{9, QVector3D(x, height(x, z), z), alongX ? 0.0f : kPi * 0.5f,
                                        6.0f, 1.0f});
                occupy(x, z, 2.4f);
            }
        }
    }

    // 树林：以若干林心做密度场，拒绝采样
    const std::vector<ForestArea> &forests = gForestAreas;
    const int forestCount = int(forests.size());

    // 树种：高处和北侧偏针叶，低处偏阔叶，偶尔插一棵枯树。
    auto treeModel = [&](float x, float z) {
        const float n = fbm(x * 0.017f + 41.0f, z * 0.017f + 17.0f);
        const float dead = fbm(x * 0.09f + 5.0f, z * 0.09f + 61.0f);
        if (dead > 0.78f) {
            return 11;
        }
        if (n > 0.55f + height(x, z) * 0.004f) {
            return 10;
        }
        return (n < 0.30f) ? 12 : 0;
    };

    auto forestMask = [&](float x, float z) {
        float m = 0.0f;
        for (int i = 0; i < forestCount; ++i) {
            const ForestArea &f = forests[i];
            const float dx = (x - f.x) / f.r, dz = (z - f.z) / f.r;
            m = std::max(m, 0.9f * std::exp(-(dx * dx + dz * dz) * 2.0f));
        }
        return m;
    };

    for (int i = 0; i < 42000 && int(gPlants.size()) < 6800; ++i) {
        const float x = rng.range(kMinX + 6.0f, kMaxX - 6.0f);
        const float z = rng.range(kMinZ + 6.0f, kMaxZ - 6.0f);
        const float m = forestMask(x, z);
        if (m < 0.12f || rng.next() > m * 0.9f) {
            continue;
        }
        if (!terrainUsable(x, z, 0.42f) || inVillageRect(x, z, 6.0f)) {
            continue;
        }
        const float size = rng.range(6.5f, 11.5f);
        if (!spotFree(x, z, size * 0.22f)) {
            continue;
        }
        gPlants.push_back(Plant{treeModel(x, z), QVector3D(x, height(x, z) - 0.25f, z),
                                rng.range(0.0f, 6.28f), size, 0.8f + rng.range(0.0f, 0.4f)});
        occupy(x, z, size * 0.22f);
    }

    // 零散乔木：让开阔地不至于空成一张绿纸
    for (int i = 0; i < 5200 && int(gPlants.size()) < 8400; ++i) {
        const float x = rng.range(kMinX + 8.0f, kMaxX - 8.0f);
        const float z = rng.range(kMinZ + 8.0f, kMaxZ - 8.0f);
        if (forestMask(x, z) > 0.30f || rng.next() > 0.30f) {
            continue;
        }
        if (!terrainUsable(x, z, 0.40f) || inVillageRect(x, z, 8.0f)) {
            continue;
        }
        if (std::fabs(x) < 90.0f && std::fabs(z) < 55.0f && rng.next() > 0.35f) {
            continue;  // 中央交战区保持稀疏
        }
        const float size = rng.range(4.6f, 8.4f);
        if (!spotFree(x, z, size * 0.24f)) {
            continue;
        }
        gPlants.push_back(Plant{treeModel(x, z), QVector3D(x, height(x, z) - 0.25f, z),
                                rng.range(0.0f, 6.28f), size, 0.75f + rng.range(0.0f, 0.4f)});
        occupy(x, z, size * 0.24f);
    }

    // 成簇的小树林：开阔地上几棵挤在一起，比均匀撒点更像自然生长的林子
    for (int c = 0; c < 260; ++c) {
        const float cx = rng.range(kMinX + 18.0f, kMaxX - 18.0f);
        const float cz = rng.range(kMinZ + 18.0f, kMaxZ - 18.0f);
        if (forestMask(cx, cz) > 0.32f || !terrainUsable(cx, cz, 0.46f) ||
            inVillageRect(cx, cz, 14.0f)) {
            continue;
        }
        if (std::fabs(cx) < 130.0f && std::fabs(cz) < 80.0f) {
            continue;   // 中央交战区留空
        }
        const int n = 3 + int(rng.range(0.0f, 4.99f));
        for (int k = 0; k < n; ++k) {
            const float ang = rng.range(0.0f, 6.28f);
            const float rad = rng.range(2.0f, 9.0f);
            const float x = cx + std::cos(ang) * rad;
            const float z = cz + std::sin(ang) * rad;
            if (x < kMinX + 6.0f || x > kMaxX - 6.0f || z < kMinZ + 6.0f ||
                z > kMaxZ - 6.0f) {
                continue;
            }
            if (!terrainUsable(x, z, 0.44f) || inVillageRect(x, z, 8.0f)) {
                continue;
            }
            const float size = rng.range(5.4f, 9.6f);
            if (!spotFree(x, z, size * 0.2f)) {
                continue;
            }
            gPlants.push_back(Plant{treeModel(x, z), QVector3D(x, height(x, z) - 0.25f, z),
                                    rng.range(0.0f, 6.28f), size,
                                    0.82f + rng.range(0.0f, 0.34f)});
            occupy(x, z, size * 0.2f);
        }
    }

    // 河岸芦苇与灌木
    for (int i = 0; i < 1400 && int(gPlants.size()) < 6000; ++i) {
        const float x = rng.range(kMinX + 8.0f, kMaxX - 8.0f);
        const float side = rng.next() < 0.5f ? -1.0f : 1.0f;
        const float half = riverHalfAt(x);
        const float z = riverCenterZ(x) + side * rng.range(half + 2.5f, half + 8.0f);
        if (z < kMinZ + 5.0f || z > kMaxZ - 5.0f) {
            continue;
        }
        const float size = rng.range(1.2f, 2.8f);
        gPlants.push_back(Plant{rng.next() < 0.35f ? 4 : 3,
                                QVector3D(x, height(x, z) - 0.1f, z), rng.range(0.0f, 6.28f), size,
                                0.8f + rng.range(0.0f, 0.4f)});
        occupy(x, z, size * 0.2f);
    }

    // 河岸行道树
    for (int i = 0; i < 640; ++i) {
        const float x = rng.range(kMinX + 8.0f, kMaxX - 8.0f);
        const float side = rng.next() < 0.5f ? -1.0f : 1.0f;
        const float half = riverHalfAt(x);
        const float z = riverCenterZ(x) + side * rng.range(half + 7.0f, half + 17.0f);
        if (z < kMinZ + 6.0f || z > kMaxZ - 6.0f || !terrainUsable(x, z, 0.42f)) {
            continue;
        }
        if (!spotFree(x, z, 2.0f)) {
            continue;
        }
        const float size = rng.range(6.0f, 10.0f);
        gPlants.push_back(Plant{treeModel(x, z), QVector3D(x, height(x, z) - 0.25f, z),
                                rng.range(0.0f, 6.28f), size, 0.75f + rng.range(0.0f, 0.35f)});
        occupy(x, z, size * 0.22f);
    }

    // 岩石
    for (int i = 0; i < 560; ++i) {
        const float x = rng.range(kMinX + 8.0f, kMaxX - 8.0f);
        const float z = rng.range(kMinZ + 8.0f, kMaxZ - 8.0f);
        const QVector3D n = normal(x, z);
        const float steep = 1.0f - n.y();
        if (steep < 0.06f && rng.next() > 0.25f) {
            continue;
        }
        if (!terrainUsable(x, z, 0.75f) || inVillageRect(x, z, 3.0f)) {
            continue;
        }
        const float size = rng.range(1.6f, 4.6f);
        if (!spotFree(x, z, size * 0.4f)) {
            continue;
        }
        gPlants.push_back(Plant{1, QVector3D(x, height(x, z) - 0.2f, z), rng.range(0.0f, 6.28f), size,
                                0.8f + rng.range(0.0f, 0.35f)});
        occupy(x, z, size * 0.4f);
    }

    // 灌木与草丛
    for (int i = 0; i < 25000 && int(gPlants.size()) < 12400; ++i) {
        const float x = rng.range(kMinX + 5.0f, kMaxX - 5.0f);
        const float z = rng.range(kMinZ + 5.0f, kMaxZ - 5.0f);
        if (!terrainUsable(x, z, 0.5f) || inVillageRect(x, z, 2.0f)) {
            continue;
        }
        const bool bush = rng.next() < 0.34f;
        const float size = bush ? rng.range(1.8f, 3.6f) : rng.range(0.9f, 2.1f);
        if (!spotFree(x, z, size * 0.3f)) {
            continue;
        }
        gPlants.push_back(Plant{bush ? 4 : 3, QVector3D(x, height(x, z) - 0.1f, z), rng.range(0.0f, 6.28f),
                                size, 0.8f + rng.range(0.0f, 0.4f)});
        occupy(x, z, size * 0.3f);
    }

    // 山脊：蓝方东北侧一段连续北/东弧，红方西南侧一段较低南/西弧；中间留出山口。
    auto addMountain = [&](float x, float z, float sc) {
        gMountains.push_back(Mountain{QVector3D(x, -4.0f, z), rng.range(0.0f, 6.28f), sc,
                                      int(rng.range(0.0f, 1.99f))});
    };
    // 北弧（东段高且厚，中间留一处隘口）
    for (float x = -150.0f; x <= 430.0f; x += 26.0f) {
        if (x > -58.0f && x < 8.0f) continue;
        addMountain(x + rng.range(-8.0f, 8.0f), -414.0f + rng.range(0.0f, 20.0f), rng.range(34.0f, 48.0f));
        addMountain(x + rng.range(-24.0f, 24.0f), -528.0f - rng.range(0.0f, 58.0f), rng.range(64.0f, 98.0f));
    }
    // 东弧（北段高，南端收低，让东南湖敞开）
    for (float z = -414.0f; z <= 70.0f; z += 26.0f) {
        const float t = clampf((z + 414.0f) / 484.0f, 0.0f, 1.0f);
        addMountain(414.0f + rng.range(0.0f, 20.0f), z + rng.range(-8.0f, 8.0f),
                    34.0f + 16.0f * (1.0f - t) + rng.range(0.0f, 4.0f));
        addMountain(528.0f + rng.range(0.0f, 58.0f), z + rng.range(-24.0f, 24.0f),
                    62.0f + 34.0f * (1.0f - t));
    }
    // 南弧（西段较低，留一处缺口给湖滨与南岸道路）
    for (float x = -430.0f; x <= 40.0f; x += 26.0f) {
        if (x > -58.0f && x < -8.0f) continue;
        addMountain(x + rng.range(-8.0f, 8.0f), 414.0f + rng.range(0.0f, 22.0f), rng.range(26.0f, 38.0f));
        addMountain(x + rng.range(-24.0f, 24.0f), 528.0f + rng.range(0.0f, 58.0f), rng.range(58.0f, 88.0f));
    }
    // 西弧（南段接南弧，北端收低，给西线桥外留出口）
    for (float z = 100.0f; z <= 414.0f; z += 26.0f) {
        addMountain(-414.0f - rng.range(0.0f, 20.0f), z + rng.range(-8.0f, 8.0f), rng.range(28.0f, 40.0f));
        addMountain(-528.0f - rng.range(0.0f, 58.0f), z + rng.range(-24.0f, 24.0f), rng.range(58.0f, 88.0f));
    }

    buildShade();
    buildWater();
}

}  // namespace terrain
