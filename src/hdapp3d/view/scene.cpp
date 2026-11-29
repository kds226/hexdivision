#include "domain/battlefield.h"
#include "view/scene.h"
#include <QTimer>
#include <QOpenGLTexture>
#include <QImage>
#include <QElapsedTimer>
#include <QHash>
#include <algorithm>
#pragma once
#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLBuffer>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>
#include <QFile>
#include <QTextStream>
#include <QDebug>
#include <QImage>
#include <QWidget>
#include <QLabel>
#include <functional>
#include <vector>
#include <array>
#include <memory>
#include <cmath>
#include <QtMath>
#include <QStringList>
#include <QCoreApplication>
#include "domain/types.h"
#include "core/assets.h"


struct Mesh { QOpenGLVertexArrayObject vao; QOpenGLBuffer vbo{QOpenGLBuffer::VertexBuffer}; int count=0; };
struct Model { Mesh mesh; float unitScale=1.0f; std::vector<float> cpu; };
struct Plant { int model; QVector3D pos; float rot; float size; };

static bool loadObj(const QString &path, Model &m)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly|QIODevice::Text)) return false;
    QTextStream in(&f);
    std::vector<QVector3D> vs, ns, vcolors; std::vector<float> out;
    QVector3D mn(1e9,1e9,1e9), mx(-1e9,-1e9,-1e9);
    while (!in.atEnd()) {
        const QString line=in.readLine();
        if (line.startsWith("v ")) {
            const QStringList p=line.split(' ',Qt::SkipEmptyParts);
            QVector3D v(p[1].toFloat(),p[2].toFloat(),p[3].toFloat()); vs.push_back(v);
            if (p.size()>=7) vcolors.push_back(QVector3D(p[4].toFloat(),p[5].toFloat(),p[6].toFloat()));
            else vcolors.push_back(QVector3D(0.75f,0.75f,0.75f));
            mn.setX(qMin(mn.x(),v.x())); mn.setY(qMin(mn.y(),v.y())); mn.setZ(qMin(mn.z(),v.z()));
            mx.setX(qMax(mx.x(),v.x())); mx.setY(qMax(mx.y(),v.y())); mx.setZ(qMax(mx.z(),v.z()));
        } else if (line.startsWith("vn ")) {
            const QStringList p=line.split(' ',Qt::SkipEmptyParts);
            ns.push_back(QVector3D(p[1].toFloat(),p[2].toFloat(),p[3].toFloat()));
        } else if (line.startsWith("f ")) {
            const QStringList p=line.split(' ',Qt::SkipEmptyParts);
            std::vector<std::array<int,2>> cs;
            for (int i=1;i<p.size();++i) {
                const QStringList idx=p[i].split('/');
                int vi=idx[0].toInt()-1;
                int ni=idx.size()>2 && !idx[2].isEmpty()?idx[2].toInt()-1:-1;
                cs.push_back({vi,ni});
            }
            for (size_t i=1;i+1<cs.size();++i)
                for (auto c : {cs[0],cs[i],cs[i+1]}) {
                    const QVector3D v=vs[c[0]];
                    const QVector3D n=(c[1]>=0 && c[1]<(int)ns.size())?ns[c[1]]:QVector3D(0,1,0);
                    const QVector3D cc=(c[0]>=0 && c[0]<(int)vcolors.size())?vcolors[c[0]]:QVector3D(0.75f,0.75f,0.75f);
                    out.push_back(v.x()); out.push_back(v.y()); out.push_back(v.z());
                    out.push_back(n.x()); out.push_back(n.y()); out.push_back(n.z());
                    out.push_back(cc.x()); out.push_back(cc.y()); out.push_back(cc.z());
                }
        }
    }
    const QVector3D center=(mn+mx)*0.5f;
    const float h=mx.y()-mn.y();
    const float sizeMax=qMax(0.001f,qMax(mx.x()-mn.x(),qMax(h,mx.z()-mn.z())));
    for (size_t i=0;i+8<out.size();i+=9) { out[i]-=center.x(); out[i+1]-=center.y()-h*0.5f; out[i+2]-=center.z(); }
    m.cpu=out;
    m.unitScale=1.0f/sizeMax;
    m.mesh.count=out.size()/9;
    m.mesh.vao.create(); m.mesh.vao.bind();
    m.mesh.vbo.create(); m.mesh.vbo.bind(); m.mesh.vbo.allocate(out.data(),out.size()*sizeof(float));
    return true;
}


static void makeCone(Model &m, int seg, const QVector3D &cBase, const QVector3D &cMid, const QVector3D &cTop, float noise=0.0f)
{
    std::vector<float> out;
    auto push=[&](const QVector3D &p, const QVector3D &n, const QVector3D &c){
        out.push_back(p.x()); out.push_back(p.y()); out.push_back(p.z());
        out.push_back(n.x()); out.push_back(n.y()); out.push_back(n.z());
        out.push_back(c.x()); out.push_back(c.y()); out.push_back(c.z());
    };
    for (int i=0;i<seg;++i) {
        const float a0=float(i)/seg*6.283185307f, a1=float(i+1)/seg*6.283185307f;
        const float k0=1.0f+noise*std::sin(a0*4.7f+0.9f), k1=1.0f+noise*std::sin(a1*4.7f+0.9f);
        const QVector3D p00(std::cos(a0)*k0,0,std::sin(a0)*k0), p10(std::cos(a1)*k1,0,std::sin(a1)*k1);
        const QVector3D p01(std::cos(a0)*0.55f*k0,0.45f,std::sin(a0)*0.55f*k0), p11(std::cos(a1)*0.55f*k1,0.45f,std::sin(a1)*0.55f*k1);
        const QVector3D apex(0,1,0);
        auto tri=[&](const QVector3D &a,const QVector3D &b,const QVector3D &c,const QVector3D &ca,const QVector3D &cb,const QVector3D &cc){
            QVector3D n=QVector3D::crossProduct(b-a,c-a).normalized();
            const QVector3D radial(a.x()+b.x()+c.x(),0.0f,a.z()+b.z()+c.z());
            if (QVector3D::dotProduct(n,radial) < 0.0f) n = -n;
            push(a,n,ca); push(b,n,cb); push(c,n,cc);
        };
        tri(p00,p11,p01,cBase,cMid,cMid);
        tri(p00,p10,p11,cBase,cBase,cMid);
        tri(p01,p11,apex,cMid,cMid,cTop);
    }
    m.unitScale=1.0f;
    m.mesh.count=int(out.size()/9);
    m.mesh.vao.create(); m.mesh.vao.bind();
    m.mesh.vbo.create(); m.mesh.vbo.bind();
    m.mesh.vbo.allocate(out.data(), out.size()*sizeof(float));
}

struct VillageDef { float x,z,w,d; };
static const VillageDef kVillages[] = {
    {-210, 10, 72, 48}, {150,-60, 66, 44}, {60,100, 60, 40}
};

struct HillDef { float x, z, r, amp; };
static const HillDef kHills[] = {
    {-190.0f,-55.0f, 70.0f, 24.0f}, {60.0f,-110.0f, 80.0f, 28.0f},
    {-80.0f, 40.0f, 60.0f, 20.0f}, {150.0f, 70.0f, 75.0f, 26.0f},
    {-200.0f,110.0f, 65.0f, 22.0f}, {120.0f,-40.0f, 55.0f, 16.0f}
};

static float terrainRaw(float x, float z)
{
    float h = 0.0f;
    for (const auto &k : kHills) {
        const float dx=(x-k.x)/k.r, dz=(z-k.z)/k.r;
        h += k.amp * std::exp(-(dx*dx+dz*dz)*2.2f);
    }
    h += 0.9f*std::sin(x*0.045f)*std::cos(z*0.052f);
    return h;
}

static float terrainHeight(float x, float z)
{
    float h = terrainRaw(x,z);
    static float vbase[3] = { terrainRaw(kVillages[0].x,kVillages[0].z),
                              terrainRaw(kVillages[1].x,kVillages[1].z),
                              terrainRaw(kVillages[2].x,kVillages[2].z) };
    for (int i=0;i<3;++i) {
        const auto &v=kVillages[i];
        const float tx=1.0f-qBound(0.0f,(std::fabs(x-v.x)-v.w*0.5f)/12.0f,1.0f);
        const float tz=1.0f-qBound(0.0f,(std::fabs(z-v.z)-v.d*0.5f)/12.0f,1.0f);
        const float w=tx*tz;
        if (w>0.0f) h = h*(1.0f-w) + vbase[i]*w;
    }
    const float ux=0.0995f, uz=0.9950f;
    const float ends[2][2] = {{74.0f+ux*22.0f,-9.0f+uz*22.0f},{74.0f-ux*22.0f,-9.0f-uz*22.0f}};
    static float pbase[2] = { terrainRaw(ends[0][0],ends[0][1]), terrainRaw(ends[1][0],ends[1][1]) };
    for (int i=0;i<2;++i) {
        const float dx=x-ends[i][0], dz=z-ends[i][1];
        const float w=1.0f-qBound(0.0f,std::sqrt(dx*dx+dz*dz)/14.0f,1.0f);
        if (w>0.0f) h = h*(1.0f-w) + pbase[i]*w;
    }
    return h;
}

struct Segment { float x1,z1,x2,z2; };
static const Segment kRanges[] = {
    {-250,-120,-120,-105}, {-120,-105,20,-115}, {20,-115,250,-100},
    {-250, 60,-150, 20}, {-150, 20,-55, 55}, {-55, 55, 30, 20}
};
struct HouseSpot { float x,z,rot,scale; int model; };
static std::vector<HouseSpot> villageHouses()
{
    std::vector<HouseSpot> out;
    unsigned int s=4242u;
    auto r=[&](){ s=s*1664525u+1013904223u; return float(s%10000)/10000.0f; };
    for (const auto &v : kVillages) {
        for (int i=0;i<14;++i) {
            const int gx=i%4, gz=i/4;
            const float x=v.x+(gx-1.5f)*v.w*0.20f+(r()-0.5f)*5.0f;
            const float z=v.z+(gz-1.5f)*v.d*0.26f+(r()-0.5f)*5.0f;
            out.push_back({x,z,r()*0.5f,9.0f+r()*3.0f,(i%3==0)?2:((i%3==1)?5:6)});
        }
    }
    return out;
}


