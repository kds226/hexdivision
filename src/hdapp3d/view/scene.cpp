#include "view/scene.h"
#include "view/terrain.h"

#include "core/assets.h"
#include "domain/battlefield.h"

#include <QColor>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QKeyEvent>
#include <QLineF>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QPainter>
#include <QVector2D>
#include <QVector4D>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace {

// ================= 模型 =================

// 顶点格式：位置 3 + 法线 3 + 颜色 3。
constexpr int kVertexFloats = 9;

struct MeshData {
    std::vector<float> verts;
    std::vector<unsigned int> indices;
    QOpenGLVertexArrayObject vao;
    QOpenGLBuffer vbo{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer ibo{QOpenGLBuffer::IndexBuffer};
    QOpenGLBuffer inst{QOpenGLBuffer::VertexBuffer};
    int vertexCount = 0;
    int indexCount = 0;
    int instBytes = 0;
    bool ready = false;
};

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

Vec3 cross3(const Vec3 &a, const Vec3 &b) {
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

float len3(const Vec3 &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// 解析 OBJ。顶点色按 v x y z r g b 读取；没有法线时按面累加计算。
bool loadObj(const QString &path, MeshData &out) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray data = file.readAll();
    if (data.isEmpty()) {
        return false;
    }

    std::vector<Vec3> pos;
    std::vector<Vec3> nrm;
    std::vector<Vec3> col;
    pos.reserve(20000);
    nrm.reserve(20000);
    col.reserve(20000);

    struct FaceVert {
        int p = -1, n = -1;
    };
    std::vector<std::array<FaceVert, 3>> faces;
    faces.reserve(30000);

    const char *base = data.constData();
    const int size = data.size();
    int at = 0;
    char line[512];

    while (at < size) {
        int eol = at;
        while (eol < size && base[eol] != '\n') {
            ++eol;
        }
        int len = eol - at;
        if (len > 1 && len < int(sizeof(line)) - 1) {
            std::memcpy(line, base + at, size_t(len));
            line[len] = '\0';
            if (line[0] == 'v' && line[1] == ' ') {
                double x = 0, y = 0, z = 0, r = 0.8, g = 0.8, b = 0.8;
                const int got = std::sscanf(line + 2, "%lf %lf %lf %lf %lf %lf", &x, &y, &z, &r, &g, &b);
                pos.push_back(Vec3{float(x), float(y), float(z)});
                if (got >= 6) {
                    col.push_back(Vec3{float(r), float(g), float(b)});
                } else {
                    col.push_back(Vec3{0.78f, 0.78f, 0.78f});
                }
            } else if (line[0] == 'v' && line[1] == 'n' && line[2] == ' ') {
                double x = 0, y = 0, z = 0;
                std::sscanf(line + 3, "%lf %lf %lf", &x, &y, &z);
                nrm.push_back(Vec3{float(x), float(y), float(z)});
            } else if (line[0] == 'f' && line[1] == ' ') {
                std::vector<FaceVert> poly;
                char *p = line + 2;
                while (*p != '\0') {
                    while (*p == ' ' || *p == '\t') {
                        ++p;
                    }
                    if (*p == '\0' || *p == '\r') {
                        break;
                    }
                    char *end = nullptr;
                    const long vi = std::strtol(p, &end, 10);
                    if (end == p) {
                        break;
                    }
                    FaceVert fv;
                    fv.p = int(vi) - 1;
                    p = end;
                    if (*p == '/') {
                        ++p;
                        if (*p != '/') {
                            const long ti = std::strtol(p, &end, 10);
                            Q_UNUSED(ti)
                            p = end;
                        }
                        if (*p == '/') {
                            ++p;
                            const long ni = std::strtol(p, &end, 10);
                            fv.n = int(ni) - 1;
                            p = end;
                        }
                    }
                    poly.push_back(fv);
                }
                for (size_t i = 1; i + 1 < poly.size(); ++i) {
                    faces.push_back({poly[0], poly[i], poly[i + 1]});
                }
            }
        }
        at = eol + 1;
    }

    if (pos.empty() || faces.empty()) {
        return false;
    }

    // 缺法线时按面累加
    if (nrm.empty()) {
        nrm.assign(pos.size(), Vec3{0.0f, 0.0f, 0.0f});
        for (const auto &f : faces) {
            const Vec3 &a = pos[size_t(f[0].p)];
            const Vec3 &b = pos[size_t(f[1].p)];
            const Vec3 &c = pos[size_t(f[2].p)];
            const Vec3 n = cross3(Vec3{b.x - a.x, b.y - a.y, b.z - a.z},
                                  Vec3{c.x - a.x, c.y - a.y, c.z - a.z});
            for (int k = 0; k < 3; ++k) {
                Vec3 &acc = nrm[size_t(f[k].p)];
                acc.x += n.x;
                acc.y += n.y;
                acc.z += n.z;
            }
        }
        for (Vec3 &n : nrm) {
            const float l = len3(n);
            if (l > 1e-6f) {
                n.x /= l;
                n.y /= l;
                n.z /= l;
            } else {
                n = Vec3{0.0f, 1.0f, 0.0f};
            }
        }
    }

    // 归一化：最大边长 = 1，XZ 居中，底面贴 y = 0
    Vec3 mn{1e9f, 1e9f, 1e9f}, mx{-1e9f, -1e9f, -1e9f};
    for (const Vec3 &p : pos) {
        mn.x = std::min(mn.x, p.x);
        mn.y = std::min(mn.y, p.y);
        mn.z = std::min(mn.z, p.z);
        mx.x = std::max(mx.x, p.x);
        mx.y = std::max(mx.y, p.y);
        mx.z = std::max(mx.z, p.z);
    }
    const float maxDim = std::max(0.001f, std::max(mx.x - mn.x, std::max(mx.y - mn.y, mx.z - mn.z)));
    const float k = 1.0f / maxDim;
    const float cx = (mn.x + mx.x) * 0.5f;
    const float cz = (mn.z + mx.z) * 0.5f;

    out.verts.clear();
    out.verts.reserve(faces.size() * 3 * kVertexFloats);
    for (const auto &f : faces) {
        for (int k2 = 0; k2 < 3; ++k2) {
            const FaceVert &fv = f[k2];
            if (fv.p < 0 || fv.p >= int(pos.size())) {
                continue;
            }
            const Vec3 &p = pos[size_t(fv.p)];
            Vec3 n = (fv.n >= 0 && fv.n < int(nrm.size())) ? nrm[size_t(fv.n)] : Vec3{0.0f, 1.0f, 0.0f};
            const Vec3 &c = col[size_t(fv.p)];
            out.verts.push_back((p.x - cx) * k);
            out.verts.push_back((p.y - mn.y) * k);
            out.verts.push_back((p.z - cz) * k);
            out.verts.push_back(n.x);
            out.verts.push_back(n.y);
            out.verts.push_back(n.z);
            out.verts.push_back(c.x);
            out.verts.push_back(c.y);
            out.verts.push_back(c.z);
        }
    }
    out.vertexCount = int(out.verts.size() / kVertexFloats);
    return out.vertexCount > 0;
}

// 道具模型槽：0 阔叶树、1 石、2/5/6 房、3 草、4 灌木、7 桶、8 箱、9 栅栏、
// 10 针叶树、11 枯树、12 阔叶树变体。地面植被和树全用程序化件。
constexpr int kPropModelCount = 13;

// ================= 程序化载具 =================
//
// 原来的载具是网上找的碎面 OBJ：几百个互不相连的小面片，炮塔和车体焊死在一块，
// 转向时整辆车像块钢板原地平移。这里改成代码里手搭的低模——车体、炮塔是两个独立
// 网格，炮塔能单独转向，开火时沿炮管后坐。
//
// 建模空间与 loadObj 保持一致：车头朝 +X、Y 向上、Z 左右，按米搭，最后统一归一化
// （最长边 = 1，XZ 居中，底面贴 y = 0）。

constexpr float kPiF = 3.14159265f;

struct VBuild {
    std::vector<float> v;
    std::vector<unsigned int> idx;

    void vert(const QVector3D &p, const QVector3D &n, const QVector3D &c) {
        v.push_back(p.x());
        v.push_back(p.y());
        v.push_back(p.z());
        v.push_back(n.x());
        v.push_back(n.y());
        v.push_back(n.z());
        v.push_back(c.x());
        v.push_back(c.y());
        v.push_back(c.z());
    }
    void tri(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &col) {
        QVector3D n = QVector3D::crossProduct(b - a, c - a);
        if (n.lengthSquared() < 1e-9f) {
            return;
        }
        n.normalize();
        const unsigned int base = static_cast<unsigned int>(v.size() / kVertexFloats);
        vert(a, n, col);
        vert(b, n, col);
        vert(c, n, col);
        idx.push_back(base);
        idx.push_back(base + 1);
        idx.push_back(base + 2);
    }
    void quad(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &d,
              const QVector3D &col) {
        tri(a, b, c, col);
        tri(a, c, d, col);
    }
    // 8 角点六面体：0..3 底面，4..7 顶面，同一套 x/z 顺序
    void hexa(const QVector3D c[8], const QVector3D &col) {
        quad(c[4], c[7], c[6], c[5], col);   // 顶
        quad(c[0], c[1], c[2], c[3], col);   // 底
        quad(c[1], c[5], c[6], c[2], col);   // +X
        quad(c[0], c[3], c[7], c[4], col);   // -X
        quad(c[0], c[4], c[5], c[1], col);   // -Z
        quad(c[2], c[6], c[7], c[3], col);   // +Z
    }
    void plate(float x0, float x1, float y0, float y1, float z0, float z1, const QVector3D &col) {
        const QVector3D c[8] = {
            {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1},
            {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1},
        };
        hexa(c, col);
    }
    // 顶面四边各内收 inset 的装甲体：比纯方块多一圈斜边，打光时能看出厚度
    void chamfer(float x0, float x1, float y0, float y1, float z0, float z1, float inset,
                 const QVector3D &col) {
        const QVector3D c[8] = {
            {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1},
            {x0 + inset, y1, z0 + inset}, {x1 - inset, y1, z0 + inset},
            {x1 - inset, y1, z1 - inset}, {x0 + inset, y1, z1 - inset},
        };
        hexa(c, col);
    }
    // 任意轴向圆柱：炮管、车轮、指挥塔都靠它
    void cyl(const QVector3D &a, const QVector3D &b, float r, int seg, const QVector3D &col) {
        const QVector3D axis = b - a;
        const float len = axis.length();
        if (len < 1e-6f || r <= 0.0f) {
            return;
        }
        const QVector3D dir = axis / len;
        QVector3D u = QVector3D::crossProduct(dir, QVector3D(0.0f, 1.0f, 0.0f));
        if (u.lengthSquared() < 1e-6f) {
            u = QVector3D(1.0f, 0.0f, 0.0f);
        }
        u.normalize();
        const QVector3D w = QVector3D::crossProduct(dir, u).normalized();
        for (int i = 0; i < seg; ++i) {
            const float a0 = kPiF * 2.0f * float(i) / float(seg);
            const float a1 = kPiF * 2.0f * float(i + 1) / float(seg);
            const QVector3D d0 = u * std::cos(a0) + w * std::sin(a0);
            const QVector3D d1 = u * std::cos(a1) + w * std::sin(a1);
            quad(a + d0 * r, a + d1 * r, b + d1 * r, b + d0 * r, col);
            tri(a, a + d1 * r, a + d0 * r, col);
            tri(b, b + d0 * r, b + d1 * r, col);
        }
    }
    // 低面球：树冠、灌木用，棱面在斜光下能分出体积
    void blob(const QVector3D &c, const QVector3D &r, int seg, int rings, const QVector3D &col,
              unsigned seed) {
        auto jitter = [&](int i, int j) {
            const float h = std::sin(float(i * 37 + j * 91 + int(seed) * 13) * 12.9898f) * 43758.5453f;
            return 1.0f + (h - std::floor(h) - 0.5f) * 0.22f;
        };
        auto at = [&](float th, float ph, float s) {
            return c + QVector3D(std::sin(th) * std::cos(ph) * r.x() * s,
                                 std::cos(th) * r.y() * s,
                                 std::sin(th) * std::sin(ph) * r.z() * s);
        };
        for (int i = 0; i < rings; ++i) {
            const float t0 = kPiF * float(i) / float(rings);
            const float t1 = kPiF * float(i + 1) / float(rings);
            for (int j = 0; j < seg; ++j) {
                const float p0 = kPiF * 2.0f * float(j) / float(seg);
                const float p1 = kPiF * 2.0f * float(j + 1) / float(seg);
                const QVector3D a = at(t0, p0, jitter(i, j));
                const QVector3D b = at(t0, p1, jitter(i, j + 1));
                const QVector3D cc = at(t1, p1, jitter(i + 1, j + 1));
                const QVector3D d = at(t1, p0, jitter(i + 1, j));
                const QVector3D shade = col * (0.86f + 0.28f * float((i * 7 + j) % 5) / 5.0f);
                tri(a, b, cc, shade);
                tri(a, cc, d, shade);
            }
        }
    }
    // 圆锥：针叶树分层
    void cone(const QVector3D &base, float height, float r, int seg, const QVector3D &col) {
        const QVector3D top = base + QVector3D(0.0f, height, 0.0f);
        for (int i = 0; i < seg; ++i) {
            const float a0 = kPiF * 2.0f * float(i) / float(seg);
            const float a1 = kPiF * 2.0f * float(i + 1) / float(seg);
            const QVector3D p0 = base + QVector3D(std::cos(a0) * r, 0.0f, std::sin(a0) * r);
            const QVector3D p1 = base + QVector3D(std::cos(a1) * r, 0.0f, std::sin(a1) * r);
            tri(p0, p1, top, col);
            tri(base, p1, p0, col * 0.72f);
        }
    }
    // 轮子：轮毂比轮胎颜色亮一点，一圈看出来是轮子
    void wheelZ(float z0, float z1, float x, float y, float r, const QVector3D &tyre) {
        cyl(QVector3D(x, y, z0), QVector3D(x, y, z1), r, 10, tyre);
        const float mid = (z0 + z1) * 0.5f;
        const float side = (z1 > z0) ? 1.0f : -1.0f;
        cyl(QVector3D(x, y, mid), QVector3D(x, y, z1 + side * 0.02f), r * 0.44f, 8,
            QVector3D(0.16f, 0.16f, 0.15f));
    }
};

// 载具配色：车漆压得比较暗，实例上的阵营色才有发挥余地，也不至于一片惨白。
const QVector3D kPaint(0.188f, 0.196f, 0.122f);       // 军绿
const QVector3D kPaint2(0.244f, 0.222f, 0.150f);      // 沙色
const QVector3D kPaintDark(0.126f, 0.134f, 0.090f);
const QVector3D kTrack(0.058f, 0.058f, 0.060f);
const QVector3D kRubber(0.034f, 0.034f, 0.036f);
const QVector3D kSteel(0.270f, 0.270f, 0.250f);
const QVector3D kGunMetal(0.175f, 0.180f, 0.175f);
const QVector3D kDark(0.040f, 0.042f, 0.040f);
const QVector3D kGlass(0.085f, 0.125f, 0.145f);
const QVector3D kLamp(0.72f, 0.66f, 0.42f);

// 炮塔转轴、炮口位置：都在归一化空间里，炮口这边相对炮塔原点。
struct Rig {
    float pivotX = 0.0f;
    float pivotY = 0.0f;
    float muzzleX = 0.0f;
    float muzzleY = 0.0f;
    bool hasTurret = false;
};

// 通用卡车底盘：车架 + 驾驶室 + 三对轮（车头朝 +X），给火箭炮/防空/雷达复用。
void truckBase(VBuild &hull, float x0, float x1, float zHalf, float deckY,
               const QVector3D &paint) {
    hull.plate(x0, x1, 0.48f, deckY, -zHalf, zHalf, paint);
    // 驾驶室
    hull.chamfer(x1 - 1.70f, x1, deckY, deckY + 1.30f, -zHalf + 0.06f, zHalf - 0.06f, 0.20f, paint);
    // 前风挡 + 侧窗
    hull.plate(x1 - 0.16f, x1 - 0.02f, deckY + 0.72f, deckY + 1.18f, -zHalf + 0.22f, zHalf - 0.22f,
               kGlass);
    hull.plate(x1 - 1.40f, x1 - 0.30f, deckY + 0.76f, deckY + 1.14f, zHalf - 0.09f, zHalf - 0.05f,
               kGlass);
    hull.plate(x1 - 1.40f, x1 - 0.30f, deckY + 0.76f, deckY + 1.14f, -zHalf + 0.05f, -zHalf + 0.09f,
               kGlass);
    // 保险杠与前灯
    hull.plate(x1, x1 + 0.22f, deckY - 0.28f, deckY + 0.06f, -zHalf + 0.10f, zHalf - 0.10f, kDark);
    for (float zs : {-1.0f, 1.0f}) {
        hull.plate(x1 + 0.02f, x1 + 0.14f, deckY - 0.02f, deckY + 0.16f, zs * (zHalf - 0.30f) - 0.10f,
                   zs * (zHalf - 0.30f) + 0.10f, kLamp);
    }
    // 三对车轮
    for (float xw : {x0 + 0.95f, x0 + 2.15f, x1 - 1.35f}) {
        for (float zs : {-1.0f, 1.0f}) {
            const float zc = zs * (zHalf - 0.10f);
            hull.wheelZ(zc - 0.26f, zc + 0.26f, xw, 0.54f, 0.52f, kRubber);
        }
    }
    // 排气管
    hull.cyl(QVector3D(x1 - 2.00f, deckY + 0.90f, -zHalf + 0.04f),
             QVector3D(x1 - 2.00f, deckY + 1.30f, -zHalf + 0.04f), 0.055f, 6, kGunMetal);
}

// 主战坦克：低矮车体 + 倾斜首上装甲 + 侧裙履带 + 独立炮塔
void buildTank(VBuild &hull, VBuild &turret, Rig &rig) {
    const float zt = 1.74f;                    // 履带中线
    for (float zs : {-1.0f, 1.0f}) {
        const float zc = zs * zt;
        // 履带
        hull.plate(-3.55f, 3.55f, 0.0f, 0.98f, zc - 0.34f, zc + 0.34f, kTrack);
        // 负重轮
        for (int i = 0; i < 5; ++i) {
            const float x = -2.55f + float(i) * 1.28f;
            hull.wheelZ(zc - 0.34f, zc + 0.34f, x, 0.46f, 0.44f, kRubber);
        }
        // 主动轮 / 诱导轮
        hull.wheelZ(zc - 0.34f, zc + 0.34f, 3.15f, 0.54f, 0.52f, kRubber);
        hull.wheelZ(zc - 0.34f, zc + 0.34f, -3.16f, 0.54f, 0.50f, kRubber);
        // 挡泥板
        hull.plate(-3.60f, 3.62f, 0.98f, 1.06f, zc - 0.38f, zc + 0.38f, kPaintDark);
        // 侧裙
        hull.plate(-3.10f, 2.95f, 0.30f, 0.96f, zc + zs * 0.36f, zc + zs * 0.40f, kPaintDark);
        // 车侧储物箱
        hull.plate(-1.60f, 0.30f, 1.06f, 1.30f, zc - 0.26f, zc + 0.26f, kPaintDark);
    }
    // 车体
    {
        const QVector3D c[8] = {
            {-3.00f, 0.55f, -1.30f}, {2.98f, 0.55f, -1.30f}, {2.98f, 0.55f, 1.30f}, {-3.00f, 0.55f, 1.30f},
            {-2.90f, 1.74f, -1.18f}, {2.42f, 1.74f, -1.18f}, {2.42f, 1.74f, 1.18f}, {-2.90f, 1.74f, 1.18f},
        };
        hull.hexa(c, kPaint);
    }
    // 首上装甲贴片 + 驾驶员舱口
    hull.plate(2.18f, 2.66f, 1.66f, 1.78f, -0.50f, 0.50f, kPaintDark);
    // 发动机舱盖 + 散热格栅
    hull.chamfer(-2.95f, -1.05f, 1.74f, 2.06f, -1.12f, 1.12f, 0.10f, kPaint);
    for (int i = 0; i < 4; ++i) {
        const float x = -2.75f + float(i) * 0.44f;
        hull.plate(x, x + 0.30f, 2.06f, 2.08f, -0.90f, 0.90f, kDark);
    }
    // 车前灯
    for (float zs : {-1.0f, 1.0f}) {
        hull.plate(2.86f, 2.98f, 1.10f, 1.30f, zs * 1.10f - 0.12f, zs * 1.10f + 0.12f, kLamp);
    }
    // 牵引钩
    hull.plate(3.30f, 3.62f, 0.42f, 0.62f, 0.95f, 1.15f, kGunMetal);
    hull.plate(3.30f, 3.62f, 0.42f, 0.62f, -1.15f, -0.95f, kGunMetal);

    // ---- 炮塔（以转轴为原点）----
    rig.hasTurret = true;
    rig.pivotX = -0.30f;
    rig.pivotY = 1.74f;
    turret.chamfer(-1.45f, 1.15f, 0.02f, 0.74f, -0.98f, 0.98f, 0.24f, kPaint);
    // 炮盾
    turret.plate(1.02f, 1.52f, 0.14f, 0.66f, -0.34f, 0.34f, kPaintDark);
    // 炮管 + 制退器
    turret.cyl(QVector3D(1.44f, 0.40f, 0.0f), QVector3D(3.86f, 0.40f, 0.0f), 0.105f, 10, kGunMetal);
    turret.plate(3.86f, 4.10f, 0.27f, 0.53f, -0.16f, 0.16f, kGunMetal);
    turret.plate(4.10f, 4.26f, 0.30f, 0.50f, -0.13f, 0.13f, kGunMetal);
    // 车长指挥塔 + 舱盖
    turret.cyl(QVector3D(-0.62f, 0.74f, 0.18f), QVector3D(-0.62f, 0.98f, 0.18f), 0.34f, 12,
               kPaintDark);
    turret.cyl(QVector3D(-0.62f, 0.98f, 0.18f), QVector3D(-0.62f, 1.03f, 0.18f), 0.27f, 12, kPaint);
    // 高射机枪
    turret.plate(-0.90f, -0.48f, 1.03f, 1.15f, 0.02f, 0.34f, kDark);
    turret.cyl(QVector3D(-0.50f, 1.12f, 0.18f), QVector3D(0.24f, 1.12f, 0.18f), 0.032f, 6, kDark);
    // 炮塔侧后部的烟幕发射器
    for (float zs : {-1.0f, 1.0f}) {
        for (int i = 0; i < 3; ++i) {
            const float x = -0.30f + float(i) * 0.20f;
            turret.cyl(QVector3D(x, 0.60f, zs * 1.02f), QVector3D(x + 0.16f, 0.74f, zs * 1.10f),
                       0.052f, 6, kGunMetal);
        }
    }
    // 天线
    turret.cyl(QVector3D(-1.34f, 0.72f, -0.72f), QVector3D(-1.34f, 2.05f, -0.72f), 0.016f, 5,
               kDark);
    rig.muzzleX = 4.26f + 0.02f;
    rig.muzzleY = 0.40f;
}

// 装甲输送车：车体更高更方，六轮，顶部一个小枪塔
void buildApc(VBuild &hull, VBuild &turret, Rig &rig) {
    const float zh = 1.52f;
    {
        const QVector3D c[8] = {
            {-3.05f, 0.42f, -zh}, {3.02f, 0.42f, -zh}, {3.02f, 0.42f, zh}, {-3.05f, 0.42f, zh},
            {-2.98f, 2.16f, -zh + 0.18f}, {2.32f, 2.16f, -zh + 0.18f}, {2.32f, 2.16f, zh - 0.18f},
            {-2.98f, 2.16f, zh - 0.18f},
        };
        hull.hexa(c, kPaint2);
    }
    // 首下装甲 + 防浪板
    hull.plate(2.72f, 3.06f, 0.62f, 1.02f, -zh + 0.18f, zh - 0.18f, kPaintDark);
    // 侧门 / 射击孔
    for (float zs : {-1.0f, 1.0f}) {
        hull.plate(-0.55f, 0.75f, 0.78f, 1.72f, zs * zh - zs * 0.02f, zs * zh + zs * 0.02f,
                   kPaintDark);
        hull.plate(-0.30f, 0.05f, 1.42f, 1.58f, zs * zh - zs * 0.04f, zs * zh + zs * 0.04f, kDark);
    }
    // 车顶舱盖
    hull.plate(-2.20f, -1.30f, 2.16f, 2.22f, -0.55f, 0.35f, kPaintDark);
    // 车轮（三对）
    for (float xw : {-2.30f, -0.75f, 1.55f}) {
        for (float zs : {-1.0f, 1.0f}) {
            const float zc = zs * (zh + 0.10f);
            hull.wheelZ(zc - 0.28f, zc + 0.28f, xw, 0.60f, 0.58f, kRubber);
            // 轮拱
            hull.plate(xw - 0.62f, xw + 0.62f, 1.28f, 1.38f, zs * (zh - 0.02f), zs * (zh + 0.16f),
                       kPaintDark);
        }
    }
    // 前灯
    for (float zs : {-1.0f, 1.0f}) {
        hull.plate(2.86f, 2.98f, 1.12f, 1.30f, zs * 1.00f - 0.11f, zs * 1.00f + 0.11f, kLamp);
    }

    // ---- 顶置枪塔 ----
    rig.hasTurret = true;
    rig.pivotX = 0.55f;
    rig.pivotY = 2.16f;
    turret.cyl(QVector3D(0.0f, 0.0f, 0.0f), QVector3D(0.0f, 0.16f, 0.0f), 0.62f, 12, kPaintDark);
    turret.chamfer(-0.52f, 0.44f, 0.16f, 0.62f, -0.50f, 0.50f, 0.14f, kPaint2);
    turret.cyl(QVector3D(0.30f, 0.42f, 0.0f), QVector3D(1.34f, 0.42f, 0.0f), 0.048f, 8, kDark);
    turret.plate(1.34f, 1.48f, 0.38f, 0.46f, -0.05f, 0.05f, kDark);
    rig.muzzleX = 1.50f;
    rig.muzzleY = 0.42f;
}

// 自行火炮：加长车体，大仰角长身管
void buildArtillery(VBuild &hull, VBuild &turret, Rig &rig) {
    for (float zs : {-1.0f, 1.0f}) {
        const float zc = zs * 2.02f;
        hull.plate(-3.70f, 3.70f, 0.0f, 0.98f, zc - 0.34f, zc + 0.34f, kTrack);
        for (int i = 0; i < 5; ++i) {
            const float x = -2.70f + float(i) * 1.30f;
            hull.wheelZ(zc - 0.34f, zc + 0.34f, x, 0.46f, 0.44f, kRubber);
        }
        hull.wheelZ(zc - 0.34f, zc + 0.34f, 3.30f, 0.54f, 0.52f, kRubber);
        hull.wheelZ(zc - 0.34f, zc + 0.34f, -3.32f, 0.54f, 0.50f, kRubber);
        hull.plate(-3.75f, 3.76f, 0.98f, 1.06f, zc - 0.38f, zc + 0.38f, kPaintDark);
        hull.plate(-3.20f, 3.10f, 0.30f, 0.96f, zc + zs * 0.36f, zc + zs * 0.40f, kPaintDark);
    }
    hull.plate(-3.15f, 3.12f, 0.55f, 1.78f, -1.55f, 1.55f, kPaint);
    hull.chamfer(-3.10f, 2.30f, 1.78f, 2.02f, -1.30f, 1.30f, 0.16f, kPaint);
    // 前灯
    for (float zs : {-1.0f, 1.0f}) {
        hull.plate(3.00f, 3.12f, 1.05f, 1.24f, zs * 1.06f - 0.12f, zs * 1.06f + 0.12f, kLamp);
    }

    // ---- 后部大炮塔 ----
    rig.hasTurret = true;
    rig.pivotX = -1.05f;
    rig.pivotY = 2.02f;
    turret.chamfer(-1.85f, 1.15f, 0.02f, 0.86f, -1.05f, 1.05f, 0.26f, kPaint);
    turret.plate(1.05f, 1.70f, 0.20f, 0.74f, -0.40f, 0.40f, kPaintDark);
    // 长身管，脑子不抬仰角时也看得出是榴弹炮
    turret.cyl(QVector3D(1.62f, 0.50f, 0.0f), QVector3D(4.90f, 0.50f, 0.0f), 0.098f, 10, kGunMetal);
    turret.plate(4.90f, 5.20f, 0.36f, 0.64f, -0.15f, 0.15f, kGunMetal);
    turret.cyl(QVector3D(-0.95f, 0.86f, 0.52f), QVector3D(-0.95f, 1.06f, 0.52f), 0.30f, 12,
               kPaintDark);
    turret.cyl(QVector3D(-1.30f, 0.86f, -0.60f), QVector3D(-1.30f, 1.90f, -0.60f), 0.015f, 5, kDark);
    rig.muzzleX = 5.20f + 0.02f;
    rig.muzzleY = 0.50f;
}

// 火箭炮：卡车底盘 + 后部可转向的箱式发射器
void buildMlrs(VBuild &hull, VBuild &turret, Rig &rig) {
    truckBase(hull, -3.30f, 3.30f, 1.55f, 1.55f, kPaint);
    // 发射箱底座
    hull.plate(-1.60f, 0.40f, 1.55f, 1.72f, -0.95f, 0.95f, kPaintDark);

    rig.hasTurret = true;
    rig.pivotX = -0.55f;
    rig.pivotY = 1.72f;
    turret.plate(-0.75f, 0.75f, 0.0f, 0.18f, -0.82f, 0.82f, kPaintDark);
    // 发射箱（2 x 3 管），整体略微上仰
    for (int row = 0; row < 2; ++row) {
        for (int col = -1; col <= 1; ++col) {
            const float zc = float(col) * 0.42f;
            const float y0 = 0.18f + float(row) * 0.40f;
            turret.cyl(QVector3D(-0.70f, y0 + 0.04f, zc), QVector3D(0.86f, y0 + 0.30f, zc), 0.175f,
                       8, kPaintDark);
            turret.cyl(QVector3D(0.86f, y0 + 0.30f, zc), QVector3D(0.90f, y0 + 0.31f, zc), 0.155f, 8,
                       kDark);
        }
    }
    // 箱体框架
    turret.plate(-0.85f, -0.65f, 0.14f, 1.02f, -0.86f, 0.86f, kPaint);
    turret.plate(0.72f, 0.92f, 0.40f, 1.14f, -0.86f, 0.86f, kPaint);
    rig.muzzleX = 0.92f;
    rig.muzzleY = 0.80f;
}

// 防空车：卡车底盘 + 四联装导弹发射箱
void buildSam(VBuild &hull, VBuild &turret, Rig &rig) {
    truckBase(hull, -3.20f, 3.30f, 1.52f, 1.52f, kPaint2);
    hull.plate(-1.80f, 0.60f, 1.52f, 1.68f, -1.00f, 1.00f, kPaintDark);

    rig.hasTurret = true;
    rig.pivotX = -0.55f;
    rig.pivotY = 1.68f;
    turret.plate(-0.70f, 0.70f, 0.0f, 0.16f, -0.80f, 0.80f, kPaintDark);
    // 四根发射筒，2 x 2，仰角约 30°
    for (int row = 0; row < 2; ++row) {
        for (float zs : {-1.0f, 1.0f}) {
            const float zc = zs * 0.40f;
            const float y0 = 0.20f + float(row) * 0.36f;
            turret.cyl(QVector3D(-0.60f, y0, zc), QVector3D(1.05f, y0 + 0.52f, zc), 0.155f, 8,
                       kPaintDark);
            turret.cyl(QVector3D(1.05f, y0 + 0.52f, zc), QVector3D(1.10f, y0 + 0.54f, zc), 0.175f, 8,
                       kGunMetal);
        }
    }
    // 光电转塔
    turret.cyl(QVector3D(0.35f, 0.90f, 0.0f), QVector3D(0.35f, 1.10f, 0.0f), 0.13f, 8, kGlass);
    rig.muzzleX = 1.10f;
    rig.muzzleY = 0.70f;
}

// 雷达车：卡车底盘 + 可旋转的相控阵天线
void buildRadar(VBuild &hull, VBuild &turret, Rig &rig) {
    truckBase(hull, -3.10f, 3.30f, 1.55f, 1.52f, kPaint2);
    hull.plate(-1.90f, 0.50f, 1.52f, 1.68f, -1.05f, 1.05f, kPaintDark);

    rig.hasTurret = true;
    rig.pivotX = -0.70f;
    rig.pivotY = 1.68f;
    turret.cyl(QVector3D(0.0f, 0.0f, 0.0f), QVector3D(0.0f, 0.22f, 0.0f), 0.72f, 12, kPaintDark);
    // 天线支架
    turret.plate(-0.16f, 0.16f, 0.22f, 1.30f, -0.16f, 0.16f, kSteel);
    // 相控阵面板，向后略后仰
    {
        const QVector3D a0(-0.30f, 1.05f, -0.95f), a1(-0.30f, 1.05f, 0.95f);
        const QVector3D b0(-0.62f, 2.30f, -0.95f), b1(-0.62f, 2.30f, 0.95f);
        turret.quad(a0, a1, b1, b0, QVector3D(0.20f, 0.24f, 0.22f));
        turret.quad(b0, b1, a1, a0, QVector3D(0.10f, 0.12f, 0.11f));
        // 面板上的格栅
        for (int i = 0; i < 5; ++i) {
            const float t = float(i + 1) / 6.0f;
            const QVector3D p0 = a0 + (b0 - a0) * t;
            const QVector3D p1 = a1 + (b1 - a1) * t;
            turret.quad(p0 + QVector3D(-0.03f, 0.0f, 0.0f), p1 + QVector3D(-0.03f, 0.0f, 0.0f),
                        p1 + QVector3D(-0.01f, 0.02f, 0.0f), p0 + QVector3D(-0.01f, 0.02f, 0.0f),
                        QVector3D(0.34f, 0.36f, 0.33f));
        }
    }
    rig.muzzleX = 0.0f;
    rig.muzzleY = 1.40f;
}

// 步兵/工兵：头盔、躯干、背包、步枪，站姿短促，比原来的白模好认
void buildSoldier(VBuild &b, const QVector3D &uniform, bool engineer) {
    const QVector3D skin(0.46f, 0.33f, 0.24f);
    const QVector3D boot(0.07f, 0.07f, 0.075f);
    const QVector3D pack = engineer ? QVector3D(0.55f, 0.46f, 0.20f) : QVector3D(0.16f, 0.17f, 0.11f);
    // 腿
    for (float zs : {-1.0f, 1.0f}) {
        const float zc = zs * 0.085f;
        b.plate(-0.045f, 0.075f, 0.06f, 0.44f, zc - 0.065f, zc + 0.065f, uniform * 0.86f);
        b.plate(-0.075f, 0.085f, 0.0f, 0.07f, zc - 0.075f, zc + 0.075f, boot);
    }
    // 躯干
    b.chamfer(-0.10f, 0.11f, 0.44f, 0.86f, -0.14f, 0.14f, 0.025f, uniform);
    // 背包
    b.plate(-0.16f, -0.08f, 0.50f, 0.80f, -0.11f, 0.11f, pack);
    // 手臂
    b.plate(0.06f, 0.16f, 0.52f, 0.80f, 0.13f, 0.20f, uniform * 0.92f);
    b.plate(0.10f, 0.22f, 0.58f, 0.84f, -0.20f, -0.13f, uniform * 0.92f);
    // 步枪（横在胸前，枪口朝前）
    b.plate(-0.10f, 0.30f, 0.60f, 0.66f, -0.11f, -0.05f, kDark);
    b.cyl(QVector3D(0.30f, 0.63f, -0.08f), QVector3D(0.52f, 0.63f, -0.08f), 0.012f, 5, kDark);
    // 脖子 + 头
    b.plate(-0.02f, 0.04f, 0.86f, 0.90f, -0.045f, 0.045f, skin);
    b.chamfer(-0.03f, 0.07f, 0.90f, 1.00f, -0.06f, 0.06f, 0.02f, skin);
    // 头盔
    b.cyl(QVector3D(0.02f, 0.98f, 0.0f), QVector3D(0.02f, 1.06f, 0.0f), 0.085f, 10,
          uniform * 0.72f);
}

// 采矿队员：土黄工装 + 亮黄安全帽 + 镐，不拿步枪。
void buildMiner(VBuild &b) {
    const QVector3D uniform(0.46f, 0.38f, 0.18f);
    const QVector3D vest(0.86f, 0.60f, 0.14f);
    const QVector3D skin(0.46f, 0.33f, 0.24f);
    const QVector3D boot(0.07f, 0.07f, 0.075f);
    const QVector3D helmet(0.96f, 0.74f, 0.16f);
    for (float zs : {-1.0f, 1.0f}) {
        const float zc = zs * 0.085f;
        b.plate(-0.045f, 0.075f, 0.06f, 0.44f, zc - 0.065f, zc + 0.065f, uniform * 0.86f);
        b.plate(-0.075f, 0.085f, 0.0f, 0.07f, zc - 0.075f, zc + 0.075f, boot);
    }
    b.chamfer(-0.10f, 0.11f, 0.44f, 0.86f, -0.14f, 0.14f, 0.025f, uniform);
    b.plate(-0.12f, 0.115f, 0.58f, 0.80f, -0.145f, 0.145f, vest);   // 反光背心
    b.plate(-0.17f, -0.08f, 0.48f, 0.80f, -0.12f, 0.12f, QVector3D(0.24f, 0.28f, 0.18f));
    b.plate(0.06f, 0.16f, 0.50f, 0.78f, 0.13f, 0.20f, uniform * 0.92f);
    b.plate(0.10f, 0.22f, 0.55f, 0.80f, -0.20f, -0.13f, uniform * 0.92f);
    // 镐：木柄 + 金属镐头
    b.cyl(QVector3D(0.10f, 0.46f, 0.18f), QVector3D(0.30f, 0.94f, 0.22f), 0.014f, 5,
          QVector3D(0.30f, 0.20f, 0.10f));
    b.cyl(QVector3D(0.22f, 0.91f, 0.08f), QVector3D(0.38f, 0.99f, 0.36f), 0.020f, 6,
          QVector3D(0.58f, 0.61f, 0.64f));
    b.plate(-0.02f, 0.04f, 0.86f, 0.90f, -0.045f, 0.045f, skin);
    b.chamfer(-0.03f, 0.07f, 0.90f, 1.00f, -0.06f, 0.06f, 0.02f, skin);
    b.cyl(QVector3D(0.02f, 0.98f, 0.0f), QVector3D(0.02f, 1.07f, 0.0f), 0.088f, 10, helmet);
}

// 把一个 VBuild 平移到另一个 VBuild 里，用来拼 4 人采矿小队。
void appendShifted(VBuild &dst, const VBuild &src, float dx, float dz) {
    const unsigned int base = static_cast<unsigned int>(dst.v.size() / kVertexFloats);
    for (size_t i = 0; i + 2 < src.v.size(); i += kVertexFloats) {
        dst.v.push_back(src.v[i] + dx);
        dst.v.push_back(src.v[i + 1]);
        dst.v.push_back(src.v[i + 2] + dz);
        for (size_t k = 3; k < kVertexFloats; ++k) dst.v.push_back(src.v[i + k]);
    }
    for (unsigned int idx : src.idx) dst.idx.push_back(base + idx);
}

// 阔叶树：分叉树干 + 几团错落的树冠
void buildBroadleaf(VBuild &b, unsigned seed) {
    const QVector3D bark(0.150f, 0.112f, 0.075f);
    const QVector3D leafA(0.135f, 0.240f, 0.075f);
    const QVector3D leafB(0.185f, 0.310f, 0.090f);
    const float h = 0.94f;
    b.cyl(QVector3D(0, 0, 0), QVector3D(0.02f, h * 0.52f, 0.01f), 0.085f, 7, bark);
    b.cyl(QVector3D(0.02f, h * 0.50f, 0.01f), QVector3D(-0.02f, h * 0.80f, 0.0f), 0.055f, 6, bark);
    b.cyl(QVector3D(0.0f, h * 0.58f, 0.0f), QVector3D(0.26f, h * 0.76f, 0.10f), 0.032f, 5, bark);
    b.cyl(QVector3D(0.0f, h * 0.62f, 0.0f), QVector3D(-0.22f, h * 0.80f, -0.12f), 0.030f, 5, bark);
    const float rx = 0.30f + 0.05f * float(seed % 3);
    b.blob(QVector3D(0.00f, h * 0.90f, 0.00f), QVector3D(rx, 0.22f, rx * 0.95f), 7, 4, leafA, seed);
    b.blob(QVector3D(0.24f, h * 0.80f, 0.08f), QVector3D(rx * 0.72f, 0.16f, rx * 0.70f), 6, 3,
           leafB, seed + 7);
    b.blob(QVector3D(-0.20f, h * 0.82f, -0.10f), QVector3D(rx * 0.66f, 0.15f, rx * 0.66f), 6, 3,
           leafA, seed + 13);
    b.blob(QVector3D(0.02f, h * 1.02f, 0.02f), QVector3D(rx * 0.58f, 0.14f, rx * 0.56f), 6, 3,
           leafB, seed + 21);
}

// 针叶树：细高主干 + 三层锥形树冠
void buildConifer(VBuild &b, unsigned seed) {
    const QVector3D bark(0.130f, 0.098f, 0.068f);
    const QVector3D needleA(0.075f, 0.165f, 0.075f);
    const QVector3D needleB(0.100f, 0.205f, 0.088f);
    const float h = 1.0f;
    b.cyl(QVector3D(0, 0, 0), QVector3D(0, h * 0.98f, 0), 0.052f, 6, bark);
    const float wob = 0.02f * float(int(seed % 5) - 2);
    b.cone(QVector3D(wob, h * 0.28f, 0.0f), h * 0.36f, 0.30f, 8, needleA);
    b.cone(QVector3D(wob * 1.4f, h * 0.50f, 0.0f), h * 0.30f, 0.235f, 8, needleB);
    b.cone(QVector3D(wob * 1.8f, h * 0.70f, 0.0f), h * 0.28f, 0.16f, 7, needleA);
}

// 枯树：只剩主干和几根秃枝
void buildDeadTree(VBuild &b, unsigned seed) {
    const QVector3D bark(0.118f, 0.098f, 0.080f);
    const float h = 1.0f;
    const float lean = 0.04f * float(int(seed % 5) - 2);
    b.cyl(QVector3D(0, 0, 0), QVector3D(lean, h * 0.55f, lean * 0.5f), 0.062f, 6, bark);
    b.cyl(QVector3D(lean, h * 0.50f, lean * 0.5f), QVector3D(lean * 2.2f, h * 0.96f, lean),
          0.030f, 5, bark);
    b.cyl(QVector3D(lean, h * 0.56f, 0.0f), QVector3D(0.30f, h * 0.74f, 0.16f), 0.022f, 5, bark);
    b.cyl(QVector3D(lean * 1.4f, h * 0.68f, 0.0f), QVector3D(-0.26f, h * 0.86f, -0.14f), 0.020f,
          5, bark);
    b.cyl(QVector3D(lean * 1.8f, h * 0.80f, 0.0f), QVector3D(0.10f, h * 0.98f, -0.22f), 0.016f, 5,
          bark);
}

// 把车体/炮塔两块网格按同一套归一化参数打包成 MeshData。
// 炮塔网格只缩不放：转轴在原点，实例位置里再补上转轴的偏移。
void finishVehicle(VBuild &hull, VBuild &turret, const Rig &rigIn, Rig &rigOut,
                   MeshData &hullOut, MeshData &turretOut) {
    // 合并包围盒（炮塔是相对转轴的坐标，要先加回去）
    float mnx = 1e9f, mny = 1e9f, mnz = 1e9f;
    float mxx = -1e9f, mxy = -1e9f, mxz = -1e9f;
    auto grow = [&](float x, float y, float z) {
        mnx = qMin(mnx, x); mny = qMin(mny, y); mnz = qMin(mnz, z);
        mxx = qMax(mxx, x); mxy = qMax(mxy, y); mxz = qMax(mxz, z);
    };
    for (size_t i = 0; i + 2 < hull.v.size(); i += kVertexFloats) {
        grow(hull.v[i], hull.v[i + 1], hull.v[i + 2]);
    }
    for (size_t i = 0; i + 2 < turret.v.size(); i += kVertexFloats) {
        grow(turret.v[i] + rigIn.pivotX, turret.v[i + 1] + rigIn.pivotY, turret.v[i + 2]);
    }
    const float maxDim = qMax(0.001f, qMax(mxx - mnx, qMax(mxy - mny, mxz - mnz)));
    const float k = 1.0f / maxDim;
    const float cx = (mnx + mxx) * 0.5f;
    const float cz = (mnz + mxz) * 0.5f;

    hullOut.verts = hull.v;
    for (size_t i = 0; i + 2 < hullOut.verts.size(); i += kVertexFloats) {
        hullOut.verts[i] = (hullOut.verts[i] - cx) * k;
        hullOut.verts[i + 1] = (hullOut.verts[i + 1] - mny) * k;
        hullOut.verts[i + 2] = (hullOut.verts[i + 2] - cz) * k;
    }
    hullOut.indices = hull.idx;
    hullOut.vertexCount = int(hullOut.verts.size() / kVertexFloats);
    hullOut.indexCount = int(hullOut.indices.size());

    turretOut.verts = turret.v;
    for (size_t i = 0; i + 2 < turretOut.verts.size(); i += kVertexFloats) {
        turretOut.verts[i] *= k;
        turretOut.verts[i + 1] *= k;
        turretOut.verts[i + 2] *= k;
    }
    turretOut.indices = turret.idx;
    turretOut.vertexCount = int(turretOut.verts.size() / kVertexFloats);
    turretOut.indexCount = int(turretOut.indices.size());

    rigOut = rigIn;
    rigOut.pivotX = (rigIn.pivotX - cx) * k;
    rigOut.pivotY = (rigIn.pivotY - mny) * k;
    rigOut.muzzleX = rigIn.muzzleX * k;
    rigOut.muzzleY = rigIn.muzzleY * k;
    rigOut.hasTurret = rigIn.hasTurret && turretOut.vertexCount > 0;
}

void buildMesh(QOpenGLFunctions_3_3_Core *gl, MeshData &m) {
    if (m.ready || m.vertexCount == 0) {
        return;
    }
    m.vao.create();
    m.vao.bind();
    m.vbo.create();
    m.vbo.setUsagePattern(QOpenGLBuffer::StaticDraw);
    m.vbo.bind();
    m.vbo.allocate(m.verts.data(), int(m.verts.size() * sizeof(float)));
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, kVertexFloats * sizeof(float), (void *)0);
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, kVertexFloats * sizeof(float),
                              (void *)(3 * sizeof(float)));
    gl->glEnableVertexAttribArray(2);
    gl->glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, kVertexFloats * sizeof(float),
                              (void *)(6 * sizeof(float)));

    if (!m.indices.empty()) {
        m.ibo.create();
        m.ibo.bind();
        m.ibo.allocate(m.indices.data(), int(m.indices.size() * sizeof(unsigned int)));
        m.indexCount = int(m.indices.size());
    }

    m.inst.create();
    m.inst.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    m.inst.bind();
    m.inst.allocate(nullptr, 0);
    gl->glEnableVertexAttribArray(3);
    gl->glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)0);
    gl->glVertexAttribDivisor(3, 1);
    gl->glEnableVertexAttribArray(4);
    gl->glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float),
                              (void *)(4 * sizeof(float)));
    gl->glVertexAttribDivisor(4, 1);
    m.vao.release();
    m.ready = true;
}

