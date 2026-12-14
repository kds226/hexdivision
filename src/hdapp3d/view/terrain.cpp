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
    {-256.f, -152.f, 64.f, 22.f}, {-152.f, -170.f, 78.f, 27.f}, {-44.f, -162.f, 68.f, 21.f},
    {58.f, -172.f, 62.f, 17.f},   {160.f, -162.f, 74.f, 24.f},  {258.f, -150.f, 58.f, 18.f},
    {-264.f, 146.f, 62.f, 21.f},  {-150.f, 164.f, 72.f, 19.f},  {170.f, 156.f, 64.f, 22.f},
    {268.f, 118.f, 64.f, 26.f},   {6.f, 152.f, 52.f, 12.f},     {-252.f, 6.f, 46.f, 10.f},
    {252.f, 34.f, 44.f, 9.f},     {16.f, -74.f, 48.f, 4.5f},    {-86.f, 34.f, 44.f, 3.4f},
    {104.f, 32.f, 46.f, 3.8f},    {-160.f, -26.f, 40.f, 3.0f},
    // 南北两条新增山带（正方形地图多出来的 ±180~±300 区）
    {-238.f, -246.f, 62.f, 20.f}, {-96.f, -256.f, 76.f, 25.f},  {92.f, -250.f, 66.f, 22.f},
    {244.f, -240.f, 58.f, 17.f},  {-232.f, 250.f, 64.f, 19.f},  {86.f, 254.f, 70.f, 21.f},
    {238.f, 244.f, 56.f, 16.f},   {-80.f, 244.f, 46.f, 8.f},    {30.f, -196.f, 52.f, 9.f},
    {0.f, 196.f, 50.f, 8.f},
};
const int kHillCount = int(sizeof(kHills) / sizeof(kHills[0]));

struct Village {
    float x, z, w, d;
};

const Village kVillages[] = {
    {-192.f, -116.f, 74.f, 48.f},
    {172.f, -108.f, 66.f, 44.f},
    {52.f, 136.f, 78.f, 48.f},
    // 新增两座村子，让南北两条新区域也有建筑与障碍
    {-158.f, -238.f, 70.f, 44.f},
    {176.f, 236.f, 64.f, 42.f},
    // 三处矿场做成小型矿村：房屋围出矿场，但中心留空放矿场标记
    {0.f, 0.f, 46.f, 30.f},
    {240.f, -240.f, 46.f, 30.f},
    {-240.f, 240.f, 46.f, 30.f},
};
const int kVillageCount = int(sizeof(kVillages) / sizeof(kVillages[0]));

struct Field {
    float x, z, w, d;
};

const Field kFields[] = {
    {-118.f, 16.f, 40.f, 26.f},
    {146.f, 48.f, 38.f, 26.f},
    {-36.f, -122.f, 34.f, 22.f},
    {216.f, -36.f, 32.f, 26.f},
    {-74.f, 120.f, 36.f, 22.f},
    {222.f, 132.f, 30.f, 20.f},
    {-236.f, -196.f, 36.f, 24.f},
    {64.f, -206.f, 32.f, 22.f},
    {-52.f, 208.f, 34.f, 24.f},
    {228.f, 196.f, 30.f, 20.f},
};
const int kFieldCount = int(sizeof(kFields) / sizeof(kFields[0]));

// 道路：两条主干道 + 斜穿村庄的一条乡道。
float roadANearZ(float x) { return -104.f + 5.0f * std::sin(x * 0.017f); }
float roadBNearX(float z) { return 68.f + 0.05f * z + 5.0f * std::sin(z * 0.02f); }
const float kRoadCX0 = -205.f, kRoadCZ0 = -92.f, kRoadCX1 = 58.f, kRoadCZ1 = 136.f;

float pointSegmentDistance(float px, float pz, float ax, float az, float bx, float bz) {
    const float vx = bx - ax, vz = bz - az;
    const float wx = px - ax, wz = pz - az;
    const float len2 = vx * vx + vz * vz;
    const float t = len2 > 0.0f ? clampf((wx * vx + wz * vz) / len2, 0.0f, 1.0f) : 0.0f;
    const float dx = px - (ax + vx * t), dz = pz - (az + vz * t);
    return std::sqrt(dx * dx + dz * dz);
}

float roadCDistance(float x, float z) {
    return pointSegmentDistance(x, z, kRoadCX0, kRoadCZ0, kRoadCX1, kRoadCZ1);
}

