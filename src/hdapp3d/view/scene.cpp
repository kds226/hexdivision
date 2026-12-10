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
    int model = 0;
    Side side = Side::Red;
    QString targetId;
    QString type;
    int hp = 0;
    int maxHp = 0;
    int ammo = 0;
    float speed = 0.0f;
    float dust = 0.0f;
    bool alive = true;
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
    int tile = 0;
    bool additive = true;
};

struct Projectile {
    QVector3D from;
    QVector3D to;
    float t = 0.0f;
    float duration = 0.4f;
    float arc = 0.0f;
    int kind = 0;  // 0 曳光，1 炮弹，2 导弹
    QVector3D color;
    float trail = 0.0f;
    bool impactDone = false;
};

struct Wreck {
    QString id;
    QVector3D pos;
    float yaw = 0.0f;
    int model = 0;
    float life = 6.0f;
};

struct OrderMark {
    QVector3D pos;
    float life = 0.0f;
};

const float kUnitSize[10] = {20.5f, 16.0f, 15.5f, 16.0f, 15.0f, 18.0f, 4.6f, 4.6f, 31.0f, 10.8f};
// 每个兵种模型局部的“车头”轴：0=+X, 1=-X, 2=+Z, 3=-Z。
// 已逐模型用 debug 单模型视图核对：坦克/装甲/火箭炮 -X，火炮/无人机 -Z，防空/雷达/步兵/工兵 +Z，飞机 +X。
constexpr int kUnitForwardAxis[10] = {1, 1, 3, 1, 2, 2, 2, 2, 0, 3};