struct FieldDef { float x,z,w,d; };
static const FieldDef kFields[] = {
    {70, 5, 34, 32}, {-150,-30, 34, 34}, {-40,110, 40, 30}, {180,-80, 34, 28}
};
static bool inField(float x,float z)
{
    for (const auto &f : kFields)
        if (x>f.x && x<f.x+f.w && z>f.z && z<f.z+f.d) return true;
    return false;
}
static bool inVillageStreet(float x,float z)
{
    for (const auto &v : kVillages)
        if (std::fabs(x-v.x)<v.w*0.5f && std::fabs(z-v.z)<v.d*0.5f)
            if (std::fabs(x-v.x)<3.8f || std::fabs(z-v.z)<3.8f) return true;
    return false;
}

static void makeBox(Model &m)
{
    const float v[] = {
        -0.5f,0,0.5f, 0,1,0, 1,1,1,   0.5f,0,0.5f, 0,1,0, 1,1,1,   0.5f,0,-0.5f, 0,1,0, 1,1,1,
        -0.5f,0,0.5f, 0,1,0, 1,1,1,   0.5f,0,-0.5f, 0,1,0, 1,1,1,  -0.5f,0,-0.5f, 0,1,0, 1,1,1,
        -0.5f,1,0.5f, 0,1,0, 1,1,1,   0.5f,1,-0.5f, 0,1,0, 1,1,1,   0.5f,1,0.5f, 0,1,0, 1,1,1,
        -0.5f,1,0.5f, 0,1,0, 1,1,1,  -0.5f,1,-0.5f, 0,1,0, 1,1,1,   0.5f,1,-0.5f, 0,1,0, 1,1,1,
        -0.5f,0,-0.5f, 0,1,0, 1,1,1,   0.5f,0,-0.5f, 0,1,0, 1,1,1,   0.5f,1,-0.5f, 0,1,0, 1,1,1,
        -0.5f,0,-0.5f, 0,1,0, 1,1,1,   0.5f,1,-0.5f, 0,1,0, 1,1,1,  -0.5f,1,-0.5f, 0,1,0, 1,1,1,
        -0.5f,0,0.5f, 0,1,0, 1,1,1,   0.5f,1,0.5f, 0,1,0, 1,1,1,   0.5f,0,0.5f, 0,1,0, 1,1,1,
        -0.5f,0,0.5f, 0,1,0, 1,1,1,  -0.5f,1,0.5f, 0,1,0, 1,1,1,   0.5f,1,0.5f, 0,1,0, 1,1,1
    };
    m.unitScale=1.0f;
    m.mesh.count=int(sizeof(v)/sizeof(float)/9);
    m.mesh.vao.create(); m.mesh.vao.bind();
    m.mesh.vbo.create(); m.mesh.vbo.bind();
    m.mesh.vbo.allocate(v,sizeof(v));
}

static void pushV(std::vector<float> &out, const QVector3D &p, const QVector3D &n)
{
    const float k=qBound(0.0f,p.y()/26.0f,1.0f);
    const float g=0.20f+0.46f*k*k;
    out.push_back(p.x()); out.push_back(p.y()); out.push_back(p.z());
    out.push_back(n.x()); out.push_back(n.y()); out.push_back(n.z());
    out.push_back(g); out.push_back(g*0.97f); out.push_back(g*0.93f);
}

static std::vector<float> buildRidgeGeometry()
{
    std::vector<float> out;
    unsigned int s=131u;
    auto r=[&](){ s=s*1664525u+1013904223u; return float(s%10000)/10000.0f; };
    for (const auto &seg : kRanges) {
        const float dx=seg.x2-seg.x1, dz=seg.z2-seg.z1;
        const float len=std::sqrt(dx*dx+dz*dz);
        if (len<1.0f) continue;
        const float ux=dx/len, uz=dz/len, px=-uz, pz=ux;
        const int nU=qMax(3,int(len/7.0f));
        const int nV=8;
        struct Peak { float pos, amp, wid; };
        std::vector<Peak> peaks;
        const int np=qMax(3,int(len/45.0f));
        for (int i=0;i<np;++i)
            peaks.push_back({len*(0.05f+0.9f*r()), 16.0f+12.0f*r(), 22.0f+16.0f*r()});
        auto heightAt=[&](float u){
            float h=0.0f;
            for (const auto &pk : peaks) { const float d=(u-pk.pos)/pk.wid; h+=pk.amp*std::exp(-d*d); }
            return h;
        };
        std::vector<std::array<QVector3D,9>> rows(nU+1);
        for (int i=0;i<=nU;++i) {
            const float u=len*float(i)/nU;
            const float cx=seg.x1+dx*(u/len), cz=seg.z1+dz*(u/len);
            const float hmax=heightAt(u);
            const float W=32.0f+10.0f*std::sin(u*0.06f);
            for (int j=0;j<=nV;++j) {
                const float t=float(j)/nV*2.0f-1.0f;
                const float fall=std::pow(1.0f-std::fabs(t),2.0f);
                const float rough=(1.6f*std::sin(u*0.31f+t*3.7f)+1.1f*std::sin(u*0.73f+t*6.1f))*fall;
                const float wx=cx+px*W*t, wz=cz+pz*W*t;
                rows[i][j]=QVector3D(wx, terrainHeight(wx,wz)+hmax*fall+rough-3.0f, wz);
            }
        }
        auto N=[&](int i,int j)->QVector3D{
            const int i0=qMax(0,i-1), i1=qMin(nU,i+1), j0=qMax(0,j-1), j1=qMin(nV,j+1);
            const QVector3D di=rows[i1][j]-rows[i0][j];
            const QVector3D dj=rows[i][j1]-rows[i][j0];
            QVector3D nn=QVector3D::crossProduct(dj,di).normalized();
            if (nn.y()<0.0f) nn=-nn;
            return nn;
        };
        for (int i=0;i<nU;++i) for (int j=0;j<nV;++j) {
            const QVector3D a=rows[i][j], b=rows[i][j+1], c=rows[i+1][j+1], d=rows[i+1][j];
            pushV(out,a,N(i,j)); pushV(out,b,N(i,j+1)); pushV(out,c,N(i+1,j+1));
            pushV(out,a,N(i,j)); pushV(out,c,N(i+1,j+1)); pushV(out,d,N(i+1,j));
        }
    }
    return out;
}

static float band(float v, float half, float soft) {
    return 1.0f - std::fmin(1.0f, std::fmax(0.0f, (std::fabs(v)-(half-soft))/(2.0f*soft)));
}

static QVector3D terrainColor(float x,float z)
{
    const float river=-25.0f+std::tan(qDegreesToRadians(12.0))*x;
    const float road1=z-(-50.0f-0.14f*x);
    const float road2=x-(75.0f+0.10f*z);
    const float wr=band(z-river,12.0f,10.0f);
    const float wrd=std::fmax(band(road1,8.0f,6.0f),band(road2,7.0f,5.5f));
    const float town=0.0f;
    const float n=0.5f+0.5f*std::sin(x*0.084f)*std::cos(z*0.108f);
    QVector3D g(0.28f+0.06f*n,0.42f+0.07f*n,0.20f+0.04f*n);
    QVector3D t(0.26f,0.26f,0.25f);
    QVector3D c(town>0.5f?t:g);
    c=c*(1.0f-wrd)+QVector3D(0.42f,0.34f,0.23f)*wrd;
    const float shore=band(z-river,16.0f,12.0f);
    c=c*(1.0f-shore)+QVector3D(0.46f,0.40f,0.28f)*shore;
    c=c*(1.0f-wr)+QVector3D(0.14f,0.31f,0.43f)*wr;
    const float lx=(x+130.0f)/44.0f, lz=(z-70.0f)/28.0f;
    const float ld=std::sqrt(lx*lx+lz*lz);
    const float wl=1.0f-std::fmin(1.0f,std::fmax(0.0f,(ld-0.72f)/0.28f));
    c=c*(1.0f-wl)+QVector3D(0.09f,0.22f,0.32f)*wl;
    const float wc=band(z-(70.0f-0.22f*x),6.0f,5.0f);
    c=c*(1.0f-wc)+QVector3D(0.14f,0.31f,0.43f)*wc;
    if (inField(x,z)) c=c*0.40f+QVector3D(0.42f,0.38f,0.17f)*0.60f;
    if (inVillageStreet(x,z)) c=c*0.35f+QVector3D(0.38f,0.33f,0.24f)*0.65f;
    return c;
}

static bool bridgeTopAt(float x, float z, float &top)
{
    struct Deck { float cx, cz, dx, dz, halfLen, halfWidth, top; };
    static const Deck decks[2] = {
        {74.0f, -9.0f, 0.0995f, 0.9950f, 23.0f, 7.5f,
         qMax(terrainHeight(74.0f+0.0995f*22.0f,-9.0f+0.9950f*22.0f),
              terrainHeight(74.0f-0.0995f*22.0f,-9.0f-0.9950f*22.0f))+1.65f},
        {0.0f, 70.0f, 0.2150f, -0.9766f, 12.0f, 4.5f,
         qMax(terrainHeight(0.2150f*22.0f,70.0f-0.9766f*22.0f),
              terrainHeight(-0.2150f*22.0f,70.0f+0.9766f*22.0f))+1.4f}
    };
    for (const auto &d : decks) {
        const float px=x-d.cx, pz=z-d.cz;
        const float u=px*d.dx+pz*d.dz;
        const float v=-px*d.dz+pz*d.dx;
        if (std::fabs(u)<=d.halfLen && std::fabs(v)<=d.halfWidth) { top=d.top; return true; }
    }
    return false;
}