float roadDistance(float x, float z) {
    const float a = std::fabs(z - roadANearZ(x));
    const float b = std::fabs(x - roadBNearX(z)) * 0.95f;
    float d = std::min(a, std::min(b, roadCDistance(x, z)));
    // 三条矿村支路，把矿场接回主路网
    d = std::min(d, pointSegmentDistance(x, z, 0.f, 0.f, 68.f, 6.f));
    d = std::min(d, pointSegmentDistance(x, z, 240.f, -240.f, 240.f, -104.f));
    d = std::min(d, pointSegmentDistance(x, z, -240.f, 240.f, -240.f, -104.f));
    return d;
}

// ---------- 水系 ----------

// 水系移到战场范围之外，战场内保持一整块陆地，不再被河湖切成三块。
float riverCenterZ(float x) { (void)x; return kMaxZ + 90.0f; }
float riverBase(float x) { (void)x; return -2.0f; }

float creekCenterZ(float x) { (void)x; return kMinZ - 90.0f; }
float creekBase(float x) { (void)x; return -2.0f; }

constexpr float kLakeX = kMaxX + 160.0f;
constexpr float kLakeZ = kMinZ - 140.0f;
constexpr float kLakeRX = 46.f;
constexpr float kLakeRZ = 29.f;
constexpr float kLakeBase = 0.2f;

constexpr float kRiverHalf = 9.0f;
constexpr float kCreekHalf = 5.0f;

float lakeRadial(float x, float z) {
    const float lx = (x - kLakeX) / kLakeRX;
    const float lz = (z - kLakeZ) / kLakeRZ;
    return std::sqrt(lx * lx + lz * lz);
}

// ---------- 外环浅湖/湿地 ----------
// 原版 600×600 地图不动，只在地图东北新增外环里铺一大片浅水。
// 用多个椭圆 + 噪声叠出不规则岸线；水很浅，单位可以涉水，不设障碍和桥。

struct WetBlob { float x, z, rx, rz; };
const WetBlob kWetBlobs[] = {
    {360.f, -286.f, 128.f, 105.f},
    {382.f, -302.f, 86.f, 82.f}, {322.f, -236.f, 72.f, 58.f},
    {420.f, -392.f, 66.f, 50.f}, {332.f, -382.f, 78.f, 52.f},
    {272.f, -312.f, 44.f, 52.f}, {400.f, -182.f, 62.f, 48.f},
    {444.f, -260.f, 40.f, 58.f},
};
const int kWetCount = int(sizeof(kWetBlobs) / sizeof(kWetBlobs[0]));

float shallowMask(float x, float z) {
    float m = 0.0f;
    for (int i = 0; i < kWetCount; ++i) {
        const WetBlob &b = kWetBlobs[i];
        const float dx = (x - b.x) / b.rx;
        const float dz = (z - b.z) / b.rz;
        m = std::max(m, std::exp(-(dx * dx + dz * dz) * 1.35f));
    }
    m += (fbm(x * 0.032f + 19.0f, z * 0.032f + 7.0f) - 0.5f) * 0.22f;
    m += (fbm(x * 0.11f + 3.0f, z * 0.11f + 11.0f) - 0.5f) * 0.07f;
    return m;
}

bool isShallowWater(float x, float z) {
    if (x < 230.0f || x > 450.0f || z < -450.0f || z > -90.0f) return false;
    return shallowMask(x, z) > 0.55f;
}