// 世界朝向 heading（0=+X，逆时针为正）换算为实例绕 Y 的旋转角 φ。
inline float modelYawFor(int modelIdx, float headingDeg)
{
    const int m = qBound(0, modelIdx, 9);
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
const bool kUnitAir[10] = {false, false, false, false, false, false, false, false, true, true};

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
        if (m_fxTex != 0) {
            glDeleteTextures(1, &m_fxTex);
        }
        if (m_visTex != 0) {
            glDeleteTextures(1, &m_visTex);
        }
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
                r.model = u.model;
                r.side = u.side;
                r.hp = u.hp;
                r.maxHp = u.maxHp;
                r.ammo = u.ammo;
                r.type = u.type;
                r.targetId = u.targetId;
                r.speed = 0.0f;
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
                r.targetId = u.targetId;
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
            w.model = r.model;
            m_wrecks.push_back(w);
            m_ru.remove(id);
            m_fireCd.remove(id);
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

    void requestUpdate() override { m_dirty = true; }
    QImage grab() override { return grabFramebuffer(); }

    void addShot(const QVector3D &from, const QVector3D &to) override {
        Projectile p;
        p.from = from;
        p.to = to;
        p.duration = 0.32f;
        p.kind = 0;
        p.color = QVector3D(1.0f, 0.86f, 0.42f);
        m_shots.push_back(p);
        spawnMuzzle(from, p.color);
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

    void setCameraZoom(float zoom) override { m_zoomGoal = qBound(24.0f, zoom, 170.0f); }

    QVector3D cameraCenter() const override { return m_target; }
    float cameraHalfHeight() const override { return m_zoom; }
    float cameraYawDegrees() const override { return m_yaw; }
    void setViewSide(Side side) override {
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
out vec3 vN; out vec3 vC; out vec3 vW;
void main(){
  float c=cos(radians(iPosYaw.w)), s=sin(radians(iPosYaw.w));
  vec3 p = vec3(c*aPos.x + s*aPos.z, aPos.y, -s*aPos.x + c*aPos.z) * (iScaleCol.x * uScaleMul) + iPosYaw.xyz;
  vec3 n = vec3(c*aNormal.x + s*aNormal.z, aNormal.y, -s*aNormal.x + c*aNormal.z);
  vN = n;
  float instJitter = fract(sin(dot(iPosYaw.xz, vec2(12.9898, 78.233))) * 43758.5453);
  vC = aColor * iScaleCol.yzw * (0.92 + 0.16 * instJitter);
  vW = p;
  gl_Position = uVP * vec4(p, 1.0);
}
)");
        m_worldProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
#version 330 core
in vec3 vN; in vec3 vC; in vec3 vW;
uniform vec3 uSunDir; uniform vec3 uSunColor;
uniform vec3 uSkyColor; uniform vec3 uGroundColor; uniform vec3 uHazeColor;
uniform vec3 uCamPos;
uniform sampler2D uVis;
uniform vec2 uMapMin; uniform vec2 uMapSize;
uniform float uFogOn;
uniform float uAlpha;
uniform float uDetail;
uniform float uVehicle;
uniform vec4 uOverride;
out vec4 FragColor;
float hash21(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise2(vec2 p){
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float a = hash21(i), b = hash21(i + vec2(1.0, 0.0));
  float c = hash21(i + vec2(0.0, 1.0)), d = hash21(i + vec2(1.0, 1.0));
  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
void main(){
  if (uOverride.a > 0.5) { FragColor = vec4(uOverride.rgb, 1.0); return; }
  vec3 n = normalize(vN);
  float ndl = max(dot(n, uSunDir), 0.0);
  vec3 amb = mix(uGroundColor, uSkyColor, n.y * 0.5 + 0.5);
  vec3 col = vC * (amb + uSunColor * ndl);
  if (uDetail > 0.5) {
    float g = vnoise2(vW.xz * 0.85) * 0.55 + vnoise2(vW.xz * 3.1) * 0.30 + vnoise2(vW.xz * 7.3) * 0.15;
    col *= 0.87 + 0.26 * g;
    float speck = smoothstep(0.80, 0.96, vnoise2(vW.xz * 5.5));
    col += vec3(0.018, 0.032, 0.006) * speck;
  }
  vec3 viewDir = normalize(uCamPos - vW);
  float metal = uVehicle > 0.5 ? 1.0 : 0.0;
  float grime = vnoise2(vW.xz * 2.3) * 0.55 + vnoise2(vW.xz * 7.1) * 0.45;
  col *= mix(1.0, 0.86 + 0.28 * grime, metal);
  float seam = smoothstep(0.045, 0.0, abs(fract(vW.y * 1.6 + vW.x * 0.02) - 0.5));
  col *= 1.0 - 0.14 * metal * seam;
  float camo = smoothstep(0.52, 0.68, vnoise2(vW.xz * 5.0 + vW.y * 1.7));
  col = mix(col, col * vec3(0.68, 0.72, 0.60), camo * 0.35 * metal);
  vec3 halfDir = normalize(viewDir + uSunDir);
  float spec = pow(max(dot(n, halfDir), 0.0), 40.0) * 0.55 * metal;
  float fres = pow(1.0 - max(dot(n, viewDir), 0.0), 4.0);
  float rim = pow(1.0 - max(dot(n, viewDir), 0.0), 3.0);
  col += uSunColor * spec + uSunColor * fres * (0.10 * metal);
  col += uSunColor * rim * 0.10;
  if (uFogOn > 0.5) {
    vec2 uv = (vW.xz - uMapMin) / uMapSize;
    float vis = texture(uVis, uv).r;
    vec3 unexplored = col * 0.16 + uHazeColor * 0.10;
    vec3 explored = col * 0.52 + uHazeColor * 0.05;
    col = vis < 0.5 ? mix(unexplored, explored, vis * 2.0)
                    : mix(explored, col, (vis - 0.5) * 2.0);
  }
  float d = length(vW.xz - uCamPos.xz);
  col = mix(col, uHazeColor, clamp((d - 430.0) / 720.0, 0.0, 0.42));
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

        // ---- 纹理 ----
        m_fxTex = makeFxAtlas(this);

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
            {"models/props/v_tree.obj"},  {"models/props/v_rock.obj"},  {"models/props/v_house.obj"},
            {"models/props/v_grass.obj"}, {"models/props/v_bush.obj"},  {"models/props/house2.obj"},
            {"models/props/house3.obj"},  {"models/props/barrel.obj"},  {"models/props/crate.obj"},
            {"models/props/fence.obj"},
        };
        for (int i = 0; i < 10; ++i) {
            loadObj(asset(QString::fromLatin1(propDefs[i].path)), m_propModels[i]);
        }

        const char *unitPaths[10] = {
            "models/units2/tank.obj",      "models/units2/apc.obj",     "models/units2/artillery.obj",
            "models/units2/mlrs.obj",      "models/units2/sam.obj",     "models/units2/radar.obj",
            "models/units2/infantry2.obj", "models/units2/engineer2.obj",
            "models/units2/jet2.obj",      "models/units2/drone.obj",
        };
        for (int i = 0; i < 10; ++i) {
            loadObj(asset(QString::fromLatin1(unitPaths[i])), m_unitModels[i]);
        }
        loadObj(asset("models/mtn/mountains.obj"), m_bigMtn);
        loadObj(asset("models/mtn/mountain.obj"), m_smallMtn);

        // 地图外的地面裙边：避免镜头拉到边缘时露出天空。
        {
            const float y = -6.0f;
            const float v[] = {
                -900.0f, y, -900.0f, 0, 1, 0, 0.150f, 0.200f, 0.110f,
                 900.0f, y, -900.0f, 0, 1, 0, 0.150f, 0.200f, 0.110f,
                 900.0f, y,  900.0f, 0, 1, 0, 0.150f, 0.200f, 0.110f,
                -900.0f, y, -900.0f, 0, 1, 0, 0.150f, 0.200f, 0.110f,
                 900.0f, y,  900.0f, 0, 1, 0, 0.150f, 0.200f, 0.110f,
                -900.0f, y,  900.0f, 0, 1, 0, 0.150f, 0.200f, 0.110f,
            };
            m_skirtMesh.verts.assign(v, v + sizeof(v) / sizeof(float));
            m_skirtMesh.vertexCount = 6;
            m_skirtInst = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f};
        }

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

        glViewport(0, 0, width(), height());
        glClearColor(0.30f, 0.36f, 0.32f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const QMatrix4x4 vp = computeViewProjection();
        m_lastVP = vp;
        m_hasVP = true;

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
        m_worldProg.bind();
        m_worldProg.setUniformValue("uVP", vp);
        m_worldProg.setUniformValue("uSunDir", m_sunDir);
        m_worldProg.setUniformValue("uSunColor", QVector3D(1.15f, 1.08f, 0.92f));
        m_worldProg.setUniformValue("uSkyColor", QVector3D(0.40f, 0.46f, 0.40f));
        m_worldProg.setUniformValue("uGroundColor", QVector3D(0.22f, 0.24f, 0.18f));
        m_worldProg.setUniformValue("uHazeColor", QVector3D(0.30f, 0.36f, 0.30f));
        m_worldProg.setUniformValue("uCamPos", m_eye);
        m_worldProg.setUniformValue("uMapMin", QVector2D(terrain::kMinX, terrain::kMinZ));
        m_worldProg.setUniformValue("uMapSize", QVector2D(terrain::kMaxX - terrain::kMinX,
                                                          terrain::kMaxZ - terrain::kMinZ));
        m_worldProg.setUniformValue("uFogOn", m_fog ? 1.0f : 0.0f);
        m_worldProg.setUniformValue("uAlpha", 1.0f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_visTex);
        m_worldProg.setUniformValue("uVis", 0);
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
        m_waterProg.setUniformValue("uSunColor", QVector3D(1.0f, 0.92f, 0.78f));
        m_waterProg.setUniformValue("uSkyColor", QVector3D(0.55f, 0.68f, 0.82f));
        m_waterProg.setUniformValue("uHazeColor", QVector3D(0.30f, 0.36f, 0.30f));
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
        m_worldProg.setUniformValue("uAlpha", 1.0f);
        m_worldProg.setUniformValue("uDetail", 0.0f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_visTex);
        for (int i = 0; i < 10; ++i) {
            drawMesh(this, m_propModels[size_t(i)], m_propInst[size_t(i)]);
        }
        drawMesh(this, m_bigMtn, m_bigMtnInst);
        drawMesh(this, m_smallMtn, m_smallMtnInst);
        drawMesh(this, m_box, m_boxInst);

        // 单位
        {
            m_worldProg.setUniformValue("uVehicle", 1.0f);
            std::array<std::vector<float>, 10> inst;
            buildUnitInstances(inst, false);
            for (int i = 0; i < 10; ++i) {
                drawMesh(this, m_unitModels[size_t(i)], inst[i]);
            }

        }
        // 部署预览
        if (m_deploy && m_hoverCellValid && m_previewModel >= 0) {
            const int m = qBound(0, m_previewModel, 9);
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
            m_worldProg.setUniformValue("uAlpha", 1.0f);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
        // 残骸        // 残骸        // 残骸
        {
            std::array<std::vector<float>, 10> inst;
            buildUnitInstances(inst, true);
            for (int i = 0; i < 10; ++i) {
                drawMesh(this, m_unitModels[size_t(i)], inst[i]);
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
                auto ruVisible=[this](const RenderUnit &u) {
                    if (!m_fog || u.side == m_friendly) return true;
                    for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                        const RenderUnit &f = it.value();
                        if (f.side != m_friendly || !f.alive) continue;
                        if ((f.pos - u.pos).lengthSquared() < 90.0f * 90.0f) return true;
                    }
                    return false;
                };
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
                // 单位状态圈：淡蓝=正常，红色脉冲=交战中；圆环加半透明填充。
                const float pulse = 0.60f + 0.40f * std::sin(m_time * 6.0f);
                for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                    const RenderUnit &u = it.value();
                    if (!u.alive || !ruVisible(u)) continue;
                    float c[2];
                    projectNd(u.pos.x(), u.pos.z(), c);
                    const bool engaged = !u.targetId.isEmpty();
                    const float radPx = engaged ? 30.0f : 24.0f;
                    const float rx = radPx / float(qMax(1, width()));
                    const float ry = radPx / float(qMax(1, height()));
                    std::vector<float> fan;
                    std::vector<float> ring;
                    fan.reserve(3 * 22);
                    ring.reserve(2 * 22);
                    for (int k = 0; k <= 22; ++k) {
                        const float a = 6.2831853f * float(k) / 22.0f;
                        const float x = c[0] + std::cos(a) * rx;
                        const float y = c[1] + std::sin(a) * ry;
                        ring.push_back(x); ring.push_back(y);
                    }
                    // 填充扇
                    for (int k = 0; k < 22; ++k) {
                        const float a0 = 6.2831853f * float(k) / 22.0f;
                        const float a1 = 6.2831853f * float(k + 1) / 22.0f;
                        fan.push_back(c[0]); fan.push_back(c[1]);
                        fan.push_back(c[0] + std::cos(a0) * rx); fan.push_back(c[1] + std::sin(a0) * ry);
                        fan.push_back(c[0] + std::cos(a1) * rx); fan.push_back(c[1] + std::sin(a1) * ry);
                    }
                    if (engaged) {
                        m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.14f, 0.10f, 0.26f * pulse));
                        uploadOverlay(fan.data(), int(fan.size()));
                        glDrawArrays(GL_TRIANGLES, 0, int(fan.size() / 2));
                        m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.24f, 0.16f, 1.0f));
                    } else {
                        m_overlayProg.setUniformValue("uColor", QVector4D(0.25f, 0.48f, 1.0f, 0.22f));
                        uploadOverlay(fan.data(), int(fan.size()));
                        glDrawArrays(GL_TRIANGLES, 0, int(fan.size() / 2));
                        m_overlayProg.setUniformValue("uColor", QVector4D(0.55f, 0.74f, 1.0f, 0.75f));
                    }
                    uploadOverlay(ring.data(), int(ring.size()));
                    glLineWidth(engaged ? 3.4f : 2.4f);
                    glDrawArrays(GL_LINE_STRIP, 0, 22);
                    if (engaged) {
                        // 顶部红色三角，表示正在交战
                        QVector2D p[3] = {QVector2D(c[0], c[1] - 34.0f / float(qMax(1, height()))),
                                          QVector2D(c[0] - 9.0f / float(qMax(1, width())), c[1] - 46.0f / float(qMax(1, height()))),
                                          QVector2D(c[0] + 9.0f / float(qMax(1, width())), c[1] - 46.0f / float(qMax(1, height())))};
                        const float tri[6] = {p[0].x(), p[0].y(), p[1].x(), p[1].y(), p[2].x(), p[2].y()};
                        m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.25f, 0.20f, 0.95f));
                        uploadOverlay(tri, 6);
                        glDrawArrays(GL_TRIANGLES, 0, 3);
                    }
                }
                // 弹道：当前弹丸位置与拖尾，作战时清晰可见。
                for (const Projectile &sh : m_shots) {
                    const QVector3D head = shotPos(sh);
                    Projectile tailShot = sh;
                    tailShot.t = qMin(1.0f, sh.t + 0.10f);
                    const QVector3D tail = shotPos(tailShot);
                    float a[2], b[2];
                    projectNd(head.x(), head.z(), a);
                    projectNd(tail.x(), tail.z(), b);
                    const float seg[4] = {a[0], a[1], b[0], b[1]};
                    QVector4D col(sh.color.x(), sh.color.y(), sh.color.z(), 1.0f);
                    if (sh.kind == 2) col = QVector4D(0.95f, 0.95f, 0.95f, 1.0f);
                    m_overlayProg.setUniformValue("uColor", col);
                    uploadOverlay(seg, 4);
                    glLineWidth(5.0f);
                    glDrawArrays(GL_LINES, 0, 2);
                    // 弹丸亮点
                    const float rr = 4.0f;
                    const float dotv[6] = {a[0] + rr / float(qMax(1, width())), a[1],
                                           a[0] - rr / float(qMax(1, width())), a[1] + rr / float(qMax(1, height())),
                                           a[0] - rr / float(qMax(1, width())), a[1] - rr / float(qMax(1, height()))};
                    m_overlayProg.setUniformValue("uColor", QVector4D(1.0f, 0.95f, 0.65f, 1.0f));
                    uploadOverlay(dotv, 6);
                    glDrawArrays(GL_TRIANGLES, 0, 3);
                }
                // 选中：金色大圈                // 选中：金色大圈
                for (const QString &id : m_selection) {
                    auto it = m_ru.constFind(id);
                    if (it == m_ru.constEnd()) { continue; }
                    float c[2];
                    projectNd(it.value().pos.x(), it.value().pos.z(), c);
                    const float srx = 26.0f / float(qMax(1, width()));
                    const float sry = 26.0f / float(qMax(1, height()));
                    std::vector<float> ring;
                    ring.reserve(64);
                    for (int k = 0; k < 24; ++k) {
                        const float a = 6.2831853f * float(k) / 24.0f;
                        ring.push_back(c[0] + std::cos(a) * srx);
                        ring.push_back(c[1] + std::sin(a) * sry * 1.8f);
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
        m_zoomGoal = qBound(24.0f, m_zoomGoal * f, 170.0f);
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
        m_eye = m_target + dir * 900.0f;

        QMatrix4x4 proj;
        const float halfH = m_zoom;
        const float halfW = m_zoom * m_aspect;
        proj.ortho(-halfW, halfW, -halfH, halfH, 1.0f, 2600.0f);
        QMatrix4x4 view;
        view.lookAt(m_eye, m_target, QVector3D(0, 1, 0));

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
            const QVector4D clip = m_lastVP * QVector4D(u.pos + QVector3D(0, 2.0f, 0), 1.0f);
            if (clip.w() <= 0.0f) {
                continue;
            }
            const QVector3D ndc = clip.toVector3DAffine();
            const QPointF sp((ndc.x() * 0.5 + 0.5) * width(), (1.0 - (ndc.y() * 0.5 + 0.5)) * height());
            const double d = QLineF(sp, QPointF(p)).length();
            if (d < 34.0 && d < best) {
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
            const QVector4D clip = m_lastVP * QVector4D(u.pos + QVector3D(0, 1.0f, 0), 1.0f);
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
        }

        autoFire(dt);
        updateShots(dt);
        updateParticles(dt);

        for (size_t i = 0; i < m_wrecks.size();) {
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
        for (auto it = m_ru.begin(); it != m_ru.end(); ++it) {
            RenderUnit &u = it.value();
            if (u.targetId.isEmpty() || !u.alive) {
                continue;
            }
            if (!m_ru.contains(u.targetId)) {
                continue;
            }
            const RenderUnit &t = m_ru.value(u.targetId);
            if (!t.alive || !unitVisible(u)) {
                continue;
            }
            float &cd = m_fireCd[u.id];
            cd -= dt;
            if (cd > 0.0f) {
                continue;
            }
            float period = 0.75f;
            float duration = 0.28f;
            float arc = 0.0f;
            int kind = 0;
            QVector3D color(1.0f, 0.88f, 0.45f);
            switch (u.model) {
            case 0: period = 0.85f; duration = 0.26f; break;                       // 坦克
            case 1: period = 0.42f; duration = 0.20f; break;                       // 装甲
            case 2: period = 2.4f; duration = 1.35f; arc = 0.55f; kind = 2;        // 火炮：导弹 + 尾迹
                break;
            case 3: period = 2.8f; duration = 1.55f; arc = 0.45f; kind = 2;        // 火箭炮
                break;
            case 4: period = 1.8f; duration = 0.95f; kind = 2;                     // 反坦克/防空
                break;
            case 6: period = 0.45f; duration = 0.22f; break;                        // 步兵
            case 7: continue;                                                        // 工兵
            case 8:
            case 9: period = 0.9f; duration = 0.35f; break;                          // 飞机
            default: break;
            }
            cd = period * (0.85f + 0.3f * float(std::rand() % 100) / 100.0f);

            Projectile p;
            const float h = kUnitSize[u.model] * 0.45f;
            p.from = u.pos + QVector3D(0, h, 0);
            p.to = t.pos + QVector3D(0, kUnitSize[t.model] * 0.35f, 0);
            p.duration = duration;
            p.arc = arc;
            p.kind = kind;
            p.color = color;
            m_shots.push_back(p);
            spawnMuzzle(p.from, color);
        }
    }

    void updateShots(float dt) {
        for (size_t i = 0; i < m_shots.size();) {
            Projectile &s = m_shots[i];
            s.t += dt / std::max(0.05f, s.duration);
            if (s.kind == 2) {
                s.trail -= dt;
                if (s.trail <= 0.0f) {
                    s.trail = 0.035f;
                    const QVector3D pos = shotPos(s);
                    Particle p;
                    p.pos = pos;
                    p.vel = QVector3D(0, 1.5f, 0);
                    p.maxLife = 0.55f;
                    p.life = 0.0f;
                    p.size0 = 1.0f;
                    p.size1 = 3.6f;
                    p.c0 = QVector3D(0.72f, 0.72f, 0.72f);
                    p.c1 = QVector3D(0.55f, 0.55f, 0.55f);
                    p.a0 = 0.45f;
                    p.a1 = 0.0f;
                    p.tile = 2;
                    p.additive = false;
                    m_parts.push_back(p);
                }
            }
            if (s.t >= 1.0f) {
                spawnImpact(s.to, s.kind, s.color);
                m_shots.erase(m_shots.begin() + long(i));
            } else {
                ++i;
            }
        }
    }

    QVector3D shotPos(const Projectile &s) const {
        const float t = qBound(0.0f, s.t, 1.0f);
        QVector3D p = s.from + (s.to - s.from) * t;
        p.setY(p.y() + s.arc * 4.0f * t * (1.0f - t) * 34.0f);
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

    void spawnMuzzle(const QVector3D &pos, const QVector3D &color) {
        Particle f;
        f.pos = pos;
        f.maxLife = 0.09f;
        f.size0 = 8.5f;
        f.size1 = 2.5f;
        f.c0 = QVector3D(1.0f, 0.95f, 0.65f);
        f.c1 = color;
        f.a0 = 1.0f;
        f.a1 = 0.0f;
        f.tile = 1;
        f.additive = true;
        m_parts.push_back(f);

        Particle s;
        s.pos = pos;
        s.vel = QVector3D(0, 2.0f, 0);
        s.maxLife = 0.45f;
        s.size0 = 2.0f;
        s.size1 = 6.0f;
        s.c0 = QVector3D(0.62f, 0.62f, 0.60f);
        s.c1 = QVector3D(0.48f, 0.48f, 0.46f);
        s.a0 = 0.32f;
        s.a1 = 0.0f;
        s.tile = 2;
        s.additive = false;
        m_parts.push_back(s);
    }

    void spawnImpact(const QVector3D &pos, int kind, const QVector3D &color) {
        (void)color;
        if (kind == 0) {
            for (int i = 0; i < 4; ++i) {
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
        spawnExplosion(pos, kind == 1 ? 1.0f : 0.7f);
    }

    void spawnExplosion(const QVector3D &pos, float scale) {
        // 闪光
        Particle f;
        f.pos = pos;
        f.maxLife = 0.16f;
        f.size0 = 26.0f * scale;
        f.size1 = 6.0f;
        f.c0 = QVector3D(1.0f, 0.96f, 0.75f);
        f.c1 = QVector3D(1.0f, 0.55f, 0.15f);
        f.tile = 1;
        f.additive = true;
        m_parts.push_back(f);

        // 火球
        for (int i = 0; i < 3; ++i) {
            Particle p;
            p.pos = pos + QVector3D(float(std::rand() % 9 - 4), float(std::rand() % 5), float(std::rand() % 9 - 4));
            p.vel = QVector3D(0, 5.0f + float(std::rand() % 4), 0);
            p.maxLife = 0.55f + 0.1f * float(i);
            p.size0 = (9.0f + float(std::rand() % 6)) * scale;
            p.size1 = (16.0f + float(std::rand() % 8)) * scale;
            p.c0 = QVector3D(1.0f, 0.62f, 0.16f);
            p.c1 = QVector3D(0.55f, 0.22f, 0.06f);
            p.a0 = 0.95f;
            p.a1 = 0.0f;
            p.tile = 0;
            f.additive = true;
            m_parts.push_back(p);
        }

        // 烟柱
        for (int i = 0; i < 5; ++i) {
            Particle p;
            p.pos = pos + QVector3D(float(std::rand() % 12 - 6), 2.0f, float(std::rand() % 12 - 6));
            p.vel = QVector3D(0, 3.0f + float(std::rand() % 4), 0);
            p.maxLife = 1.1f + 0.2f * float(i);
            p.size0 = 8.0f * scale;
            p.size1 = 26.0f * scale;
            p.c0 = QVector3D(0.30f, 0.28f, 0.26f);
            p.c1 = QVector3D(0.62f, 0.60f, 0.58f);
            p.a0 = 0.55f;
            p.a1 = 0.0f;
            p.tile = 2;
            p.additive = false;
            m_parts.push_back(p);
        }

        // 火花
        for (int i = 0; i < 10; ++i) {
            Particle p;
            p.pos = pos + QVector3D(0, 1.0f, 0);
            const float a = float(std::rand() % 628) * 0.01f;
            const float up = 6.0f + float(std::rand() % 12);
            const float r = 6.0f + float(std::rand() % 10);
            p.vel = QVector3D(std::cos(a) * r, up, std::sin(a) * r);
            p.gravity = 26.0f;
            p.maxLife = 0.5f + float(std::rand() % 30) * 0.01f;
            p.size0 = 2.6f * scale;
            p.size1 = 0.6f;
            p.c0 = QVector3D(1.0f, 0.85f, 0.4f);
            p.c1 = QVector3D(1.0f, 0.35f, 0.05f);
            p.tile = 1;
            m_parts.push_back(p);
        }

        // 冲击环
        Particle ring;
        ring.pos = QVector3D(pos.x(), terrain::ground(pos.x(), pos.z()).y() + 0.6f, pos.z());
        ring.maxLife = 0.5f;
        ring.size0 = 8.0f * scale;
        ring.size1 = 34.0f * scale;
        ring.c0 = QVector3D(1.0f, 0.9f, 0.6f);
        ring.c1 = QVector3D(0.9f, 0.6f, 0.3f);
        ring.a0 = 0.75f;
        ring.a1 = 0.0f;
        ring.tile = 3;
        ring.additive = true;
        m_parts.push_back(ring);
    }

    // ---------- 可见性 ----------

    void invalidateFog() {
        m_fogDirty = true;
        m_dirty = true;
    }

    float sightOf(const RenderUnit &u) const {
        switch (u.model) {
        case 5: return 120.0f;   // 雷达
        case 8:
        case 9: return 110.0f;   // 飞机
        case 2:
        case 3: return 95.0f;    // 炮兵
        case 6:
        case 7: return 62.0f;    // 步兵
        default: return 78.0f;
        }
    }

    void recomputeFog() {
        if (m_vis.empty()) {
            return;
        }
        std::fill(m_vis.begin(), m_vis.end(), 0.0f);
        if (!m_fog) {
            std::fill(m_vis.begin(), m_vis.end(), 1.0f);
            std::fill(m_seen.begin(), m_seen.end(), 1);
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
        for (int j = 0; j < nz; ++j) {
            const float z = terrain::kMinZ + (terrain::kMaxZ - terrain::kMinZ) * float(j) / float(nz - 1);
            for (int i = 0; i < nx; ++i) {
                const float x = terrain::kMinX + (terrain::kMaxX - terrain::kMinX) * float(i) / float(nx - 1);
                const QVector3D c = terrain::color(x, z);
                const QVector3D n = terrain::normal(x, z);
                const float y = terrain::height(x, z);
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

    void buildStaticInstances() {
        const std::vector<terrain::Plant> &plants = terrain::plants();
        for (int i = 0; i < 10; ++i) {
            m_propInst[size_t(i)].clear();
        }
        // 道具 OBJ 的顶点色是导素材时烘进去的近似色（树是黄绿、草与房子接近白色），
        // 逐型号再乘一层基色，才能得到正确的植被与建材色调。
        static const QVector3D kPropTint[10] = {
            QVector3D(0.30f, 0.44f, 0.16f),  // 树
            QVector3D(0.58f, 0.57f, 0.53f),  // 石
            QVector3D(0.78f, 0.68f, 0.53f),  // 房
            QVector3D(0.31f, 0.46f, 0.17f),  // 草
            QVector3D(0.29f, 0.42f, 0.16f),  // 灌木
            QVector3D(0.74f, 0.64f, 0.50f),  // 房 2
            QVector3D(0.72f, 0.62f, 0.48f),  // 房 3
            QVector3D(0.82f, 0.68f, 0.48f),  // 木桶
            QVector3D(0.80f, 0.66f, 0.45f),  // 木箱
            QVector3D(0.78f, 0.65f, 0.46f),  // 栅栏
        };
        m_propShadowInst.clear();
        for (const terrain::Plant &p : plants) {
            if (p.model < 0 || p.model >= 10) {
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
                const float s = p.scale * (p.model == 0 ? 0.72f : (p.model == 2 ? 0.9f : 0.6f));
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

        // 单位落地阴影
        for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
            const RenderUnit &u = it.value();
            if (!u.alive || kUnitAir[u.model]) {
                continue;
            }
            const QVector3D g = terrain::ground(u.pos.x(), u.pos.z());
            const float s = kUnitSize[u.model] * 0.95f;
            pushQuad(out, g + QVector3D(0, 0.10f, 0), s, s, QColor(0, 0, 0, 90), u.yaw, 0);
        }
        for (const Wreck &w : m_wrecks) {
            const QVector3D g = terrain::ground(w.pos.x(), w.pos.z());
            pushQuad(out, g + QVector3D(0, 0.12f, 0), kUnitSize[w.model] * 0.9f,
                     kUnitSize[w.model] * 0.9f, QColor(0, 0, 0, 110), w.yaw, 0);
        }
    }

    void buildUnitInstances(std::array<std::vector<float>, 10> &inst, bool wrecks) {
        if (!wrecks) {
            for (auto it = m_ru.constBegin(); it != m_ru.constEnd(); ++it) {
                const RenderUnit &u = it.value();
                if (!u.alive || !unitVisible(u)) {
                    continue;
                }
                const int m = qBound(0, u.model, 9);
                const float size = kUnitSize[m];
                QVector3D pos = u.pos;
                if (kUnitAir[m]) {
                    pos.setY(pos.y() + 24.0f + 1.6f * std::sin(m_time * 1.8f + float(u.id.size())));
                }
                const QVector3D tint = u.side == Side::Red ? QVector3D(0.95f, 0.52f, 0.44f)
                                                           : QVector3D(0.48f, 0.62f, 0.95f);
                inst[m].push_back(pos.x());
                inst[m].push_back(pos.y());
                inst[m].push_back(pos.z());
                inst[m].push_back(modelYawFor(m, u.yaw));
                inst[m].push_back(size);
                inst[m].push_back(tint.x());
                inst[m].push_back(tint.y());
                inst[m].push_back(tint.z());
            }
        } else {
            for (const Wreck &w : m_wrecks) {
                const int m = qBound(0, w.model, 9);
                const float k = qBound(0.0f, 1.0f, (6.0f - w.life) / 6.0f);
                inst[m].push_back(w.pos.x());
                inst[m].push_back(w.pos.y() - 1.8f * k);
                inst[m].push_back(w.pos.z());
                inst[m].push_back(modelYawFor(m, w.yaw));
                inst[m].push_back(kUnitSize[m]);
                inst[m].push_back(0.22f);
                inst[m].push_back(0.20f);
                inst[m].push_back(0.18f);
            }
        }
    }

    void drawParticles(const QMatrix4x4 &vp) {
        if (m_parts.empty()) {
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
            if (p.additive) {
                pushBillboard(dst, p.pos, size, size, col, m_time * 2.0f, p.tile);
            } else {
                pushBillboard(dst, p.pos, size, size, col, m_time * 0.7f, p.tile);
            }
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
            const int m = qBound(0, u.model, 9);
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

    std::array<MeshData, 10> m_propModels;
    std::array<MeshData, 10> m_unitModels;
    MeshData m_bigMtn, m_smallMtn, m_box, m_boxUnit, m_terrainMesh, m_skirtMesh;
    std::vector<float> m_skirtInst;

    std::vector<float> m_propInst[10];
    std::vector<float> m_propShadowInst;
    std::vector<float> m_bigMtnInst, m_smallMtnInst, m_boxInst;
    std::vector<float> m_terrainInstance;

    QHash<QString, RenderUnit> m_ru;
    QHash<QString, float> m_fireCd;
    QStringList m_selection;
    std::vector<Particle> m_parts;
    std::vector<Projectile> m_shots;
    std::vector<Wreck> m_wrecks;
    bool m_silentUnits = false;
    std::vector<OrderMark> m_marks;
    std::vector<QVector3D> m_deployCells;
    std::vector<QVector3D> m_mineCenters;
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
    QVector3D m_sunDir{-0.42f, 0.82f, -0.38f};
    float m_zoom = 190.0f, m_zoomGoal = 190.0f;
    float m_yaw = 90.0f, m_yawGoal = 90.0f;
    float m_pitch = 38.0f;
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
    QuadBatch m_quadBatch, m_billboardBatch;
    QOpenGLVertexArrayObject m_skyVao, m_waterVao, m_overlayVao;
    QOpenGLBuffer m_skyVbo{QOpenGLBuffer::VertexBuffer}, m_waterVbo{QOpenGLBuffer::VertexBuffer},
        m_waterIbo{QOpenGLBuffer::IndexBuffer}, m_overlayVbo{QOpenGLBuffer::VertexBuffer};
    int m_waterCount = 0;
    GLuint m_fxTex = 0, m_visTex = 0;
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

void registerMapObstacles(Battlefield &field) { field.setObstacles(terrain::obstacleRects()); }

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

int unitModelIndex(const QString &type, const QString &modelName) {
    if (type == QLatin1String("tank")) return 0;
    if (type == QLatin1String("armor")) return 1;
    if (type == QLatin1String("artillery")) return 2;
    if (type == QLatin1String("missile")) return 3;
    if (type == QLatin1String("atgm") || type == QLatin1String("antiair")) return 4;
    if (type == QLatin1String("radar")) return 5;
    if (type == QLatin1String("infantry")) return 6;
    // 采矿车借用工程车辆的模型
    if (type == QLatin1String("engineer") || type == QLatin1String("miner")) return 7;
    if (type == QLatin1String("aircraft")) return modelName == QLatin1String("uav") ? 9 : 8;
    return 1;
}