void drawMesh(QOpenGLFunctions_3_3_Core *gl, MeshData &m, const std::vector<float> &instances) {
    if (!m.ready || instances.empty()) {
        return;
    }
    m.vao.bind();
    m.inst.bind();
    const int bytes = int(instances.size() * sizeof(float));
    if (bytes > m.instBytes) {
        m.inst.allocate(instances.data(), bytes);
        m.instBytes = bytes;
    } else {
        m.inst.write(0, instances.data(), bytes);
    }
    const int count = int(instances.size() / 8);
    if (m.indexCount > 0) {
        m.ibo.bind();
        gl->glDrawElementsInstanced(GL_TRIANGLES, m.indexCount, GL_UNSIGNED_INT, nullptr, count);
    } else {
        gl->glDrawArraysInstanced(GL_TRIANGLES, 0, m.vertexCount, count);
    }
}

// ================= 四边形实例批次 =================

// 每个实例 12 个 float：
//   [0..3] 中心 xyz + 横向尺寸
//   [4..7] rgba
//   [8..11] 纵向尺寸、旋转、图集编号、保留
constexpr int kQuadInstFloats = 12;

struct QuadBatch {
    QOpenGLVertexArrayObject vao;
    QOpenGLBuffer quad{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer inst{QOpenGLBuffer::VertexBuffer};
    int instBytes = 0;
    bool ready = false;

    void build(QOpenGLFunctions_3_3_Core *gl) {
        if (ready) {
            return;
        }
        const float q[] = {
            -0.5f, -0.5f, 0.0f, 0.0f, 0.5f,  -0.5f, 1.0f, 0.0f, 0.5f,  0.5f,  1.0f, 1.0f,
            -0.5f, -0.5f, 0.0f, 0.0f, 0.5f,  0.5f,  1.0f, 1.0f, -0.5f, 0.5f,  0.0f, 1.0f,
        };
        vao.create();
        vao.bind();
        quad.create();
        quad.bind();
        quad.allocate(q, sizeof(q));
        gl->glEnableVertexAttribArray(0);
        gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
        gl->glEnableVertexAttribArray(1);
        gl->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                                  (void *)(2 * sizeof(float)));
        inst.create();
        inst.setUsagePattern(QOpenGLBuffer::DynamicDraw);
        inst.bind();
        inst.allocate(nullptr, 0);
        gl->glEnableVertexAttribArray(1);
        gl->glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, kQuadInstFloats * sizeof(float), (void *)0);
        gl->glVertexAttribDivisor(1, 1);
        gl->glEnableVertexAttribArray(2);
        gl->glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, kQuadInstFloats * sizeof(float),
                                  (void *)(4 * sizeof(float)));
        gl->glVertexAttribDivisor(2, 1);
        gl->glEnableVertexAttribArray(3);
        gl->glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, kQuadInstFloats * sizeof(float),
                                  (void *)(8 * sizeof(float)));
        gl->glVertexAttribDivisor(3, 1);
        vao.release();
        ready = true;
    }

    void draw(QOpenGLFunctions_3_3_Core *gl, const std::vector<float> &instances) {
        if (!ready || instances.empty()) {
            return;
        }
        vao.bind();
        inst.bind();
        const int bytes = int(instances.size() * sizeof(float));
        if (bytes > instBytes) {
            inst.allocate(instances.data(), bytes);
            instBytes = bytes;
        } else {
            inst.write(0, instances.data(), bytes);
        }
        const int count = int(instances.size() / kQuadInstFloats);
        gl->glDrawArraysInstanced(GL_TRIANGLES, 0, 6, count);
    }
};

inline void pushQuad(std::vector<float> &out, const QVector3D &center, float sx, float sz,
                     const QColor &color, float rot = 0.0f, int tile = 0) {
    out.push_back(center.x());
    out.push_back(center.y());
    out.push_back(center.z());
    out.push_back(sx);
    out.push_back(float(color.redF()));
    out.push_back(float(color.greenF()));
    out.push_back(float(color.blueF()));
    out.push_back(float(color.alphaF()));
    out.push_back(sz);
    out.push_back(rot);
    out.push_back(float(tile));
    out.push_back(0.0f);
}

inline void pushBillboard(std::vector<float> &out, const QVector3D &center, float sx, float sy,
                          const QColor &color, float rot = 0.0f, int tile = 0) {
    pushQuad(out, center, sx, sy, color, rot, tile);
}

// ================= 纹理 =================

// 地面细节贴图：R 大块明暗、G 细草纹、B 土粒。全部用可平铺的整数格噪声生成，
// 不依赖外部贴图文件；世界着色器按三平面采样，坡面上也不会拉花。
GLuint makeGroundTex(QOpenGLFunctions_3_3_Core *gl) {
    const int S = 256;
    QImage img(S, S, QImage::Format_RGBA8888);

    auto hash2 = [](int x, int y) {
        uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return float(h & 0xFFFFFFu) / float(0xFFFFFF);
    };
    auto smooth = [](float t) { return t * t * (3.0f - 2.0f * t); };
    // 周期为 period 的可平铺 value noise，u/v ∈ [0,1)
    auto noise = [&](float u, float v, int period) {
        const float x = u * float(period), y = v * float(period);
        int xi = int(std::floor(x)), yi = int(std::floor(y));
        const float fx = smooth(x - float(xi)), fy = smooth(y - float(yi));
        auto w = [&](int i, int j) {
            i = ((i % period) + period) % period;
            j = ((j % period) + period) % period;
            return hash2(i, j);
        };
        const float a = w(xi, yi), b = w(xi + 1, yi);
        const float c = w(xi, yi + 1), d = w(xi + 1, yi + 1);
        return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
    };
    auto fbm = [&](float u, float v, int base, int octaves) {
        float sum = 0.0f, amp = 0.5f, norm = 0.0f;
        int period = base;
        for (int o = 0; o < octaves; ++o) {
            sum += noise(u, v, period) * amp;
            norm += amp;
            amp *= 0.5f;
            period *= 2;
        }
        return sum / norm;
    };

    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float u = (float(x) + 0.5f) / float(S);
            const float v = (float(y) + 0.5f) / float(S);
            // 大块明暗
            const float macro = fbm(u, v, 4, 4);
            // 草纹：沿 v 方向拉长的细噪声，像一撮撮草叶
            const float streak = fbm(u * 6.0f, v * 0.55f, 8, 3);
            const float fine = fbm(u, v, 32, 3);
            const float blade = std::pow(streak, 2.2f);
            // 土粒：稀疏亮点
            const float speck = hash2(x, y) > 0.965f ? 1.0f : 0.0f;
            const float speckN = smooth(std::min(1.0f, fbm(u, v, 16, 2) * 1.4f));

            const float r = 0.35f + 0.65f * macro;
            const float g = 0.30f + 0.55f * blade + 0.15f * fine;
            const float b = 0.25f * speck + 0.75f * speckN * speck;
            img.setPixelColor(x, y, QColor::fromRgbF(std::min(1.0f, r), std::min(1.0f, g),
                                                     std::min(1.0f, b), 1.0f));
        }
    }

    GLuint tex = 0;
    gl->glGenTextures(1, &tex);
    gl->glBindTexture(GL_TEXTURE_2D, tex);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.constBits());
    gl->glGenerateMipmap(GL_TEXTURE_2D);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return tex;
}

GLuint makeFxAtlas(QOpenGLFunctions_3_3_Core *gl) {
    const int tile = 64;
    const int size = tile * 3;
    QImage img(size, size, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    auto put = [&img](int tx, int ty, int x, int y, float r, float g, float b, float a) {
        img.setPixelColor(tx * tile + x, ty * tile + y,
                          QColor::fromRgbF(std::min(1.0f, r), std::min(1.0f, g), std::min(1.0f, b),
                                           std::min(1.0f, a)));
    };

    for (int y = 0; y < tile; ++y) {
        for (int x = 0; x < tile; ++x) {
            const float u = (x + 0.5f) / tile * 2.0f - 1.0f;
            const float v = (y + 0.5f) / tile * 2.0f - 1.0f;
            const float r = std::sqrt(u * u + v * v);

            // 0：柔和圆形
            float soft = std::max(0.0f, 1.0f - r);
            soft = soft * soft * (3.0f - 2.0f * soft);
            put(0, 0, x, y, 1.0f, 1.0f, 1.0f, soft);

            // 1：火花
            float spark = std::max(0.0f, 1.0f - r * 1.9f);
            spark = spark * spark;
            put(1, 0, x, y, 1.0f, 1.0f, 1.0f, spark);

            // 2：烟雾（带扰动）
            float n = 0.0f;
            n += std::sin(u * 9.1f + v * 3.3f) * 0.5f + 0.5f;
            n += std::sin(u * 15.7f - v * 11.9f) * 0.5f + 0.5f;
            n /= 2.0f;
            float smoke = std::max(0.0f, 1.0f - r * 0.95f);
            smoke *= 0.55f + 0.45f * n;
            put(2, 0, x, y, 1.0f, 1.0f, 1.0f, smoke * smoke);

            // 3：圆环
            const float ring = std::fabs(r - 0.72f);
            float ringA = std::max(0.0f, 1.0f - ring * 11.0f);
            put(0, 1, x, y, 1.0f, 1.0f, 1.0f, ringA);

            // 4：实心方块
            const bool inside = (x > 1 && x < tile - 2 && y > 1 && y < tile - 2);
            put(1, 1, x, y, 1.0f, 1.0f, 1.0f, inside ? 1.0f : 0.0f);

            // 5：方框
            const bool edge = (x >= 1 && x <= 3) || (x >= tile - 4 && x <= tile - 2) ||
                              (y >= 1 && y <= 3) || (y >= tile - 4 && y <= tile - 2);
            const bool inBox = (x >= 1 && x <= tile - 2 && y >= 1 && y <= tile - 2);
            put(2, 1, x, y, 1.0f, 1.0f, 1.0f, (edge && inBox) ? 1.0f : 0.0f);
        }
    }

    GLuint tex = 0;
    gl->glGenTextures(1, &tex);
    gl->glBindTexture(GL_TEXTURE_2D, tex);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     img.bits());
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->glGenerateMipmap(GL_TEXTURE_2D);
    return tex;
}

// ================= 渲染对象 =================

struct RenderUnit {
    QString id;
    QVector3D pos;
    QVector3D goal;
    float yaw = 0.0f;
    float yawGoal = 0.0f;
    // 炮塔按目标方向独立转向；开火时沿炮管后坐（0..1）
    float turretYaw = 0.0f;
    float turretYawGoal = 0.0f;
    float recoil = 0.0f;
    // 步兵行军相位：站着不动时归零
    float walk = 0.0f;
    int model = 0;
    Side side = Side::Red;
    QString targetId;
    QVector3D targetPos;
    bool hasTargetPos = false;
    bool inForest = false;
    bool forestDetected = false;
    QString type;
    QString displayName;        // 型号显示名，用于世界标签
    float range = 0.0f;         // 武器射程，世界单位
    float sight = 0.0f;         // 目视半径，世界单位
    float support = 0.0f;       // 补给车绿圈，世界单位
    int hp = 0;
    int maxHp = 0;
    int ammo = 0;
    float speed = 0.0f;
    float dust = 0.0f;
    bool alive = true;
    // 开火事件：sim 的累计开火次数一旦增加，就排一次齐射特效。
    // 原先是按冷却时间轮询目标——开火窗口只有一两步，绝大多数炮弹都没被画出来。
    int shotsFired = 0;
    int pendingShots = 0;
    QVector3D aimPoint;         // 最近一次开火时的目标位置，目标当场被毁也还有地方可打
    bool hasAim = false;
};

struct Particle {
    QVector3D pos;
    QVector3D vel;
    float life = 0.0f;
    float maxLife = 1.0f;
    float size0 = 1.0f;
    float size1 = 1.0f;
    QVector3D c0;
    QVector3D c1;
    float a0 = 1.0f;
    float a1 = 0.0f;
    float gravity = 0.0f;
    float drag = 0.0f;
    // 沿某一方向拉长（炮口焰锥）以及固定角度；useAngle=false 时仍靠时间旋转
    float stretch = 1.0f;
    float angle = 0.0f;
    bool useAngle = false;
    int tile = 0;
    bool additive = true;
};

struct Projectile {
    QVector3D from;
    QVector3D to;
    float t = 0.0f;
    float duration = 0.4f;
    float peak = 0.0f;   // 抛物线弧顶高度（世界单位），0 表示直射
    float arc = 0.0f;    // 兼容旧字段，等价于 peak/34
    int kind = 0;        // 0 曳光，1 炮弹，2 导弹
    bool heavy = false;  // 固定火箭炮重弹：更粗弹体、更亮曳尾、更大落地爆炸
    float width = 3.0f;  // 曳光宽度
    float head = 9.0f;   // 弹头光点大小
    float impact = 1.0f; // 命中爆炸规模
    float shake = 0.0f;  // 命中时的屏幕震动
    QVector3D color;
    float trail = 0.0f;
    bool impactDone = false;
};

// 点射/齐射里还没打出去的后续弹丸。开火瞬间一次性排好，
// 由 updateShots 按 delay 依次放出去，枪口焰和后坐也跟着每一发走，
// 这样才有一串子弹出去的感觉，而不是一次打出一整串。
struct PendingShot {
    QVector3D from;
    QVector3D to;
    float delay = 0.0f;
    float flight = 0.25f;
    float peak = 0.0f;
    float width = 3.0f;
    float head = 9.0f;
    float impact = 1.0f;
    float muzzle = 1.0f;
    float shake = 0.0f;
    int kind = 0;
    bool heavy = false;
    QVector3D color;
};

// 每种兵器的表现参数。这里不是物理量，是手感量：
// 连发节奏、弹丸速度、曳光粗细、抛物线高度、命中威力都在这张表里定。
struct WeaponFx {
    int burst = 1;
    float gap = 0.0f;      // 点射内两发的间隔
    float period = 1.0f;   // 两轮之间的间隔
    float speed = 420.0f;  // 弹丸速度（世界单位/秒）
    float minFlight = 0.10f;
    float maxFlight = 0.55f;
    float arcFactor = 0.0f;  // 弧顶高度 = 距离 * arcFactor + arcBase
    float arcBase = 0.0f;
    int kind = 0;
    float width = 3.0f;
    float head = 9.0f;
    float spread = 0.0f;   // 落点散布半径
    float muzzle = 1.0f;   // 炮口焰大小
    float impact = 1.0f;   // 命中爆炸规模
    float shake = 0.0f;    // 命中时的屏幕震动
    bool heavy = false;    // 固定火箭炮重弹（单独加强弹体/曳尾/爆炸）
    QVector3D color = QVector3D(1.0f, 0.88f, 0.45f);
};