class GLW : public QOpenGLWidget, public BattleScene, protected QOpenGLFunctions_3_3_Core {
public:
    explicit GLW(QWidget*p=nullptr):QOpenGLWidget(p){}
    void setUnits(const std::vector<SimUnit> &units) override {
        m_simUnits = units;
        for (auto &u : m_simUnits) {
            float y=terrainHeight(u.pos.x(), u.pos.z());
            float bt=0.0f;
            if (bridgeTopAt(u.pos.x(), u.pos.z(), bt)) y=bt;
            u.pos.setY(y);
        }
        m_lineData.clear();
        for (const auto &u : m_simUnits) {
            if (u.targetId.isEmpty() || !unitVisible(u)) continue;
            for (const auto &t : m_simUnits) {
                if (t.id!=u.targetId || !unitVisible(t)) continue;
                const QVector3D a=u.pos+QVector3D(0,2.5f,0), b=t.pos+QVector3D(0,2.5f,0);
                for (const auto &p : {a,b}) {
                    m_lineData.push_back(p.x()); m_lineData.push_back(p.y()); m_lineData.push_back(p.z());
                    m_lineData.push_back(0); m_lineData.push_back(1); m_lineData.push_back(0);
                    m_lineData.push_back(1.0f); m_lineData.push_back(0.62f); m_lineData.push_back(0.18f);
                }
            }
        }
        m_lineDirty=true;
        spawnCombatShots();
        applyFog();
    }
    void setFogEnabled(bool on) override { m_fog = on; applyFog(); update(); }
    bool fogEnabled() const override { return m_fog; }
    void setDeployMode(bool on) override { m_deployMode = on; applyFog(); update(); }
    std::function<void(const QVector3D &)> onGroundClick;
    std::function<void(const QVector3D &)> onGroundOrder;
    std::function<void(const QVector3D &)> onGroundRightClick;
    QWidget *widget() override { return this; }
    void setOnPick(std::function<void(const QString &)> f) override { onPick = std::move(f); }
    void setOnGroundClick(std::function<void(const QVector3D &)> f) override { onGroundClick = std::move(f); }
    void setOnGroundRightClick(std::function<void(const QVector3D &)> f) override { onGroundRightClick = std::move(f); }
    void requestUpdate() override { update(); }
    QImage grab() override { return grabFramebuffer(); }

    struct Shot { QVector3D a, b; float t=0.0f; };
    struct Boom { QVector3D p; float t=0.0f; };
    std::vector<Shot> m_shots;
    std::vector<Boom> m_booms;
    QHash<QString,float> m_shotCd;
    QTimer *m_fxTimer=nullptr;
    QElapsedTimer m_fxClock;
    qint64 m_fxLast=0;

    void ensureFxTimer() {
        if (m_fxTimer) return;
        m_fxTimer=new QTimer(this);
        m_fxClock.start(); m_fxLast=0;
        connect(m_fxTimer,&QTimer::timeout,this,[this]{ fxTick(); });
        m_fxTimer->start(33);
    }
    void addShot(const QVector3D &from, const QVector3D &to) override {
        m_shots.push_back({from,to,0.0f});
        ensureFxTimer();
    }
    std::vector<QVector3D> m_deployCells;
    QOpenGLVertexArrayObject m_gridVao;
    QOpenGLBuffer m_gridVbo{QOpenGLBuffer::VertexBuffer};
    std::vector<float> m_gridData; bool m_gridDirty=false;
    void setDeployCells(const std::vector<QVector3D> &freeCells) override {
        m_deployCells=freeCells;
        m_gridData.clear();
        const float h=4.6f;
        for (const auto &c : freeCells) {
            const float y=terrainHeight(c.x(),c.z())+0.45f;
            const float x0=c.x()-h, x1=c.x()+h, z0=c.z()-h, z1=c.z()+h;
            const float verts[6][3]={{x0,y,z0},{x1,y,z0},{x1,y,z1},{x0,y,z0},{x1,y,z1},{x0,y,z1}};
            for (const auto &v : verts) {
                m_gridData.push_back(v[0]); m_gridData.push_back(v[1]); m_gridData.push_back(v[2]);
                m_gridData.push_back(0); m_gridData.push_back(1); m_gridData.push_back(0);
                m_gridData.push_back(0.22f); m_gridData.push_back(0.52f); m_gridData.push_back(0.28f);
            }
        }
        m_gridDirty=true; update();
    }
    void setOnGroundOrder(std::function<void(const QVector3D &)> f) override { onGroundOrder = std::move(f); }
    void setSelected(const QString &id) override { m_selectedId=id; update(); }
    QString m_selectedId;

    void addExplosion(const QVector3D &pos) override {
        m_booms.push_back({pos,0.0f});
        ensureFxTimer();
    }
    QPoint projectToScreen(const QVector3D &world) override {
        const QVector4D clip=m_lastProj*m_lastView*QVector4D(world,1.0f);
        if (qFuzzyIsNull(clip.w())) return QPoint(-1,-1);
        const QVector3D ndc=clip.toVector3DAffine();
        return QPoint(int((ndc.x()*0.5f+0.5f)*width()), int((1.0f-(ndc.y()*0.5f+0.5f))*height()));
    }
    void spawnCombatShots() {
        for (const auto &u : m_simUnits) {
            if (u.targetId.isEmpty() || !unitVisible(u)) continue;
            float cd=m_shotCd.value(u.id,0.0f)-1.0f;
            if (cd>0.0f) { m_shotCd[u.id]=cd; continue; }
            for (const auto &t : m_simUnits) {
                if (t.id!=u.targetId || !unitVisible(t)) continue;
                addShot(u.pos+QVector3D(0,3.0f,0), t.pos+QVector3D(0,3.0f,0));
                break;
            }
            m_shotCd[u.id]=2.0f;
        }
    }
    void fxTick() {
        const qint64 now=m_fxClock.elapsed();
        const float dt=m_fxLast?float(now-m_fxLast)*0.001f:0.033f;
        m_fxLast=now;
        for (auto &s : m_shots) s.t += dt/0.42f;
        m_shots.erase(std::remove_if(m_shots.begin(),m_shots.end(),[](const Shot &s){ return s.t>=1.0f; }),m_shots.end());
        for (auto &b : m_booms) b.t += dt/0.55f;
        m_booms.erase(std::remove_if(m_booms.begin(),m_booms.end(),[](const Boom &b){ return b.t>=1.0f; }),m_booms.end());
        if (m_shots.empty() && m_booms.empty()) { m_fxTimer->stop(); m_fxTimer->deleteLater(); m_fxTimer=nullptr; }
        update();
    }