float shallowWaterY() { return -0.16f; }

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

    // 主河道：先压平谷地，再下切河床
    {
        const float d = std::fabs(z - riverCenterZ(x));
        const float corridor = 1.0f - smoothstep(14.0f, 48.0f, d);
        h = lerpf(h, riverBase(x), corridor * 0.93f);
        const float channel = 1.0f - smoothstep(8.0f, 15.0f, d);
        h -= channel * 3.0f;
    }

    // 支流
    {
        const float d = std::fabs(z - creekCenterZ(x));
        const float corridor = 1.0f - smoothstep(9.0f, 34.0f, d);
        h = lerpf(h, creekBase(x), corridor * 0.88f);
        const float channel = 1.0f - smoothstep(4.5f, 10.0f, d);
        h -= channel * 2.3f;
    }

    // 湖
    {
        const float r = lakeRadial(x, z);
        const float corridor = 1.0f - smoothstep(0.86f, 1.22f, r);
        h = lerpf(h, kLakeBase, corridor * 0.92f);
        const float depth = 1.0f - smoothstep(0.58f, 1.02f, r);
        h -= depth * 2.7f;
    }

    // 外环浅湖：只压出很浅的盆底，水面只到脚踝
    {
        const float wet = smoothstep(0.34f, 0.78f, shallowMask(x, z));
        h = lerpf(h, -0.52f, wet * 0.92f);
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
    const float dRiver = std::fabs(z - riverCenterZ(x));
    const float dCreek = std::fabs(z - creekCenterZ(x));
    if (dRiver < kRiverHalf + 5.0f || dCreek < kCreekHalf + 4.0f) {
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

    // 主河
    {
        std::vector<QVector3D> left, right;
        for (float x = kMinX - 12.0f; x <= kMaxX + 12.0f; x += 4.0f) {
            const float z = riverCenterZ(x);
            const float y = riverBase(x) - 1.15f;
            left.push_back(QVector3D(x, y, z - kRiverHalf + 0.6f));
            right.push_back(QVector3D(x, y, z + kRiverHalf - 0.6f));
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

    // 支流
    {
        std::vector<QVector3D> left, right;
        for (float x = kLakeX; x <= kMaxX + 12.0f; x += 4.0f) {
            const float z = creekCenterZ(x);
            const float y = creekBase(x) - 0.95f;
            left.push_back(QVector3D(x, y, z - kCreekHalf + 0.4f));
            right.push_back(QVector3D(x, y, z + kCreekHalf - 0.4f));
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

    // 湖：同心圆盘
    {
        const int seg = 40;
        const int rings = 4;
        std::vector<QVector3D> pts;
        const float y = kLakeBase - 1.1f;
        for (int r = 0; r <= rings; ++r) {
            const float k = float(r) / rings;
            for (int i = 0; i < seg; ++i) {
                const float a = float(i) / seg * 2.0f * kPi;
                pts.push_back(QVector3D(kLakeX + std::cos(a) * kLakeRX * k * 0.98f, y,
                                        kLakeZ + std::sin(a) * kLakeRZ * k * 0.98f));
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

    // 外环浅湖：共享顶点的网格水面，避免逐格拼接产生接缝
    {
        const float step = 3.0f;
        const float x0 = 230.0f, x1 = 450.0f;
        const float z0 = -450.0f, z1 = -90.0f;
        const int nx = int((x1 - x0) / step) + 1;
        const int nz = int((z1 - z0) / step) + 1;
        const unsigned int base = static_cast<unsigned int>(gWaterVerts.size() / 6);
        const float y = shallowWaterY();
        for (int iz = 0; iz < nz; ++iz) {
            for (int ix = 0; ix < nx; ++ix) {
                gWaterVerts.push_back(x0 + ix * step);
                gWaterVerts.push_back(y);
                gWaterVerts.push_back(z0 + iz * step);
                gWaterVerts.push_back(0.0f);
                gWaterVerts.push_back(1.0f);
                gWaterVerts.push_back(0.0f);
            }
        }
        for (int iz = 0; iz + 1 < nz; ++iz) {
            for (int ix = 0; ix + 1 < nx; ++ix) {
                const float cx = x0 + (ix + 0.5f) * step;
                const float cz = z0 + (iz + 0.5f) * step;
                if (!isShallowWater(cx, cz)) continue;
                const unsigned int a = base + iz * nx + ix;
                const unsigned int b = a + 1;
                const unsigned int c = a + nx;
                const unsigned int d = c + 1;
                gWaterIdx.insert(gWaterIdx.end(), {a, c, b, b, c, d});
            }
        }
    }

}

}  // namespace

// ---------- 对外接口 ----------

float riverZ(float x) { return riverCenterZ(x); }
float creekZ(float x) { return creekCenterZ(x); }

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
    if (std::fabs(z - riverCenterZ(x)) < kRiverHalf) {
        return true;
    }
    if (std::fabs(z - creekCenterZ(x)) < kCreekHalf) {
        return true;
    }
    if (lakeRadial(x, z) < 0.98f) {
        return true;
    }
    return isShallowWater(x, z);
}

float waterY(float x, float z) {
    if (std::fabs(z - riverCenterZ(x)) < kRiverHalf + 2.0f) {
        return riverBase(x) - 1.15f;
    }
    if (std::fabs(z - creekCenterZ(x)) < kCreekHalf + 2.0f) {
        return creekBase(x) - 0.95f;
    }
    if (lakeRadial(x, z) < 1.2f) {
        return kLakeBase - 1.1f;
    }
    if (isShallowWater(x, z)) {
        return shallowWaterY();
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
    const float roadW = 1.0f - smoothstep(3.4f, 5.0f, rd);
    const float shoulder = 1.0f - smoothstep(5.0f, 7.4f, rd);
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
    const float dRiver = std::fabs(z - riverCenterZ(x));
    const float dCreek = std::fabs(z - creekCenterZ(x));
    const float shore = std::max(1.0f - smoothstep(kRiverHalf + 2.0f, kRiverHalf + 10.0f, dRiver),
                                 1.0f - smoothstep(kCreekHalf + 1.0f, kCreekHalf + 7.0f, dCreek));
    const float lakeShore = 1.0f - smoothstep(0.90f, 1.16f, lakeRadial(x, z));
    const float sand = clampf(std::max(shore * 0.8f, lakeShore * 0.9f), 0.0f, 1.0f);
    if (sand > 0.0f) {
        col = QVector3D(lerpf(col.x(), 0.505f, sand), lerpf(col.y(), 0.455f, sand),
                        lerpf(col.z(), 0.330f, sand));
    }

    // 外环浅湖：沙洲、浅水、泥滩
    {
        const float m = shallowMask(x, z);
        const float wet = smoothstep(0.30f, 0.62f, m);
        if (wet > 0.0f) {
            const float n = fbm(x * 0.07f + 41.0f, z * 0.07f + 13.0f);
            const QVector3D mud(0.30f + 0.04f * n, 0.27f + 0.04f * n, 0.17f + 0.03f * n);
            const QVector3D shallow(0.10f + 0.03f * n, 0.22f + 0.04f * n, 0.21f + 0.03f * n);
            const QVector3D target = (m > 0.55f) ? shallow : mud;
            col = QVector3D(lerpf(col.x(), target.x(), wet * 0.9f),
                            lerpf(col.y(), target.y(), wet * 0.9f),
                            lerpf(col.z(), target.z(), wet * 0.9f));
        }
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
    auto addWorldRect = [&out](float cx, float cz, float w, float d) {
        const float sx = 600.0f / float(kDomainW);
        const float sz = 600.0f / float(kDomainH);
        out.append(Rect{(cx - w * 0.5f + 300.0f) / sx, (cz - d * 0.5f + 300.0f) / sz,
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

    for (float x = kMinX; x <= kMaxX; x += 8.0f) {
        const float z = riverCenterZ(x);
        if (nearBridge(x, z, 30.0f)) {
            continue;
        }
        addWorldRect(x, z, 20.0f, 26.0f);
    }
    for (float x = kLakeX; x <= kMaxX; x += 8.0f) {
        const float z = creekCenterZ(x);
        if (nearBridge(x, z, 24.0f)) {
            continue;
        }
        addWorldRect(x, z, 14.0f, 16.0f);
    }
    for (float x = kLakeX - kLakeRX; x <= kLakeX + kLakeRX; x += 9.0f) {
        for (float z = kLakeZ - kLakeRZ; z <= kLakeZ + kLakeRZ; z += 9.0f) {
            if (lakeRadial(x, z) < 0.82f) {
                addWorldRect(x, z, 9.0f, 9.0f);
            }
        }
    }
    return out;
}

const std::vector<float> &waterVertices() { return gWaterVerts; }
const std::vector<unsigned int> &waterIndices() { return gWaterIdx; }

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

    // 桥：沿道路找过河点
    {
        float z = -4.0f;
        float x = 68.0f;
        for (int i = 0; i < 10; ++i) {
            x = roadBNearX(z);
            z = riverCenterZ(x);
        }
        const float dx = 0.05f + 5.0f * 0.02f * std::cos(z * 0.02f);
        const float len = std::sqrt(dx * dx + 1.0f);
        gBridges.push_back(makeBridge(x, z, dx / len, 1.0f / len, 21.0f, 7.2f));
    }
    {
        float bestX = 0.0f;
        float bestD = 1e9f;
        for (float x = -70.0f; x <= 40.0f; x += 1.0f) {
            const float rz = kRoadCZ0 + (x - kRoadCX0) * (kRoadCZ1 - kRoadCZ0) / (kRoadCX1 - kRoadCX0);
            const float d = std::fabs(rz - creekCenterZ(x));
            if (d < bestD) {
                bestD = d;
                bestX = x;
            }
        }
        const float rz = kRoadCZ0 + (bestX - kRoadCX0) * (kRoadCZ1 - kRoadCZ0) / (kRoadCX1 - kRoadCX0);
        const float dx = kRoadCX1 - kRoadCX0, dz = kRoadCZ1 - kRoadCZ0;
        const float len = std::sqrt(dx * dx + dz * dz);
        gBridges.push_back(makeBridge(bestX, rz, dx / len, dz / len, 17.0f, 6.0f));
    }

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

    // 矿场做成小矿村：房屋、栅栏围在矿场外圈，留出进矿道路
    {
        const struct { float x, z; int openDir; } hamlets[] = {
            {0.f, 0.f, 0},       // 东侧是主路支线
            {240.f, -240.f, 1},  // 南侧接主路
            {-240.f, 240.f, 2},  // 北侧接主路
        };
        for (const auto &h : hamlets) {
            for (int k = 0; k < 6; ++k) {
                const float a = kPi * 2.0f * k / 6.0f + 0.25f;
                const float cx = std::cos(a), cz = std::sin(a);
                // 对应方向留出道路入口
                if ((h.openDir == 0 && cx > 0.55f) ||
                    (h.openDir == 1 && cz > 0.55f) ||
                    (h.openDir == 2 && cz < -0.55f)) {
                    continue;
                }
                const float r = 52.0f + rng.range(-5.0f, 10.0f);
                const float x = h.x + cx * r;
                const float z = h.z + cz * r;
                if (isWater(x, z)) continue;
                const float yaw = std::atan2(h.x - x, h.z - z);
                addHouse(x, z, rng.range(10.0f, 14.0f), rng.range(7.5f, 10.0f), yaw,
                         (k % 2 == 0) ? 2 : 5, 0.9f + rng.range(0.0f, 0.15f));
            }
            // 矿场主仓/工棚：放在背水、背离路口的一侧，让矿场看起来是矿村
            {
                const struct { float x, z; } sheds[] = {
                    {h.x - 48.f, h.z - 34.f}, {h.x - 42.f, h.z + 34.f},
                    {h.x + 44.f, h.z + 10.f},
                };
                for (const auto &sh : sheds) {
                    const float x = sh.x + rng.range(-4.0f, 4.0f);
                    const float z = sh.z + rng.range(-4.0f, 4.0f);
                    if (isWater(x, z)) continue;
                    addHouse(x, z, rng.range(17.0f, 22.0f), rng.range(11.0f, 14.0f),
                             rng.range(-0.35f, 0.35f), (rng.next() < 0.5f) ? 2 : 5,
                             0.88f + rng.range(0.0f, 0.15f));
                }
            }
            // 矿场围栏，和房子一起把这里读成"矿村"
            for (int k = 0; k < 14; ++k) {
                const float a = kPi * 2.0f * k / 14.0f;
                const float cx = std::cos(a), cz = std::sin(a);
                if ((h.openDir == 0 && cx > 0.65f) ||
                    (h.openDir == 1 && cz > 0.65f) ||
                    (h.openDir == 2 && cz < -0.65f)) {
                    continue;
                }
                const float x = h.x + cx * 52.0f;
                const float z = h.z + cz * 48.0f;
                if (isWater(x, z) || !spotFree(x, z, 1.2f)) continue;
                gPlants.push_back(Plant{9, QVector3D(x, height(x, z), z), a, 5.5f, 1.0f});
                occupy(x, z, 2.0f);
            }
        }
    }

    // 树林：以若干林心做密度场，拒绝采样
    struct Forest {
        float x, z, r, strength;
    };
    const Forest forests[] = {
        {-246.f, -62.f, 54.f, 0.95f}, {-72.f, -148.f, 60.f, 0.85f}, {132.f, -78.f, 48.f, 0.75f},
        {238.f, 106.f, 54.f, 0.85f},  {-124.f, 104.f, 44.f, 0.7f},  {204.f, 12.f, 38.f, 0.5f},
        {-238.f, 74.f, 38.f, 0.6f},   {22.f, -66.f, 30.f, 0.34f},   {92.f, 74.f, 32.f, 0.3f},
        {-52.f, 46.f, 26.f, 0.26f},
        // 南北两条新区域：让角上的出生地不全是空草地
        {-232.f, -210.f, 52.f, 0.9f}, {-60.f, -246.f, 62.f, 0.8f},  {150.f, -214.f, 46.f, 0.7f},
        {-196.f, 214.f, 56.f, 0.85f}, {40.f, 250.f, 58.f, 0.75f},    {232.f, 206.f, 44.f, 0.65f},
        // 外环林带：补足扩建区纵深，湖岸只留疏林
        {-392.f, -74.f, 46.f, 0.85f}, {-372.f, 126.f, 50.f, 0.80f},
        {-330.f, 286.f, 42.f, 0.75f}, {-258.f, -342.f, 46.f, 0.80f},
        {-126.f, 392.f, 50.f, 0.75f}, {36.f, 406.f, 46.f, 0.70f},
        {176.f, 404.f, 40.f, 0.65f}, {326.f, 366.f, 34.f, 0.60f},
    };
    const int forestCount = int(sizeof(forests) / sizeof(forests[0]));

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
            const Forest &f = forests[i];
            const float dx = (x - f.x) / f.r, dz = (z - f.z) / f.r;
            m = std::max(m, f.strength * std::exp(-(dx * dx + dz * dz) * 2.0f));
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
        const float z = riverCenterZ(x) + side * rng.range(kRiverHalf + 2.5f, kRiverHalf + 8.0f);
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
        const float z = riverCenterZ(x) + side * rng.range(kRiverHalf + 7.0f, kRiverHalf + 17.0f);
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

    // 外环浅湖的芦苇、浮草、少量枯树：水面大而浅，植被稀疏，不做成"湖边一圈树"
    for (int i = 0; i < 2600 && int(gPlants.size()) < 14000; ++i) {
        const float x = rng.range(230.0f, 450.0f);
        const float z = rng.range(-450.0f, -90.0f);
        const float m = shallowMask(x, z);
        if (m < 0.30f) continue;
        if (m > 0.55f) {
            if (rng.next() > 0.42f) continue;
            const float size = rng.range(1.0f, 2.4f);
            gPlants.push_back(Plant{rng.next() < 0.6f ? 3 : 4,
                                    QVector3D(x, height(x, z) + 0.02f, z),
                                    rng.range(0.0f, 6.28f), size, 0.8f + rng.range(0.0f, 0.3f)});
        } else {
            if (rng.next() > 0.35f) continue;
            const float size = rng.range(2.2f, 4.8f);
            gPlants.push_back(Plant{11, QVector3D(x, height(x, z), z),
                                    rng.range(0.0f, 6.28f), size, 0.75f + rng.range(0.0f, 0.3f)});
        }
    }

    // 远山：边界环。两圈——近坡矮而密，远峰高而疏，中间留一段荒地，
    // 从地图里看出去才有纵深，而不是一堵贴着边界的纸山。
    for (float x = -320.0f; x <= 320.0f; x += 24.0f) {
        for (int side = -1; side <= 1; side += 2) {
            const float z1 = side * (502.0f + rng.range(0.0f, 46.0f));
            gMountains.push_back(Mountain{QVector3D(x + rng.range(-11.0f, 11.0f), -4.0f, z1),
                                          rng.range(0.0f, 6.28f), rng.range(28.0f, 46.0f),
                                          int(rng.range(0.0f, 1.99f))});
            const float z2 = side * (620.0f + rng.range(0.0f, 90.0f));
            gMountains.push_back(Mountain{QVector3D(x + rng.range(-26.0f, 26.0f), -4.0f, z2),
                                          rng.range(0.0f, 6.28f), rng.range(62.0f, 104.0f),
                                          int(rng.range(0.0f, 1.99f))});
        }
    }
    for (float z = -320.0f; z <= 320.0f; z += 26.0f) {
        for (int side = -1; side <= 1; side += 2) {
            const float x1 = side * (502.0f + rng.range(0.0f, 46.0f));
            gMountains.push_back(Mountain{QVector3D(x1, -4.0f, z + rng.range(-11.0f, 11.0f)),
                                          rng.range(0.0f, 6.28f), rng.range(28.0f, 46.0f),
                                          int(rng.range(0.0f, 1.99f))});
            const float x2 = side * (620.0f + rng.range(0.0f, 90.0f));
            gMountains.push_back(Mountain{QVector3D(x2, -4.0f, z + rng.range(-26.0f, 26.0f)),
                                          rng.range(0.0f, 6.28f), rng.range(62.0f, 104.0f),
                                          int(rng.range(0.0f, 1.99f))});
        }
    }

    buildShade();
    buildWater();
}

}  // namespace terrain