inline WeaponFx weaponFxFor(int model)
{
    WeaponFx w;
    switch (model) {
    case 0:  // 坦克：单发炮弹，快而重的曳光，命中炸一小片
        w.burst = 1;
        w.period = 2.5f;
        w.speed = 620.0f;
        w.minFlight = 0.16f;
        w.maxFlight = 0.40f;
        w.kind = 1;
        w.width = 5.4f;
        w.head = 12.0f;
        w.muzzle = 1.7f;
        w.impact = 0.62f;
        w.shake = 0.5f;
        w.color = QVector3D(1.0f, 0.80f, 0.34f);
        break;
    case 1:  // 装甲车：连发机枪
        w.burst = 6;
        w.gap = 0.075f;
        w.period = 1.7f;
        w.speed = 560.0f;
        w.minFlight = 0.09f;
        w.maxFlight = 0.26f;
        w.kind = 0;
        w.width = 2.3f;
        w.head = 7.0f;
        w.spread = 2.2f;
        w.muzzle = 0.85f;
        w.impact = 0.10f;
        w.color = QVector3D(1.0f, 0.86f, 0.40f);
        break;
    case 2:  // 自行火炮：单发高抛物线榴弹
        w.burst = 1;
        w.period = 3.4f;
        w.speed = 260.0f;
        w.minFlight = 1.1f;
        w.maxFlight = 2.1f;
        w.arcFactor = 0.30f;
        w.arcBase = 26.0f;
        w.kind = 2;
        w.width = 4.0f;
        w.head = 9.0f;
        w.impact = 1.15f;
        w.shake = 0.8f;
        w.color = QVector3D(1.0f, 0.72f, 0.30f);
        break;
    case 3:  // 火箭车：全屏都能看到的抛物线齐射，这是最要紧的一档
        w.burst = 6;
        w.gap = 0.13f;
        w.period = 4.6f;
        w.speed = 300.0f;
        w.minFlight = 1.3f;
        w.maxFlight = 2.4f;
        w.arcFactor = 0.34f;
        w.arcBase = 30.0f;
        w.kind = 2;
        w.width = 5.0f;
        w.head = 10.0f;
        w.spread = 6.0f;
        w.muzzle = 1.25f;
        w.impact = 1.45f;
        w.shake = 1.25f;
        w.color = QVector3D(1.0f, 0.66f, 0.26f);
        break;
    case 4:  // 反坦克导弹：两发，低弧线
        w.burst = 2;
        w.gap = 0.35f;
        w.period = 2.6f;
        w.speed = 300.0f;
        w.minFlight = 0.55f;
        w.maxFlight = 1.2f;
        w.arcFactor = 0.12f;
        w.arcBase = 8.0f;
        w.kind = 2;
        w.width = 3.6f;
        w.head = 8.0f;
        w.impact = 0.85f;
        w.shake = 0.55f;
        w.color = QVector3D(1.0f, 0.78f, 0.36f);
        break;
    case 6:  // 步兵：三连发步枪
        w.burst = 3;
        w.gap = 0.085f;
        w.period = 1.45f;
        w.speed = 470.0f;
        w.minFlight = 0.10f;
        w.maxFlight = 0.34f;
        w.kind = 0;
        w.width = 1.8f;
        w.head = 5.5f;
        w.spread = 1.6f;
        w.muzzle = 0.55f;
        w.impact = 0.08f;
        w.color = QVector3D(1.0f, 0.90f, 0.52f);
        break;
    case 8:
    case 9:  // 飞机/无人机：短点射
        w.burst = 3;
        w.gap = 0.07f;
        w.period = 1.1f;
        w.speed = 640.0f;
        w.minFlight = 0.08f;
        w.maxFlight = 0.20f;
        w.width = 2.6f;
        w.head = 8.0f;
        w.spread = 2.6f;
        w.muzzle = 0.7f;
        w.impact = 0.12f;
        w.color = QVector3D(1.0f, 0.84f, 0.42f);
        break;
    case 10:  // 固定火箭炮：单发重弹，四发一个基数，飞得慢、弧线高
        w.burst = 1;
        w.period = 4.0f;
        w.speed = 150.0f;
        w.minFlight = 2.6f;
        w.maxFlight = 5.0f;
        w.arcFactor = 0.55f;
        w.arcBase = 70.0f;
        w.kind = 2;
        w.heavy = true;
        w.width = 14.5f;
        w.head = 29.0f;
        w.spread = 3.0f;
        w.muzzle = 3.0f;
        w.impact = 3.8f;
        w.shake = 2.8f;
        w.color = QVector3D(1.0f, 0.56f, 0.18f);
        break;
    default:  // 工兵、雷达、矿车等：不打
        w.burst = 0;
        break;
    }
    return w;
}

// 地面烧灼痕迹：爆炸和炮弹落点在地面留一块焦黑，十几秒里慢慢淡掉。
struct Scorch {
    QVector3D pos;
    float size = 10.0f;
    float life = 0.0f;
    float maxLife = 14.0f;
};

// 瞬时点光源：炮口焰和爆炸在地上、车体上投下的那一闪
struct FlashPulse {
    QVector3D pos;
    QVector3D color;
    float life = 0.0f;
    float maxLife = 0.11f;
    float power = 1.0f;
    float range = 40.0f;
};

struct Wreck {
    QString id;
    QVector3D pos;
    float yaw = 0.0f;
    float turretYaw = 0.0f;
    int model = 0;
    float life = 6.0f;
    float smoke = 0.0f;   // 冒烟节拍
    float fall = 0.0f;    // 步兵倒地进度
};

struct OrderMark {
    QVector3D pos;
    float life = 0.0f;
};

constexpr int kUnitModelCount = 12;
const float kUnitSize[kUnitModelCount] = {16.5f, 16.0f, 15.5f, 16.0f, 15.0f, 18.0f, 4.6f, 4.6f, 31.0f, 10.8f, 14.5f, 10.5f};
// 每个兵种模型局部的“车头”轴：0=+X, 1=-X, 2=+Z, 3=-Z。
// 程序化模型统一车头朝 +X（0）；飞机沿用导出时的 +X，无人机 -Z。
constexpr int kUnitForwardAxis[kUnitModelCount] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0};

// 世界朝向 heading（0=+X，逆时针为正）换算为实例绕 Y 的旋转角 φ。
inline float modelYawFor(int modelIdx, float headingDeg)
{
    const int m = qBound(0, modelIdx, kUnitModelCount - 1);
    float phi = 0.0f;
    switch (kUnitForwardAxis[m]) {
    case 0: phi = -headingDeg; break;
    case 1: phi = 180.0f - headingDeg; break;
    case 2: phi = 90.0f - headingDeg; break;
    default: phi = 270.0f - headingDeg; break;
    }
    while (phi < 0.0f) phi += 360.0f;
    while (phi >= 360.0f) phi -= 360.0f;
    return phi;
}
const bool kUnitAir[kUnitModelCount] = {false, false, false, false, false, false, false, false, true, true, false, false};

// 阴影贴图边长。2048 在 700 单位见方的光照包围盒里约为 0.35 单位/texel，
// 配合 3x3 PCF 足够盖住坦克大小的投影，又不至于在集显上太贵。
constexpr int kShadowSize = 2048;

// ================= 主控件 =================

class BattleView : public QOpenGLWidget, public BattleScene, protected QOpenGLFunctions_3_3_Core {
public:
    explicit BattleView(QWidget *parent = nullptr) : QOpenGLWidget(parent) {
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setMinimumSize(480, 300);
        m_clock.start();
        m_frameTimer = new QTimer(this);
        m_frameTimer->setInterval(16);
        connect(m_frameTimer, &QTimer::timeout, this, &BattleView::onFrame);
        m_frameTimer->start();
        terrain::build();
    }

    ~BattleView() override {
        makeCurrent();
        m_worldProg.removeAllShaders();
        m_waterProg.removeAllShaders();
        m_quadProg.removeAllShaders();
        m_billboardProg.removeAllShaders();
        m_skyProg.removeAllShaders();
        m_overlayProg.removeAllShaders();
        m_shadowProg.removeAllShaders();
        m_brightProg.removeAllShaders();
        m_blurProg.removeAllShaders();
        m_compositeProg.removeAllShaders();
        if (m_fxTex != 0) {
            glDeleteTextures(1, &m_fxTex);
        }
        if (m_groundTex != 0) {
            glDeleteTextures(1, &m_groundTex);
            m_groundTex = 0;
        }
        if (m_visTex != 0) {
            glDeleteTextures(1, &m_visTex);
        }
        destroyRenderTargets();
        doneCurrent();
    }

    // ---------- BattleScene ----------

    QWidget *widget() override { return this; }

    void setUnitsSilent() override { m_silentUnits = true; }

    void setUnits(const std::vector<SimUnit> &units) override {
        QSet<QString> seen;
        for (const SimUnit &u : units) seen.insert(u.id);
        const bool silent = m_silentUnits;
        m_silentUnits = false;
        if (silent) {
            m_ru.clear();
            for (size_t i = 0; i < m_wrecks.size();) {
                if (!seen.contains(m_wrecks[i].id)) m_wrecks.erase(m_wrecks.begin() + long(i));
                else ++i;
            }
        }
        m_ru.reserve(int(units.size()) * 2);
        for (const SimUnit &u : units) {
            seen.insert(u.id);
            auto it = m_ru.find(u.id);
            if (it == m_ru.end()) {
                RenderUnit r;
                r.id = u.id;
                r.pos = terrain::ground(u.pos.x(), u.pos.z());
                r.goal = r.pos;
                r.yaw = u.heading;
                r.yawGoal = u.heading;
                r.turretYaw = u.heading;
                r.turretYawGoal = u.heading;
                r.model = u.model;
                r.side = u.side;
                r.hp = u.hp;
                r.maxHp = u.maxHp;
                r.ammo = u.ammo;
                r.type = u.type;
                r.displayName = u.displayName;
                r.range = u.range;
                r.sight = u.sight;
                r.support = u.support;
                r.targetId = u.targetId;
                r.targetPos = u.targetPos;
                r.hasTargetPos = u.hasTargetPos;
                r.inForest = u.inForest;
                r.forestDetected = u.forestDetected;
                r.speed = 0.0f;
                r.shotsFired = u.shotsFired;   // 新出场的单位不用补画之前的开火
                it = m_ru.insert(u.id, r);
            } else {
                RenderUnit &r = it.value();
                const QVector3D g = terrain::ground(u.pos.x(), u.pos.z());
                r.speed = (g - r.pos).length();
                r.goal = g;
                r.yawGoal = u.heading;
                r.model = u.model;
                r.side = u.side;
                r.hp = u.hp;
                r.maxHp = u.maxHp;
                r.ammo = u.ammo;
                r.type = u.type;
                r.displayName = u.displayName;
                r.range = u.range;
                r.sight = u.sight;
                r.targetId = u.targetId;
                r.targetPos = u.targetPos;
                r.hasTargetPos = u.hasTargetPos;
                r.inForest = u.inForest;
                r.forestDetected = u.forestDetected;
                // 快照里累计开火次数增加了，就排上一轮齐射特效
                if (u.shotsFired > r.shotsFired) {
                    r.pendingShots = qMin(2, r.pendingShots + (u.shotsFired - r.shotsFired));
                    r.shotsFired = u.shotsFired;
                }
                r.alive = true;
            }
        }
        // 消失的单位：爆炸 + 残骸
        QStringList gone;
        for (auto it = m_ru.begin(); it != m_ru.end(); ++it) {
            if (!seen.contains(it.key())) {
                gone.append(it.key());
            }
        }
        for (const QString &id : gone) {
            const RenderUnit r = m_ru.value(id);
            if (!silent) spawnExplosion(r.pos + QVector3D(0, 2.0f, 0), 1.25f);
            Wreck w;
            w.id = id;
            w.pos = r.pos;
            w.yaw = r.yaw;
            w.turretYaw = r.turretYaw;
            w.model = r.model;
            if (r.model == 6 || r.model == 7) { w.life = 2.2f; }
            m_wrecks.push_back(w);
            m_ru.remove(id);
            m_fireCd.remove(id);
        }
        // 记下每个射手的瞄准点：目标可能在同一刷新里被打掉，特效仍要打向它最后的位置。
        for (const SimUnit &u : units) {
            const auto it = m_ru.find(u.id);
            if (it == m_ru.end() || u.targetId.isEmpty()) {
                continue;
            }
            const auto tit = m_ru.constFind(u.targetId);
            if (tit == m_ru.constEnd()) {
                continue;
            }
            RenderUnit &r = it.value();
            const int tm = qBound(0, tit.value().model, kUnitModelCount - 1);
            r.aimPoint = tit.value().pos + QVector3D(0, kUnitSize[tm] * 0.35f, 0);
            r.hasAim = true;
        }
        for (const QString &id : m_selection) {
            if (!m_ru.contains(id)) {
                continue;
            }
        }
        invalidateFog();
        m_dirty = true;
    }

    void setFogEnabled(bool on) override {
        if (m_fog == on) {
            return;
        }
        m_fog = on;
        invalidateFog();
        m_dirty = true;
    }
    bool fogEnabled() const override { return m_fog; }
    void clearFogMemory() override {
        std::fill(m_seen.begin(), m_seen.end(), 0);
        invalidateFog();
    }
    void setLaneGuide(bool on) override { m_laneGuide = on; m_dirty = true; }
    bool unitVisibleById(const QString &id) const override {
        auto it = m_ru.constFind(id);
        return it != m_ru.constEnd() && unitVisible(it.value());
    }

    void setDeployMode(bool on) override {
        m_deploy = on;   // 视野不在这里动：是否开迷雾由主窗口按按钮状态决定
        m_dirty = true;
    }

    void setOnPick(std::function<void(const QString &)> f) override { m_onPick = std::move(f); }
    void setOnGroundClick(std::function<void(const QVector3D &)> f) override {
        m_onGroundClick = std::move(f);
    }
    void setOnGroundRightClick(std::function<void(const QVector3D &)> f) override {
        m_onGroundRightClick = std::move(f);
    }
    void setOnGroundOrder(std::function<void(const QVector3D &)> f) override {
        m_onGroundOrder = std::move(f);
    }
    void setOnBoxSelect(std::function<void(const QStringList &)> f) override {
        m_onBoxSelect = std::move(f);
    }
    void setOnTogglePlay(std::function<void()> f) override { m_onTogglePlay = std::move(f); }
    void setDeployPreview(int modelIndex) override {
        m_previewModel = modelIndex;
        m_dirty = true;
    }
    int deployPreviewModel() const override { return m_previewModel; }
    float modelSightRadius(int modelIndex) const override { return sightOfModel(qBound(0, modelIndex, kUnitModelCount - 1)); }
    void setTargetingMode(bool on) override {
        m_targetingMode = on;
        if (!on) { m_targetPreviewId.clear(); }
        m_dirty = true;
    }
    void setOrderPath(const std::vector<QVector3D> &path, const QString &unitId) override {
        m_orderPath = path;
        m_orderPathUnitId = unitId;
        m_orderPathLife = 4.5f;
        m_dirty = true;
    }
    void setForestReveal(bool on) override {
        m_forestReveal = on;
        m_dirty = true;
    }

    void requestUpdate() override { m_dirty = true; }
    QImage grab() override { return grabFramebuffer(); }

    void addShot(const QVector3D &from, const QVector3D &to) override {
        Projectile p;
        p.from = from;
        p.to = to;
        p.duration = 0.32f;
        p.kind = 0;
        p.width = 2.2f;
        p.head = 7.0f;
        p.color = QVector3D(1.0f, 0.86f, 0.42f);
        m_shots.push_back(p);
        spawnMuzzle(from, (to - from).normalized(), 0.7f, false);
    }

    void addExplosion(const QVector3D &pos) override { spawnExplosion(pos, 1.0f); }

    QPoint projectToScreen(const QVector3D &world) override {
        if (!m_hasVP) {
            return QPoint(-1, -1);
        }
        const QVector4D clip = m_lastVP * QVector4D(world, 1.0f);
        if (std::fabs(clip.w()) < 1e-5f) {
            return QPoint(-1, -1);
        }
        const QVector3D ndc = clip.toVector3DAffine();
        return QPoint(int((ndc.x() * 0.5f + 0.5f) * width()), int((1.0f - (ndc.y() * 0.5f + 0.5f)) * height()));
    }

    void setDeployCells(const std::vector<QVector3D> &freeCells) override {
        m_deployCells = freeCells;
        m_deployKeys.clear();
        for (const QVector3D &c : freeCells) {
            m_deployKeys.insert(cellKey(c.x(), c.z()));
        }
        m_dirty = true;
    }

    void setMineFields(const std::vector<QVector3D> &centers, float radius) override {
        m_mineCenters = centers;
        m_mineRadius = radius > 1.0f ? radius : 1.0f;
        m_dirty = true;
    }

    void setBaseAreas(const std::vector<QVector3D> &centers, float radius) override {
        m_baseCenters = centers;
        m_baseRadius = radius > 1.0f ? radius : 1.0f;
        m_dirty = true;
    }

    void setSelected(const QString &id) override {
        m_selection.clear();
        if (!id.isEmpty()) {
            m_selection.append(id);
        }
        m_dirty = true;
    }

    void setSelection(const QStringList &ids) override {
        m_selection = ids;
        m_dirty = true;
    }

    void focusOn(const QString &id) override {
        if (m_ru.contains(id)) {
            m_targetGoal = m_ru.value(id).pos;
            m_targetGoal.setY(0.0f);
        }
    }

    void focusAt(const QVector3D &world) override {
        m_targetGoal = QVector3D(world.x(), 0.0f, world.z());
    }

    void setCameraZoom(float zoom) override { m_zoomGoal = qBound(10.0f, zoom, 170.0f); }

    QVector3D cameraCenter() const override { return m_target; }
    float cameraHalfHeight() const override { return m_zoom; }
    float cameraYawDegrees() const override { return m_yaw; }
    void setViewSide(Side side) override {
        if (m_friendly != side) {
            // 换阵营视角时清空“已探索”记忆，否则上一方看到的区域会一直半亮
            if (!m_seen.empty()) {
                std::fill(m_seen.begin(), m_seen.end(), 0);
            }
        }
        m_friendly = side;
        invalidateFog();
    }

protected:
    void initializeGL() override {
        initializeOpenGLFunctions();
        const char *ver = (const char *)glGetString(GL_VERSION);
        qInfo("GL: %s", ver ? ver : "?");

        m_worldProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec3 aColor;
layout(location=3) in vec4 iPosYaw;
layout(location=4) in vec4 iScaleCol;
uniform mat4 uVP;
uniform float uScaleMul;
uniform float uInfantry;
uniform float uWalk;
uniform float uWalkAmp;
uniform float uDeath;
uniform float uAim;
uniform float uRecoilInf;
out vec3 vN; out vec3 vC; out vec3 vW; out vec3 vObj;
void main(){
  float c=cos(radians(iPosYaw.w)), s=sin(radians(iPosYaw.w));
  vec3 ap = aPos;
  if (uInfantry > 0.5) {
    // 死亡：绕脚底前倾倒地，0.65 秒完成。
    if (uDeath > 0.001) {
      float ang = uDeath * 1.55;
      float ca = cos(ang);
      float sa = sin(ang);
      float x0 = ap.x;
      float y0 = ap.y;
      ap.x = ca * x0 - sa * y0;
      ap.y = max(0.015, sa * x0 + ca * y0);
    }
    // 归一化模型空间：腿在 y<0.45，手臂在 y 0.5~0.85 且 |z|>0.12。
    float leg = 1.0 - smoothstep(0.34, 0.46, aPos.y);
    float arm = smoothstep(0.48, 0.56, aPos.y) * (1.0 - smoothstep(0.80, 0.90, aPos.y))
              * smoothstep(0.10, 0.16, abs(aPos.z));
    float side = aPos.z >= 0.0 ? 0.0 : 3.14159265;
    float legPhase = uWalk + side;
    float armPhase = legPhase + 3.14159265;
    ap.x += (sin(legPhase) * 0.095 * leg + sin(armPhase) * 0.065 * arm) * uWalkAmp * (1.0 - uDeath);
    // 瞄准时身体略前倾、后坐时上身向后顿一下。
    float upper = smoothstep(0.42, 0.58, aPos.y) * (1.0 - uDeath);
    ap.x += (0.012 * uAim - 0.030 * uRecoilInf) * upper;
    ap.y += 0.006 * uAim * upper;
  }
  vec3 p = vec3(c*ap.x + s*ap.z, ap.y, -s*ap.x + c*ap.z) * (iScaleCol.x * uScaleMul) + iPosYaw.xyz;
  vec3 n = vec3(c*aNormal.x + s*aNormal.z, aNormal.y, -s*aNormal.x + c*aNormal.z);
  vN = n;
  float instJitter = fract(sin(dot(iPosYaw.xz, vec2(12.9898, 78.233))) * 43758.5453);
  vC = aColor * iScaleCol.yzw * (0.92 + 0.16 * instJitter);
  vW = p;
  vObj = ap * (iScaleCol.x * uScaleMul);
  gl_Position = uVP * vec4(p, 1.0);
}
)");
        m_worldProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec3 vN; in vec3 vC; in vec3 vW; in vec3 vObj;
uniform vec3 uSunDir; uniform vec3 uSunColor;
uniform vec3 uSkyColor; uniform vec3 uGroundColor; uniform vec3 uHazeColor;
uniform vec3 uCamPos;
uniform sampler2D uVis;
uniform sampler2D uGround;
uniform sampler2DShadow uShadow;
uniform mat4 uLightVP;
uniform float uShadowTexel;
uniform vec2 uMapMin; uniform vec2 uMapSize;
uniform float uFogOn;
uniform float uTime;
uniform float uAlpha;
uniform float uDetail;
uniform float uVehicle;
uniform vec4 uOverride;
uniform vec3 uFlashPos;
uniform vec3 uFlashColor;
uniform float uFlashPower;
uniform float uFlashRange;
out vec4 FragColor;
float hash21(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise2(vec2 p){
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float a = hash21(i), b = hash21(i + vec2(1.0, 0.0));
  float c = hash21(i + vec2(0.0, 1.0)), d = hash21(i + vec2(1.0, 1.0));
  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
float shadowAt(vec3 wp, vec3 n){
  vec4 lp = uLightVP * vec4(wp + n * 0.85, 1.0);
  vec3 sp = lp.xyz / lp.w * 0.5 + 0.5;
  if (sp.x < 0.0 || sp.x > 1.0 || sp.y < 0.0 || sp.y > 1.0 || sp.z > 1.0) return 1.0;
  float z = sp.z - 0.0009;
  float s = 0.0;
  for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x)
      s += texture(uShadow, vec3(sp.xy + vec2(x, y) * uShadowTexel, z));
  return s / 9.0;
}
void main(){
  if (uOverride.a > 0.5) { FragColor = vec4(uOverride.rgb, 1.0); return; }
  vec3 n = normalize(vN);
  float ndl = max(dot(n, uSunDir), 0.0);
  float sh = shadowAt(vW, n);
  vec3 amb = mix(uGroundColor, uSkyColor, n.y * 0.5 + 0.5);
  vec3 col = vC * (amb + uSunColor * ndl * sh);
  // 载具补一盏弱补光：背光面只剩环境光会黑成一整块，看不出形体
  col += vC * (0.15 * (uVehicle > 0.5 ? 1.0 : 0.0));
  // 植被/建筑也给一点环境补光，树干和树冠背光面不至于纯黑
  col += vC * (0.10 * (uDetail < 0.5 && uVehicle < 0.5 ? 1.0 : 0.0));
  // 炮口焰/爆炸的瞬时点光：车体、地面和植被被照亮一瞬，是战斗质感的一半
  if (uFlashPower > 0.001) {
    vec3 fd = uFlashPos - vW;
    float fdist = length(fd);
    float att = clamp(1.0 - fdist / max(1.0, uFlashRange), 0.0, 1.0);
    att *= att;
    float fnl = max(dot(n, fd / max(fdist, 0.001)), 0.0) * 0.7 + 0.3;
    col += vC * uFlashColor * (uFlashPower * att * fnl);
  }
  if (uDetail > 0.5) {
    float g = vnoise2(vW.xz * 0.85) * 0.55 + vnoise2(vW.xz * 3.1) * 0.30 + vnoise2(vW.xz * 7.3) * 0.15;
    col *= 0.87 + 0.26 * g;
    // 三平面细节贴图：坡面上按法线权重混三个投影，避免拉伸
    vec3 tw = abs(n);
    tw /= (tw.x + tw.y + tw.z + 0.0001);
    const float scale = 0.055;
    vec3 gt = texture(uGround, vW.zy * scale).rgb * tw.x
            + texture(uGround, vW.xz * scale).rgb * tw.y
            + texture(uGround, vW.xy * scale).rgb * tw.z;
    vec3 gf = texture(uGround, vW.xz * 0.23 + vec2(0.37, 0.61)).rgb;
    col *= 0.80 + 0.34 * gt.r;
    col *= 1.0 + (gt.g - 0.45) * 0.30 + (gf.g - 0.45) * 0.16;
    col += vec3(0.020, 0.026, 0.010) * smoothstep(0.55, 1.0, gt.b) * 0.9;
    float speck = smoothstep(0.80, 0.96, vnoise2(vW.xz * 5.5));
    col += vec3(0.018, 0.032, 0.006) * speck;
  }
  vec3 viewDir = normalize(uCamPos - vW);
  float metal = uVehicle > 0.5 ? 1.0 : 0.0;
  vec3 mat = mix(vW, vObj, metal);
  float grime = vnoise2(mat.xz * 2.1) * 0.55 + vnoise2(mat.xz * 6.4) * 0.45;
  col *= mix(1.0, 0.80 + 0.34 * grime, metal);
  float seam = smoothstep(0.045, 0.0, abs(fract(mat.y * 2.4 + mat.x * 0.03) - 0.5));
  col *= 1.0 - 0.16 * metal * seam;
  float camo = smoothstep(0.52, 0.68, vnoise2(mat.xz * 3.6 + mat.y * 1.9));
  col = mix(col, col * vec3(0.64, 0.69, 0.58), camo * 0.36 * metal);
  vec3 halfDir = normalize(viewDir + uSunDir);
  float spec = pow(max(dot(n, halfDir), 0.0), 46.0) * 0.50 * metal * sh;
  float fres = pow(1.0 - max(dot(n, viewDir), 0.0), 4.0);
  float rim = pow(1.0 - max(dot(n, viewDir), 0.0), 3.0);
  col += uSunColor * spec + uSunColor * fres * (0.07 * metal * sh);
  col += uSunColor * rim * (0.05 + 0.05 * metal) * (0.35 + 0.65 * sh);
  if (uFogOn > 0.5) {
    vec2 uv = (vW.xz - uMapMin) / uMapSize;
    float vis = texture(uVis, uv).r;
    // 三条边界都用低频噪声抖开，避免迷雾边缘露出规则的圆形插值带
    float n = vnoise2(vW.xz * 0.052 + vec2(uTime * 0.040, 0.0)) * 0.62
            + vnoise2(vW.xz * 0.163) * 0.38;
    float lit = smoothstep(0.34, 0.68, vis + (n - 0.5) * 0.40);
    float mem = smoothstep(0.08, 0.38, vis + (n - 0.5) * 0.30);
    // 记忆区（看过但当前没视野）：压暗、去饱和、偏冷蓝
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    vec3 memory = mix(vec3(lum), col, 0.55) * 0.50 + vec3(0.028, 0.040, 0.050);
    // 未探索：冷灰蓝雾幕，慢速流动的云层，地面只透一点点轮廓
    float drift = vnoise2(vW.xz * 0.011 + vec2(uTime * 0.013, uTime * 0.008)) * 0.7
                + vnoise2(vW.xz * 0.031 - vec2(uTime * 0.020, 0.0)) * 0.3;
    vec3 shroud = vec3(0.040, 0.049, 0.062) + vec3(0.030, 0.036, 0.048) * drift;
    shroud += col * 0.055;
    col = mix(mix(shroud, memory, mem), col, lit);
  }
  float d = length(vW.xz - uCamPos.xz);
  col = mix(col, uHazeColor * 0.85, clamp((d - 420.0) / 760.0, 0.0, 0.48));
  FragColor = vec4(col, uAlpha);
}
)");
        m_worldProg.link();

        m_waterProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
uniform mat4 uVP;
out vec3 vW;
void main(){ vW = aPos; gl_Position = uVP * vec4(aPos, 1.0); }
)");
        m_waterProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec3 vW;
uniform float uTime;
uniform vec3 uSunDir; uniform vec3 uSunColor; uniform vec3 uSkyColor; uniform vec3 uHazeColor;
uniform vec3 uCamPos;
out vec4 FragColor;
void main(){
  vec2 p = vW.xz;
  float w = sin(p.x * 1.7 + uTime * 1.9) * 0.5
          + sin(p.y * 2.3 - uTime * 1.4) * 0.35
          + sin((p.x + p.y) * 1.1 + uTime * 0.8) * 0.25
          + sin((p.x - p.y) * 3.7 - uTime * 2.2) * 0.12;
  vec3 n = normalize(vec3(w * 0.020, 1.0, w * 0.016));
  vec3 viewDir = normalize(uCamPos - vW);
  float fres = pow(1.0 - max(dot(n, viewDir), 0.0), 3.0);
  vec3 deep = vec3(0.028, 0.085, 0.105);
  vec3 shallow = vec3(0.065, 0.175, 0.195);
  vec3 col = mix(deep, shallow, 0.55 + 0.12 * w);
  col = mix(col, uSkyColor * 0.72, 0.10 + 0.30 * fres);
  float spec = pow(max(dot(reflect(-uSunDir, n), viewDir), 0.0), 220.0);
  col += uSunColor * spec * 0.35;
  float d = length(vW.xz - uCamPos.xz);
  col = mix(col, uHazeColor, clamp((d - 430.0) / 720.0, 0.0, 0.42));
  FragColor = vec4(col, 0.94);
}
)");
        m_waterProg.link();

        m_quadProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
#version 330 core
layout(location=0) in vec2 aQuad;
layout(location=1) in vec4 iA;
layout(location=2) in vec4 iB;
layout(location=3) in vec4 iC;
uniform mat4 uVP;
out vec2 vUV; out vec4 vColor;
void main(){
  float c = cos(iC.y), s = sin(iC.y);
  vec2 q = vec2(aQuad.x * c - aQuad.y * s, aQuad.x * s + aQuad.y * c);
  vec3 p = iA.xyz + vec3(q.x * iA.w, 0.0, q.y * iC.x);
  vec2 tile = vec2(mod(iC.z, 3.0), floor(iC.z / 3.0 + 0.001));
  vUV = (aQuad + 0.5) / 3.0 + tile / 3.0;
  vColor = iB;
  gl_Position = uVP * vec4(p, 1.0);
}
)");
        m_quadProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec2 vUV; in vec4 vColor;