    std::function<void(const QString &)> onPick;
    ~GLW() override { makeCurrent(); m_prog.removeAllShaders(); m_skyProg.removeAllShaders(); doneCurrent(); }
protected:
    void initializeGL() override {
        initializeOpenGLFunctions();
        qDebug()<<"GL"<<(const char*)glGetString(GL_VERSION);
        m_prog.addShaderFromSourceCode(QOpenGLShader::Vertex,R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec3 aColor;
uniform mat4 uMVP; uniform mat4 uModel; uniform mat4 uLightVP;
out vec3 vN; out vec3 vC; out vec3 vW; out vec4 vLightPos;
void main(){ vec4 w=uModel*vec4(aPos,1.0); vN=mat3(uModel)*aNormal; vC=aColor; vW=w.xyz; vLightPos=uLightVP*w; gl_Position=uMVP*w; }
)");
        m_prog.addShaderFromSourceCode(QOpenGLShader::Fragment,R"(
#version 330 core
in vec3 vN; in vec3 vC; in vec3 vW;
uniform vec3 uColor; uniform vec3 uLight; uniform float uUseColor;
uniform vec3 uCamPos; uniform vec3 uFogColor;
uniform sampler2DShadow uShadow; uniform float uShadowTexel;
in vec4 vLightPos;
out vec4 FragColor;
void main(){
  vec3 base = uUseColor>0.5 ? vC : uColor;
  float d=max(dot(normalize(vN),-normalize(uLight)),0.0);
  base *= 0.58 + 0.55*d;
  float sh=1.0;
  vec3 sp=vLightPos.xyz/max(vLightPos.w,0.0001)*0.5+0.5;
  if (sp.z<=1.0 && sp.x>0.0 && sp.x<1.0 && sp.y>0.0 && sp.y<1.0) {
    sh=0.0;
    for(int i=-1;i<=1;++i) for(int j=-1;j<=1;++j)
      sh += texture(uShadow, vec3(sp.xy+vec2(i,j)*uShadowTexel, sp.z-0.0012));
    sh/=9.0;
  }
  base *= 1.0;
  float f=clamp((length(vW-uCamPos)-650.0)/700.0,0.0,1.0);
  FragColor=vec4(mix(base,uFogColor,f),1.0);
}
)");
        m_prog.link(); m_prog.bind();
        m_lightLoc=m_prog.uniformLocation("uLight"); m_colorLoc=m_prog.uniformLocation("uColor");
        m_mvpLoc=m_prog.uniformLocation("uMVP"); m_modelLoc=m_prog.uniformLocation("uModel");
        m_useColorLoc=m_prog.uniformLocation("uUseColor"); m_camLoc=m_prog.uniformLocation("uCamPos"); m_fogLoc=m_prog.uniformLocation("uFogColor");
        m_prog.setUniformValue(m_lightLoc,QVector3D(-0.45f,-1.0f,-0.35f));
        m_prog.setUniformValue(m_fogLoc,QVector3D(0.58f,0.65f,0.70f));

        m_skyProg.addShaderFromSourceCode(QOpenGLShader::Vertex,R"(
#version 330 core
layout(location=0) in vec2 aPos; out vec2 vP;
void main(){ vP=aPos; gl_Position=vec4(aPos,0.0,1.0); }
)");
        m_skyProg.addShaderFromSourceCode(QOpenGLShader::Fragment,R"(
#version 330 core
in vec2 vP; out vec4 FragColor;
void main(){
  float t=clamp(vP.y*0.5+0.5,0.0,1.0);
  vec3 horizon=vec3(0.72,0.77,0.80);
  vec3 top=vec3(0.30,0.46,0.62);
  FragColor=vec4(mix(horizon,top,pow(t,0.8)),1.0);
}
)");
        m_skyProg.link();
        float skyVerts[]={-1,-1, 3,-1, -1,3};
        m_skyVao.create(); m_skyVao.bind(); m_skyVbo.create(); m_skyVbo.bind(); m_skyVbo.allocate(skyVerts,sizeof(skyVerts));

        // 植被与单位位置（先算，供地面接触阴影使用）
        unsigned int seed=12345;
        auto rnd=[&](){ seed=seed*1664525u+1013904223u; return float(seed%10000)/10000.0f; };
        auto blocked=[&](float x,float z){ const float river=-25.0f+std::tan(qDegreesToRadians(12.0))*x;
            if (std::fabs(z-river)<18.0f || std::fabs(z-(-50.0f-0.14f*x))<13.0f) return true;
            for (const auto &v : kVillages) {
                if (std::fabs(x-v.x)<v.w*0.55f+8.0f && std::fabs(z-v.z)<v.d*0.55f+8.0f) return true;
            }
            for (const auto &k : kHills) {
                if (k.amp < 18.0f) continue;
                const float dx=x-k.x, dz=z-k.z;
                if (dx*dx+dz*dz < 900.0f) return true;
            }
            return false; };
        const float fcx[10]={-180,-105,-20,60,145,190,-195,110,-150,170};
        const float fcz[10]={-85,55,-115,95,20,-70,95,-120,120,90};
        for (int i=0;i<900;++i) { const int k=i%10; float x=fcx[k]+(rnd()*2.0f-1.0f)*38.0f, z=fcz[k]+(rnd()*2.0f-1.0f)*28.0f;
            if (blocked(x,z)) continue;
            m_plants.push_back({0,QVector3D(x,terrainHeight(x,z)-0.4f,z),rnd()*6.28f,6.0f+rnd()*5.0f}); }
        for (int i=0;i<200;++i) { float x=-245+rnd()*490,z=-145+rnd()*290; if (blocked(x,z)) continue; m_plants.push_back({1,QVector3D(x,terrainHeight(x,z),z),rnd()*6.28f,1.5f+rnd()*2.5f}); }
        for (int i=0;i<420;++i) { float x=-245+rnd()*490,z=-145+rnd()*290; if (blocked(x,z)) continue; m_plants.push_back({i%2?3:4,QVector3D(x,terrainHeight(x,z),z),rnd()*6.28f,1.0f+rnd()*1.2f}); }
        for (const auto &v : kVillages) {
            for (int i=0;i<5;++i) {
                const float a=rnd()*6.28f, r=14.0f+rnd()*10.0f;
                const float x=v.x+std::cos(a)*r, z=v.z+std::sin(a)*r;
                m_plants.push_back({(i%2)?7:8,QVector3D(x,terrainHeight(x,z),z),rnd()*6.28f,1.6f+rnd()*0.8f});
            }
            for (int i=0;i<10;++i) {
                const float a=i/10.0f*6.28f, r=v.w*0.42f;
                const float x=v.x+std::cos(a)*r, z=v.z+std::sin(a)*(v.d*0.42f);
                m_plants.push_back({9,QVector3D(x,terrainHeight(x,z),z),a+1.57f,1.0f});
            }

        }
        {

        }
        const float px[]={-45,-10,30,55}; const float pz[]={-20,15,-15,25};
        for (int i=0;i<4;++i) m_plantPos.append(QVector3D(px[i],0,pz[i]));

        // 地面网格（带接触阴影烘焙）
        const int NX=301,NZ=181; std::vector<float> v; 
        for (int iz=0;iz<NZ;++iz) for (int ix=0;ix<NX;++ix) {
            const float x=-300.0f+ix*2.0f, z=-180.0f+iz*2.0f;
            QVector3D c=terrainColor(x,z);
            float shade=0.0f;
            for (const auto &p : m_plants) {
                const float r=p.size*0.55f; const float dx=x-p.pos.x(), dz=z-p.pos.z();
                const float d=std::sqrt(dx*dx+dz*dz);
                if (d<r) shade += 0.55f*(1.0f-d/r)*(1.0f-d/r);
            }
            for (const auto &q : m_plantPos) {
                const float r=6.0f; const float dx=x-q.x(), dz=z-q.z(); const float d=std::sqrt(dx*dx+dz*dz);
                if (d<r) shade += 0.6f*(1.0f-d/r)*(1.0f-d/r);
            }
            const float k=qMax(0.35f,1.0f-qMin(0.55f,shade));
            const float hL=terrainHeight(x-2.0f,z), hR=terrainHeight(x+2.0f,z);
            const float hD=terrainHeight(x,z-2.0f), hU=terrainHeight(x,z+2.0f);
            const QVector3D nrm=QVector3D(hL-hR,4.0f,hD-hU).normalized();
            v.push_back(x); v.push_back(terrainHeight(x,z)); v.push_back(z);
            v.push_back(nrm.x()); v.push_back(nrm.y()); v.push_back(nrm.z());
            v.push_back(c.x()*k); v.push_back(c.y()*k); v.push_back(c.z()*k);
        }
        std::vector<unsigned int> idx;
        for (int iz=0;iz<NZ-1;++iz) for (int ix=0;ix<NX-1;++ix) {
            const unsigned int a=iz*NX+ix,b=a+1,c=a+NX,d=c+1;
            idx.push_back(a); idx.push_back(c); idx.push_back(b);
            idx.push_back(b); idx.push_back(c); idx.push_back(d);
        }
        m_groundCount=idx.size();
        m_groundVao.create(); m_groundVao.bind();
        m_groundVbo.create(); m_groundVbo.bind(); m_groundVbo.allocate(v.data(),v.size()*sizeof(float));
        m_groundIbo.create(); m_groundIbo.bind(); m_groundIbo.allocate(idx.data(),idx.size()*sizeof(unsigned int));
        m_groundData = v;
        m_groundBase.resize(NX*NZ);
        m_groundPos.resize(NX*NZ);
        m_explored.assign(NX*NZ, 0);
        for (int i=0;i<NX*NZ;++i) {
            m_groundBase[i] = QVector3D(v[i*9+6], v[i*9+7], v[i*9+8]);
            m_groundPos[i] = QVector3D(v[i*9], v[i*9+1], v[i*9+2]);
        }

        const QString paths[]={asset("/models/props/v_tree.obj"),asset("/models/props/v_rock.obj"),
            asset("/models/props/v_house.obj"),asset("/models/props/v_grass.obj"),asset("/models/props/v_bush.obj"),
            asset("/models/props2/house2.obj"),asset("/models/props2/house3.obj"),
            asset("/models/props2/barrel.obj"),asset("/models/props2/crate.obj"),asset("/models/props2/fence.obj")};
        for (int i=0;i<10;++i) { auto m=std::make_unique<Model>(); loadObj(paths[i],*m); m_props.push_back(std::move(m)); }
        const QString units[]={asset("models/units/v_tank.obj"),asset("models/units/v_apc.obj"),asset("models/units/v_mlrs.obj"),asset("models/units/v_radar.obj")};
        for (int i=0;i<4;++i) { auto m=std::make_unique<Model>(); loadObj(units[i],*m); m_units.push_back(std::move(m)); }
        makeCone(m_mountain, 9, QVector3D(0.13f,0.17f,0.11f), QVector3D(0.25f,0.27f,0.25f), QVector3D(0.58f,0.62f,0.66f));
        makeCone(m_hill, 16, QVector3D(0.17f,0.24f,0.13f), QVector3D(0.21f,0.30f,0.16f), QVector3D(0.24f,0.33f,0.18f));
        makeCone(m_ridge, 14, QVector3D(0.18f,0.17f,0.15f), QVector3D(0.28f,0.27f,0.24f), QVector3D(0.50f,0.51f,0.52f), 0.30f);
        {
            std::vector<float> rd=buildRidgeGeometry();
            m_ridgeLine.mesh.count=int(rd.size()/9);
            m_ridgeLine.mesh.vao.create(); m_ridgeLine.mesh.vao.bind();
            m_ridgeLine.mesh.vbo.create(); m_ridgeLine.mesh.vbo.bind();
            m_ridgeLine.mesh.vbo.allocate(rd.data(),rd.size()*sizeof(float));
        }
        {
            unsigned int ms=97;
            auto mr=[&](){ ms=ms*1664525u+1013904223u; return float(ms%10000)/10000.0f; };
            for (int i=0;i<26;++i) {
                const float x=-275.0f+i*22.5f+mr()*10.0f;
                m_mounts.push_back({QVector3D(x,terrainHeight(x,-168.0f)-1.0f,-168.0f-mr()*45.0f),mr()*6.28f,22.0f+mr()*22.0f,28.0f+mr()*45.0f});
                m_mounts.push_back({QVector3D(x,terrainHeight(x,168.0f)-1.0f, 168.0f+mr()*45.0f),mr()*6.28f,22.0f+mr()*22.0f,28.0f+mr()*45.0f});
            }
            for (int i=0;i<15;++i) {
                const float z=-175.0f+i*25.0f+mr()*8.0f;
                m_mounts.push_back({QVector3D(-272.0f-mr()*45.0f,terrainHeight(-272.0f,z)-1.0f,z),mr()*6.28f,22.0f+mr()*20.0f,25.0f+mr()*40.0f});
                m_mounts.push_back({QVector3D( 272.0f+mr()*45.0f,terrainHeight(272.0f,z)-1.0f,z),mr()*6.28f,22.0f+mr()*20.0f,25.0f+mr()*40.0f});
            }
        }
        {
            const float g=0.10f,h=0.14f,k=0.09f;
            float sk[] = {
                -480,-2.0f,-340, 0,1,0, g,h,k,   480,-2.0f,-340, 0,1,0, g,h,k,   480,-2.0f,340, 0,1,0, g,h,k,
                -480,-2.0f,-340, 0,1,0, g,h,k,   480,-2.0f,340, 0,1,0, g,h,k,  -480,-2.0f,340, 0,1,0, g,h,k };
            m_skirtCount=6;
            m_skirtVao.create(); m_skirtVao.bind();
            m_skirtVbo.create(); m_skirtVbo.bind(); m_skirtVbo.allocate(sk,sizeof(sk));
        }
        for (const auto &h : villageHouses())
            m_plants.push_back({h.model,QVector3D(h.x,terrainHeight(h.x,h.z)-0.6f,h.z),h.rot,h.scale});
        makeBox(m_box);
        loadObj(asset("/models/mtn/mountains.obj"), m_bigMtn);
        loadObj(asset("/models/mtn/mountain.obj"), m_smallMtn);
        loadObj(asset("/models/mtn/bridge.obj"), m_bridgeModel);
        {
            unsigned int ms=555u;
            auto mr=[&](){ ms=ms*1664525u+1013904223u; return float(ms%10000)/10000.0f; };
            auto wet=[&](float x,float z){
                const float river=-25.0f+std::tan(qDegreesToRadians(12.0))*x;
                if (std::fabs(z-river)<22.0f) return true;
                const float lx=(x+130.0f)/50.0f, lz=(z-70.0f)/34.0f;
                if (lx*lx+lz*lz<1.0f) return true;
                if (std::fabs(z-(70.0f-0.22f*x))<10.0f) return true;
                if (std::fabs(z-(-50.0f-0.14f*x))<11.0f) return true;
                if (std::fabs(x-(75.0f+0.10f*z))<10.0f) return true;
                if (inField(x,z)) return true;
                for (const auto &v : kVillages)
                    if (std::fabs(x-v.x)<v.w*0.62f+6.0f && std::fabs(z-v.z)<v.d*0.62f+6.0f) return true;
                return false;
            };
            for (const auto &seg : kRanges) {
                const float dx=seg.x2-seg.x1, dz=seg.z2-seg.z1;
                const float len=std::sqrt(dx*dx+dz*dz);
                const int n=qMax(1,int(len/40.0f));
                for (int i=0;i<=n;++i) {
                    const float t=float(i)/n;
                    const float x=seg.x1+dx*t+(mr()-0.5f)*8.0f;
                    const float z=seg.z1+dz*t+(mr()-0.5f)*8.0f;
                    if (wet(x,z)) continue;
                    const float rad=34.0f+mr()*16.0f;
                    bool clash=false;
                    for (const auto &p : m_plants) {
                        const float pdx=x-p.pos.x(), pdz=z-p.pos.z();
                        if (pdx*pdx+pdz*pdz < rad*rad*0.08f) { clash=true; break; }
                    }
                    if (clash) continue;
                    for (const auto &m : m_bigMtnSpots) {
                        const float ddx=x-m.pos.x(), ddz=z-m.pos.z();
                        const float minD=(m.radius+rad)*0.55f;
                        if (ddx*ddx+ddz*ddz < minD*minD) { clash=true; break; }
                    }
                    if (clash) continue;
                    m_bigMtnSpots.push_back({QVector3D(x,terrainHeight(x,z)-5.0f,z),mr()*6.28f,rad,0});
                }
            }
            for (int i=0;i<14;++i) {
                const float x=-230.0f+mr()*460.0f, z=(mr()<0.5f?-1.0f:1.0f)*(95.0f+mr()*40.0f);
                if (wet(x,z)) continue;
                const float rad=12.0f+mr()*10.0f;
                bool clash=false;
                for (const auto &p : m_plants) {
                    const float pdx=x-p.pos.x(), pdz=z-p.pos.z();
                    if (pdx*pdx+pdz*pdz < rad*rad*0.08f) { clash=true; break; }
                }
                if (clash) continue;
                for (const auto &m : m_bigMtnSpots) {
                    const float ddx=x-m.pos.x(), ddz=z-m.pos.z();
                    const float minD=(m.radius+rad)*0.5f;
                    if (ddx*ddx+ddz*ddz < minD*minD) { clash=true; break; }
                }
                if (clash) continue;
                m_smallMtnSpots.push_back({QVector3D(x,terrainHeight(x,z)-2.5f,z),mr()*6.28f,rad,0});
            }
            const float rotA=std::atan2(-1.0f,0.1f);
            const float h0=terrainHeight(72.0f,-29.0f), h1=terrainHeight(76.0f,11.0f);
            const float byA=qMax(h0,h1)+0.15f;
            m_boxes.push_back({QVector3D(74.0f,byA,-9.0f),QVector3D(46,1.5f,14),rotA,QVector3D(0.38f,0.29f,0.19f)});
            const float sA=std::sin(rotA), cA=std::cos(rotA);
            m_boxes.push_back({QVector3D(74.0f+7.5f*sA,byA+1.6f,-9.0f+7.5f*cA),QVector3D(40,2.4f,0.9f),rotA,QVector3D(0.30f,0.23f,0.16f)});
            m_boxes.push_back({QVector3D(74.0f-7.5f*sA,byA+1.6f,-9.0f-7.5f*cA),QVector3D(40,2.4f,0.9f),rotA,QVector3D(0.30f,0.23f,0.16f)});
            m_boxes.push_back({QVector3D(0,terrainHeight(0,70)+0.6f,70.0f),QVector3D(24,1.3f,8),std::atan2(-1.0f,0.22f),QVector3D(0.38f,0.29f,0.19f)});

        }
        for (const auto &seg : kRanges) {
            const float dx=seg.x2-seg.x1, dz=seg.z2-seg.z1;
            const float len=std::sqrt(dx*dx+dz*dz);
            const int n=qMax(2,int(len/26.0f));
            for (int i=0;i<=n;++i) {
                const float t=float(i)/n;
                const float x=seg.x1+dx*t+(rnd()*2.0f-1.0f)*5.0f;
                const float z=seg.z1+dz*t+(rnd()*2.0f-1.0f)*5.0f;
                Mount mn;
                mn.pos=QVector3D(x,terrainHeight(x,z)-2.0f,z);
                mn.rot=rnd()*6.28f;
                mn.radius=12.0f+rnd()*6.0f;
                mn.height=14.0f+rnd()*10.0f;
                m_ridges.push_back(mn);
            }
        }
        // 阴影贴图与光源矩阵
        m_depthProg.addShaderFromSourceCode(QOpenGLShader::Vertex,R"(
#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uLightVP; uniform mat4 uModel;
void main(){ gl_Position=uLightVP*uModel*vec4(aPos,1.0); }
)");
        m_depthProg.addShaderFromSourceCode(QOpenGLShader::Fragment,R"(
#version 330 core
void main(){}
)");
        m_depthProg.link();
        m_dLightVPLoc=m_depthProg.uniformLocation("uLightVP");
        m_dModelLoc=m_depthProg.uniformLocation("uModel");
        QVector3D L(-0.45f,-1.0f,-0.35f); L.normalize();
        QMatrix4x4 lv; lv.lookAt(-L*180.0f,QVector3D(0,0,0),QVector3D(0,1,0));
        QMatrix4x4 lp; lp.ortho(-140,140,-100,100,1.0f,420.0f);
        m_lightVP=lp*lv;
        glGenTextures(1,&m_shadowTex); glBindTexture(GL_TEXTURE_2D,m_shadowTex);
        glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,kShadowSize,kShadowSize,0,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr);
        glBindTexture(GL_TEXTURE_2D,0);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);
        const float border[4]={1,1,1,1}; glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,border);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
        glGenFramebuffers(1,&m_shadowFbo); glBindFramebuffer(GL_FRAMEBUFFER,m_shadowFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,m_shadowTex,0);
        glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
        qDebug()<<"shadow fbo status"<<glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        m_prog.bind();
        m_lightVPLoc=m_prog.uniformLocation("uLightVP");
        m_shadowLoc=m_prog.uniformLocation("uShadow");
        m_shadowTexelLoc=m_prog.uniformLocation("uShadowTexel");
        m_prog.setUniformValue(m_lightVPLoc,m_lightVP);
        m_prog.setUniformValue(m_shadowLoc,0);
        m_prog.setUniformValue(m_shadowTexelLoc,1.0f/float(kShadowSize));
        buildPropBatch();
        buildSprites();
        glEnable(GL_DEPTH_TEST);
    }
    void resizeGL(int w,int h) override { m_aspect=float(w)/qMax(1,h); }
    void buildSprites() {
        m_spriteProg.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUV;
uniform mat4 uMVP; uniform mat4 uModel; out vec2 vUV;
void main(){ vec4 w=uModel*vec4(aPos,1.0); vUV=aUV; gl_Position=uMVP*w; })");
        m_spriteProg.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(#version 330 core
in vec2 vUV; uniform sampler2D uTex; uniform vec3 uTint; out vec4 FragColor;
void main(){ vec4 c=texture(uTex,vUV); if (c.a<0.35) discard; FragColor=vec4(c.rgb*uTint,1.0); })");
        m_spriteProg.link();
        const char *names[8]={"player_r_s.png","player_u_s.png","player_l_s.png","player_s.png",
                              "enemy_r_s.png","enemy_s.png","enemy_l_s.png","enemy_d_s.png"};
        for (int i=0;i<8;++i) {
            const QString path=asset(QString("sprites/")+QString::fromLatin1(names[i]));
            QImage img(path);
            if (img.isNull()) continue;
            m_tankAspect[i]=float(img.height())/float(qMax(1,img.width()));
            m_tankTex[i]=new QOpenGLTexture(img.mirrored());
            m_tankTex[i]->setMinificationFilter(QOpenGLTexture::Linear);
            m_tankTex[i]->setMagnificationFilter(QOpenGLTexture::Linear);
        }
        const float verts[]={ -0.5f,-0.5f,0, 0,0,  0.5f,-0.5f,0, 1,0,
                               0.5f, 0.5f,0, 1,1, -0.5f,-0.5f,0, 0,0,
                               0.5f, 0.5f,0, 1,1, -0.5f, 0.5f,0, 0,1 };
        m_spriteVao.create(); m_spriteVao.bind();
        m_spriteVbo.create(); m_spriteVbo.bind();
        m_spriteVbo.allocate(verts,sizeof(verts));
    }

    void buildPropBatch() {
        static const QVector3D cols[]={{0.16f,0.26f,0.12f},{0.42f,0.42f,0.40f},{0.52f,0.40f,0.28f},{0.24f,0.36f,0.16f},{0.20f,0.31f,0.15f},
                                       {0.56f,0.44f,0.32f},{0.47f,0.39f,0.29f},{0.34f,0.24f,0.14f},{0.45f,0.35f,0.20f},{0.40f,0.32f,0.22f}};
        m_batchData.clear();
        for (const auto &p : m_plants) {
            const Model &mdl=*m_props[p.model];
            if (mdl.cpu.empty()) continue;
            const QVector3D col=cols[p.model];
            QMatrix4x4 mm; mm.translate(p.pos); mm.rotate(p.rot,0,1,0); mm.scale(p.size*mdl.unitScale);
            QMatrix4x4 rm; rm.rotate(p.rot,0,1,0);
            for (size_t i=0;i+8<mdl.cpu.size();i+=9) {
                QVector3D v(mdl.cpu[i],mdl.cpu[i+1],mdl.cpu[i+2]);
                QVector3D n(mdl.cpu[i+3],mdl.cpu[i+4],mdl.cpu[i+5]);
                v=mm*v; n=(rm*QVector4D(n,0.0f)).toVector3D().normalized();
                m_batchData.push_back(v.x()); m_batchData.push_back(v.y()); m_batchData.push_back(v.z());
                m_batchData.push_back(n.x()); m_batchData.push_back(n.y()); m_batchData.push_back(n.z());
                m_batchData.push_back(col.x()); m_batchData.push_back(col.y()); m_batchData.push_back(col.z());
            }
        }
        m_batchCount=int(m_batchData.size()/9);
        if (m_batchCount>0) {
            m_batchVao.create(); m_batchVao.bind();
            m_batchVbo.create(); m_batchVbo.bind();
            m_batchVbo.allocate(m_batchData.data(), int(m_batchData.size()*sizeof(float)));
        }
    }
    void paintGL() override {
        glViewport(0,0,width(),height());
        glClearColor(0.70f,0.76f,0.80f,1.0f); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        if (!m_lineVao.isCreated()) { m_lineVao.create(); m_lineVbo.create(); }
        if (m_lineDirty) {
            m_lineVao.bind(); m_lineVbo.bind();
            m_lineVbo.allocate(m_lineData.data(), int(m_lineData.size()*sizeof(float)));
            m_lineDirty=false;
        }
        if (m_groundDirty && !m_groundData.empty()) {
            m_groundVbo.bind();
            glBufferSubData(GL_ARRAY_BUFFER, 0, m_groundData.size()*sizeof(float), m_groundData.data());
            m_groundDirty=false;
        }

        glBindFramebuffer(GL_FRAMEBUFFER,m_shadowFbo);
        glViewport(0,0,kShadowSize,kShadowSize);
        glClearDepth(1.0);
        glClear(GL_DEPTH_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
        glViewport(0,0,width(),height());

        m_prog.bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,m_shadowTex);
        m_prog.setUniformValue(m_camLoc,eye());
        const float halfH=m_zoom, halfW=m_zoom*m_aspect;
        QMatrix4x4 proj; proj.ortho(-halfW,halfW,-halfH,halfH,1.0f,2200.0f);
        QMatrix4x4 view; view.lookAt(eye(),m_target,QVector3D(0,1,0));
        m_lastProj=proj; m_lastView=view;
        QMatrix4x4 mvp=proj*view;
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_colorLoc,QVector3D(0.24f,0.34f,0.18f));
        m_prog.setUniformValue(m_mvpLoc,mvp);
        m_prog.setUniformValue(m_modelLoc,QMatrix4x4());
        m_skirtVao.bind(); m_skirtVbo.bind();
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
        glDrawArrays(GL_TRIANGLES,0,m_skirtCount);
        m_prog.setUniformValue(m_useColorLoc,1.0f);
        m_groundVao.bind(); m_groundVbo.bind(); m_groundIbo.bind();
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(6*sizeof(float)));
        glDrawElements(GL_TRIANGLES,m_groundCount,GL_UNSIGNED_INT,nullptr);

        m_prog.setUniformValue(m_useColorLoc,0.0f);
        auto drawModel=[&](Model &m,const QVector3D &pos,float rot,float size,const QVector3D &col){
            QMatrix4x4 model; model.translate(pos); model.rotate(rot,0,1,0); const float s=size*m.unitScale; model.scale(s);
            m_prog.setUniformValue(m_modelLoc,model); m_prog.setUniformValue(m_colorLoc,col);
            m.mesh.vao.bind(); m.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glEnableVertexAttribArray(2); glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(6*sizeof(float)));
            glDrawArrays(GL_TRIANGLES,0,m.mesh.count);
        };
        const QVector3D cols[]={{0.16f,0.26f,0.12f},{0.42f,0.42f,0.40f},{0.52f,0.40f,0.28f},{0.24f,0.36f,0.16f},{0.20f,0.31f,0.15f},
                                 {0.56f,0.44f,0.32f},{0.47f,0.39f,0.29f},{0.34f,0.24f,0.14f},{0.45f,0.35f,0.20f},{0.40f,0.32f,0.22f}};
        if (m_batchCount>0) {
            m_prog.setUniformValue(m_useColorLoc,1.0f);
            m_prog.setUniformValue(m_modelLoc,QMatrix4x4());
            m_batchVao.bind(); m_batchVbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glEnableVertexAttribArray(2); glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(6*sizeof(float)));
            glDrawArrays(GL_TRIANGLES,0,m_batchCount);
            m_prog.setUniformValue(m_useColorLoc,0.0f);
        }
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_colorLoc,QVector3D(0.40f,0.42f,0.40f));
        for (const auto &m : m_mounts) {
            m_prog.setUniformValue(m_colorLoc,QVector3D(0.40f,0.42f,0.40f)*fogFactorAt(m.pos.x(),m.pos.z()));
            QMatrix4x4 mm; mm.translate(m.pos); mm.rotate(m.rot,0,1,0); mm.scale(m.radius,m.height,m.radius);
            m_prog.setUniformValue(m_modelLoc,mm);
            m_mountain.mesh.vao.bind(); m_mountain.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glEnableVertexAttribArray(2); glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(6*sizeof(float)));
            glDrawArrays(GL_TRIANGLES,0,m_mountain.mesh.count);
        }
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_colorLoc,QVector3D(0.19f,0.27f,0.15f));
        for (const auto &h : m_hills) {
            QMatrix4x4 mm; mm.translate(h.pos); mm.scale(h.radius,h.height,h.radius);
            m_prog.setUniformValue(m_modelLoc,mm);
            m_hill.mesh.vao.bind(); m_hill.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glDisableVertexAttribArray(2);
            glDrawArrays(GL_TRIANGLES,0,m_hill.mesh.count);
        }
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_colorLoc,QVector3D(0.34f,0.33f,0.31f));
        auto drawMount=[&](Model &mdl,const Mount &m,const QVector3D &col){
            QMatrix4x4 mm; mm.translate(m.pos); mm.rotate(m.rot*57.29578f,0,1,0); mm.scale(m.radius*mdl.unitScale);
            m_prog.setUniformValue(m_modelLoc,mm); m_prog.setUniformValue(m_colorLoc,col);
            mdl.mesh.vao.bind(); mdl.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glDisableVertexAttribArray(2);
            glDrawArrays(GL_TRIANGLES,0,mdl.mesh.count);
        };
        for (const auto &m : m_bigMtnSpots) drawMount(m_bigMtn,m,QVector3D(0.36f,0.35f,0.33f)*fogFactorAt(m.pos.x(),m.pos.z()));
        for (const auto &m : m_smallMtnSpots) drawMount(m_smallMtn,m,QVector3D(0.34f,0.33f,0.31f)*fogFactorAt(m.pos.x(),m.pos.z()));

        for (const auto &b : m_boxes) {
            QMatrix4x4 mm; mm.translate(b.pos); mm.rotate(b.rot*57.29578f,0,1,0); mm.scale(b.size);
            m_prog.setUniformValue(m_modelLoc,mm);
            m_prog.setUniformValue(m_colorLoc,b.color*fogFactorAt(b.pos.x(),b.pos.z()));
            m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glDisableVertexAttribArray(2);
            glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
        }
        const float usize[4]={16.0f,14.5f,13.5f,15.0f};
        if (m_deployMode && !m_gridData.empty()) {
            if (!m_gridVao.isCreated()) { m_gridVao.create(); m_gridVbo.create(); }
            m_gridVao.bind(); m_gridVbo.bind();
            if (m_gridDirty) {
                m_gridVbo.allocate(m_gridData.data(), int(m_gridData.size()*sizeof(float)));
                glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
                glEnableVertexAttribArray(2); glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(6*sizeof(float)));
                m_gridDirty=false;
            }
            m_prog.setUniformValue(m_useColorLoc,1.0f);
            m_prog.setUniformValue(m_modelLoc,QMatrix4x4());
            glDrawArrays(GL_TRIANGLES,0,int(m_gridData.size()/9));
            m_prog.setUniformValue(m_useColorLoc,0.0f);
        }
        if (m_deployMode) {
            for (const auto &u : m_simUnits) {
                QMatrix4x4 base; base.translate(u.pos+QVector3D(0,0.6f,0)); base.scale(8.0f,0.8f,8.0f);
                m_prog.setUniformValue(m_useColorLoc,0.0f);
                m_prog.setUniformValue(m_colorLoc,QVector3D(1.0f,0.55f,0.15f));
                m_prog.setUniformValue(m_modelLoc,base);
                m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
                glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
                glDisableVertexAttribArray(2);
                glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
                QMatrix4x4 mm; mm.translate(u.pos+QVector3D(0,16.0f,0)); mm.scale(2.0f,26.0f,2.0f);
                m_prog.setUniformValue(m_useColorLoc,0.0f);
                m_prog.setUniformValue(m_colorLoc,QVector3D(1.0f,0.82f,0.25f));
                m_prog.setUniformValue(m_modelLoc,mm);
                m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
                glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
                glDisableVertexAttribArray(2);
                glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
            }
        }
        if (!m_selectedId.isEmpty()) {
            for (const auto &u : m_simUnits) {
                if (u.id!=m_selectedId) continue;
                const float y=terrainHeight(u.pos.x(),u.pos.z())+0.55f;
                const float cx=u.pos.x(), cz=u.pos.z(), r=7.5f, t=1.1f;
                const float quads[4][3]={{r*2,t,t},{t,r*2,t},{r*2,t,t},{t,r*2,t}};
                const float offs[4][3]={{-r,0,-r},{0,0,-r},{-r,0,r},{0,0,r}};
                for (int q=0;q<4;++q) {
                    QMatrix4x4 mm; mm.translate(QVector3D(cx+offs[q][0],y,cz+offs[q][2])); mm.scale(quads[q][0],quads[q][1],quads[q][2]);
                    m_prog.setUniformValue(m_useColorLoc,0.0f);
                    m_prog.setUniformValue(m_colorLoc,QVector3D(1.0f,0.86f,0.25f));
                    m_prog.setUniformValue(m_modelLoc,mm);
                    m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
                    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
                    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
                    glDisableVertexAttribArray(2);
                    glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
                }
            }
        }
        if (false && m_spriteProg.isLinked()) {
            m_spriteProg.bind();
            m_spriteProg.setUniformValue("uMVP",mvp);
            m_spriteProg.setUniformValue("uTint",QVector3D(1,1,1));
            m_spriteVao.bind(); m_spriteVbo.bind();
            m_spriteProg.enableAttributeArray(0); m_spriteProg.setAttributeBuffer(0,GL_FLOAT,0,3,5*sizeof(float));
            m_spriteProg.enableAttributeArray(1); m_spriteProg.setAttributeBuffer(1,GL_FLOAT,3*sizeof(float),2,5*sizeof(float));
            const QVector3D camDir=(m_target-eye()).normalized();
            const QVector3D right=QVector3D::crossProduct(camDir,QVector3D(0,1,0)).normalized();
            const QVector3D up2=QVector3D::crossProduct(right,camDir).normalized();
            m_prog.setUniformValue(m_useColorLoc,0.0f);
            m_prog.setUniformValue(m_colorLoc,QVector3D(0.04f,0.07f,0.04f));
            for (const auto &u : m_simUnits) {
                if (!unitVisible(u)) continue;
                QMatrix4x4 sm; sm.translate(u.pos+QVector3D(0,0.25f,0)); sm.scale(usize[u.model]*2.2f,0.1f,usize[u.model]*1.4f);
                m_prog.setUniformValue(m_modelLoc,sm);
                m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
                glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
                glDisableVertexAttribArray(2);
                glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
            }
            m_spriteProg.bind();
            m_spriteProg.setUniformValue("uMVP",mvp);
            m_spriteProg.setUniformValue("uTint",QVector3D(1,1,1));
            m_spriteVao.bind(); m_spriteVbo.bind();
            m_spriteProg.enableAttributeArray(0); m_spriteProg.setAttributeBuffer(0,GL_FLOAT,0,3,5*sizeof(float));
            m_spriteProg.enableAttributeArray(1); m_spriteProg.setAttributeBuffer(1,GL_FLOAT,3*sizeof(float),2,5*sizeof(float));
            for (const auto &u : m_simUnits) {
                if (!unitVisible(u)) continue;
                const int dir=int((u.heading+45.0f)/90.0f)%4;
                const int base=(u.side==Side::Red)?0:4;
                const int idx=base+dir;
                if (!m_tankTex[idx]) continue;
                const float w=usize[u.model]*3.0f, h=w*m_tankAspect[idx];
                QMatrix4x4 mm;
                mm.setColumn(0,QVector4D(right*w,0));
                mm.setColumn(1,QVector4D(up2*h,0));
                mm.setColumn(2,QVector4D(0,0,0,0));
                mm.setColumn(3,QVector4D(u.pos+up2*(h*0.5f)+QVector3D(0,0.8f,0),1));
                m_spriteProg.setUniformValue("uModel",mm);
                m_tankTex[idx]->bind(0);
                m_spriteProg.setUniformValue("uTex",0);
                glDrawArrays(GL_TRIANGLES,0,6);
            }
            m_prog.bind();
        }
        for (const auto &u : m_simUnits) {
            if (u.targetId.isEmpty() || !unitVisible(u)) continue;
            for (const auto &t : m_simUnits) {
                if (t.id!=u.targetId || !unitVisible(t)) continue;
                const QVector3D a=u.pos+QVector3D(0,7.5f,0), b=t.pos+QVector3D(0,6.0f,0);
                QVector3D d=b-a;
                const float len=d.length();
                if (len<0.5f) break;
                const QVector3D mid=(a+b)*0.5f;
                const float ang=std::atan2(d.z(),d.x())*180.0f/3.14159265f;
                QMatrix4x4 mm; mm.translate(mid); mm.rotate(ang,0,1,0); mm.translate(-len*0.5f,0,0); mm.scale(len,1.2f,1.2f);
                m_prog.setUniformValue(m_useColorLoc,0.0f);
                m_prog.setUniformValue(m_colorLoc,QVector3D(1.0f,0.82f,0.28f));
                m_prog.setUniformValue(m_modelLoc,mm);
                m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
                glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
                glDisableVertexAttribArray(2);
                glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
                QMatrix4x4 ig; ig.translate(b-QVector3D(2.2f,2.2f,2.2f)); ig.scale(4.4f,4.4f,4.4f);
                m_prog.setUniformValue(m_colorLoc,QVector3D(1.0f,0.55f,0.22f));
                m_prog.setUniformValue(m_modelLoc,ig);
                glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
                break;
            }
        }
        for (const auto &u : m_simUnits) if (unitVisible(u)) drawModel(*m_units[u.model],u.pos,u.heading+180.0f,usize[u.model],u.color);
        if (!m_shots.empty() || !m_booms.empty()) {
            auto drawFxBox=[&](const QVector3D &p,const QVector3D &size,const QVector3D &col){
                QMatrix4x4 mm; mm.translate(p-QVector3D(size.x()*0.5f,size.y()*0.5f,size.z()*0.5f)); mm.scale(size);
                m_prog.setUniformValue(m_useColorLoc,0.0f);
                m_prog.setUniformValue(m_colorLoc,col);
                m_prog.setUniformValue(m_modelLoc,mm);
                m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
                glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
                glDisableVertexAttribArray(2);
                glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
            };
            for (const auto &sh : m_shots) {
                const QVector3D p=sh.a+(sh.b-sh.a)*qBound(0.0f,sh.t,1.0f);
                QVector3D dir=sh.b-sh.a;
                if (dir.length()>0.01f) dir.normalize();
                for (int k=0;k<3;++k) {
                    const QVector3D q=p-dir*float(k)*1.6f;
                    const float fade=1.0f-0.28f*float(k);
                    drawFxBox(q,QVector3D(2.0f,2.0f,2.0f)*fade,QVector3D(1.0f,0.9f-0.12f*float(k),0.4f));
                }
                if (sh.t<0.22f) drawFxBox(sh.a,QVector3D(4.5f,4.5f,4.5f),QVector3D(1.0f,0.78f,0.28f));
                if (sh.t>0.72f) { const float k=(sh.t-0.72f)/0.28f; drawFxBox(sh.b,QVector3D(3.0f+6.0f*k,3.0f+6.0f*k,3.0f+6.0f*k),QVector3D(1.0f,0.92f,0.55f)); }
            }
            for (const auto &bm : m_booms) {
                const float k=qBound(0.0f,bm.t,1.0f);
                if (k<0.35f) drawFxBox(bm.p+QVector3D(0,3.0f,0),QVector3D(7.0f,7.0f,7.0f)*(1.0f-k*1.6f),QVector3D(1.0f,0.88f,0.45f));
                for (int i=0;i<10;++i) {
                    const float a=float(i)*2.39996f;
                    const float r=2.0f+26.0f*k*(0.55f+0.45f*std::sin(float(i)*1.7f));
                    const QVector3D off(std::cos(a)*r, 2.0f+14.0f*k*(0.5f+0.5f*std::sin(float(i)*2.3f)), std::sin(a)*r);
                    const QVector3D col(1.0f-0.5f*k,0.62f-0.38f*k,0.2f-0.12f*k);
                    const float sz=3.2f*(1.0f-0.65f*k);
                    drawFxBox(bm.p+off,QVector3D(sz,sz,sz),col);
                }
            }
        }
        if (!m_lineData.empty()) {
            m_prog.setUniformValue(m_useColorLoc,1.0f);
            m_prog.setUniformValue(m_modelLoc,QMatrix4x4());
            m_lineVao.bind(); m_lineVbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glEnableVertexAttribArray(2); glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(6*sizeof(float)));
            glDrawArrays(GL_LINES,0,int(m_lineData.size()/9));
            m_prog.setUniformValue(m_useColorLoc,0.0f);
        }
    }
    void mousePressEvent(QMouseEvent*e) override {
        m_last=e->pos();
        if (e->button()==Qt::LeftButton) {
            if (m_deployMode) {
                QVector3D g;
                if (screenToGround(e->pos(), g) && onGroundClick) onGroundClick(g);
                return;
            }
            QString id;
            if (pickUnit(e->pos(), id) && onPick) onPick(id);
        } else if (e->button()==Qt::RightButton) {
            QVector3D g;
            if (screenToGround(e->pos(), g)) {
                if (m_deployMode) { if (onGroundRightClick) onGroundRightClick(g); }
                else if (onGroundOrder) onGroundOrder(g);
            }
        }
    }
    bool screenToGround(const QPoint &p, QVector3D &out) const {
        const QMatrix4x4 inv=(m_lastProj*m_lastView).inverted();
        const float nx=2.0f*p.x()/qMax(1,width())-1.0f;
        const float ny=1.0f-2.0f*p.y()/qMax(1,height());
        const QVector4D a=inv*QVector4D(nx,ny,-1.0f,1.0f);
        const QVector4D b=inv*QVector4D(nx,ny, 1.0f,1.0f);
        if (qFuzzyIsNull(a.w()) || qFuzzyIsNull(b.w())) return false;
        const QVector3D pa=a.toVector3DAffine(), pb=b.toVector3DAffine();
        const QVector3D dir=pb-pa;
        if (qFuzzyIsNull(dir.y())) return false;
        const float t=-pa.y()/dir.y();
        out=pa+dir*t;
        return true;
    }
    bool pickUnit(const QPoint &p, QString &out) const {
        double best=1e9;
        for (const auto &u : m_simUnits) {
            const QVector4D clip=m_lastProj*m_lastView*QVector4D(u.pos+QVector3D(0,2.0f,0),1.0f);
            if (clip.w()<=0.0f) continue;
            const QVector3D ndc=clip.toVector3DAffine();
            const QPointF sp((ndc.x()*0.5+0.5)*width(), (1.0-(ndc.y()*0.5+0.5))*height());
            const double d=QLineF(sp,p).length();
            if (d<45.0 && d<best) { best=d; out=u.id; }
        }
        return best<1e8;
    }
    void mouseMoveEvent(QMouseEvent*e) override {
        if(!(e->buttons()&(Qt::LeftButton|Qt::MiddleButton|Qt::RightButton))) return;
        QPoint d=e->pos()-m_last; m_last=e->pos();
        const float scale=2.0f*m_zoom/qMax(1,height());
        const float yaw=qDegreesToRadians(45.0f);
        const float cy=cosf(yaw), sy=sinf(yaw);
        const QVector3D fwd(-cy,0,-sy), right(-sy,0,cy);
        m_target += right*(-float(d.x())*scale) + fwd*(-float(d.y())*scale);
        update();
    }
    void wheelEvent(QWheelEvent*e) override { m_zoom=qBound(55.0f,m_zoom-e->angleDelta().y()*0.05f,260.0f); update(); }
