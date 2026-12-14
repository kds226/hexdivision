#pragma once

// 战场地形与静态布景。
//
// 世界坐标：x ∈ [-450, 450]，z ∈ [-450, 450]，y 向上，1 单位约合 0.5 m。
// 推演坐标（domain）：x ∈ [0, 3000]，y ∈ [0, 3000]，两套坐标由 worldX/domainX 互转。
// 大地图：红方在西北角、蓝方在东南角；北侧支流与南侧主河围出中央河谷，
// 三处矿场落在西南—东北对角线上（红蓝到家矿与中央矿路程对称），
// 东北、西南两角为山地与湖，西北/东南为双方基地。
//
// 本模块只做纯数据：高度场、颜色、水面、桥面、植被与建筑落点、障碍矩形。
// 所有函数首次调用 build() 之后都是只读的，渲染层可以随意采样。

#include <QVector3D>
#include <QVector>

#include <vector>

#include "domain/geometry.h"

namespace terrain {

constexpr float kMinX = -450.0f;
constexpr float kMaxX = 450.0f;
constexpr float kMinZ = -450.0f;
constexpr float kMaxZ = 450.0f;

constexpr double kDomainW = 3000.0;
constexpr double kDomainH = 3000.0;

// 部署网格：50 × 50 格，格边长 18 个世界单位（= 60 个推演单位）。
constexpr int kCells = 50;
constexpr float kCellSize = (kMaxX - kMinX) / float(kCells);

inline float worldX(double domainX) { return float(domainX * 0.3 - 450.0); }
inline float worldZ(double domainY) { return float(domainY * 0.3 - 450.0); }
inline double domainX(double worldXValue) { return (double(worldXValue) + 450.0) / 0.3; }
inline double domainZ(double worldZValue) { return (double(worldZValue) + 450.0) / 0.3; }

// 布景实例。model 是渲染层的模型下标。
struct Plant {
    int model = 0;
    QVector3D pos;
    float yaw = 0.0f;
    float scale = 1.0f;
    float tint = 1.0f;  // 0..1，颜色明度扰动
};

// 立方体物件：桥面、栏杆、围墙。
struct PropBox {
    QVector3D pos;    // 底面中心
    QVector3D size;
    float yaw = 0.0f;
    QVector3D color;
};

// 远景山体。
struct Mountain {
    QVector3D pos;
    float yaw = 0.0f;
    float scale = 1.0f;
    int model = 0;  // 0 大山，1 小山
};

// 桥面。
struct Bridge {
    QVector3D center;
    float dirX = 0.0f, dirZ = 1.0f;  // 桥面纵轴
    float halfLen = 0.0f;
    float halfWidth = 0.0f;
    float top = 0.0f;
};

// 生成布景。幂等，可重复调用。
void build();

// 地形高度（不含桥面）。
float height(float x, float z);

// 地表法线，已归一化。
QVector3D normal(float x, float z);

// 地表反照率，含草地、道路、农田、沙滩与水下河床。
QVector3D color(float x, float z);

// 是否位于水面范围内。
bool isWater(float x, float z);

// 该点的水面高度；不在水面范围内时返回地形高度。
float waterY(float x, float z);

// 该点是否位于桥面范围内；是则写入桥面顶高度。
bool bridgeTop(float x, float z, float &top);

// 行走面高度：桥面优先，其次地形。
QVector3D ground(float x, float z);

// 河道中心线。
float riverZ(float x);
float creekZ(float x);

const std::vector<Plant> &plants();
const std::vector<PropBox> &boxes();
const std::vector<Mountain> &mountains();
const std::vector<Bridge> &bridges();

// 障碍矩形（推演坐标），供 Battlefield 使用。
QVector<Rect> obstacleRects();

// 森林圆心（世界坐标），供密林隐蔽与场景树冠使用。
struct ForestArea { float x, z, r; };
const std::vector<ForestArea> &forests();

// 水面网格：每顶点 6 个 float（位置 + 法线）。
const std::vector<float> &waterVertices();
const std::vector<unsigned int> &waterIndices();

// 大范围地表采样，用于小地图底图。返回值 0..255 RGB。
void sampleMiniMap(int w, int h, unsigned char *rgb);

}  // namespace terrain