uniform sampler2D uTex;
out vec4 FragColor;
void main(){
  float a = texture(uTex, vUV).a;
  FragColor = vec4(vColor.rgb, vColor.a * a);
}
)");
        m_quadProg.link();

        m_billboardProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
#version 330 core
layout(location=0) in vec2 aQuad;
layout(location=1) in vec4 iA;
layout(location=2) in vec4 iB;
layout(location=3) in vec4 iC;
uniform mat4 uVP;
uniform vec3 uRight; uniform vec3 uUp;
out vec2 vUV; out vec4 vColor;
void main(){
  float c = cos(iC.y), s = sin(iC.y);
  vec2 q = vec2(aQuad.x * c - aQuad.y * s, aQuad.x * s + aQuad.y * c);
  vec3 p = iA.xyz + uRight * q.x * iA.w + uUp * q.y * iC.x;
  vec2 tile = vec2(mod(iC.z, 3.0), floor(iC.z / 3.0 + 0.001));
  vUV = (aQuad + 0.5) / 3.0 + tile / 3.0;
  vColor = iB;
  gl_Position = uVP * vec4(p, 1.0);
}
)");
        m_billboardProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec2 vUV; in vec4 vColor;
uniform sampler2D uTex;
out vec4 FragColor;
void main(){
  float a = texture(uTex, vUV).a;
  FragColor = vec4(vColor.rgb, vColor.a * a);
}
)");
        m_billboardProg.link();

        m_skyProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
#version 330 core
layout(location=0) in vec2 aPos;
out vec2 vUV;
void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }
)");
        m_skyProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec2 vUV;
uniform vec3 uSunDir;
out vec4 FragColor;
void main(){
  vec3 horizon = vec3(0.72, 0.78, 0.83);
  vec3 zenith = vec3(0.24, 0.42, 0.62);
  float t = pow(clamp(vUV.y, 0.0, 1.0), 0.8);
  vec3 col = mix(horizon, zenith, t);
  vec3 dir = normalize(vec3(vUV.x * 2.0 - 1.0, vUV.y * 1.6, 0.7));
  float sun = max(dot(dir, uSunDir), 0.0);
  col += vec3(1.0, 0.92, 0.78) * pow(sun, 220.0) * 1.2;
  col += vec3(1.0, 0.85, 0.62) * pow(sun, 9.0) * 0.10;
  FragColor = vec4(col, 1.0);
}
)");
        m_skyProg.link();

        m_overlayProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
#version 330 core
layout(location=0) in vec2 aPos;
uniform vec4 uColor;
out vec4 vC;
void main(){ vC = uColor; gl_Position = vec4(aPos, 0.0, 1.0); }
)");
        m_overlayProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec4 vC; out vec4 FragColor;
void main(){ FragColor = vC; }
)");
        m_overlayProg.link();

        // ---- 阴影与后期 ----
        m_shadowProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=3) in vec4 iPosYaw;
layout(location=4) in vec4 iScaleCol;
uniform mat4 uLightVP;
uniform float uScaleMul;
void main(){
  float c=cos(radians(iPosYaw.w)), s=sin(radians(iPosYaw.w));
  vec3 p = vec3(c*aPos.x + s*aPos.z, aPos.y, -s*aPos.x + c*aPos.z) * (iScaleCol.x * uScaleMul) + iPosYaw.xyz;
  gl_Position = uLightVP * vec4(p, 1.0);
}
)");
        m_shadowProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
void main(){}
)");
        m_shadowProg.link();

        const char *postVert = R"(
#version 330 core
layout(location=0) in vec2 aPos;
out vec2 vUV;
void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }
)";
        m_brightProg.addShaderFromSourceCode(QOpenGLShader::Vertex, postVert);
        m_brightProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uScene;
uniform float uThreshold;
out vec4 FragColor;
void main(){
  vec3 c = texture(uScene, vUV).rgb;
  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
  float k = smoothstep(uThreshold, uThreshold + 0.55, l);
  FragColor = vec4(c * k, 1.0);
}
)");
        m_brightProg.link();

        m_blurProg.addShaderFromSourceCode(QOpenGLShader::Vertex, postVert);
        m_blurProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uTexel;
uniform vec2 uDir;
out vec4 FragColor;
void main(){
  vec2 d = uTexel * uDir;
  vec3 c = texture(uTex, vUV).rgb * 0.227027;
  c += (texture(uTex, vUV + d * 1.384615).rgb + texture(uTex, vUV - d * 1.384615).rgb) * 0.316216;
  c += (texture(uTex, vUV + d * 3.230769).rgb + texture(uTex, vUV - d * 3.230769).rgb) * 0.070270;
  FragColor = vec4(c, 1.0);
}
)");
        m_blurProg.link();

        m_compositeProg.addShaderFromSourceCode(QOpenGLShader::Vertex, postVert);
        m_compositeProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform vec2 uTexel;