private:
    float fogRadiusAt(const SimUnit &u) const {
        return float(kFogRadius) + (terrainHeight(u.pos.x(),u.pos.z())>6.0f ? 35.0f : 0.0f);
    }
    float fogFactorAt(float wx, float wz) const {
        if (!m_fog) return 1.0f;
        for (const auto &f : m_simUnits) {
            if (f.side!=m_friendly) continue;
            const float r=fogRadiusAt(f);
            const float dx=wx-f.pos.x(), dz=wz-f.pos.z();
            if (dx*dx+dz*dz < r*r) return 1.0f;
        }
        const int gx=int((wx+300.0f)/2.0f), gz=int((wz+180.0f)/2.0f);
        if (gx>=0 && gz>=0 && gx<301 && gz<181) {
            const int idx=gz*301+gx;
            if (idx<int(m_explored.size()) && m_explored[idx]) return 0.55f;
        }
        return 0.16f;
    }

    bool unitVisible(const SimUnit &u) const {
        if (!m_fog || u.side==m_friendly) return true;
        for (const auto &f : m_simUnits) {
            if (f.side!=m_friendly) continue;
            const float r=fogRadiusAt(f);
            const float dx=u.pos.x()-f.pos.x(), dz=u.pos.z()-f.pos.z();
            if (dx*dx+dz*dz < r*r) return true;
        }
        return false;
    }
    void applyFog() {
        if (m_groundBase.empty()) return;
        for (size_t i=0;i<m_groundBase.size();++i) {
            bool vis=false;
            if (m_fog) {
                for (const auto &f : m_simUnits) {
                    if (f.side!=m_friendly) continue;
                    const float r=fogRadiusAt(f);
                    const float dx=m_groundPos[i].x()-f.pos.x(), dz=m_groundPos[i].z()-f.pos.z();
                    if (dx*dx+dz*dz < r*r) { vis=true; break; }
                }
            }
            if (vis) m_explored[i]=1;
            float factor=1.0f;
            if (m_fog) factor = vis ? 1.0f : (m_explored[i] ? 0.55f : 0.16f);
            float r=m_groundBase[i].x()*factor, g=m_groundBase[i].y()*factor, b=m_groundBase[i].z()*factor;
            if (m_deployMode && m_groundPos[i].x()<0.0f) {
                r=r*0.72f+0.34f*0.28f; g=g*0.72f+0.10f*0.28f; b=b*0.72f+0.08f*0.28f;
            }
            m_groundData[i*9+6]=r; m_groundData[i*9+7]=g; m_groundData[i*9+8]=b;
        }
        m_groundDirty = true;
    }
    QVector3D eye() const {
        const float yaw=qDegreesToRadians(45.0f), pitch=qDegreesToRadians(38.0f);
        const float cy=cosf(yaw), sy=sinf(yaw), cp=cosf(pitch), sp=sinf(pitch);
        return m_target + QVector3D(cp*cy,sp,cp*sy)*420.0f;
    }
    QOpenGLShaderProgram m_prog, m_skyProg, m_depthProg;
    GLuint m_shadowFbo=0, m_shadowTex=0; QMatrix4x4 m_lightVP;
    static const int kShadowSize=1024;
    int m_lightVPLoc=-1, m_shadowLoc=-1, m_shadowTexelLoc=-1;
    int m_dLightVPLoc=-1, m_dModelLoc=-1;
    QOpenGLVertexArrayObject m_groundVao, m_skyVao; QOpenGLBuffer m_groundVbo{QOpenGLBuffer::VertexBuffer}, m_groundIbo{QOpenGLBuffer::IndexBuffer}, m_skyVbo{QOpenGLBuffer::VertexBuffer};
    int m_groundCount=0;
    std::vector<std::unique_ptr<Model>> m_props, m_units;
    struct Mount { QVector3D pos; float rot; float radius; float height; };
    Model m_mountain, m_hill, m_ridge, m_ridgeLine, m_bigMtn, m_smallMtn, m_bridgeModel;
    QOpenGLVertexArrayObject m_lineVao; QOpenGLBuffer m_lineVbo{QOpenGLBuffer::VertexBuffer};
    std::vector<float> m_lineData; bool m_lineDirty=false;
    std::vector<Mount> m_mounts, m_hills, m_ridges, m_bigMtnSpots, m_smallMtnSpots, m_bridges;
    QOpenGLVertexArrayObject m_skirtVao; QOpenGLBuffer m_skirtVbo{QOpenGLBuffer::VertexBuffer}; int m_skirtCount=0;
    QOpenGLShaderProgram m_spriteProg;
    QOpenGLTexture *m_tankTex[8]={nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr};
    float m_tankAspect[8]={1,1,1,1,1,1,1,1};
    QOpenGLVertexArrayObject m_spriteVao; QOpenGLBuffer m_spriteVbo{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject m_batchVao; QOpenGLBuffer m_batchVbo{QOpenGLBuffer::VertexBuffer};
    int m_batchCount=0; std::vector<float> m_batchData;
    struct Box { QVector3D pos, size; float rot; QVector3D color; };
    Model m_box; std::vector<Box> m_boxes;
    std::vector<Plant> m_plants; QVector<QVector3D> m_plantPos;
    std::vector<SimUnit> m_simUnits;
    bool m_fog = false; bool m_deployMode = false; Side m_friendly = Side::Red;
    std::vector<float> m_groundData;
    std::vector<QVector3D> m_groundBase;
    std::vector<QVector3D> m_groundPos;
    std::vector<unsigned char> m_explored;
    bool m_groundDirty = false;
    static const int kFogRadius = 65;
    QVector3D m_target{0,0,0};
    float m_zoom=85.0f, m_aspect=16.0f/9.0f; QPoint m_last;
    QMatrix4x4 m_lastProj, m_lastView;
    int m_lightLoc=-1,m_colorLoc=-1,m_mvpLoc=-1,m_modelLoc=-1,m_useColorLoc=-1,m_camLoc=-1,m_fogLoc=-1;
};




BattleScene *createBattleScene() { return new GLW; }

void registerMapObstacles(Battlefield &field)
{
    QVector<Rect> obs;
    auto addRect=[&](double wx,double wz,double ww,double wh){
        obs.push_back(Rect{(wx-ww*0.5+250.0)*4.0,(wz-wh*0.5+150.0)*4.0,ww*4.0,wh*4.0});
    };
    for (const auto &h : villageHouses()) addRect(h.x,h.z,8.0,8.0);
    for (const auto &seg : kRanges) {
        const double dx=seg.x2-seg.x1, dz=seg.z2-seg.z1;
        const double len=std::sqrt(dx*dx+dz*dz);
        const int n=qMax(1,int(len/16.0));
        for (int i=0;i<=n;++i) {
            const double t=double(i)/n;
            addRect(seg.x1+dx*t, seg.z1+dz*t, 40.0, 40.0);
        }
    }
    field.setObstacles(obs);
}