uniform float uTime;
uniform float uBloomStrength;
uniform float uExposure;
out vec4 FragColor;
const vec3 LUMA = vec3(0.299, 0.587, 0.114);
vec3 aces(vec3 x){ return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
vec3 graded(vec3 c){
  c *= uExposure;
  c = aces(c);
  float l = dot(c, LUMA);
  c = mix(vec3(l), c, 0.94);
  c = (c - 0.5) * 1.05 + 0.5;
  c += vec3(-0.010, 0.002, 0.016) * (1.0 - l);
  c *= vec3(1.035, 1.0, 0.965);
  return clamp(c, 0.0, 1.0);
}
vec3 fetch(vec2 uv){
  vec3 c = texture(uScene, uv).rgb;
  vec3 b = texture(uBloom, uv).rgb;
  return graded(c + b * uBloomStrength);
}
float luma(vec3 c){ return dot(c, LUMA); }
float hash(vec2 p){ return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
void main(){
  vec2 uv = vUV;
  vec3 c = fetch(uv);
  float lM = luma(c);
  float lN = luma(fetch(uv + vec2(0.0, uTexel.y)));
  float lS = luma(fetch(uv - vec2(0.0, uTexel.y)));
  float lE = luma(fetch(uv + vec2(uTexel.x, 0.0)));
  float lW = luma(fetch(uv - vec2(uTexel.x, 0.0)));
  float lMin = min(lM, min(min(lN, lS), min(lE, lW)));
  float lMax = max(lM, max(max(lN, lS), max(lE, lW)));
  if (lMax - lMin > 0.055) {
    vec2 dir = vec2(-((lN + lS) - 2.0 * lM), (lE + lW) - 2.0 * lM);
    dir = clamp(dir * 4.0, vec2(-2.0), vec2(2.0)) * uTexel;
    vec3 a = 0.5 * (fetch(uv + dir * 0.5) + fetch(uv - dir * 0.5));
    vec3 b = 0.25 * (fetch(uv + dir) + fetch(uv - dir)) + 0.5 * a;
    c = mix(a, b, 0.35);
  }
  vec2 q = uv - 0.5;
  c *= 1.0 - dot(q, q) * 0.42;
  c += (hash(gl_FragCoord.xy + fract(uTime) * 37.0) - 0.5) * 0.018;
  FragColor = vec4(c, 1.0);
}
)");
        m_compositeProg.link();

        // ---- 纹理 ----
        m_fxTex = makeFxAtlas(this);
        m_groundTex = makeGroundTex(this);

        m_visW = 160;
        m_visH = 96;
        m_vis.assign(size_t(m_visW) * m_visH, 0.0f);
        m_seen.assign(size_t(m_visW) * m_visH, 0);
        glGenTextures(1, &m_visTex);
        glBindTexture(GL_TEXTURE_2D, m_visTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, m_visW, m_visH, 0, GL_RED, GL_FLOAT, m_vis.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        // ---- 模型 ----
        struct PropDef {
            const char *path;
        };
        const PropDef propDefs[10] = {
            {nullptr},                    {"models/props/v_rock.obj"},  {"models/props/v_house.obj"},
            {"models/props/v_grass.obj"}, {"models/props/v_bush.obj"},  {"models/props/house2.obj"},
            {"models/props/house3.obj"},  {"models/props/barrel.obj"},  {"models/props/crate.obj"},
            {"models/props/fence.obj"},
        };
        for (int i = 0; i < 10; ++i) {
            if (!propDefs[i].path) {
                continue;
            }
            loadObj(asset(QString::fromLatin1(propDefs[i].path)), m_propModels[i]);
        }
        // 三种树：阔叶两种姿态、针叶、枯树。原来的 v_tree.obj 是一整团糊在一起的
        // 低模，换成分叉树干 + 分离树冠之后，顺光逆光都能看出层次。
        {
            struct TreeSpec {
                int model;
                int kind;   // 0 阔叶 1 针叶 2 枯树
                unsigned seed;
            };
            const TreeSpec trees[] = {
                {0, 0, 3u}, {10, 1, 7u}, {11, 2, 11u}, {12, 0, 19u},
            };
            for (const TreeSpec &t : trees) {
                VBuild b;
                if (t.kind == 0) {
                    buildBroadleaf(b, t.seed);
                } else if (t.kind == 1) {
                    buildConifer(b, t.seed);
                } else {
                    buildDeadTree(b, t.seed);
                }
                VBuild empty;
                Rig none;
                MeshData unused;
                finishVehicle(b, empty, none, none, m_propModels[size_t(t.model)], unused);
            }
        }

        // 地面载具和步兵全用程序化模型：车体/炮塔分开，炮塔能独立转向。
        // 飞机和无人机还是 OBJ（空中单位，暂时没有炮塔需求）。
        auto buildUnitModel = [this](int model, void (*fn)(VBuild &, VBuild &, Rig &)) {
            VBuild hull;
            VBuild turret;
            Rig rigIn;
            fn(hull, turret, rigIn);
            finishVehicle(hull, turret, rigIn, m_vehicleRig[size_t(model)],
                          m_unitModels[size_t(model)], m_turretModels[size_t(model)]);
        };
        buildUnitModel(0, buildTank);
        buildUnitModel(1, buildApc);
        buildUnitModel(2, buildArtillery);
        buildUnitModel(3, buildMlrs);
        buildUnitModel(4, buildSam);
        buildUnitModel(5, buildRadar);
        // 步兵 / 工兵：只有一块身体网格，没有炮塔
        {
            VBuild body;
            VBuild empty;
            Rig none;
            buildSoldier(body, QVector3D(0.20f, 0.23f, 0.14f), false);
            finishVehicle(body, empty, none, m_vehicleRig[6], m_unitModels[6], m_turretModels[6]);
            body.v.clear();
            body.idx.clear();
            buildSoldier(body, QVector3D(0.26f, 0.24f, 0.16f), true);
            finishVehicle(body, empty, none, m_vehicleRig[7], m_unitModels[7], m_turretModels[7]);
        }
        loadObj(asset("models/units2/jet2.obj"), m_unitModels[8]);
        loadObj(asset("models/units2/drone.obj"), m_unitModels[9]);
        loadObj(asset("models/units2/mlrs.obj"), m_unitModels[10]);
        // 采矿队在场景里是一个单位、4 个小人：4 套工装矿工并排拼成一个网格。
        {
            VBuild crew;
            VBuild empty;
            Rig none;
            const float off[4][2] = {{0.58f, 0.00f}, {-0.26f, 0.36f}, {-0.26f, -0.36f}, {-0.82f, 0.00f}};
            for (int i = 0; i < 4; ++i) {
                VBuild one;
                buildMiner(one);
                appendShifted(crew, one, off[i][0], off[i][1]);
            }
            finishVehicle(crew, empty, none, m_vehicleRig[11], m_unitModels[11], m_turretModels[11]);
        }
        loadObj(asset("models/mtn/mountains.obj"), m_bigMtn);
        loadObj(asset("models/mtn/mountain.obj"), m_smallMtn);

        // 地图外的地面裙边在 buildTerrain() 之后按地形最低点生成，见 buildSkirt()。

        // 单位立方体
        {
            const float v[] = {
                // 位置, 法线, 颜色
                -0.5f, 0,0.5f, 0,1,0, 1,1,1,   0.5f,0,0.5f, 0,1,0, 1,1,1,   0.5f,0,-0.5f, 0,1,0, 1,1,1,
                -0.5f, 0,0.5f, 0,1,0, 1,1,1,   0.5f,0,-0.5f, 0,1,0, 1,1,1,  -0.5f,0,-0.5f, 0,1,0, 1,1,1,
                -0.5f, 1,0.5f, 0,1,0, 1,1,1,   0.5f,1,-0.5f, 0,1,0, 1,1,1,   0.5f,1,0.5f, 0,1,0, 1,1,1,
                -0.5f, 1,0.5f, 0,1,0, 1,1,1,  -0.5f,1,-0.5f, 0,1,0, 1,1,1,   0.5f,1,-0.5f, 0,1,0, 1,1,1,
                -0.5f, 0,-0.5f, 0,1,0, 1,1,1,  0.5f,0,-0.5f, 0,1,0, 1,1,1,   0.5f,1,-0.5f, 0,1,0, 1,1,1,
                -0.5f, 0,-0.5f, 0,1,0, 1,1,1,  0.5f,1,-0.5f, 0,1,0, 1,1,1,  -0.5f,1,-0.5f, 0,1,0, 1,1,1,
                -0.5f, 0,0.5f, 0,1,0, 1,1,1,   0.5f,1,0.5f, 0,1,0, 1,1,1,   0.5f,0,0.5f, 0,1,0, 1,1,1,
                -0.5f, 0,0.5f, 0,1,0, 1,1,1,  -0.5f,1,0.5f, 0,1,0, 1,1,1,   0.5f,1,0.5f, 0,1,0, 1,1,1,
            };
            m_boxUnit.verts.assign(v, v + sizeof(v) / sizeof(float));
            m_boxUnit.vertexCount = int(sizeof(v) / sizeof(float)) / kVertexFloats;
        }

        // ---- 地形网格 ----
        buildTerrain();
        // 裙边必须低于地形最低点，否则会在河谷上方切出一块平板、
        // 在主画面里盖住水面，也会在阴影图里挡住整片谷地和植被。
        buildSkirt();

        // ---- 水面 ----
        {
            const std::vector<float> &wv = terrain::waterVertices();
            const std::vector<unsigned int> &wi = terrain::waterIndices();
            m_waterVao.create();
            m_waterVao.bind();
            m_waterVbo.create();
            m_waterVbo.bind();
            m_waterVbo.allocate(wv.data(), int(wv.size() * sizeof(float)));
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                                  (void *)(3 * sizeof(float)));
            m_waterIbo.create();
            m_waterIbo.bind();
            m_waterIbo.allocate(wi.data(), int(wi.size() * sizeof(unsigned int)));
            m_waterCount = int(wi.size());
        }

        // ---- 静态实例 ----
        buildStaticInstances();

        // ---- 上传几何 ----
        for (MeshData &m : m_propModels) {
            buildMesh(this, m);
        }
        for (MeshData &m : m_unitModels) {
            buildMesh(this, m);
        }
        for (MeshData &m : m_turretModels) {
            buildMesh(this, m);
        }
        buildMesh(this, m_bigMtn);
        buildMesh(this, m_smallMtn);
        buildMesh(this, m_box);
        buildMesh(this, m_terrainMesh);
        buildMesh(this, m_skirtMesh);

        // ---- 全屏三角形 ----
        {
            const float tri[] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
            m_skyVao.create();
            m_skyVao.bind();
            m_skyVbo.create();
            m_skyVbo.bind();
            m_skyVbo.allocate(tri, sizeof(tri));
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
            m_skyVao.release();
        }

        m_quadBatch.build(this);
        m_billboardBatch.build(this);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        m_glReady = true;
        m_dirty = true;
    }

    void resizeGL(int w, int h) override {
        m_aspect = float(w) / float(qMax(1, h));
        m_dirty = true;
    }

    void paintGL() override {
        if (!m_glReady) {
            return;
        }
        const qint64 now = m_clock.elapsed();
        float dt = m_lastMs > 0 ? float(now - m_lastMs) * 0.001f : 0.016f;
        m_lastMs = now;
        dt = qBound(0.0f, dt, 0.08f);
        m_time += dt;
        for (auto it = m_ru.begin(); it != m_ru.end(); ++it) {
            RenderUnit &r = it.value();
            float diff = r.yawGoal - r.yaw;
            while (diff > 180.0f) { diff -= 360.0f; }
            while (diff < -180.0f) { diff += 360.0f; }
            r.yaw += diff * qMin(1.0f, dt * 10.0f);
        }

        stepAnimation(dt);

        if (m_fogDirty) {
            recomputeFog();
        }
        if (m_visUpload) {
            glBindTexture(GL_TEXTURE_2D, m_visTex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_visW, m_visH, GL_RED, GL_FLOAT, m_vis.data());
            m_visUpload = false;
        }

        ensureRenderTargets();
        const QMatrix4x4 vp = computeViewProjection();
        m_lastVP = vp;
        m_hasVP = true;

        // 先渲阴影贴图，世界着色时按光空间采样
        drawShadowPass();

        glBindFramebuffer(GL_FRAMEBUFFER, m_sceneFbo);
        glViewport(0, 0, width(), height());
        glClearColor(0.20f, 0.23f, 0.25f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // 天空
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        m_skyProg.bind();
        m_skyProg.setUniformValue("uSunDir", m_sunDir);
        m_skyVao.bind();
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);

        // 世界
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_shadowTex);
        glActiveTexture(GL_TEXTURE0);
        m_worldProg.bind();
        m_worldProg.setUniformValue("uVP", vp);
        m_worldProg.setUniformValue("uSunDir", m_sunDir);
        m_worldProg.setUniformValue("uSunColor", QVector3D(3.10f, 2.78f, 2.24f));
        m_worldProg.setUniformValue("uSkyColor", QVector3D(0.36f, 0.44f, 0.56f));
        m_worldProg.setUniformValue("uGroundColor", QVector3D(0.15f, 0.14f, 0.12f));
        m_worldProg.setUniformValue("uHazeColor", QVector3D(0.34f, 0.37f, 0.40f));
        m_worldProg.setUniformValue("uLightVP", m_lightVP);
        m_worldProg.setUniformValue("uShadow", 1);
        m_worldProg.setUniformValue("uShadowTexel", 1.0f / float(kShadowSize));
        m_worldProg.setUniformValue("uCamPos", m_eye);
        m_worldProg.setUniformValue("uMapMin", QVector2D(terrain::kMinX, terrain::kMinZ));
        m_worldProg.setUniformValue("uMapSize", QVector2D(terrain::kMaxX - terrain::kMinX,
                                                          terrain::kMaxZ - terrain::kMinZ));
        m_worldProg.setUniformValue("uFogOn", m_fog ? 1.0f : 0.0f);
        // 炮口焰/爆炸的瞬时点光：取此刻最强的一盏
        {
            QVector3D flashPos(0.0f, 0.0f, 0.0f), flashColor(1.0f, 1.0f, 1.0f);
            float flashPower = 0.0f, flashRange = 1.0f;
            for (const FlashPulse &f : m_flashes) {
                const float k = 1.0f - qBound(0.0f, f.life / std::max(0.01f, f.maxLife), 1.0f);
                const float p = f.power * k * k;
                if (p > flashPower) {
                    flashPower = p;
                    flashPos = f.pos;
                    flashColor = f.color;
                    flashRange = f.range;
                }
            }
            m_worldProg.setUniformValue("uFlashPos", flashPos);
            m_worldProg.setUniformValue("uFlashColor", flashColor);
            m_worldProg.setUniformValue("uFlashPower", flashPower);
            m_worldProg.setUniformValue("uFlashRange", flashRange);
        }
        m_worldProg.setUniformValue("uTime", m_time);
        m_worldProg.setUniformValue("uAlpha", 1.0f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_visTex);
        m_worldProg.setUniformValue("uVis", 0);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_groundTex);
        m_worldProg.setUniformValue("uGround", 2);
        glActiveTexture(GL_TEXTURE0);
        m_worldProg.setUniformValue("uDetail", 0.0f);
        m_worldProg.setUniformValue("uVehicle", 0.0f);
        m_worldProg.setUniformValue("uScaleMul", 1.0f);
        m_worldProg.setUniformValue("uOverride", QVector4D(0,0,0,0));
        drawMesh(this, m_skirtMesh, m_skirtInst);
        m_worldProg.setUniformValue("uDetail", 1.0f);

        // 地面
        drawMesh(this, m_terrainMesh, m_terrainInstance);

        // 水面
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        m_waterProg.bind();
        m_waterProg.setUniformValue("uVP", vp);
        m_waterProg.setUniformValue("uTime", m_time);
        m_waterProg.setUniformValue("uSunDir", m_sunDir);
        m_waterProg.setUniformValue("uSunColor", QVector3D(2.40f, 2.10f, 1.70f));
        m_waterProg.setUniformValue("uSkyColor", QVector3D(0.45f, 0.56f, 0.70f));
        m_waterProg.setUniformValue("uHazeColor", QVector3D(0.34f, 0.37f, 0.40f));
        m_waterProg.setUniformValue("uCamPos", m_eye);
        if (m_waterCount > 0 && !qEnvironmentVariableIsSet("HD_NOWATER")) {
            m_waterVao.bind();
            m_waterIbo.bind();
            glDrawElements(GL_TRIANGLES, m_waterCount, GL_UNSIGNED_INT, nullptr);
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);

        // 地面贴片：部署格、选中环、残骸阴影
        {
            std::vector<float> quads;
            quads.reserve(4096);
            buildGroundQuads(quads);
            if (!quads.empty()) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDepthMask(GL_FALSE);
                m_quadProg.bind();
                m_quadProg.setUniformValue("uVP", vp);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, m_fxTex);
                m_quadProg.setUniformValue("uTex", 0);
                m_quadBatch.draw(this, quads);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
            }
        }

        // 静态模型
        m_worldProg.bind();
        m_worldProg.setUniformValue("uVP", vp);
        m_worldProg.setUniformValue("uFogOn", m_fog ? 1.0f : 0.0f);
        m_worldProg.setUniformValue("uFlashPower", 0.0f);
        m_worldProg.setUniformValue("uAlpha", 1.0f);
        m_worldProg.setUniformValue("uDetail", 0.0f);
        m_worldProg.setUniformValue("uInfantry", 0.0f);
        m_worldProg.setUniformValue("uWalk", 0.0f);
        m_worldProg.setUniformValue("uWalkAmp", 0.0f);
        m_worldProg.setUniformValue("uDeath", 0.0f);
        m_worldProg.setUniformValue("uAim", 0.0f);
        m_worldProg.setUniformValue("uRecoilInf", 0.0f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_visTex);
        if (m_forestReveal) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        }
        for (int i = 0; i < kPropModelCount; ++i) {
            const bool tree = (i == 0 || i == 10 || i == 11 || i == 12);
            m_worldProg.setUniformValue("uAlpha", (m_forestReveal && tree) ? 0.28f : 1.0f);
            drawMesh(this, m_propModels[size_t(i)], m_propInst[size_t(i)]);
        }
        m_worldProg.setUniformValue("uAlpha", 1.0f);
        if (m_forestReveal) {
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
        drawMesh(this, m_bigMtn, m_bigMtnInst);
        drawMesh(this, m_smallMtn, m_smallMtnInst);
        drawMesh(this, m_box, m_boxInst);

        // 单位：车体 + 独立转向的炮塔
        {
            m_worldProg.setUniformValue("uVehicle", 1.0f);
            std::array<std::vector<float>, kUnitModelCount> inst;
            std::array<std::vector<float>, kUnitModelCount> turrets;
            buildUnitInstances(inst, false);
            buildTurretInstances(turrets, false);
            for (int i = 0; i < kUnitModelCount; ++i) {
                if (i == 6 || i == 7) { continue; }   // 步兵单独画，按人传入步态
                drawMesh(this, m_unitModels[size_t(i)], inst[i]);
                drawMesh(this, m_turretModels[size_t(i)], turrets[i]);
            }
            // 步兵：每个单位单独一个实例，把 walk 相位传给顶点着色器做摆臂/迈腿。
            for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                const RenderUnit &u = it.value();
                if (!u.alive || (u.model != 6 && u.model != 7) || !unitVisible(u)) { continue; }
                const int m = u.model;
                const QVector3D tint = sideTint(u.side);
                std::vector<float> one;
                one.push_back(u.pos.x()); one.push_back(u.pos.y()); one.push_back(u.pos.z());
                one.push_back(modelYawFor(m, u.yaw)); one.push_back(kUnitSize[m]);
                one.push_back(tint.x()); one.push_back(tint.y()); one.push_back(tint.z());
                m_worldProg.setUniformValue("uInfantry", 1.0f);
                m_worldProg.setUniformValue("uWalk", u.walk);
                m_worldProg.setUniformValue("uWalkAmp", qBound(0.15f, 0.15f + u.speed * 6.0f, 1.0f));
                m_worldProg.setUniformValue("uAim", u.targetId.isEmpty() ? 0.0f : 1.0f);
                m_worldProg.setUniformValue("uRecoilInf", u.recoil);
                drawMesh(this, m_unitModels[size_t(m)], one);
                m_worldProg.setUniformValue("uInfantry", 0.0f);
                m_worldProg.setUniformValue("uWalkAmp", 0.0f);
                m_worldProg.setUniformValue("uAim", 0.0f);
                m_worldProg.setUniformValue("uRecoilInf", 0.0f);
            }
        }
        // 部署预览
        if (m_deploy && m_hoverCellValid && m_previewModel >= 0) {
            const int m = qBound(0, m_previewModel, kUnitModelCount - 1);
            std::vector<float> inst;
            inst.push_back(m_hoverCell.x());
            inst.push_back(m_hoverCell.y());
            inst.push_back(m_hoverCell.z());
            inst.push_back(modelYawFor(m, 90.0f));
            inst.push_back(kUnitSize[m]);
            inst.push_back(0.55f);
            inst.push_back(1.0f);
            inst.push_back(0.62f);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            m_worldProg.setUniformValue("uAlpha", 0.55f);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, m_visTex);
            drawMesh(this, m_unitModels[size_t(m)], inst);
            if (m_vehicleRig[size_t(m)].hasTurret) {
                const Rig &rig = m_vehicleRig[size_t(m)];
                const float th = qDegreesToRadians(90.0f);
                std::vector<float> tinst;
                tinst.push_back(m_hoverCell.x() + std::cos(th) * rig.pivotX * kUnitSize[m]);
                tinst.push_back(m_hoverCell.y() + rig.pivotY * kUnitSize[m]);
                tinst.push_back(m_hoverCell.z() + std::sin(th) * rig.pivotX * kUnitSize[m]);
                tinst.push_back(modelYawFor(m, 90.0f));
                tinst.push_back(kUnitSize[m]);
                tinst.push_back(0.55f);
                tinst.push_back(1.0f);
                tinst.push_back(0.62f);
                drawMesh(this, m_turretModels[size_t(m)], tinst);
            }
            m_worldProg.setUniformValue("uAlpha", 1.0f);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
        // 残骸（车体 + 炮塔一起压暗）
        {
            std::array<std::vector<float>, kUnitModelCount> inst;
            std::array<std::vector<float>, kUnitModelCount> turrets;
            buildUnitInstances(inst, true);
            buildTurretInstances(turrets, true);
            for (int i = 0; i < kUnitModelCount; ++i) {
                drawMesh(this, m_unitModels[size_t(i)], inst[i]);
                drawMesh(this, m_turretModels[size_t(i)], turrets[i]);
            }
            // 步兵尸体：单独绘制，顶点着色器按 fall 进度做倒地。
            for (const Wreck &w : m_wrecks) {
                if (w.model != 6 && w.model != 7) { continue; }
                std::vector<float> one;
                one.push_back(w.pos.x()); one.push_back(w.pos.y()); one.push_back(w.pos.z());
                one.push_back(modelYawFor(w.model, w.yaw)); one.push_back(kUnitSize[w.model]);
                one.push_back(0.55f); one.push_back(0.48f); one.push_back(0.42f);
                m_worldProg.setUniformValue("uInfantry", 1.0f);
                m_worldProg.setUniformValue("uWalk", 0.0f);
                m_worldProg.setUniformValue("uWalkAmp", 0.0f);
                m_worldProg.setUniformValue("uDeath", w.fall);
                drawMesh(this, m_unitModels[size_t(w.model)], one);
                m_worldProg.setUniformValue("uInfantry", 0.0f);
                m_worldProg.setUniformValue("uDeath", 0.0f);
            }
        }

        m_worldProg.setUniformValue("uVehicle", 0.0f);

        // 粒子
        drawParticles(vp);

        // 选择框
        if (m_boxSelectActive) {
            const float x0 = float(qMin(m_pressPos.x(), m_cursorPos.x())) / width() * 2.0f - 1.0f;
            const float x1 = float(qMax(m_pressPos.x(), m_cursorPos.x())) / width() * 2.0f - 1.0f;
            const float y0 = 1.0f - float(qMax(m_pressPos.y(), m_cursorPos.y())) / height() * 2.0f;
            const float y1 = 1.0f - float(qMin(m_pressPos.y(), m_cursorPos.y())) / height() * 2.0f;
            const float verts[] = {x0, y0, x1, y0, x1, y1, x0, y1};
            m_overlayProg.bind();
            m_overlayProg.setUniformValue("uColor", QVector4D(0.35f, 0.95f, 0.55f, 0.16f));
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);
            uploadOverlay(verts, 8);
            glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
            m_overlayProg.setUniformValue("uColor", QVector4D(0.45f, 1.0f, 0.62f, 0.9f));
            uploadOverlay(verts, 8);
            glDrawArrays(GL_LINE_LOOP, 0, 4);
            glEnable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
        }

        // ---- 后期：HDR 场景解析到默认帧缓冲，后面的 2D 叠层直接画在成品上 ----
        drawPost();

        // 2D 叠层：部署格与选中标记。顶点直接给 NDC，画在 3D 之上。
        {
            auto projectNd=[this](float wx, float wz, float out[2]) {
                const QVector3D g = terrain::ground(wx, wz) + QVector3D(0, 0.2f, 0);
                const QVector4D c = m_lastVP * QVector4D(g, 1.0f);
                if (std::fabs(c.w()) < 1e-5f) { out[0] = -2.0f; out[1] = -2.0f; return; }
                out[0] = c.x() / c.w();
                out[1] = c.y() / c.w();
            };
            m_overlayProg.bind();
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);
            // 开局三路指引：己方基地 → 东北角矿 / 西南角矿 / 中央矿，流动的黄色渐变光带。
            if (!m_deploy && m_laneGuide && !m_baseCenters.empty() && !m_mineCenters.empty()) {
                const QVector3D base = (m_friendly == Side::Red || m_baseCenters.size() < 2)
                                           ? m_baseCenters.front()
                                           : m_baseCenters[1];
                auto laneBand = [&](const QPointF &a, const QPointF &b, float halfW,
                                    const QColor &c, float alpha) {
                    if (alpha <= 0.004f || halfW <= 0.0002f) return;
                    const float dx = float(b.x() - a.x());
                    const float dy = float(b.y() - a.y());
                    const float len = std::sqrt(dx * dx + dy * dy);
                    if (len < 1e-6f) return;
                    const float nx = -dy / len * halfW;
                    const float ny = dx / len * halfW;
                    const float v[] = {float(a.x() + nx), float(a.y() + ny), float(a.x() - nx), float(a.y() - ny),
                                       float(b.x() + nx), float(b.y() + ny), float(a.x() - nx), float(a.y() - ny),
                                       float(b.x() - nx), float(b.y() - ny), float(b.x() + nx), float(b.y() + ny)};
                    m_overlayProg.setUniformValue("uColor", QVector4D(c.redF(), c.greenF(), c.blueF(), alpha));
                    uploadOverlay(v, 12);
                    glDrawArrays(GL_TRIANGLES, 0, 6);
                };
                for (size_t mi = 0; mi < m_mineCenters.size(); ++mi) {
                    const QVector3D end = m_mineCenters[mi];
                    const float dx = end.x() - base.x();
                    const float dz = end.z() - base.z();
                    const float dlen = std::sqrt(dx * dx + dz * dz);
                    if (dlen < 12.0f) continue;
                    const float nx = -dz / dlen;
                    const float nz = dx / dlen;
                    // 三条路做不同弧度：东北、西南、中央，像 MOBA 三路从基地分开。
                    const float bend = (mi % 3 == 0) ? 0.085f : (mi % 3 == 1 ? -0.085f : 0.025f);
                    const float cx = (base.x() + end.x()) * 0.5f + nx * dlen * bend;
                    const float cz = (base.z() + end.z()) * 0.5f + nz * dlen * bend;
                    const int N = 40;
                    QPointF pts[N + 1];
                    for (int i = 0; i <= N; ++i) {
                        const float t = float(i) / float(N);
                        const float u = 1.0f - t;
                        const float wx = u * u * base.x() + 2.0f * u * t * cx + t * t * end.x();
                        const float wz = u * u * base.z() + 2.0f * u * t * cz + t * t * end.z();
                        float nd[2];
                        projectNd(wx, wz, nd);
                        pts[i] = QPointF(nd[0], nd[1]);
                    }
                    for (int i = 1; i <= N; ++i) {
                        const float t = float(i) / float(N);
                        // 沿路径流动的渐变：亮头随时间从基地推进到矿场，底色从暗金到亮金。
                        const float wave = 0.5f + 0.5f * std::cos(6.2831853f * (t * 1.15f - m_time * 0.38f));
                        const float head = std::pow(wave, 3.0f);
                        const float alpha = 0.13f + 0.19f * t + 0.52f * head;
                        const QColor warm(int(228 + 27 * t), int(160 + 52 * head), int(44 + 56 * head));
                        laneBand(pts[i - 1], pts[i], 0.0085f, warm, alpha * 0.20f);   // 外晕
                        laneBand(pts[i - 1], pts[i], 0.0032f, warm, alpha * 0.85f);   // 主光带
                        laneBand(pts[i - 1], pts[i], 0.0013f, QColor(255, 244, 196), alpha * 0.75f);
                    }
                    // 矿场端一个小脉冲点
                    const QPointF tip = pts[N];
                    const float rr = 0.010f + 0.004f * std::sin(m_time * 4.0f);
                    laneBand(tip + QPointF(-rr, 0), tip + QPointF(rr, 0), 0.0030f, QColor(255, 226, 130), 0.85f);
                    laneBand(tip + QPointF(0, -rr), tip + QPointF(0, rr), 0.0030f, QColor(255, 226, 130), 0.85f);
                }
            }

            // 矿场标记：贴地圆盘，非部署态也画，让玩家看得见去哪挖矿
            if (!m_mineCenters.empty()) {
                std::vector<float> mv;
                const int kSegs = 24;
                for (const QVector3D &c : m_mineCenters) {
                    for (int k = 0; k < kSegs; ++k) {
                        const float a0 = float(k) * 6.2831853f / float(kSegs);
                        const float a1 = float(k + 1) * 6.2831853f / float(kSegs);
                        float p[3][2];
                        projectNd(c.x(), c.z(), p[0]);
                        projectNd(c.x() + std::cos(a0) * m_mineRadius,
                                  c.z() + std::sin(a0) * m_mineRadius, p[1]);
                        projectNd(c.x() + std::cos(a1) * m_mineRadius,
                                  c.z() + std::sin(a1) * m_mineRadius, p[2]);
                        for (int m = 0; m < 3; ++m) {
                            mv.push_back(p[m][0]);
                            mv.push_back(p[m][1]);
                        }
                    }
                }
                m_overlayProg.setUniformValue("uColor", QVector4D(0.96f, 0.80f, 0.26f, 0.24f));
                uploadOverlay(mv.data(), int(mv.size()));
                glDrawArrays(GL_TRIANGLES, 0, int(mv.size() / 2));
            }
            // 基地圈：红蓝各一张，颜色跟阵营一致，提示「打空弹药回这里补」
            if (!m_baseCenters.empty()) {
                const QVector4D tint[2] = {QVector4D(0.90f, 0.30f, 0.26f, 0.30f),
                                           QVector4D(0.30f, 0.55f, 0.95f, 0.30f)};
                const QVector4D edge[2] = {QVector4D(1.00f, 0.46f, 0.38f, 0.75f),
                                           QVector4D(0.46f, 0.70f, 1.00f, 0.75f)};
                const int kSegs = 40;
                for (size_t idx = 0; idx < m_baseCenters.size(); ++idx) {
                    const QVector3D &c = m_baseCenters[idx];
                    std::vector<float> bv;
                    for (int k = 0; k < kSegs; ++k) {
                        const float a0 = float(k) * 6.2831853f / float(kSegs);
                        const float a1 = float(k + 1) * 6.2831853f / float(kSegs);
                        float p[3][2];
                        projectNd(c.x(), c.z(), p[0]);
                        projectNd(c.x() + std::cos(a0) * m_baseRadius,
                                  c.z() + std::sin(a0) * m_baseRadius, p[1]);
                        projectNd(c.x() + std::cos(a1) * m_baseRadius,
                                  c.z() + std::sin(a1) * m_baseRadius, p[2]);
                        for (int m = 0; m < 3; ++m) {
                            bv.push_back(p[m][0]);
                            bv.push_back(p[m][1]);
                        }
                    }
                    m_overlayProg.setUniformValue("uColor", tint[idx % 2]);
                    uploadOverlay(bv.data(), int(bv.size()));
                    glDrawArrays(GL_TRIANGLES, 0, int(bv.size() / 2));

                    // 圈边：让基地范围和地形、矿场一眼能分开
                    std::vector<float> ring;
                    const float w = m_baseRadius * 0.06f;
                    for (int k = 0; k < kSegs; ++k) {
                        const float a0 = float(k) * 6.2831853f / float(kSegs);
                        const float a1 = float(k + 1) * 6.2831853f / float(kSegs);
                        const float rIn = m_baseRadius - w;
                        float p0[2], p1[2], p2[2], p3[2];
                        projectNd(c.x() + std::cos(a0) * rIn, c.z() + std::sin(a0) * rIn, p0);
                        projectNd(c.x() + std::cos(a0) * m_baseRadius, c.z() + std::sin(a0) * m_baseRadius, p1);
                        projectNd(c.x() + std::cos(a1) * m_baseRadius, c.z() + std::sin(a1) * m_baseRadius, p2);
                        projectNd(c.x() + std::cos(a1) * rIn, c.z() + std::sin(a1) * rIn, p3);
                        const float quad[6][2] = {{p0[0],p0[1]},{p1[0],p1[1]},{p2[0],p2[1]},
                                                  {p0[0],p0[1]},{p2[0],p2[1]},{p3[0],p3[1]}};
                        for (int m = 0; m < 6; ++m) {
                            ring.push_back(quad[m][0]);
                            ring.push_back(quad[m][1]);
                        }
                    }
                    m_overlayProg.setUniformValue("uColor", edge[idx % 2]);
                    uploadOverlay(ring.data(), int(ring.size()));
                    glDrawArrays(GL_TRIANGLES, 0, int(ring.size() / 2));
                }
            }
            if (m_deploy && !m_deployCells.empty()) {
                std::vector<float> v;
                v.reserve(m_deployCells.size() * 12);
                const float h = (terrain::kMaxX - terrain::kMinX) / 50.0f * 0.42f;
                for (const QVector3D &c : m_deployCells) {
                    float p[4][2];
                    projectNd(c.x() - h, c.z() - h, p[0]);
                    projectNd(c.x() + h, c.z() - h, p[1]);
                    projectNd(c.x() + h, c.z() + h, p[2]);
                    projectNd(c.x() - h, c.z() + h, p[3]);
                    const int tri[6] = {0, 1, 2, 0, 2, 3};
                    for (int k = 0; k < 6; ++k) {
                        v.push_back(p[tri[k]][0]);
                        v.push_back(p[tri[k]][1]);
                    }
                }
                m_overlayProg.setUniformValue("uColor", QVector4D(0.30f, 0.88f, 0.42f, 0.26f));
                uploadOverlay(v.data(), int(v.size()));
                glDrawArrays(GL_TRIANGLES, 0, int(v.size() / 2));
                // 格子描边：纯填充在草地上太淡，加一圈亮绿网格线才看得出部署区
                std::vector<float> lv;
                lv.reserve(m_deployCells.size() * 16);
                for (const QVector3D &c : m_deployCells) {
                    float q[4][2];
                    projectNd(c.x() - h, c.z() - h, q[0]);
                    projectNd(c.x() + h, c.z() - h, q[1]);
                    projectNd(c.x() + h, c.z() + h, q[2]);
                    projectNd(c.x() - h, c.z() + h, q[3]);
                    for (int k = 0; k < 4; ++k) {
                        const int a = k, b = (k + 1) % 4;
                        lv.push_back(q[a][0]);
                        lv.push_back(q[a][1]);
                        lv.push_back(q[b][0]);
                        lv.push_back(q[b][1]);
                    }
                }
                m_overlayProg.setUniformValue("uColor", QVector4D(0.42f, 1.0f, 0.55f, 0.50f));
                uploadOverlay(lv.data(), int(lv.size()));
                glDrawArrays(GL_LINES, 0, int(lv.size() / 2));
                if (m_hoverCellValid) {
                    float p[4][2];
                    const float hh = h * 1.2f;
                    projectNd(m_hoverCell.x() - hh, m_hoverCell.z() - hh, p[0]);
                    projectNd(m_hoverCell.x() + hh, m_hoverCell.z() - hh, p[1]);
                    projectNd(m_hoverCell.x() + hh, m_hoverCell.z() + hh, p[2]);
                    projectNd(m_hoverCell.x() - hh, m_hoverCell.z() + hh, p[3]);
                    const float hv[8] = {p[0][0], p[0][1], p[1][0], p[1][1],
                                         p[2][0], p[2][1], p[3][0], p[3][1]};
                    m_overlayProg.setUniformValue("uColor", QVector4D(0.55f, 1.0f, 0.65f, 0.60f));
                    uploadOverlay(hv, 8);
                    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
                }
            } else {
                auto ruVisible=[this](const RenderUnit &u) { return unitVisible(u); };
                // 弹道叠加：在最终画面上再画一遍飞行轨迹，保证缩小时也能看见
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                for (const Projectile &sh : m_shots) {
                    const int n = 18;
                    QPoint prev;
                    for (int k = 0; k <= n; ++k) {
                        Projectile q = sh;
                        q.t = sh.t * float(k) / float(n);
                        const QPoint cur = projectToScreen(shotPos(q));
                        if (k > 0 && (k % 2) == 0) {
                            const float x0 = float(prev.x()) / float(qMax(1, width())) * 2.0f - 1.0f;
                            const float y0 = 1.0f - float(prev.y()) / float(qMax(1, height())) * 2.0f;
                            const float x1 = float(cur.x()) / float(qMax(1, width())) * 2.0f - 1.0f;
                            const float y1 = 1.0f - float(cur.y()) / float(qMax(1, height())) * 2.0f;
                            const float f = float(k) / float(n);
                            const QVector3D col = sh.color;
                            m_overlayProg.setUniformValue("uColor", QVector4D(col.x(), col.y(), col.z(), 0.15f + 0.75f * f));
                            const float seg[] = {x0, y0, x1, y1};
                            uploadOverlay(seg, 4);
                            glLineWidth(sh.kind == 2 ? 4.5f : (sh.kind == 1 ? 2.6f : 1.6f));
                            glDrawArrays(GL_LINES, 0, 2);
                        }
                        prev = cur;
                    }
                    const QPoint head = projectToScreen(shotPos(sh));
                    const float hx = float(head.x()) / float(qMax(1, width())) * 2.0f - 1.0f;
                    const float hy = 1.0f - float(head.y()) / float(qMax(1, height())) * 2.0f;
                    const float r = (sh.kind == 2 ? 10.0f : 5.0f) / float(qMax(1, height()));
                    std::vector<float> ring;
                    for (int k = 0; k <= 16; ++k) {
                        const float a = 6.2831853f * float(k) / 16.0f;
                        ring.push_back(hx + std::cos(a) * r * float(qMax(1, height())) / float(qMax(1, width())));
                        ring.push_back(hy + std::sin(a) * r);
                    }
                    m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.9f, 0.55f, 0.9f));
                    uploadOverlay(ring.data(), int(ring.size()));
                    glLineWidth(2.0f);
                    glDrawArrays(GL_LINE_LOOP, 0, 16);
                }
                glDisable(GL_BLEND);
                // 移动路径提示：从车当前位置出发，把 A* 折线圆滑成曲线，带流动光带与箭头
                if (!m_orderPath.empty() && !m_orderPathUnitId.isEmpty() &&
                    m_selection.contains(m_orderPathUnitId)) {
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    std::vector<QVector3D> raw;
                    const RenderUnit *mover = nullptr;
                    auto ownerIt = m_ru.constFind(m_orderPathUnitId);
                    if (ownerIt != m_ru.constEnd() && ownerIt.value().alive) { mover = &ownerIt.value(); }
                    const bool aircraftPath = (mover != nullptr && mover->type == QLatin1String("aircraft"));
                    if (aircraftPath) {
                        // 空军/无人机：直线跟随当前位置到目标，固定当前高度，不贴地起伏。
                        const float y = mover->pos.y() + 0.55f;
                        raw.push_back(QVector3D(mover->pos.x(), y, mover->pos.z()));
                        raw.push_back(QVector3D(m_orderPath.back().x(), y, m_orderPath.back().z()));
                    } else if (mover != nullptr) {
                        // 起始点必须跟着车：在路径上找离当前位置最近的顶点，只保留它之后的剩余段。
                        // 之前把加密后的 path[1..] 全画出来，path[1] 仍紧挨点击时的旧起点，于是旧起点被“刻舟求剑”留在原地。
                        raw.push_back(mover->pos);
                        size_t best = 0;
                        float bestD = 1e18f;
                        for (size_t i = 0; i < m_orderPath.size(); ++i) {
                            const float dx = m_orderPath[i].x() - mover->pos.x();
                            const float dz = m_orderPath[i].z() - mover->pos.z();
                            const float d = dx * dx + dz * dz;
                            if (d < bestD) { bestD = d; best = i; }
                        }
                        const size_t from = qMin(best + 1, m_orderPath.size() - 1);
                        for (size_t i = from; i < m_orderPath.size(); ++i) { raw.push_back(m_orderPath[i]); }
                        if (raw.size() < 2) { raw.push_back(m_orderPath.back()); }
                    } else {
                        for (size_t i = 1; i < m_orderPath.size(); ++i) { raw.push_back(m_orderPath[i]); }
                        if (raw.size() < 2) { raw = m_orderPath; }
                    }
                    // Chaikin 切角：两轮就足够把网格折线变成平滑曲线，且不会像样条那样穿墙
                    for (int iter = 0; iter < 2 && raw.size() > 2; ++iter) {
                        std::vector<QVector3D> next;
                        next.push_back(raw.front());
                        for (size_t i = 0; i + 1 < raw.size(); ++i) {
                            next.push_back(raw[i] * 0.75f + raw[i + 1] * 0.25f);
                            next.push_back(raw[i] * 0.25f + raw[i + 1] * 0.75f);
                        }
                        next.push_back(raw.back());
                        raw.swap(next);
                    }
                    auto pndc = [&](const QPointF &p) {
                        return QPointF(p.x() / float(qMax(1, width())) * 2.0f - 1.0f,
                                       1.0f - p.y() / float(qMax(1, height())) * 2.0f);
                    };
                    auto pband = [&](const QPointF &a, const QPointF &b, float halfW,
                                     const QColor &c, float alpha) {
                        const float dx = float(b.x() - a.x());
                        const float dy = float(b.y() - a.y());
                        const float len = std::sqrt(dx * dx + dy * dy);
                        if (len < 0.01f || alpha <= 0.002f) { return; }
                        const float nx = -dy / len * halfW;
                        const float ny = dx / len * halfW;
                        const QPointF p0 = pndc(QPointF(a.x() + nx, a.y() + ny));
                        const QPointF p1 = pndc(QPointF(a.x() - nx, a.y() - ny));
                        const QPointF q0 = pndc(QPointF(b.x() + nx, b.y() + ny));
                        const QPointF q1 = pndc(QPointF(b.x() - nx, b.y() - ny));
                        const float v[] = {float(p0.x()), float(p0.y()), float(p1.x()), float(p1.y()), float(q0.x()), float(q0.y()),
                                           float(p1.x()), float(p1.y()), float(q1.x()), float(q1.y()), float(q0.x()), float(q0.y())};
                        m_overlayProg.setUniformValue("uColor", QVector4D(c.redF(), c.greenF(), c.blueF(), alpha));
                        uploadOverlay(v, 12);
                        glDrawArrays(GL_TRIANGLES, 0, 6);
                    };
                    auto pglow = [&](const QPointF &a, const QPointF &b, float halfW,
                                     const QColor &c, float alpha) {
                        pband(a, b, halfW * 4.0f, c, alpha * 0.08f);
                        pband(a, b, halfW * 2.0f, c, alpha * 0.20f);
                        pband(a, b, halfW, c, alpha);
                    };
                    QPointF prev;
                    std::vector<QPointF> screenPts;
                    screenPts.reserve(raw.size());
                    for (const QVector3D &p : raw) { screenPts.push_back(QPointF(projectToScreen(p))); }
                    for (size_t i = 1; i < screenPts.size(); ++i) {
                        const float f = float(i) / float(qMax<size_t>(1, screenPts.size() - 1));
                        const float wave = 0.5f + 0.5f * std::sin(6.2831853f * (f * 2.0f - m_time * 1.1f));
                        const float alpha = 0.22f + 0.68f * f * (0.45f + 0.55f * wave);
                        QColor col = aircraftPath ? QColor(255, 78, 62) : QColor(255, 198, 74);
                        if (wave > 0.78f) { col = aircraftPath ? QColor(255, 164, 140) : QColor(255, 238, 164); }
                        pglow(screenPts[i - 1], screenPts[i], aircraftPath ? 2.2f : 1.9f, col, alpha);
                    }
                    // 终点标记
                    const QPoint end = projectToScreen(raw.empty() ? m_orderPath.back() : raw.back());
                    std::vector<float> mark;
                    for (int k = 0; k <= 28; ++k) {
                        const float a = 6.2831853f * float(k) / 28.0f;
                        const QPointF q = pndc(QPointF(end.x() + std::cos(a) * (12.0f + 2.0f * std::sin(m_time * 5.0f)),
                                                      end.y() + std::sin(a) * (12.0f + 2.0f * std::sin(m_time * 5.0f))));
                        mark.push_back(float(q.x()));
                        mark.push_back(float(q.y()));
                    }
                    m_overlayProg.setUniformValue("uColor", aircraftPath ? QVector4D(1.0f, 0.34f, 0.28f, 0.95f)
                                                                         : QVector4D(1.0f, 0.84f, 0.30f, 0.95f));
                    uploadOverlay(mark.data(), int(mark.size()));
                    glLineWidth(2.0f);
                    glDrawArrays(GL_LINE_LOOP, 0, 28);
                    glDisable(GL_BLEND);
                }
                // 交战连线：谁在打谁
                std::vector<float> lines;
                for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                    const RenderUnit &u = it.value();
                    if (!u.alive || u.targetId.isEmpty() || !ruVisible(u)) continue;
                    auto t = m_ru.constFind(u.targetId);
                    if (t == m_ru.constEnd() || !t.value().alive || !ruVisible(t.value())) continue;
                    float a[2], b[2];
                    projectNd(u.pos.x(), u.pos.z(), a);
                    projectNd(t.value().pos.x(), t.value().pos.z(), b);
                    lines.push_back(a[0]); lines.push_back(a[1]);
                    lines.push_back(b[0]); lines.push_back(b[1]);
                }
                if (!lines.empty()) {
                    m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.35f, 0.28f, 0.75f));
                    uploadOverlay(lines.data(), int(lines.size()));
                    glLineWidth(1.6f);
                    glDrawArrays(GL_LINES, 0, int(lines.size() / 2));
                }
                // 交战标记：只在交战中画一圈细红环，普通单位不再画大块状态圈盖住车体。
                const float pulse = 0.60f + 0.40f * std::sin(m_time * 6.0f);
                for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                    const RenderUnit &u = it.value();
                    if (!u.alive || u.targetId.isEmpty() || !ruVisible(u)) continue;
                    float c[2];
                    projectNd(u.pos.x(), u.pos.z(), c);
                    const float radPx = 14.0f;
                    const float rx = radPx / float(qMax(1, width()));
                    const float ry = radPx / float(qMax(1, height()));
                    std::vector<float> ring;
                    for (int k = 0; k <= 18; ++k) {
                        const float a = 6.2831853f * float(k) / 18.0f;
                        ring.push_back(c[0] + std::cos(a) * rx);
                        ring.push_back(c[1] + std::sin(a) * ry);
                    }
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.24f, 0.16f, 0.55f + 0.40f * pulse));
                    uploadOverlay(ring.data(), int(ring.size()));
                    glLineWidth(1.8f);
                    glDrawArrays(GL_LINE_STRIP, 0, 18);
                    glDisable(GL_BLEND);
                }
                // 选中单位：射程圈、视野圈、到目标的实际弹道预览，全部虚线 + 渐隐
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                auto screenNdc = [&](const QPointF &p) {
                    return QPointF(p.x() / float(qMax(1, width())) * 2.0f - 1.0f,
                                   1.0f - p.y() / float(qMax(1, height())) * 2.0f);
                };
                auto drawRibbon = [&](const QPointF &a, const QPointF &b,
                                      float halfWidth, const QColor &c, float alpha) {
                    if (alpha <= 0.001f || halfWidth <= 0.05f) { return; }
                    const float dx = float(b.x() - a.x());
                    const float dy = float(b.y() - a.y());
                    const float len = std::sqrt(dx * dx + dy * dy);
                    if (len < 0.01f) { return; }
                    const float nx = -dy / len * halfWidth;
                    const float ny = dx / len * halfWidth;
                    const QPointF pa0 = screenNdc(QPointF(a.x() + nx, a.y() + ny));
                    const QPointF pa1 = screenNdc(QPointF(a.x() - nx, a.y() - ny));
                    const QPointF pb0 = screenNdc(QPointF(b.x() + nx, b.y() + ny));
                    const QPointF pb1 = screenNdc(QPointF(b.x() - nx, b.y() - ny));
                    const float v[] = {float(pa0.x()), float(pa0.y()), float(pa1.x()), float(pa1.y()), float(pb0.x()), float(pb0.y()),
                                       float(pa1.x()), float(pa1.y()), float(pb1.x()), float(pb1.y()), float(pb0.x()), float(pb0.y())};
                    m_overlayProg.setUniformValue("uColor", QVector4D(c.redF(), c.greenF(), c.blueF(), alpha));
                    uploadOverlay(v, 12);
                    glDrawArrays(GL_TRIANGLES, 0, 6);
                };
                auto drawGlowRibbon = [&](const QPointF &a, const QPointF &b,
                                          float halfWidth, const QColor &c, float alpha) {
                    drawRibbon(a, b, halfWidth * 4.2f, c, alpha * 0.075f);
                    drawRibbon(a, b, halfWidth * 2.2f, c, alpha * 0.18f);
                    drawRibbon(a, b, halfWidth, c, alpha);
                };
                auto drawDashedCircle = [&](const QVector3D &center, float radius,
                                             const QColor &base, float lineW, int phase) {
                    Q_UNUSED(phase);
                    if (radius <= 0.0f) { return; }
                    const int n = 84;
                    QPoint prev;
                    for (int k = 0; k <= n; ++k) {
                        const float ang = 6.2831853f * float(k) / float(n);
                        const QVector3D w(center.x() + std::cos(ang) * radius, center.y(),
                                          center.z() + std::sin(ang) * radius);
                        const QPoint cur = projectToScreen(w);
                        if (k > 0) {
                            const float wave = 0.5f + 0.5f * std::sin(ang * 3.0f - m_time * 2.8f);
                            const float alpha = base.alphaF() * (0.28f + 0.62f * wave);
                            QColor col = base;
                            if (wave > 0.72f) { col = base.lighter(135); }
                            drawGlowRibbon(QPointF(prev), QPointF(cur), lineW, col, alpha);
                        }
                        prev = cur;
                    }
                    // 旋转的能量头：一小段更亮的弧
                    const int head = int(std::fmod(m_time * 42.0f, 84.0f));
                    for (int k = 0; k < 5; ++k) {
                        const int i0 = (head + k) % 84;
                        const int i1 = (head + k + 1) % 84;
                        const float a0 = 6.2831853f * float(i0) / 84.0f;
                        const float a1 = 6.2831853f * float(i1) / 84.0f;
                        const QVector3D w0(center.x() + std::cos(a0) * radius, center.y(), center.z() + std::sin(a0) * radius);
                        const QVector3D w1(center.x() + std::cos(a1) * radius, center.y(), center.z() + std::sin(a1) * radius);
                        drawGlowRibbon(QPointF(projectToScreen(w0)), QPointF(projectToScreen(w1)),
                                       lineW * 1.2f, base.lighter(165), 0.95f);
                    }
                };
                auto drawBallistic = [&](const RenderUnit &u, const RenderUnit &t) {
                    const WeaponFx w = weaponFxFor(u.model);
                    QVector3D a = u.pos + QVector3D(0, kUnitSize[qBound(0, u.model, kUnitModelCount - 1)] * 0.55f, 0);
                    QVector3D b = t.pos + QVector3D(0, kUnitSize[qBound(0, t.model, kUnitModelCount - 1)] * 0.35f, 0);
                    const float dist = (b - a).length();
                    const float peak = w.arcFactor * dist + w.arcBase;
                    QPoint prev;
                    for (int k = 0; k <= 40; ++k) {
                        const float f = float(k) / 40.0f;
                        QVector3D p = a + (b - a) * f;
                        p.setY(p.y() + peak * 4.0f * f * (1.0f - f));
                        const QPoint cur = projectToScreen(p);
                        if (k > 0) {
                            const float pulse = 0.5f + 0.5f * std::sin(6.2831853f * (f * 2.2f - m_time * 1.2f));
                            const float alpha = 0.20f + 0.72f * f * (0.42f + 0.58f * pulse);
                            QColor col(255, 108, 34);
                            if (pulse > 0.75f) { col = QColor(255, 190, 90); }
                            drawGlowRibbon(QPointF(prev), QPointF(cur), 1.8f, col, alpha);
                        }
                        prev = cur;
                    }
                    const QPoint tc = projectToScreen(t.pos + QVector3D(0, 4.0f, 0));
                    for (int ring = 0; ring < 2; ++ring) {
                        const float rp = 10.0f + 7.0f * ring + 2.0f * std::sin(m_time * 5.0f);
                        std::vector<float> ringVerts;
                        for (int k = 0; k <= 28; ++k) {
                            const float ang = 6.2831853f * float(k) / 28.0f;
                            const QPointF q = screenNdc(QPointF(tc.x() + std::cos(ang) * rp, tc.y() + std::sin(ang) * rp));
                            ringVerts.push_back(float(q.x()));
                            ringVerts.push_back(float(q.y()));
                        }
                        m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.28f, 0.16f, ring == 0 ? 0.9f : 0.35f));
                        uploadOverlay(ringVerts.data(), int(ringVerts.size()));
                        glLineWidth(ring == 0 ? 2.0f : 1.2f);
                        glDrawArrays(GL_LINE_LOOP, 0, 28);
                    }
                };
                for (const QString &id : m_selection) {
                    auto it = m_ru.constFind(id);
                    if (it == m_ru.constEnd() || !it.value().alive) { continue; }
                    const RenderUnit &u = it.value();
                    if (u.type == QLatin1String("supply")) {
                        // 补给车：蓝圈改为绿圈，表示弹药补给范围，不再画视野圈。
                        if (u.support > 0.0f) {
                            drawDashedCircle(u.pos, u.support, QColor(96, 226, 132, 235), 2.4f, 0);
                        }
                    } else {
                        // 固定火箭炮全图射程（1000）远超地图，不画射程圈，避免圈跑出地图/面板。
                        if (u.model != 10) {
                            drawDashedCircle(u.pos, u.range, QColor(255, 196, 72, 235), 2.2f, 0);
                        }
                        drawDashedCircle(u.pos, sightOf(u), QColor(82, 214, 255, 220), 1.8f, 3);
                    }
                    QString tid = m_targetPreviewId;
                    if (tid.isEmpty()) { tid = u.targetId; }
                    if (!tid.isEmpty() && m_ru.contains(tid) && m_ru.value(tid).alive) {
                        drawBallistic(u, m_ru.value(tid));
                    }
                }
                glDisable(GL_BLEND);
                // 选中：金色大圈                // 选中：金色大圈
                for (const QString &id : m_selection) {
                    auto it = m_ru.constFind(id);
                    if (it == m_ru.constEnd()) { continue; }
                    const RenderUnit &su = it.value();
                    const bool airSel = kUnitAir[qBound(0, su.model, kUnitModelCount - 1)];
                    const QVector3D selWorld = su.pos + QVector3D(0, airSel ? 24.0f : 1.0f, 0);
                    const QPoint selScreen = projectToScreen(selWorld);
                    const float c[2] = {float(selScreen.x()) / float(qMax(1, width())) * 2.0f - 1.0f,
                                        1.0f - float(selScreen.y()) / float(qMax(1, height())) * 2.0f};
                    const float srx = 26.0f / float(qMax(1, width()));
                    const float sry = 26.0f / float(qMax(1, height()));
                    std::vector<float> ring;
                    ring.reserve(64);
                    for (int k = 0; k < 24; ++k) {
                        const float a = 6.2831853f * float(k) / 24.0f;
                        ring.push_back(c[0] + std::cos(a) * srx);
                        ring.push_back(c[1] + std::sin(a) * sry * 1.8f);
                    }
                    if (airSel) {
                        const QPoint groundPt = projectToScreen(su.pos);
                        float g[2] = {float(groundPt.x()) / float(qMax(1, width())) * 2.0f - 1.0f,
                                      1.0f - float(groundPt.y()) / float(qMax(1, height())) * 2.0f};
                        const float tether[] = {g[0], g[1], c[0], c[1]};
                        m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.84f, 0.25f, 0.38f));
                        uploadOverlay(tether, 4);
                        glLineWidth(1.2f);
                        glDrawArrays(GL_LINES, 0, 2);
                    }
                    m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.84f, 0.25f, 0.95f));
                    uploadOverlay(ring.data(), int(ring.size()));
                    glLineWidth(2.4f);
                    glDrawArrays(GL_LINE_LOOP, 0, 24);
                }
            }
            glLineWidth(1.0f);
            glEnable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
        }

}

    // ---------- 输入 ----------

    void mousePressEvent(QMouseEvent *e) override {
        setFocus();
        m_pressPos = e->pos();
        m_cursorPos = e->pos();
        m_dragging = false;
        m_boxSelectActive = false;
        if (e->button() == Qt::LeftButton) {
            m_leftDown = true;
            if (m_deploy) {
                QVector3D g;
                if (screenToGround(e->pos(), g) && m_onGroundClick) {
                    m_onGroundClick(g);
                }
                m_leftDown = false;
            }
        } else if (e->button() == Qt::RightButton || e->button() == Qt::MiddleButton) {
            m_panDown = true;
        }
        m_dirty = true;
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        m_cursorPos = e->pos();
        if (m_targetingMode && !m_deploy) {
            QString hover;
            m_targetPreviewId.clear();
            if (pickUnit(e->pos(), hover) && m_ru.contains(hover) &&
                m_ru.value(hover).side != m_friendly && m_ru.value(hover).alive) {
                m_targetPreviewId = hover;
            }
            m_dirty = true;
        }
        if (m_leftDown && !m_deploy) {
            if (!m_dragging && (e->pos() - m_pressPos).manhattanLength() > 7) {
                m_dragging = true;
                m_boxSelectActive = true;
            }
            if (m_dragging) {
                m_dirty = true;
            }
        } else if (m_panDown) {
            const QPoint d = e->pos() - m_pressPos;
            m_pressPos = e->pos();
            panBy(d);
            m_dragging = true;
        } else if (m_deploy) {
            QVector3D g;
            if (screenToGround(e->pos(), g)) {
                const float cw = (terrain::kMaxX - terrain::kMinX) / 50.0f;
                const float ch = (terrain::kMaxZ - terrain::kMinZ) / 50.0f;
                const int gx = int((g.x() - terrain::kMinX) / cw);
                const int gz = int((g.z() - terrain::kMinZ) / ch);
                if (gx >= 0 && gx < 50 && gz >= 0 && gz < 50) {
                    const QVector3D c(terrain::kMinX + (gx + 0.5f) * cw, 0.0f,
                                      terrain::kMinZ + (gz + 0.5f) * ch);
                    m_hoverCell = terrain::ground(c.x(), c.z());
                    m_hoverCellValid = m_deployKeys.contains(cellKey(c.x(), c.z()));
                } else {
                    m_hoverCellValid = false;
                }
            }
            m_dirty = true;
        }
        m_dirty = true;
    }

    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) {
            m_leftDown = false;
            if (m_boxSelectActive && m_dragging && m_onBoxSelect) {
                QStringList ids = unitsInRect(m_pressPos, e->pos());
                m_onBoxSelect(ids);
            } else if (!m_dragging) {
                QString id;
                if (pickUnit(e->pos(), id) && m_onPick) {
                    m_onPick(id);
                } else if (m_onPick) {
                    m_onPick(QString());
                }
            }
            m_boxSelectActive = false;
            m_dragging = false;
        } else if (e->button() == Qt::RightButton || e->button() == Qt::MiddleButton) {
            const bool wasDrag = m_dragging;
            m_panDown = false;
            m_dragging = false;
            if (e->button() == Qt::RightButton && !wasDrag) {
                QVector3D g;
                if (screenToGround(e->pos(), g)) {
                    if (m_deploy) {
                        if (m_onGroundRightClick) {
                            m_onGroundRightClick(g);
                        }
                    } else if (m_onGroundOrder) {
                        OrderMark mark;
                        mark.pos = terrain::ground(g.x(), g.z());
                        m_marks.push_back(mark);
                        m_onGroundOrder(g);
                    }
                }
            }
        }
        m_dirty = true;
    }

    void wheelEvent(QWheelEvent *e) override {
        const int delta = e->angleDelta().y();
        if (delta == 0) {
            return;
        }
        QVector3D before;
        const QPoint cursor = e->position().toPoint();
        const bool hasBefore = screenToGround(cursor, before);
        const float f = std::pow(0.88f, float(delta) / 120.0f);
        m_zoomGoal = qBound(10.0f, m_zoomGoal * f, 170.0f);
        if (hasBefore) {
            QVector3D after;
            if (groundAt(cursor, m_zoomGoal, m_targetGoal, after)) {
                m_targetGoal += before - after;
                m_targetGoal.setY(0.0f);
                clampTarget();
            }
        }
        m_dirty = true;
    }

    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) {
        case Qt::Key_Q:
            m_yawGoal -= 15.0f;
            break;
        case Qt::Key_E:
            m_yawGoal += 15.0f;
            break;
        case Qt::Key_W:
        case Qt::Key_Up:
            m_targetGoal += QVector3D(-std::cos(qDegreesToRadians(m_yawGoal)), 0,
                                      -std::sin(qDegreesToRadians(m_yawGoal))) * (m_zoom * 0.35f);
            break;
        case Qt::Key_S:
        case Qt::Key_Down:
            m_targetGoal -= QVector3D(-std::cos(qDegreesToRadians(m_yawGoal)), 0,
                                      -std::sin(qDegreesToRadians(m_yawGoal))) * (m_zoom * 0.35f);
            break;
        case Qt::Key_A:
        case Qt::Key_Left:
            m_targetGoal -= QVector3D(-std::sin(qDegreesToRadians(m_yawGoal)), 0,
                                      std::cos(qDegreesToRadians(m_yawGoal))) * (m_zoom * 0.35f);
            break;
        case Qt::Key_D:
        case Qt::Key_Right:
            m_targetGoal += QVector3D(-std::sin(qDegreesToRadians(m_yawGoal)), 0,
                                      std::cos(qDegreesToRadians(m_yawGoal))) * (m_zoom * 0.35f);
            break;
        case Qt::Key_Space:
            if (m_onTogglePlay) {
                m_onTogglePlay();
            }
            break;
        default:
            QOpenGLWidget::keyPressEvent(e);
            return;
        }
        clampTarget();
        m_dirty = true;
    }

private:
    void onFrame() {
        const bool fx = !m_parts.empty() || !m_shots.empty() || !m_marks.empty();
        bool moving = false;
        for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
            const RenderUnit &r = it.value();
            if ((r.pos - r.goal).lengthSquared() > 0.01f || std::fabs(r.yaw - r.yawGoal) > 0.5f) {
                moving = true;
                break;
            }
        }
        const bool camMoving = (m_target - m_targetGoal).lengthSquared() > 0.05f ||
                               std::fabs(m_zoom - m_zoomGoal) > 0.05f ||
                               std::fabs(m_yaw - m_yawGoal) > 0.05f;
        if (fx || moving || camMoving || m_dirty) {
            m_dirty = false;
            update();
        }
    }

    // ---------- 相机 ----------

    QMatrix4x4 computeViewProjection() {
        const float k = 1.0f - std::exp(-0.016f * 10.0f);
        m_target += (m_targetGoal - m_target) * k;
        m_zoom += (m_zoomGoal - m_zoom) * k;
        m_yaw += (m_yawGoal - m_yaw) * k;

        const float yawRad = qDegreesToRadians(m_yaw);
        const float pitchRad = qDegreesToRadians(m_pitch);
        const QVector3D dir(std::cos(pitchRad) * std::cos(yawRad), std::sin(pitchRad),
                            std::cos(pitchRad) * std::sin(yawRad));
        QVector3D eye = m_target + dir * 900.0f;
        QVector3D look = m_target;
        // 屏幕震动：眼和视线同向平移，画面整体抖，透视不变。
        // 用几条不同频率的正弦叠加，比纯随机更顺，也不会一帧一跳。
        if (m_shake > 0.001f) {
            const float t = m_time;
            const float s = m_shake;
            const QVector3D off((std::sin(t * 47.0f) + 0.6f * std::sin(t * 89.0f)) * s,
                                (std::sin(t * 61.0f + 1.3f) + 0.6f * std::sin(t * 41.0f)) * s * 0.55f,
                                (std::sin(t * 53.0f + 2.1f) + 0.6f * std::sin(t * 73.0f)) * s);
            eye += off;
            look += off;
        }
        m_eye = eye;

        QMatrix4x4 proj;
        const float halfH = m_zoom;
        const float halfW = m_zoom * m_aspect;
        proj.ortho(-halfW, halfW, -halfH, halfH, 1.0f, 2600.0f);
        QMatrix4x4 view;
        view.lookAt(eye, look, QVector3D(0, 1, 0));

        const QVector3D fwd = (m_target - m_eye).normalized();
        m_right = QVector3D::crossProduct(fwd, QVector3D(0, 1, 0)).normalized();
        m_up = QVector3D::crossProduct(m_right, fwd).normalized();

        return proj * view;
    }

    bool groundAt(const QPoint &p, float zoom, const QVector3D &center, QVector3D &out) const {
        const float yawRad = qDegreesToRadians(m_yaw);
        const float pitchRad = qDegreesToRadians(m_pitch);
        const QVector3D dir(std::cos(pitchRad) * std::cos(yawRad), std::sin(pitchRad),
                            std::cos(pitchRad) * std::sin(yawRad));
        const QVector3D eye = center + dir * 900.0f;
        QMatrix4x4 proj;
        proj.ortho(-zoom * m_aspect, zoom * m_aspect, -zoom, zoom, 1.0f, 2600.0f);
        QMatrix4x4 view;
        view.lookAt(eye, center, QVector3D(0, 1, 0));
        const QMatrix4x4 inv = (proj * view).inverted();
        const float nx = 2.0f * float(p.x()) / float(qMax(1, width())) - 1.0f;
        const float ny = 1.0f - 2.0f * float(p.y()) / float(qMax(1, height()));
        const QVector4D a = inv * QVector4D(nx, ny, -1.0f, 1.0f);
        const QVector4D b = inv * QVector4D(nx, ny, 1.0f, 1.0f);
        if (std::fabs(a.w()) < 1e-6f || std::fabs(b.w()) < 1e-6f) {
            return false;
        }
        const QVector3D pa = a.toVector3DAffine();
        const QVector3D pb = b.toVector3DAffine();
        const QVector3D d = pb - pa;
        if (std::fabs(d.y()) < 1e-6f) {
            return false;
        }
        const float t = -pa.y() / d.y();
        out = pa + d * t;
        return true;
    }

    bool screenToGround(const QPoint &p, QVector3D &out) const {
        return groundAt(p, m_zoom, m_target, out);
    }

    void panBy(const QPoint &delta) {
        const float scale = 2.0f * m_zoom / float(qMax(1, height()));
        // 屏幕「向上」落在地面上是哪一边：相机 up 抹掉 Y 再归一化。
        // 直接拿 m_up 平移会让竖直位移被俯仰角乘上 cos，上下拖起来比左右慢一截。
        QVector3D upGround(m_up.x(), 0.0f, m_up.z());
        if (upGround.lengthSquared() < 1e-4f) upGround = QVector3D(0.0f, 0.0f, -1.0f);
        upGround.normalize();
        // 拖拽＝抓住地图拖：地图跟着光标走，相机往反方向移动
        m_targetGoal -= m_right * (float(delta.x()) * scale);
        m_targetGoal += upGround * (float(delta.y()) * scale);
        m_targetGoal.setY(0.0f);
        clampTarget();
    }

    void clampTarget() {
        m_targetGoal.setX(qBound(terrain::kMinX + 25.0f, m_targetGoal.x(), terrain::kMaxX - 25.0f));
        m_targetGoal.setZ(qBound(terrain::kMinZ + 20.0f, m_targetGoal.z(), terrain::kMaxZ - 20.0f));
        m_targetGoal.setY(0.0f);
    }

    bool pickUnit(const QPoint &p, QString &out) const {
        if (!m_hasVP) {
            return false;
        }
        double best = 1e9;
        for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
            const RenderUnit &u = it.value();
            if (!u.alive) {
                continue;
            }
            const float pickY = kUnitAir[qBound(0, u.model, kUnitModelCount - 1)] ? 24.0f : 2.0f;
            const QVector4D clip = m_lastVP * QVector4D(u.pos + QVector3D(0, pickY, 0), 1.0f);
            if (clip.w() <= 0.0f) {
                continue;
            }
            const QVector3D ndc = clip.toVector3DAffine();
            const QPointF sp((ndc.x() * 0.5 + 0.5) * width(), (1.0 - (ndc.y() * 0.5 + 0.5)) * height());
            const double d = QLineF(sp, QPointF(p)).length();
            const double pickRadius = kUnitAir[qBound(0, u.model, kUnitModelCount - 1)] ? 60.0 : 34.0;
            if (d < pickRadius && d < best) {
                best = d;
                out = u.id;
            }
        }
        return best < 1e8;
    }

    QStringList unitsInRect(const QPoint &a, const QPoint &b) const {
        QStringList ids;
        const QRect r = QRect(a, b).normalized();
        for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
            const RenderUnit &u = it.value();
            if (!u.alive || u.side != m_friendly) {
                continue;
            }
            const float pickY = kUnitAir[qBound(0, u.model, kUnitModelCount - 1)] ? 24.0f : 1.0f;
            const QVector4D clip = m_lastVP * QVector4D(u.pos + QVector3D(0, pickY, 0), 1.0f);
            if (clip.w() <= 0.0f) {
                continue;
            }
            const QVector3D ndc = clip.toVector3DAffine();
            const QPoint sp(int((ndc.x() * 0.5 + 0.5) * width()),
                            int((1.0 - (ndc.y() * 0.5 + 0.5)) * height()));
            if (r.contains(sp)) {
                ids.append(u.id);
            }
        }
        return ids;
    }

    // ---------- 动画 ----------

    void stepAnimation(float dt) {
        const float k = 1.0f - std::exp(-dt * 9.0f);
        for (auto it = m_ru.begin(); it != m_ru.end(); ++it) {
            RenderUnit &u = it.value();
            u.pos += (u.goal - u.pos) * k;
            float d = u.yawGoal - u.yaw;
            while (d > 180.0f) d -= 360.0f;
            while (d < -180.0f) d += 360.0f;
            u.yaw += d * (1.0f - std::exp(-dt * 8.0f));

            // 炮塔：有目标就瞄目标，没目标就跟着车头。
            // 炮塔转速有限，转起来才像有人在里面摇手柄。
            float aim = u.yawGoal;
            if (!u.targetId.isEmpty() && m_ru.contains(u.targetId)) {
                const RenderUnit &t = m_ru.value(u.targetId);
                const QVector3D dv = t.pos - u.pos;
                if (dv.lengthSquared() > 0.25f) {
                    aim = float(qRadiansToDegrees(std::atan2(double(dv.z()), double(dv.x()))));
                }
            }
            u.turretYawGoal = aim;
            float td = aim - u.turretYaw;
            while (td > 180.0f) td -= 360.0f;
            while (td < -180.0f) td += 360.0f;
            const float maxTurn = 150.0f * dt;
            u.turretYaw += qBound(-maxTurn, td, maxTurn);
            while (u.turretYaw < 0.0f) u.turretYaw += 360.0f;
            while (u.turretYaw >= 360.0f) u.turretYaw -= 360.0f;

            // 后坐：开火瞬间拉到 1，然后弹回
            if (u.recoil > 0.0f) {
                u.recoil = qMax(0.0f, u.recoil - dt * 3.2f);
            }
            // 行军相位：移动中的步兵才摆臂蹬腿
            if (u.model == 6 || u.model == 7) {
                if (u.speed > 0.05f) {
                    u.walk += dt * (6.5f + 8.0f * qMin(3.0f, u.speed));
                } else {
                    u.walk += dt * 0.9f;   // 站岗时的轻微呼吸
                }
            }

            // 行军扬尘：轮子后面拖一溜土，速度越快扬得越凶
            if (!kUnitAir[u.model] && unitVisible(u)) {
                u.dust -= dt;
                if (u.speed > 0.12f && u.dust <= 0.0f) {
                    u.dust = 0.085f;
                    const float th = qDegreesToRadians(u.yaw);
                    const QVector3D back(-std::cos(th), 0.0f, -std::sin(th));
                    Particle p;
                    p.pos = u.pos + back * (kUnitSize[u.model] * 0.32f) +
                            QVector3D(float(std::rand() % 7 - 3), 0.6f, float(std::rand() % 7 - 3));
                    p.vel = back * (2.0f + 3.0f * qMin(2.0f, u.speed)) +
                            QVector3D(0.0f, 1.6f + float(std::rand() % 3), 0.0f);
                    p.maxLife = 0.75f + 0.1f * float(std::rand() % 4);
                    p.size0 = kUnitSize[u.model] * 0.16f;
                    p.size1 = kUnitSize[u.model] * 0.46f;
                    p.c0 = QVector3D(0.52f, 0.47f, 0.36f);
                    p.c1 = QVector3D(0.62f, 0.58f, 0.47f);
                    p.a0 = 0.34f;
                    p.a1 = 0.0f;
                    p.tile = 2;
                    p.additive = false;
                    m_parts.push_back(p);
                }
            }
        }

        // 残骸冒烟：刚炸完浓一些，快消失时只剩一缕
        for (Wreck &w : m_wrecks) {
            w.smoke -= dt;
            if (w.smoke <= 0.0f) {
                w.smoke = 0.13f;
                const float k2 = qBound(0.0f, w.life / 6.0f, 1.0f);
                Particle p;
                p.pos = w.pos + QVector3D(float(std::rand() % 9 - 4) * 0.6f, 2.5f,
                                          float(std::rand() % 9 - 4) * 0.6f);
                p.vel = QVector3D(0.4f, 6.0f + float(std::rand() % 4), 0.2f);
                p.maxLife = 1.4f + 0.5f * k2;
                p.size0 = 4.0f + 3.0f * k2;
                p.size1 = (12.0f + 10.0f * k2);
                p.c0 = QVector3D(0.22f, 0.20f, 0.19f);
                p.c1 = QVector3D(0.46f, 0.44f, 0.42f);
                p.a0 = 0.18f + 0.30f * k2;
                p.a1 = 0.0f;
                p.tile = 2;
                p.additive = false;
                m_parts.push_back(p);
            }
        }

        autoFire(dt);
        updateShots(dt);
        updateParticles(dt);

        // 震动与动光衰减：指数收敛，最后几帧直接归零，免得一直抖
        m_shake *= std::exp(-dt * 6.5f);
        if (m_shake < 0.02f) {
            m_shake = 0.0f;
        }
        for (size_t i = 0; i < m_flashes.size();) {
            m_flashes[i].life += dt;
            if (m_flashes[i].life >= m_flashes[i].maxLife) {
                m_flashes.erase(m_flashes.begin() + long(i));
            } else {
                ++i;
            }
        }
        for (size_t i = 0; i < m_scorches.size();) {
            m_scorches[i].life += dt;
            if (m_scorches[i].life >= m_scorches[i].maxLife) {
                m_scorches.erase(m_scorches.begin() + long(i));
            } else {
                ++i;
            }
        }

        for (size_t i = 0; i < m_wrecks.size();) {
            if (m_wrecks[i].model == 6 || m_wrecks[i].model == 7) {
                m_wrecks[i].fall = qMin(1.0f, m_wrecks[i].fall + dt / 0.65f);
            }
            m_wrecks[i].life -= dt;
            if (m_wrecks[i].life <= 0.0f) {
                m_wrecks.erase(m_wrecks.begin() + long(i));
            } else {
                ++i;
            }
        }
        for (size_t i = 0; i < m_marks.size();) {
            m_marks[i].life += dt;
            if (m_marks[i].life > 1.2f) {
                m_marks.erase(m_marks.begin() + long(i));
            } else {
                ++i;
            }
        }
    }

    void autoFire(float dt) {
        Q_UNUSED(dt);
        for (auto it = m_ru.begin(); it != m_ru.end(); ++it) {
            RenderUnit &u = it.value();
            // 开火由 sim 的射击事件驱动：这一步真的打了几发，就画几次齐射。
            // 之前按冷却时间轮询目标，而交火窗口常常只有一两步，绝大多数炮弹都没被画出来。
            if (u.pendingShots <= 0 || !u.alive) {
                continue;
            }
            --u.pendingShots;
            const bool targetVisible =
                m_ru.contains(u.targetId) && unitVisible(m_ru.value(u.targetId));
            if (!unitVisible(u) && !targetVisible) {
                continue;
            }
            const int m = qBound(0, u.model, kUnitModelCount - 1);
            const WeaponFx w = weaponFxFor(m);
            if (w.burst <= 0) {
                continue;
            }

            // 炮口位置：有炮塔的从炮管口出，步兵从身体高度出
            QVector3D muzzle;
            if (m_vehicleRig[size_t(m)].hasTurret) {
                const Rig &rig = m_vehicleRig[size_t(m)];
                const float tt = qDegreesToRadians(u.turretYaw);
                const float size = kUnitSize[m];
                muzzle = turretOrigin(u, m) +
                         QVector3D(std::cos(tt) * rig.muzzleX, rig.muzzleY, std::sin(tt) * rig.muzzleX) * size;
            } else {
                muzzle = u.pos + QVector3D(0, kUnitSize[m] * 0.45f, 0);
            }
            u.recoil = 1.0f;

            // 瞄准点：目标还在就打目标；同一步里被击毁的话，打它最后所在的位置。
            QVector3D aim;
            if (m_ru.contains(u.targetId) && m_ru.value(u.targetId).alive) {
                const RenderUnit &t = m_ru.value(u.targetId);
                aim = t.pos + QVector3D(0, kUnitSize[qBound(0, t.model, kUnitModelCount - 1)] * 0.35f, 0);
            } else if (u.hasTargetPos) {
                aim = u.targetPos;
            } else if (u.hasAim) {
                aim = u.aimPoint;
            } else {
                continue;
            }
            const float dist = (aim - muzzle).length();
            const float flight = qBound(w.minFlight, dist / std::max(1.0f, w.speed), w.maxFlight);
            // 抛物线弧顶按距离算：近距离是淡淡一条弧线，远距离才会抛得又高又好看
            const float peak = w.arcFactor * dist + w.arcBase;

            // 整个点射一次排好，按间隔依次出膛；枪口焰、后坐、音效跟着每一发
            for (int b = 0; b < w.burst; ++b) {
                PendingShot ps;
                ps.from = muzzle;
                ps.delay = float(b) * w.gap;
                const float sp = w.spread;
                ps.to = aim + QVector3D(float(std::rand() % 2001 - 1000) / 1000.0f * sp,
                                        float(std::rand() % 2001 - 1000) / 1000.0f * sp * 0.35f,
                                        float(std::rand() % 2001 - 1000) / 1000.0f * sp);
                ps.flight = flight * (0.92f + 0.16f * float(std::rand() % 100) / 100.0f);
                ps.peak = peak;
                ps.width = w.width;
                ps.head = w.head;
                ps.impact = w.impact;
                ps.muzzle = w.muzzle;
                ps.shake = w.shake;
                ps.kind = w.kind;
                ps.heavy = w.heavy;
                ps.color = w.color;
                m_pending.push_back(ps);
            }
        }
    }

    void updateShots(float dt) {
        // 点射排队：到点才真正出膛，枪口焰和后坐都跟着这一发走
        for (size_t i = 0; i < m_pending.size();) {
            PendingShot &ps = m_pending[i];
            ps.delay -= dt;
            if (ps.delay > 0.0f) {
                ++i;
                continue;
            }
            Projectile s;
            s.from = ps.from;
            s.to = ps.to;
            s.duration = std::max(0.05f, ps.flight);
            s.peak = ps.peak;
            s.arc = ps.peak / 34.0f;
            s.kind = ps.kind;
            s.width = ps.width;
            s.head = ps.head;
            s.impact = ps.impact;
            s.shake = ps.shake;
            s.heavy = ps.heavy;
            s.color = ps.color;
            m_shots.push_back(s);
            const QVector3D dir = (ps.to - ps.from).normalized();
            spawnMuzzle(ps.from, dir, ps.muzzle, ps.kind >= 1);
            m_pending.erase(m_pending.begin() + long(i));
        }

        for (size_t i = 0; i < m_shots.size();) {
            Projectile &s = m_shots[i];
            s.t += dt / std::max(0.05f, s.duration);
            if (s.kind == 2) {
                // 导弹尾迹：一团团排开的灰烟，比点状拖尾更像“飞过去了一条线”
                s.trail -= dt;
                if (s.trail <= 0.0f) {
                    const bool heavy = s.heavy;
                    s.trail = heavy ? 0.022f : 0.028f;
                    const QVector3D pos = shotPos(s);
                    Particle p;
                    p.pos = pos;
                    p.vel = QVector3D(float(std::rand() % 7 - 3) * 0.35f, 1.2f,
                                      float(std::rand() % 7 - 3) * 0.35f);
                    p.maxLife = heavy ? 1.0f : 0.9f;
                    p.life = 0.0f;
                    p.size0 = heavy ? 3.2f : 2.6f;
                    p.size1 = heavy ? 11.0f : 8.5f;
                    p.c0 = heavy ? QVector3D(0.86f, 0.82f, 0.76f) : QVector3D(0.80f, 0.78f, 0.74f);
                    p.c1 = QVector3D(0.52f, 0.51f, 0.49f);
                    p.a0 = heavy ? 0.62f : 0.55f;
                    p.a1 = 0.0f;
                    p.tile = 2;
                    p.additive = false;
                    m_parts.push_back(p);
                    if (heavy) {
                        // 固定火箭炮：尾迹里再带一团亮芯，远看是一条发光的火尾
                        Particle e;
                        e.pos = pos;
                        e.vel = QVector3D(float(std::rand() % 5 - 2) * 0.4f, 1.0f,
                                          float(std::rand() % 5 - 2) * 0.4f);
                        e.maxLife = 0.42f;
                        e.life = 0.0f;
                        e.size0 = 5.2f;
                        e.size1 = 1.2f;
                        e.c0 = QVector3D(1.0f, 0.86f, 0.52f);
                        e.c1 = QVector3D(1.0f, 0.32f, 0.06f);
                        e.a0 = 0.9f;
                        e.a1 = 0.0f;
                        e.tile = 1;
                        e.additive = true;
                        m_parts.push_back(e);
                    }
                }
            }
            if (s.t >= 1.0f) {
                spawnImpact(s.to, s.kind, s.impact, s.shake, s.heavy);
                m_shots.erase(m_shots.begin() + long(i));
            } else {
                ++i;
            }
        }
    }

    QVector3D shotPos(const Projectile &s) const {
        const float t = qBound(0.0f, s.t, 1.0f);
        QVector3D p = s.from + (s.to - s.from) * t;
        p.setY(p.y() + s.peak * 4.0f * t * (1.0f - t));
        return p;
    }

    void updateParticles(float dt) {
        for (size_t i = 0; i < m_parts.size();) {
            Particle &p = m_parts[i];
            p.life += dt;
            if (p.life >= p.maxLife) {
                m_parts.erase(m_parts.begin() + long(i));
                continue;
            }
            p.vel.setY(p.vel.y() - p.gravity * dt);
            p.vel *= (1.0f - p.drag * dt);
            p.pos += p.vel * dt;
            ++i;
        }
    }

    // 炮口焰：核心闪光 + 沿枪管拉长的一层 + 前喷的烟 + 火花，再补一盏瞬时点光，
    // 让炮塔、车体和脚下的地面真的被照亮一瞬——这一下比单纯的贴片亮光值钱。
    void spawnMuzzle(const QVector3D &pos, const QVector3D &dir, float scale, bool heavy) {
        const float s = qMax(0.4f, scale);
        Particle f;
        f.pos = pos;
        f.maxLife = 0.075f;
        f.size0 = 9.0f * s;
        f.size1 = 2.8f * s;
        f.c0 = QVector3D(1.0f, 0.95f, 0.68f);
        f.c1 = QVector3D(1.0f, 0.72f, 0.30f);
        f.a0 = 1.0f;
        f.a1 = 0.0f;
        f.tile = 1;
        f.additive = true;
        m_parts.push_back(f);

        // 顺着枪管方向拉长的一束焰
        Particle cone;
        cone.pos = pos + dir * (4.0f * s);
        cone.maxLife = 0.09f;
        cone.size0 = 4.5f * s;
        cone.size1 = 15.0f * s;
        cone.stretch = 2.6f;
        cone.angle =
            std::atan2(QVector3D::dotProduct(dir, m_up), QVector3D::dotProduct(dir, m_right));
        cone.useAngle = true;
        cone.c0 = QVector3D(1.0f, 0.90f, 0.55f);
        cone.c1 = QVector3D(1.0f, 0.58f, 0.16f);
        cone.a0 = 0.80f;
        cone.a1 = 0.0f;
        cone.tile = 1;
        cone.additive = true;
        m_parts.push_back(cone);

        // 前喷的烟
        Particle sm;
        sm.pos = pos + dir * (2.0f * s);
        sm.vel = dir * (9.0f * s) + QVector3D(0, 1.6f, 0);
        sm.maxLife = 0.55f + 0.2f * s;
        sm.size0 = 2.0f * s;
        sm.size1 = 8.0f * s;
        sm.c0 = QVector3D(0.68f, 0.66f, 0.62f);
        sm.c1 = QVector3D(0.46f, 0.45f, 0.43f);
        sm.a0 = 0.34f;
        sm.a1 = 0.0f;
        sm.tile = 2;
        sm.additive = false;
        m_parts.push_back(sm);

        // 火花
        for (int i = 0; i < 3; ++i) {
            Particle p;
            p.pos = pos;
            const float a = float(std::rand() % 628) * 0.01f;
            p.vel = dir * (12.0f + float(std::rand() % 14)) +
                    QVector3D(std::cos(a) * 3.0f, 2.0f + float(std::rand() % 4), std::sin(a) * 3.0f);
            p.gravity = 22.0f;
            p.maxLife = 0.18f + float(std::rand() % 12) * 0.01f;
            p.size0 = 1.5f * s;
            p.size1 = 0.3f;
            p.c0 = QVector3D(1.0f, 0.92f, 0.55f);
            p.c1 = QVector3D(1.0f, 0.42f, 0.08f);
            p.tile = 1;
            p.additive = true;
            m_parts.push_back(p);
        }

        // 动光：枪弹只照亮枪口一圈，炮弹能把整台车和脚下的地映亮
        addFlash(pos, heavy ? 2.6f * s : 0.55f * s, (heavy ? 46.0f : 16.0f) * s,
                 heavy ? QVector3D(1.0f, 0.78f, 0.45f) : QVector3D(1.0f, 0.85f, 0.55f));
    }

    void addFlash(const QVector3D &pos, float power, float range, const QVector3D &color) {
        FlashPulse f;
        f.pos = pos;
        f.color = color;
        f.life = 0.0f;
        f.maxLife = 0.11f;
        f.power = power;
        f.range = range;
        m_flashes.push_back(f);
        if (m_flashes.size() > 32) {
            m_flashes.erase(m_flashes.begin());
        }
    }

    // 屏幕震动按离镜头中心的距离衰减：远处炸开只是轻轻一颤，近处才晃得厉害
    void addShake(const QVector3D &pos, float amount) {
        const float d = (pos - m_target).length();
        const float fall = qBound(0.0f, 1.0f - d / 420.0f, 1.0f);
        m_shake = qMax(m_shake, amount * fall);
    }

    void spawnImpact(const QVector3D &pos, int kind, float scale, float shake, bool heavy = false) {
        if (kind == 0) {
            // 枪弹：几颗火花 + 一小团土，不炸
            for (int i = 0; i < 3; ++i) {
                Particle p;
                p.pos = pos;
                const float a = float(std::rand() % 628) * 0.01f;
                p.vel = QVector3D(std::cos(a) * 8.0f, 5.0f + float(std::rand() % 5), std::sin(a) * 8.0f);
                p.gravity = 18.0f;
                p.maxLife = 0.25f + float(std::rand() % 20) * 0.01f;
                p.size0 = 1.8f;
                p.size1 = 0.4f;
                p.c0 = QVector3D(1.0f, 0.85f, 0.4f);
                p.c1 = QVector3D(0.9f, 0.35f, 0.1f);
                p.tile = 1;
                m_parts.push_back(p);
            }
            Particle s;
            s.pos = pos;
            s.vel = QVector3D(0, 2.4f, 0);
            s.maxLife = 0.6f;
            s.size0 = 2.0f;
            s.size1 = 6.5f;
            s.c0 = QVector3D(0.55f, 0.52f, 0.48f);
            s.c1 = QVector3D(0.42f, 0.40f, 0.38f);
            s.a0 = 0.4f;
            s.a1 = 0.0f;
            s.tile = 2;
            s.additive = false;
            m_parts.push_back(s);
            return;
        }
        spawnExplosion(pos, scale, heavy);
        addShake(pos, shake);
    }

    void spawnExplosion(const QVector3D &pos, float scale, bool heavy = false) {
        // 闪光
        Particle f;
        f.pos = pos;
        f.maxLife = heavy ? 0.20f : 0.16f;
        f.size0 = (heavy ? 30.0f : 26.0f) * scale;
        f.size1 = 6.0f;
        f.c0 = QVector3D(1.0f, 0.96f, 0.75f);
        f.c1 = QVector3D(1.0f, 0.55f, 0.15f);
        f.tile = 1;
        f.additive = true;
        m_parts.push_back(f);

        // 火球
        const int fireCount = heavy ? 5 : 3;
        for (int i = 0; i < fireCount; ++i) {
            Particle p;
            p.pos = pos + QVector3D(float(std::rand() % 9 - 4), float(std::rand() % 5), float(std::rand() % 9 - 4));
            p.vel = QVector3D(0, 5.0f + float(std::rand() % 4), 0);
            p.maxLife = 0.55f + 0.1f * float(i);
            p.size0 = (9.0f + float(std::rand() % 6)) * scale * (heavy ? 1.12f : 1.0f);
            p.size1 = (16.0f + float(std::rand() % 8)) * scale * (heavy ? 1.12f : 1.0f);
            p.c0 = QVector3D(1.0f, 0.62f, 0.16f);
            p.c1 = QVector3D(0.55f, 0.22f, 0.06f);
            p.a0 = 0.95f;
            p.a1 = 0.0f;
            p.tile = 0;
            f.additive = true;
            m_parts.push_back(p);
        }

        // 烟柱
        const int smokeCount = heavy ? 7 : 5;
        for (int i = 0; i < smokeCount; ++i) {
            Particle p;
            p.pos = pos + QVector3D(float(std::rand() % 12 - 6), 2.0f, float(std::rand() % 12 - 6));
            p.vel = QVector3D(0, 3.0f + float(std::rand() % 4), 0);
            p.maxLife = 1.1f + 0.2f * float(i);
            p.size0 = 8.0f * scale * (heavy ? 1.08f : 1.0f);
            p.size1 = 26.0f * scale * (heavy ? 1.12f : 1.0f);
            p.c0 = QVector3D(0.30f, 0.28f, 0.26f);
            p.c1 = QVector3D(0.62f, 0.60f, 0.58f);
            p.a0 = 0.55f;
            p.a1 = 0.0f;
            p.tile = 2;
            p.additive = false;
            m_parts.push_back(p);
        }

        // 火花
        const int sparkCount = heavy ? 16 : 10;
        for (int i = 0; i < sparkCount; ++i) {
            Particle p;
            p.pos = pos + QVector3D(0, 1.0f, 0);
            const float a = float(std::rand() % 628) * 0.01f;
            const float up = 6.0f + float(std::rand() % 12);
            const float r = 6.0f + float(std::rand() % 10);
            p.vel = QVector3D(std::cos(a) * r, up, std::sin(a) * r);
            p.gravity = 26.0f;
            p.maxLife = 0.5f + float(std::rand() % 30) * 0.01f;
            p.size0 = (heavy ? 3.1f : 2.6f) * scale;
            p.size1 = 0.6f;
            p.c0 = QVector3D(1.0f, 0.85f, 0.4f);
            p.c1 = QVector3D(1.0f, 0.35f, 0.05f);
            p.tile = 1;
            m_parts.push_back(p);
        }

        // 冲击环
        Particle ring;
        ring.pos = QVector3D(pos.x(), terrain::ground(pos.x(), pos.z()).y() + 0.6f, pos.z());
        ring.maxLife = heavy ? 0.62f : 0.5f;
        ring.size0 = (heavy ? 10.0f : 8.0f) * scale;
        ring.size1 = (heavy ? 44.0f : 34.0f) * scale;
        ring.c0 = QVector3D(1.0f, 0.9f, 0.6f);
        ring.c1 = QVector3D(0.9f, 0.6f, 0.3f);
        ring.a0 = 0.75f;
        ring.a1 = 0.0f;
        ring.tile = 3;
        ring.additive = true;
        m_parts.push_back(ring);

        // 动光：爆炸把整片地面和车体点亮一下
        addFlash(pos, (heavy ? 3.8f : 3.2f) * scale, (heavy ? 84.0f : 70.0f) * scale,
                 QVector3D(1.0f, 0.72f, 0.34f));

        // 碎块：几块带重力的暗色碎片，爆炸才有“有东西被炸开了”的实感
        const int debrisCount = heavy ? 10 : 7;
        for (int i = 0; i < debrisCount; ++i) {
            Particle p;
            p.pos = pos + QVector3D(float(std::rand() % 5 - 2), 1.0f, float(std::rand() % 5 - 2));
            const float a = float(std::rand() % 628) * 0.01f;
            const float r = 9.0f + float(std::rand() % 14);
            p.vel = QVector3D(std::cos(a) * r, 9.0f + float(std::rand() % 12), std::sin(a) * r);
            p.gravity = 30.0f;
            p.maxLife = 0.55f + float(std::rand() % 25) * 0.01f;
            p.size0 = (1.6f + float(std::rand() % 10) * 0.1f) * scale;
            p.size1 = p.size0 * 0.55f;
            p.c0 = QVector3D(0.16f, 0.14f, 0.12f);
            p.c1 = QVector3D(0.09f, 0.08f, 0.07f);
            p.tile = 2;
            p.additive = false;
            m_parts.push_back(p);
        }

        // 地面焦痕：炸过的地方留下一块焦黑，十几秒里慢慢淡掉
        const QVector3D g = terrain::ground(pos.x(), pos.z());
        Scorch sc;
        sc.pos = QVector3D(pos.x(), g.y() + 0.06f, pos.z());
        sc.size = ((heavy ? 8.5f : 7.0f) + float(std::rand() % 5)) * scale;
        sc.life = 0.0f;
        sc.maxLife = 12.0f + float(std::rand() % 6);
        m_scorches.push_back(sc);
        if (m_scorches.size() > 24) {
            m_scorches.erase(m_scorches.begin());
        }
    }

    // ---------- 可见性 ----------

    void invalidateFog() {
        m_fogDirty = true;
        m_dirty = true;
    }

    // 旧模型兜底值；正式单位一律使用 SimUnit/RenderUnit 自带的 sight（来自型号表）。
    float sightOfModel(int model) const {
        switch (model) {
        case 0: return 400.0f;   // 坦克
        case 1: return 240.0f;   // 装甲车
        case 2: return 850.0f;   // 自行火炮
        case 3: return 700.0f;   // 导弹车
        case 4: return 700.0f;   // 反坦克/防空
        case 5: return 130.0f;   // 雷达兜底（正式单位用自带 sight）
        case 6: return 210.0f;   // 步兵
        case 7: return 120.0f;   // 工程兵
        case 8: return 260.0f;   // 有人机
        case 9: return 72.0f;    // 无人机兜底（正式单位用自带 sight）
        case 10: return 0.0f;    // 固定火箭炮没有视野，只能靠队友提供目标
        case 11: return 24.0f;   // 采矿队：视野极小
        default: return 240.0f;
        }
    }
    float sightOf(const RenderUnit &u) const {
        // 只认单位自带的 sight（由型号表换算）。不能按模型兜底：部署预览幽灵单位
        // 以前没填 sight，fallback 到模型表里 400~850 的兜底值，一放重型反坦克就把全图点亮。
        return u.sight > 0.0f ? u.sight : 0.0f;
    }

    void recomputeFog() {
        if (m_vis.empty()) {
            return;
        }
        std::fill(m_vis.begin(), m_vis.end(), 0.0f);
        if (!m_fog) {
            // 部署/上帝视角只是“当前全亮”，不能写进已探索记忆；否则回到战斗时全图都留半亮。
            std::fill(m_vis.begin(), m_vis.end(), 1.0f);
            m_fogDirty = false;
            return;
        }
        const float sx = (terrain::kMaxX - terrain::kMinX) / float(m_visW);
        const float sz = (terrain::kMaxZ - terrain::kMinZ) / float(m_visH);
        for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
            const RenderUnit &u = it.value();
            if (u.side != m_friendly || !u.alive) {
                continue;
            }
            const float r = sightOf(u);
            const int gx = int((u.pos.x() - terrain::kMinX) / sx);
            const int gz = int((u.pos.z() - terrain::kMinZ) / sz);
            const int rad = int(std::ceil(r / std::min(sx, sz)));
            for (int dz = -rad; dz <= rad; ++dz) {
                const int z = gz + dz;
                if (z < 0 || z >= m_visH) {
                    continue;
                }
                for (int dx = -rad; dx <= rad; ++dx) {
                    const int x = gx + dx;
                    if (x < 0 || x >= m_visW) {
                        continue;
                    }
                    const float wx = terrain::kMinX + (float(x) + 0.5f) * sx;
                    const float wz = terrain::kMinZ + (float(z) + 0.5f) * sz;
                    const float ddx = wx - u.pos.x(), ddz = wz - u.pos.z();
                    if (ddx * ddx + ddz * ddz <= r * r) {
                        const size_t idx = size_t(z) * size_t(m_visW) + size_t(x);
                        m_vis[idx] = 1.0f;
                        m_seen[idx] = 1;
                    }
                }
            }
        }
        for (size_t i = 0; i < m_vis.size(); ++i) {
            if (m_vis[i] == 0.0f) {
                m_vis[i] = m_seen[i] ? 0.45f : 0.0f;
            }
        }
        m_fogDirty = false;
        m_visUpload = true;
    }

    bool unitVisible(const RenderUnit &u) const {
        if (!m_fog || u.side == m_friendly) {
            return true;
        }
        // 密林隐蔽：敌方林内单位只能在被本方雷达/无人机发现后显示；普通视野哪怕扫到也不露头。
        if (u.inForest) {
            return u.forestDetected;
        }
        for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
            const RenderUnit &f = it.value();
            if (f.side != m_friendly || !f.alive) {
                continue;
            }
            const float r = sightOf(f);
            const float dx = u.pos.x() - f.pos.x(), dz = u.pos.z() - f.pos.z();
            if (dx * dx + dz * dz < r * r) {
                return true;
            }
        }
        return false;
    }

    // ---------- 网格构建 ----------

    void buildTerrain() {
        // 索引网格：约 1.65 个世界单位一个格子，起伏与颜色过渡更细腻。
        const int nx = 361;
        const int nz = 217;
        m_terrainMesh.verts.clear();
        m_terrainMesh.verts.reserve(size_t(nx * nz * kVertexFloats));
        m_terrainMinY = 1.0e9f;
        for (int j = 0; j < nz; ++j) {
            const float z = terrain::kMinZ + (terrain::kMaxZ - terrain::kMinZ) * float(j) / float(nz - 1);
            for (int i = 0; i < nx; ++i) {
                const float x = terrain::kMinX + (terrain::kMaxX - terrain::kMinX) * float(i) / float(nx - 1);
                const QVector3D c = terrain::color(x, z);
                const QVector3D n = terrain::normal(x, z);
                const float y = terrain::height(x, z);
                m_terrainMinY = qMin(m_terrainMinY, y);
                m_terrainMesh.verts.push_back(x);
                m_terrainMesh.verts.push_back(y);
                m_terrainMesh.verts.push_back(z);
                m_terrainMesh.verts.push_back(n.x());
                m_terrainMesh.verts.push_back(n.y());
                m_terrainMesh.verts.push_back(n.z());
                m_terrainMesh.verts.push_back(c.x());
                m_terrainMesh.verts.push_back(c.y());
                m_terrainMesh.verts.push_back(c.z());
            }
        }
        m_terrainMesh.vertexCount = nx * nz;
        m_terrainMesh.indices.clear();
        m_terrainMesh.indices.reserve(size_t((nx - 1) * (nz - 1) * 6));
        for (int j = 0; j < nz - 1; ++j) {
            for (int i = 0; i < nx - 1; ++i) {
                const unsigned int a = static_cast<unsigned int>(j * nx + i);
                const unsigned int b = a + 1;
                const unsigned int c = a + static_cast<unsigned int>(nx);
                const unsigned int d = c + 1;
                m_terrainMesh.indices.push_back(a);
                m_terrainMesh.indices.push_back(c);
                m_terrainMesh.indices.push_back(b);
                m_terrainMesh.indices.push_back(b);
                m_terrainMesh.indices.push_back(c);
                m_terrainMesh.indices.push_back(d);
            }
        }
        m_terrainInstance = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    }

    // 地图外的地面裙边：避免镜头拉到边缘时露出天空。
    // 高度取地形最低点再下压 3 个单位——曾经固定在 y=-6，
    // 而河道与湖底比这更低，结果这块平板从上方把整条河谷切平，
    // 既挡住水面，也在阴影图里盖住谷地和植被。
    // 地图外的那一圈：不是一块平板，而是一圈崖壁斜坡接上外围荒地。
    // 崖顶贴着地形边缘的实际高度，往下两级台阶落到最低点，颜色越远越暗，
    // 配合雾气把视线自然地挡在地图边界上。
    void buildSkirt() {
        const float baseY = m_terrainMinY - 3.0f;
        std::vector<float> &V = m_skirtMesh.verts;
        V.clear();
        auto vtx = [&](float x, float y, float z, const QVector3D &n, const QVector3D &c) {
            V.push_back(x);
            V.push_back(y);
            V.push_back(z);
            V.push_back(n.x());
            V.push_back(n.y());
            V.push_back(n.z());
            V.push_back(c.x());
            V.push_back(c.y());
            V.push_back(c.z());
        };
        auto tri = [&](const QVector3D &a, const QVector3D &b, const QVector3D &c,
                       const QVector3D &outward, const QVector3D &col) {
            QVector3D n = QVector3D::crossProduct(b - a, c - a);
            if (n.lengthSquared() < 1e-9f) {
                return;
            }
            n.normalize();
            if (QVector3D::dotProduct(n, outward) < 0.0f) {
                n = -n;
            }
            vtx(a.x(), a.y(), a.z(), n, col);
            vtx(b.x(), b.y(), b.z(), n, col);
            vtx(c.x(), c.y(), c.z(), n, col);
        };

        // 地图外的荒地是一整块平板时最出戏：用低频噪声给它起伏和斑驳，
        // 频率压低，远看才不会碎成噪点。
        auto hash2 = [](float x, float z) {
            const float s = std::sin(x * 127.1f + z * 311.7f) * 43758.5453f;
            return s - std::floor(s);
        };
        auto noise2 = [&](float x, float z) {
            const float xi = std::floor(x), zi = std::floor(z);
            const float fx = x - xi, fz = z - zi;
            const float u = fx * fx * (3.0f - 2.0f * fx);
            const float v = fz * fz * (3.0f - 2.0f * fz);
            const float a = hash2(xi, zi), b = hash2(xi + 1.0f, zi);
            const float c = hash2(xi, zi + 1.0f), d = hash2(xi + 1.0f, zi + 1.0f);
            const float ab = a + (b - a) * u, cd = c + (d - c) * u;
            return ab + (cd - ab) * v;
        };
        auto distOut = [](float x, float z) {
            const float dx = qMax(0.0f, qMax(float(terrain::kMinX) - x, x - float(terrain::kMaxX)));
            const float dz = qMax(0.0f, qMax(float(terrain::kMinZ) - z, z - float(terrain::kMaxZ)));
            return std::sqrt(dx * dx + dz * dz);
        };

        // ---- 崖壁：沿四条边把地形边缘垂下去，分三层做出岩层 ----
        const QVector3D rockTop(0.152f, 0.146f, 0.126f);
        const QVector3D rockMid(0.104f, 0.101f, 0.089f);
        const QVector3D rockLow(0.072f, 0.075f, 0.068f);
        const float e = float(terrain::kMaxX);      // 300
        const float step = 7.5f;
        auto edgePoint = [&](float along, int side, float outward) {
            // side 0=-Z 1=+Z 2=-X 3=+X
            switch (side) {
            case 0: return QVector2D(along, -e - outward);
            case 1: return QVector2D(along, e + outward);
            case 2: return QVector2D(-e - outward, along);
            default: return QVector2D(e + outward, along);
            }
        };
        auto edgeHeight = [&](float along, int side) {
            switch (side) {
            case 0: return terrain::height(along, -e + 0.5f);
            case 1: return terrain::height(along, e - 0.5f);
            case 2: return terrain::height(-e + 0.5f, along);
            default: return terrain::height(e - 0.5f, along);
            }
        };
        auto outwardOf = [&](int side) {
            switch (side) {
            case 0: return QVector3D(0, 0, -1);
            case 1: return QVector3D(0, 0, 1);
            case 2: return QVector3D(-1, 0, 0);
            default: return QVector3D(1, 0, 0);
            }
        };
        // 崖线外扩量随位置抖动，整条边界才不会像一刀切出来的直边
        auto wobAt = [&](float along, int side) {
            return noise2(along * 0.017f, float(side) * 13.7f) * 0.68f
                 + noise2(along * 0.061f, float(side) * 3.1f + 4.0f) * 0.32f;
        };
        for (int side = 0; side < 4; ++side) {
            const QVector3D out = outwardOf(side);
            for (float a = -e; a < e - 0.01f; a += step) {
                const float a1 = qMin(e, a + step);
                const float h0 = edgeHeight(a, side);
                const float h1 = edgeHeight(a1, side);
                const float w0 = wobAt(a, side);
                const float w1 = wobAt(a1, side);
                // 每一层的水平外扩距离
                const float d1 = 6.0f + w0 * 7.0f, d1b = 6.0f + w1 * 7.0f;
                const float d2 = 20.0f + w0 * 15.0f, d2b = 20.0f + w1 * 15.0f;
                const float d3 = 38.0f + w0 * 20.0f, d3b = 38.0f + w1 * 20.0f;
                const QVector2D p0 = edgePoint(a, side, 0.0f);
                const QVector2D p1 = edgePoint(a1, side, 0.0f);
                const QVector3D A0(p0.x(), h0 - 0.15f, p0.y());
                const QVector3D A1(p1.x(), h1 - 0.15f, p1.y());
                const QVector2D m0 = edgePoint(a, side, d1), m1 = edgePoint(a1, side, d1b);
                const QVector2D n0 = edgePoint(a, side, d2), n1 = edgePoint(a1, side, d2b);
                const QVector2D r0 = edgePoint(a, side, d3), r1 = edgePoint(a1, side, d3b);
                const float yM0 = baseY + (h0 - baseY) * 0.56f;
                const float yM1 = baseY + (h1 - baseY) * 0.56f;
                const float yN0 = baseY + (h0 - baseY) * 0.17f;
                const float yN1 = baseY + (h1 - baseY) * 0.17f;
                const QVector3D B0(m0.x(), yM0, m0.y());
                const QVector3D B1(m1.x(), yM1, m1.y());
                const QVector3D C0(n0.x(), yN0, n0.y());
                const QVector3D C1(n1.x(), yN1, n1.y());
                const QVector3D D0(r0.x(), baseY, r0.y());
                const QVector3D D1(r1.x(), baseY, r1.y());
                // 逐段微调明度，岩壁上有深浅变化才不像一块刷平的灰墙
                const float shade = 0.80f + 0.40f * noise2(a * 0.09f, float(side) * 5.3f);
                const QVector3D cTop = rockTop * shade;
                const QVector3D cMid = rockMid * (0.86f + 0.28f * shade);
                const QVector3D cLow = rockLow * (0.90f + 0.20f * shade);
                tri(A0, A1, B1, out, cTop);
                tri(A0, B1, B0, out, cTop);
                tri(B0, B1, C1, out, cMid);
                tri(B0, C1, C0, out, cMid);
                tri(C0, C1, D1, out, cLow);
                tri(C0, D1, D0, out, cLow);
            }
        }

        // ---- 外围荒地：低频起伏 + 斑驳色，远处交给大气雾 ----
        const float xs[] = {-900.0f, -620.0f, -430.0f, -350.0f, -300.0f, 300.0f,
                            350.0f, 430.0f, 620.0f, 900.0f};
        const int nxs = int(sizeof(xs) / sizeof(xs[0]));
        // 越往外抬得越高，和远山的山脚接上，地平线不再是刀切一样的一条
        auto groundY = [&](float x, float z) {
            const float d = distOut(x, z);
            const float t = qBound(0.0f, (d - 210.0f) / 430.0f, 1.0f);
            return baseY + 22.0f * t * t
                 + (noise2(x * 0.0065f + 11.0f, z * 0.0065f + 5.0f) - 0.5f) * 9.0f * t;
        };
        auto groundCol = [&](float x, float z) {
            const float d = distOut(x, z);
            const float k = qBound(0.0f, d / 340.0f, 1.0f);
            const float n = noise2(x * 0.013f, z * 0.013f) * 0.62f
                          + noise2(x * 0.049f + 3.0f, z * 0.049f + 7.0f) * 0.38f;
            QVector3D c(0.060f, 0.066f, 0.050f);
            c *= 0.72f + 0.56f * n;
            c *= 1.0f - 0.45f * k;
            c += QVector3D(0.016f, 0.020f, 0.026f) * (0.50f + 0.50f * k);
            return c;
        };
        for (int i = 0; i + 1 < nxs; ++i) {
            for (int j = 0; j + 1 < nxs; ++j) {
                const float x0 = xs[i], x1 = xs[i + 1];
                const float z0 = xs[j], z1 = xs[j + 1];
                const bool insideX = x0 >= -300.0f && x1 <= 300.0f;
                const bool insideZ = z0 >= -300.0f && z1 <= 300.0f;
                if (insideX && insideZ) {
                    continue;
                }
                const QVector3D a(x0, groundY(x0, z0), z0), b(x1, groundY(x1, z0), z0);
                const QVector3D c(x1, groundY(x1, z1), z1), d(x0, groundY(x0, z1), z1);
                const QVector3D n(0, 1, 0);
                // 一个格子拆成两个三角，四个角各自取色，边界处才有渐变
                const QVector3D ca = groundCol(x0, z0), cb = groundCol(x1, z0);
                const QVector3D cc = groundCol(x1, z1), cd = groundCol(x0, z1);
                vtx(a.x(), a.y(), a.z(), n, ca);
                vtx(b.x(), b.y(), b.z(), n, cb);
                vtx(c.x(), c.y(), c.z(), n, cc);
                vtx(a.x(), a.y(), a.z(), n, ca);
                vtx(c.x(), c.y(), c.z(), n, cc);
                vtx(d.x(), d.y(), d.z(), n, cd);
            }
        }
        m_skirtMesh.vertexCount = int(V.size() / kVertexFloats);
        m_skirtMesh.indices.clear();
        m_skirtMesh.indexCount = 0;
        m_skirtInst = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    }

    void buildStaticInstances() {
        const std::vector<terrain::Plant> &plants = terrain::plants();
        for (int i = 0; i < kPropModelCount; ++i) {
            m_propInst[size_t(i)].clear();
        }
        // 道具 OBJ 的顶点色是导素材时烘进去的近似色（树是黄绿、草与房子接近白色），
        // 逐型号再乘一层基色，才能得到正确的植被与建材色调。
        static const QVector3D kPropTint[kPropModelCount] = {
            QVector3D(1.00f, 1.00f, 1.00f),  // 阔叶树（顶点色已经是树色，不再上色）
            QVector3D(0.58f, 0.57f, 0.53f),  // 石
            QVector3D(0.78f, 0.68f, 0.53f),  // 房
            QVector3D(0.31f, 0.46f, 0.17f),  // 草
            QVector3D(0.29f, 0.42f, 0.16f),  // 灌木
            QVector3D(0.74f, 0.64f, 0.50f),  // 房 2
            QVector3D(0.72f, 0.62f, 0.48f),  // 房 3
            QVector3D(0.82f, 0.68f, 0.48f),  // 木桶
            QVector3D(0.80f, 0.66f, 0.45f),  // 木箱
            QVector3D(0.78f, 0.65f, 0.46f),  // 栅栏
            QVector3D(1.00f, 1.00f, 1.00f),  // 针叶树
            QVector3D(1.00f, 1.00f, 1.00f),  // 枯树
            QVector3D(1.00f, 1.00f, 1.00f),  // 阔叶树变体
        };
        m_propShadowInst.clear();
        for (const terrain::Plant &p : plants) {
            if (p.model < 0 || p.model >= kPropModelCount) {
                continue;
            }
            const float tint = qBound(0.6f, p.tint, 1.25f);
            const QVector3D base = kPropTint[p.model] * tint;
            m_propInst[size_t(p.model)].push_back(p.pos.x());
            m_propInst[size_t(p.model)].push_back(p.pos.y());
            m_propInst[size_t(p.model)].push_back(p.pos.z());
            m_propInst[size_t(p.model)].push_back(p.yaw);
            m_propInst[size_t(p.model)].push_back(p.scale);
            m_propInst[size_t(p.model)].push_back(base.x());
            m_propInst[size_t(p.model)].push_back(base.y());
            m_propInst[size_t(p.model)].push_back(base.z());

            // 静态接触阴影：树、房、石，草与灌木不投
            if (p.model != 3 && p.model != 4) {
                const bool tree = p.model == 0 || p.model == 10 || p.model == 11 || p.model == 12;
                const float s = p.scale * (tree ? (p.model == 10 ? 0.52f : 0.66f)
                                                : (p.model == 2 ? 0.9f : 0.6f));
                pushQuad(m_propShadowInst, p.pos + QVector3D(0.0f, 0.08f, 0.0f), s, s,
                         QColor(0, 0, 0, 64), p.yaw, 0);
            }
        }
        const std::vector<terrain::Mountain> &mountains = terrain::mountains();
        m_bigMtnInst.clear();
        m_smallMtnInst.clear();
        for (const terrain::Mountain &m : mountains) {
            std::vector<float> &dst = m.model == 0 ? m_bigMtnInst : m_smallMtnInst;
            dst.push_back(m.pos.x());
            dst.push_back(m.pos.y());
            dst.push_back(m.pos.z());
            dst.push_back(m.yaw);
            dst.push_back(m.scale);
            dst.push_back(0.46f);
            dst.push_back(0.45f);
            dst.push_back(0.43f);
        }
        bakeBoxes();
    }

    // 桥面与栏杆是非等比立方体，实例化无法表达，这里把几何直接烘焙到世界坐标，
    // 顶点色写入物件颜色，最终整批只画一次。
    void bakeBoxes() {
        m_box.verts.clear();
        const int n = m_boxUnit.vertexCount;
        for (const terrain::PropBox &b : terrain::boxes()) {
            const float cy = std::cos(b.yaw), sy = std::sin(b.yaw);
            for (int i = 0; i < n; ++i) {
                const float *v = &m_boxUnit.verts[size_t(i) * kVertexFloats];
                const float px = v[0] * b.size.x();
                const float py = v[1] * b.size.y();
                const float pz = v[2] * b.size.z();
                const float nx = v[3], ny = v[4], nz = v[5];
                m_box.verts.push_back(b.pos.x() + px * cy + pz * sy);
                m_box.verts.push_back(b.pos.y() + py);
                m_box.verts.push_back(b.pos.z() - px * sy + pz * cy);
                m_box.verts.push_back(nx * cy + nz * sy);
                m_box.verts.push_back(ny);
                m_box.verts.push_back(-nx * sy + nz * cy);
                m_box.verts.push_back(b.color.x());
                m_box.verts.push_back(b.color.y());
                m_box.verts.push_back(b.color.z());
            }
        }
        m_box.vertexCount = int(m_box.verts.size() / kVertexFloats);
        m_boxInst = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    }

    void buildGroundQuads(std::vector<float> &out) {
        // 静态布景的接触阴影
        out.insert(out.end(), m_propShadowInst.begin(), m_propShadowInst.end());

        // 部署格
        if (m_deploy) {
            for (const QVector3D &c : m_deployCells) {
                const QVector3D g = terrain::ground(c.x(), c.z());
                pushQuad(out, g + QVector3D(0, 0.16f, 0),
                         (terrain::kMaxX - terrain::kMinX) / 50.0f - 0.4f,
                         (terrain::kMaxZ - terrain::kMinZ) / 50.0f - 0.4f,
                         QColor(70, 210, 120, 90), 0.0f, 5);
            }
            // 悬停格
            if (m_hoverCellValid) {
                const QVector3D g = terrain::ground(m_hoverCell.x(), m_hoverCell.z());
                const float pulse = 0.55f + 0.25f * std::sin(m_time * 6.0f);
                pushQuad(out, g + QVector3D(0, 0.22f, 0),
                         (terrain::kMaxX - terrain::kMinX) / 50.0f - 0.2f,
                         (terrain::kMaxZ - terrain::kMinZ) / 50.0f - 0.2f,
                         QColor(120, 255, 150, int(120 * pulse)), 0.0f, 4);
                pushQuad(out, g + QVector3D(0, 0.30f, 0), 18.0f, 18.0f,
                         QColor(255, 220, 110, int(150 * pulse)), 0.0f, 3);
            }
        }

        // 选中环
        for (const QString &id : m_selection) {
            if (!m_ru.contains(id)) {
                continue;
            }
            const RenderUnit &u = m_ru.value(id);
            const QVector3D g = terrain::ground(u.pos.x(), u.pos.z());
            const float pulse = 0.80f + 0.20f * std::sin(m_time * 4.0f);
            pushQuad(out, g + QVector3D(0, 0.16f, 0), 26.0f, 26.0f,
                     QColor(255, 214, 90, int(180 * pulse)), 0.0f, 3);
            pushQuad(out, g + QVector3D(0, 0.30f, 0), 20.0f, 20.0f,
                     QColor(255, 214, 90, 40), 0.0f, 4);
        }

        // 命令标记
        for (const OrderMark &m : m_marks) {
            const float k = m.life / 1.2f;
            const QVector3D g = terrain::ground(m.pos.x(), m.pos.z());
            pushQuad(out, g + QVector3D(0, 0.4f, 0), 6.0f + 30.0f * k, 6.0f + 30.0f * k,
                     QColor(120, 255, 160, int(200 * (1.0f - k))), 0.0f, 3);
        }

        // 单位落地阴影已经由阴影贴图负责，这里不再铺黑色方块——
        // 那块方块比车还大，斜插进地形里像一摊墨。
    }

    // 阵营色：只做轻微染色，车漆本色靠模型顶点色撑住，避免整片粉白/粉蓝。
    QVector3D sideTint(Side s) const {
        return s == Side::Red ? QVector3D(1.00f, 0.72f, 0.60f) : QVector3D(0.64f, 0.77f, 1.00f);
    }

    QVector3D turretOrigin(const RenderUnit &u, int m) const {
        const Rig &rig = m_vehicleRig[size_t(m)];
        const float th = qDegreesToRadians(u.yaw);
        const QVector3D pivot = QVector3D(std::cos(th) * rig.pivotX, rig.pivotY,
                                          std::sin(th) * rig.pivotX) * kUnitSize[m];
        const float tt = qDegreesToRadians(u.turretYaw);
        const QVector3D back(std::cos(tt), 0.0f, std::sin(tt));
        return u.pos + pivot - back * (u.recoil * 0.05f * kUnitSize[m]);
    }

    void buildUnitInstances(std::array<std::vector<float>, kUnitModelCount> &inst, bool wrecks) {
        if (!wrecks) {
            for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                const RenderUnit &u = it.value();
                if (!u.alive || !unitVisible(u)) {
                    continue;
                }
                const int m = qBound(0, u.model, kUnitModelCount - 1);
                const float size = kUnitSize[m];
                QVector3D pos = u.pos;
                if (kUnitAir[m]) {
                    pos.setY(pos.y() + 24.0f + 1.6f * std::sin(m_time * 1.8f + float(u.id.size())));
                } else if (m == 6 || m == 7) {
                    // 步兵行军：上下起伏 + 轻微左右晃，静止时只留呼吸
                    const float amp = qMin(1.0f, u.speed * 3.0f);
                    pos.setY(pos.y() + amp * 0.55f * std::fabs(std::sin(u.walk)));
                }
                const QVector3D tint = sideTint(u.side);
                inst[m].push_back(pos.x());
                inst[m].push_back(pos.y());
                inst[m].push_back(pos.z());
                float phi = modelYawFor(m, u.yaw);
                if (m == 6 || m == 7) {
                    const float amp = qMin(1.0f, u.speed * 3.0f);
                    phi += amp * 3.5f * std::sin(u.walk);   // 行军时左右摆
                }
                inst[m].push_back(phi);
                inst[m].push_back(size);
                inst[m].push_back(tint.x());
                inst[m].push_back(tint.y());
                inst[m].push_back(tint.z());
            }
        } else {
            for (const Wreck &w : m_wrecks) {
                const int m = qBound(0, w.model, kUnitModelCount - 1);
                if (m == 6 || m == 7) { continue; }   // 步兵尸体单独绘制，带倒地
                const float k = qBound(0.0f, 1.0f, (6.0f - w.life) / 6.0f);
                inst[m].push_back(w.pos.x());
                inst[m].push_back(w.pos.y() - 1.2f * k);
                inst[m].push_back(w.pos.z());
                inst[m].push_back(modelYawFor(m, w.yaw));
                inst[m].push_back(kUnitSize[m]);
                inst[m].push_back(0.20f);
                inst[m].push_back(0.18f);
                inst[m].push_back(0.16f);
            }
        }
    }

    // 炮塔单独一批实例：位置是转轴所在的点，朝向是炮塔自己的朝向。
    void buildTurretInstances(std::array<std::vector<float>, kUnitModelCount> &inst, bool wrecks) {
        if (!wrecks) {
            for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                const RenderUnit &u = it.value();
                if (!u.alive || !unitVisible(u)) {
                    continue;
                }
                const int m = qBound(0, u.model, kUnitModelCount - 1);
                if (!m_vehicleRig[size_t(m)].hasTurret) {
                    continue;
                }
                const QVector3D pos = turretOrigin(u, m);
                const QVector3D tint = sideTint(u.side);
                inst[m].push_back(pos.x());
                inst[m].push_back(pos.y());
                inst[m].push_back(pos.z());
                inst[m].push_back(modelYawFor(m, u.turretYaw));
                inst[m].push_back(kUnitSize[m]);
                inst[m].push_back(tint.x());
                inst[m].push_back(tint.y());
                inst[m].push_back(tint.z());
            }
        } else {
            for (const Wreck &w : m_wrecks) {
                const int m = qBound(0, w.model, kUnitModelCount - 1);
                if (!m_vehicleRig[size_t(m)].hasTurret) {
                    continue;
                }
                const float k = qBound(0.0f, 1.0f, (6.0f - w.life) / 6.0f);
                const Rig &rig = m_vehicleRig[size_t(m)];
                const float th = qDegreesToRadians(w.yaw);
                QVector3D pos = w.pos;
                pos.setY(pos.y() - 1.2f * k);
                pos += QVector3D(std::cos(th) * rig.pivotX, rig.pivotY, std::sin(th) * rig.pivotX) *
                       kUnitSize[m];
                inst[m].push_back(pos.x());
                inst[m].push_back(pos.y());
                inst[m].push_back(pos.z());
                inst[m].push_back(modelYawFor(m, w.turretYaw));
                inst[m].push_back(kUnitSize[m]);
                inst[m].push_back(0.20f);
                inst[m].push_back(0.18f);
                inst[m].push_back(0.16f);
            }
        }
    }

    // ---------- 离屏渲染目标 ----------

    void destroyRenderTargets() {
        for (GLuint *t : {&m_sceneTex, &m_brightTex, &m_bloomTex[0], &m_bloomTex[1],
                          &m_shadowTex}) {
            if (*t != 0) {
                glDeleteTextures(1, t);
                *t = 0;
            }
        }
        // 场景深度是 renderbuffer，名字空间与 texture 不同，必须分开删
        if (m_sceneDepth != 0) {
            glDeleteRenderbuffers(1, &m_sceneDepth);
            m_sceneDepth = 0;
        }
        for (GLuint *f : {&m_sceneFbo, &m_brightFbo, &m_bloomFbo[0], &m_bloomFbo[1], &m_shadowFbo}) {
            if (*f != 0) {
                glDeleteFramebuffers(1, f);
                *f = 0;
            }
        }
        m_rtW = m_rtH = m_bloomW = m_bloomH = 0;
    }

    void ensureRenderTargets() {
        const int w = qMax(1, width());
        const int h = qMax(1, height());
        if (m_sceneFbo != 0 && m_rtW == w && m_rtH == h) {
            return;
        }
        // 注意：m_sceneDepth 若是 renderbuffer，上面循环会先把它当纹理删一次；这里单独初始化。
        destroyRenderTargets();
        m_rtW = w;
        m_rtH = h;
        m_bloomW = qMax(1, w / 4);
        m_bloomH = qMax(1, h / 4);

        auto makeColorTex = [this](GLuint &tex, int tw, int th) {
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, tw, th, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        };
        auto makeColorFbo = [this](GLuint &fbo, GLuint tex) {
            glGenFramebuffers(1, &fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        };

        // 场景：RGBA16F 颜色 + 24 位深度
        makeColorTex(m_sceneTex, w, h);
        glGenRenderbuffers(1, &m_sceneDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, m_sceneDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glGenFramebuffers(1, &m_sceneFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, m_sceneFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_sceneTex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                  m_sceneDepth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            qWarning("shadow/post: 场景 FBO 不完整");
        }

        // 辉光：亮部提取 + 两级模糊，(1/4) 分辨率
        makeColorTex(m_brightTex, m_bloomW, m_bloomH);
        makeColorFbo(m_brightFbo, m_brightTex);
        for (int i = 0; i < 2; ++i) {
            makeColorTex(m_bloomTex[i], m_bloomW, m_bloomH);
            makeColorFbo(m_bloomFbo[i], m_bloomTex[i]);
        }

        // 阴影：深度纹理，比较采样 + 边界白（盒外视为受光）
        glGenTextures(1, &m_shadowTex);
        glBindTexture(GL_TEXTURE_2D, m_shadowTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0,
                     GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float borderWhite[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderWhite);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glGenFramebuffers(1, &m_shadowFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_shadowTex, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            qWarning("shadow/post: 阴影 FBO 不完整");
        }

        glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    }

    // 方向光阴影：把相机可见的地面范围包进光源的正交盒里。
    void drawShadowPass() {
        const float yawRad = qDegreesToRadians(m_yaw);
        const float pitchRad = qDegreesToRadians(m_pitch);
        const QVector3D camDir(std::cos(pitchRad) * std::cos(yawRad), std::sin(pitchRad),
                               std::cos(pitchRad) * std::sin(yawRad));
        const QVector3D fwd = QVector3D(-camDir.x(), 0.0f, -camDir.z()).normalized();
        const float halfW = m_zoom * m_aspect;
        const float depth = m_zoom / qMax(0.30f, std::sin(pitchRad)) + 60.0f;
        const QVector3D center = m_target + fwd * (depth * 0.30f);
        const float radius = std::sqrt(halfW * halfW + depth * depth) + 80.0f;
        const QVector3D sun = m_sunDir.normalized();
        const float back = radius + 700.0f;

        QMatrix4x4 view;
        // 光源相机放在“太阳那一侧”俯视战场：放在 -sun 一侧会跑到地面以下，
        // 深度图里地面挡住一切植被和单位，阴影查询也随之全黑。
        view.lookAt(center + sun * back, center, QVector3D(0.0f, 1.0f, 0.0f));
        QMatrix4x4 proj;
        proj.ortho(-radius, radius, -radius, radius, 1.0f, back * 2.0f + 400.0f);
        m_lightVP = proj * view;

        glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFbo);
        glViewport(0, 0, kShadowSize, kShadowSize);
        glClear(GL_DEPTH_BUFFER_BIT);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        // 把投影体沿光方向推远一点，抵消自阴影条纹
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.8f, 6.0f);

        m_shadowProg.bind();
        m_shadowProg.setUniformValue("uLightVP", m_lightVP);
        m_shadowProg.setUniformValue("uScaleMul", 1.0f);
        drawMesh(this, m_skirtMesh, m_skirtInst);
        drawMesh(this, m_terrainMesh, m_terrainInstance);
        for (int i = 0; i < kPropModelCount; ++i) {
            drawMesh(this, m_propModels[size_t(i)], m_propInst[size_t(i)]);
        }
        drawMesh(this, m_bigMtn, m_bigMtnInst);
        drawMesh(this, m_smallMtn, m_smallMtnInst);
        drawMesh(this, m_box, m_boxInst);
        {
            std::array<std::vector<float>, kUnitModelCount> inst;
            std::array<std::vector<float>, kUnitModelCount> turrets;
            buildUnitInstances(inst, false);
            buildTurretInstances(turrets, false);
            for (int i = 0; i < kUnitModelCount; ++i) {
                drawMesh(this, m_unitModels[size_t(i)], inst[i]);
                drawMesh(this, m_turretModels[size_t(i)], turrets[i]);
            }
            std::array<std::vector<float>, kUnitModelCount> wrecks;
            std::array<std::vector<float>, kUnitModelCount> wreckTurrets;
            buildUnitInstances(wrecks, true);
            buildTurretInstances(wreckTurrets, true);
            for (int i = 0; i < kUnitModelCount; ++i) {
                drawMesh(this, m_unitModels[size_t(i)], wrecks[i]);
                drawMesh(this, m_turretModels[size_t(i)], wreckTurrets[i]);
            }
        }

        glDisable(GL_POLYGON_OFFSET_FILL);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    }

    // 后期：亮部 → 模糊 → 色调映射合成到默认帧缓冲。
    void drawPost() {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDepthMask(GL_FALSE);
        const float quad[8] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
        uploadOverlay(quad, 8);

        glBindFramebuffer(GL_FRAMEBUFFER, m_brightFbo);
        glViewport(0, 0, m_bloomW, m_bloomH);
        m_brightProg.bind();
        m_brightProg.setUniformValue("uScene", 0);
        m_brightProg.setUniformValue("uThreshold", 0.95f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_sceneTex);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        m_blurProg.bind();
        m_blurProg.setUniformValue("uTex", 0);
        m_blurProg.setUniformValue("uTexel", QVector2D(1.0f / float(m_bloomW),
                                                      1.0f / float(m_bloomH)));
        glBindFramebuffer(GL_FRAMEBUFFER, m_bloomFbo[1]);
        glBindTexture(GL_TEXTURE_2D, m_brightTex);
        m_blurProg.setUniformValue("uDir", QVector2D(2.2f, 0.0f));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        glBindFramebuffer(GL_FRAMEBUFFER, m_bloomFbo[0]);
        glBindTexture(GL_TEXTURE_2D, m_bloomTex[1]);
        m_blurProg.setUniformValue("uDir", QVector2D(0.0f, 2.2f));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
        glViewport(0, 0, width(), height());
        m_compositeProg.bind();
        m_compositeProg.setUniformValue("uScene", 0);
        m_compositeProg.setUniformValue("uBloom", 1);
        m_compositeProg.setUniformValue("uTexel", QVector2D(1.0f / float(qMax(1, width())),
                                                            1.0f / float(qMax(1, height()))));
        m_compositeProg.setUniformValue("uTime", m_time);
        m_compositeProg.setUniformValue("uBloomStrength", 0.85f);
        m_compositeProg.setUniformValue("uExposure", 1.12f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_sceneTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_bloomTex[0]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glActiveTexture(GL_TEXTURE0);

        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    }

    void drawParticles(const QMatrix4x4 &vp) {
        if (m_parts.empty() && m_shots.empty() && m_scorches.empty()) {
            return;
        }
        std::vector<float> additive;
        std::vector<float> alpha;
        additive.reserve(m_parts.size() * 4);
        alpha.reserve(m_parts.size() * 4);
        for (const Particle &p : m_parts) {
            const float t = qBound(0.0f, p.life / std::max(0.001f, p.maxLife), 1.0f);
            const float size = p.size0 + (p.size1 - p.size0) * t;
            const QVector3D c = p.c0 + (p.c1 - p.c0) * t;
            const float a = p.a0 + (p.a1 - p.a0) * t;
            const QColor col(int(c.x() * 255.0f), int(c.y() * 255.0f), int(c.z() * 255.0f),
                             int(qBound(0.0f, a, 1.0f) * 255.0f));
            std::vector<float> &dst = p.additive ? additive : alpha;
            const float rot = p.useAngle ? p.angle : (p.additive ? m_time * 2.0f : m_time * 0.7f);
            pushBillboard(dst, p.pos, size, size * p.stretch, col, rot, p.tile);
        }

        // 弹道：世界空间曳光，沿速度方向拉长，能被地形和建筑挡住
        for (const Projectile &sh : m_shots) {
            const QVector3D head = shotPos(sh);
            Projectile backShot = sh;
            backShot.t = qBound(0.0f, sh.t - (sh.kind == 2 ? (sh.heavy ? 0.24f : 0.16f) : 0.26f), 1.0f);
            const QVector3D tail = shotPos(backShot);
            const QVector3D v = head - tail;
            const float len = qMax(5.0f, v.length());
            const float ang = std::atan2(QVector3D::dotProduct(v, m_up),
                                         QVector3D::dotProduct(v, m_right));
            const float W = sh.width;
            const float H = sh.head;
            if (sh.kind == 2) {
                // 导弹：一条灰烟尾 + 中间一条橙色尾焰 + 尾端喷口
                pushBillboard(alpha, (head + tail) * 0.5f, len, W * 0.95f,
                              QColor(226, 222, 214, 80), ang, 2);
                pushBillboard(additive, (head + tail) * 0.5f, len, W * 0.42f,
                              QColor(255, 186, 96, 150), ang, 1);
                pushBillboard(additive, tail, W * 1.5f, W * 1.5f, QColor(255, 160, 64, 200), 0.0f, 1);
                if (sh.heavy) {
                    // 固定火箭炮：外层暖光 + 白热芯 + 更大尾焰 + 弹头光晕
                    pushBillboard(additive, (head + tail) * 0.5f, len * 1.06f, W * 0.80f,
                                  QColor(255, 178, 84, 100), ang, 1);
                    pushBillboard(additive, (head + tail) * 0.5f, len, W * 0.22f,
                                  QColor(255, 244, 210, 220), ang, 1);
                    pushBillboard(additive, tail, W * 2.1f, W * 2.1f, QColor(255, 196, 110, 215), 0.0f, 1);
                    pushBillboard(additive, head, H * 1.45f, H * 1.45f, QColor(255, 150, 58, 95), 0.0f, 1);
                }
            } else {
                pushBillboard(additive, (head + tail) * 0.5f, len, W,
                              QColor(255, 214, 128, 150), ang, 1);
            }
            // 弹头：两层叠加，HDR 里才有“亮点”而不是贴纸
            pushBillboard(additive, head, H, H, QColor(255, 208, 120, 220), 0.0f, 1);
            pushBillboard(additive, head, H * 0.46f, H * 0.46f, QColor(255, 252, 230, 255), 0.0f, 1);
        }

        m_billboardProg.bind();
        m_billboardProg.setUniformValue("uVP", vp);
        m_billboardProg.setUniformValue("uRight", m_right);
        m_billboardProg.setUniformValue("uUp", m_up);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_fxTex);
        m_billboardProg.setUniformValue("uTex", 0);

        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        if (!alpha.empty()) {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            m_billboardBatch.draw(this, alpha);
        }
        if (!additive.empty()) {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            m_billboardBatch.draw(this, additive);
        }
        // 焦痕：把公告板换成地面基底，贴在地上而不是永远朝向镜头
        if (!m_scorches.empty()) {
            std::vector<float> decals;
            decals.reserve(m_scorches.size() * 4);
            for (const Scorch &sc : m_scorches) {
                const float k = 1.0f - qBound(0.0f, sc.life / std::max(0.1f, sc.maxLife), 1.0f);
                if (k <= 0.0f) {
                    continue;
                }
                const int alpha = int(130.0f * k * k);
                const float rot = float(int(sc.pos.x() * 7.0f + sc.pos.z() * 13.0f) % 100) * 0.0628f;
                pushBillboard(decals, sc.pos, sc.size, sc.size, QColor(16, 13, 11, alpha), rot, 0);
            }
            if (!decals.empty()) {
                m_billboardProg.setUniformValue("uRight", QVector3D(1, 0, 0));
                m_billboardProg.setUniformValue("uUp", QVector3D(0, 0, 1));
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                m_billboardBatch.draw(this, decals);
                m_billboardProg.setUniformValue("uRight", m_right);
                m_billboardProg.setUniformValue("uUp", m_up);
            }
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);

        // 血条
        std::vector<float> bars;
        for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
            const RenderUnit &u = it.value();
            if (!u.alive || !unitVisible(u) || u.maxHp <= 0) {
                continue;
            }
            const bool selected = m_selection.contains(u.id);
            if (u.hp >= u.maxHp && !selected) {
                continue;
            }
            const float ratio = qBound(0.0f, float(u.hp) / float(u.maxHp), 1.0f);
            const int m = qBound(0, u.model, kUnitModelCount - 1);
            const float h = kUnitSize[m] * 0.9f + (kUnitAir[m] ? 24.0f : 0.0f);
            const QVector3D base = u.pos + QVector3D(0, h, 0);
            const float w = 22.0f;
            pushBillboard(bars, base + m_right * 0.0f, w + 2.0f, 5.2f, QColor(0, 0, 0, 150), 0.0f, 4);
            const QColor fill = ratio > 0.55f ? QColor(96, 214, 90, 235)
                                 : (ratio > 0.28f ? QColor(232, 190, 60, 235) : QColor(222, 74, 54, 235));
            const QVector3D off = m_right * (-(1.0f - ratio) * w * 0.5f);
            pushBillboard(bars, base + off, w * ratio, 3.6f, fill, 0.0f, 4);
        }
        if (!bars.empty()) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            m_billboardBatch.draw(this, bars);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
    }

    void uploadOverlay(const float *verts, int count) {
        if (!m_overlayVao.isCreated()) {
            m_overlayVao.create();
            m_overlayVbo.create();
        }
        m_overlayVao.bind();
        m_overlayVbo.bind();
        m_overlayVbo.allocate(verts, count * int(sizeof(float)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
    }

    // ---------- 状态 ----------

    std::array<MeshData, kPropModelCount> m_propModels;
    std::array<MeshData, kUnitModelCount> m_unitModels;
    std::array<MeshData, kUnitModelCount> m_turretModels;   // 炮塔网格：没有炮塔的型号为空
    std::array<Rig, kUnitModelCount> m_vehicleRig;          // 转轴、炮口位置（归一化空间）
    MeshData m_bigMtn, m_smallMtn, m_box, m_boxUnit, m_terrainMesh, m_skirtMesh;
    float m_terrainMinY = 0.0f;
    std::vector<float> m_skirtInst;

    std::vector<float> m_propInst[kPropModelCount];
    std::vector<float> m_propShadowInst;
    std::vector<float> m_bigMtnInst, m_smallMtnInst, m_boxInst;
    std::vector<float> m_terrainInstance;

    QHash<QString, RenderUnit> m_ru;
    QHash<QString, float> m_fireCd;
    QStringList m_selection;
    std::vector<Particle> m_parts;
    std::vector<Projectile> m_shots;
    std::vector<PendingShot> m_pending;
    std::vector<Scorch> m_scorches;
    std::vector<FlashPulse> m_flashes;
    float m_shake = 0.0f;
    std::vector<Wreck> m_wrecks;
    bool m_silentUnits = false;
    std::vector<OrderMark> m_marks;
    bool m_targetingMode = false;
    bool m_forestReveal = false;
    QString m_targetPreviewId;
    std::vector<QVector3D> m_orderPath;
    QString m_orderPathUnitId;
    float m_orderPathLife = 0.0f;
    std::vector<QVector3D> m_deployCells;
    bool m_laneGuide = false;
    std::vector<QVector3D> m_mineCenters;
    std::vector<QVector3D> m_baseCenters;
    float m_baseRadius = 60.0f;
    float m_mineRadius = 20.0f;
    QSet<int> m_deployKeys;

    bool m_fog = false;
    bool m_deploy = false;
    Side m_friendly = Side::Red;
    bool m_dirty = true;
    bool m_glReady = false;
    float m_time = 0.0f;
    qint64 m_lastMs = 0;

    QVector3D m_targetGoal{0, 0, 0};
    QVector3D m_target{0, 0, 0};
    QVector3D m_eye{0, 200, 400};
    QVector3D m_right{1, 0, 0};
    QVector3D m_up{0, 1, 0};
    QVector3D m_sunDir{-0.62f, 0.50f, -0.60f};
    float m_zoom = 150.0f, m_zoomGoal = 150.0f;
    float m_yaw = 90.0f, m_yawGoal = 90.0f;
    float m_pitch = 33.0f;
    float m_aspect = 16.0f / 9.0f;

    QMatrix4x4 m_lastVP;
    bool m_hasVP = false;
    QElapsedTimer m_clock;
    QTimer *m_frameTimer = nullptr;

    // 输入
    QPoint m_pressPos, m_cursorPos;
    bool m_leftDown = false, m_panDown = false, m_dragging = false, m_boxSelectActive = false;
    QVector3D m_hoverCell;
    bool m_hoverCellValid = false;
    int m_previewModel = -1;

    // 弹窗回调
    std::function<void(const QString &)> m_onPick;
    std::function<void(const QVector3D &)> m_onGroundClick;
    std::function<void(const QVector3D &)> m_onGroundRightClick;
    std::function<void(const QVector3D &)> m_onGroundOrder;
    std::function<void(const QStringList &)> m_onBoxSelect;
    std::function<void()> m_onTogglePlay;

    // GL
    QOpenGLShaderProgram m_worldProg, m_waterProg, m_quadProg, m_billboardProg, m_skyProg,
        m_overlayProg;
    QOpenGLShaderProgram m_shadowProg, m_brightProg, m_blurProg, m_compositeProg;
    QuadBatch m_quadBatch, m_billboardBatch;
    QOpenGLVertexArrayObject m_skyVao, m_waterVao, m_overlayVao;
    QOpenGLBuffer m_skyVbo{QOpenGLBuffer::VertexBuffer}, m_waterVbo{QOpenGLBuffer::VertexBuffer},
        m_waterIbo{QOpenGLBuffer::IndexBuffer}, m_overlayVbo{QOpenGLBuffer::VertexBuffer};
    int m_waterCount = 0;
    GLuint m_fxTex = 0, m_visTex = 0, m_groundTex = 0;
    // HDR 场景 / 辉光 / 阴影贴图
    GLuint m_sceneFbo = 0, m_sceneTex = 0, m_sceneDepth = 0;
    GLuint m_brightFbo = 0, m_brightTex = 0;
    GLuint m_bloomFbo[2] = {0, 0};
    GLuint m_bloomTex[2] = {0, 0};
    GLuint m_shadowFbo = 0, m_shadowTex = 0;
    int m_rtW = 0, m_rtH = 0, m_bloomW = 0, m_bloomH = 0;
    QMatrix4x4 m_lightVP;
    int m_visW = 0, m_visH = 0;
    std::vector<float> m_vis;
    std::vector<unsigned char> m_seen;
    bool m_fogDirty = true;
    bool m_visUpload = false;

    int m_lastHoverGx = -999, m_lastHoverGz = -999;

    int cellKey(float x, float z) const {
        const int gx = int((x - terrain::kMinX) / ((terrain::kMaxX - terrain::kMinX) / 50.0f));
        const int gz = int((z - terrain::kMinZ) / ((terrain::kMaxZ - terrain::kMinZ) / 50.0f));
        return gx * 1000 + gz;
    }
};

}  // namespace

BattleScene *createBattleScene() { return new BattleView; }

void registerMapObstacles(Battlefield &field) {
    field.setObstacles(terrain::obstacleRects());
    // 与 terrain 的森林圆心一致：世界坐标 (-300..300) 转领域坐标 (0..2000)
    const struct { float x, z, r; } forests[] = {
        {-246.f, -62.f, 54.f}, {-72.f, -148.f, 60.f}, {132.f, -78.f, 48.f},
        {238.f, 106.f, 54.f}, {-124.f, 104.f, 44.f}, {-238.f, 74.f, 38.f},
        {-232.f, -210.f, 52.f}, {-60.f, -246.f, 62.f}, {150.f, -214.f, 46.f},
        {-196.f, 214.f, 56.f}, {40.f, 250.f, 58.f}, {232.f, 206.f, 44.f},
    };
    QVector<ForestZone> zones;
    for (const auto &f : forests) {
        zones.append(ForestZone{Vec2{(f.x + 300.0f) / 0.3, (f.z + 300.0f) / 0.3}, f.r / 0.3});
    }
    field.setForestZones(zones);
}

void registerMapMines(Battlefield &field, BattleScene *scene) {
    // 三处矿场：地图正中与另两个对角连线的中点，三处都落在「红方左上角—蓝方右下角」
    // 这条对角线的中垂线上，因此红蓝双方到任一矿场的路程完全相等。
    // 坐标是领域坐标（2000×2000），半径同为 100（= 25 个世界单位）。
    static const struct { double x, y, r; } kMines[] = {
        {1800.0, 200.0, 100.0},
        {200.0, 1800.0, 100.0},
        {1000.0, 1000.0, 100.0},
    };
    QVector<MineField> mines;
    std::vector<QVector3D> markers;
    for (const auto &m : kMines) {
        MineField mine;
        mine.center = Vec2{m.x, m.y};
        mine.radius = m.r;
        mines.push_back(mine);
        markers.push_back(QVector3D(terrain::worldX(m.x), 0.0f, terrain::worldZ(m.y)));
    }
    field.setMineFields(mines);
    if (scene != nullptr) {
        scene->setMineFields(markers, float(kMines[0].r / terrain::kDomainW * 600.0));
    }
}

// 双方基地：红方左上角、蓝方右下角各一块圆区，半径 240 领域单位。
// 弹药打光的单位开回圈内即补满（结算在 StepRunner::resupplyPass）。
void registerMapBases(Battlefield &field, BattleScene *scene) {
    const double r = 240.0;
    field.setBaseArea(Side::Red, Vec2{300.0, 300.0}, r);
    field.setBaseArea(Side::Blue, Vec2{1700.0, 1700.0}, r);
    if (scene != nullptr) {
        scene->setBaseAreas({QVector3D(terrain::worldX(300.0), 0.0f, terrain::worldZ(300.0)),
                             QVector3D(terrain::worldX(1700.0), 0.0f, terrain::worldZ(1700.0))},
                            float(r / terrain::kDomainW * 600.0));
    }
}

int unitModelIndex(const QString &type, const QString &modelName) {
    if (type == QLatin1String("tank")) return 0;
    if (type == QLatin1String("armor")) return 1;
    if (type == QLatin1String("artillery")) {
        return modelName == QLatin1String("rocket") ? 10 : 2;
    }
    if (type == QLatin1String("missile")) return 3;
    if (type == QLatin1String("atgm") || type == QLatin1String("antiair")) return 4;
    if (type == QLatin1String("radar")) return 5;
    if (type == QLatin1String("infantry")) return 6;
    // 采矿车借用工程车辆的模型
    // 采矿队是 4 人小组；补给车仍是车辆
    if (type == QLatin1String("miner")) return 11;
    if (type == QLatin1String("supply")) return 1;
    if (type == QLatin1String("engineer")) {
        return 7;
    }
    if (type == QLatin1String("aircraft")) return modelName == QLatin1String("uav") ? 9 : 8;
    return 1;
}
