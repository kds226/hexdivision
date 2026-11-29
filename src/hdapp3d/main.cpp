
#include <QApplication>
#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLBuffer>
#include <QSurfaceFormat>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QTimer>
#include <QMatrix4x4>
#include <QVector3D>
#include <QFile>
#include <QTextStream>
#include <QDebug>
#include <vector>
#include <array>
#include <memory>
#include <cmath>
#include <QtMath>
#include <QElapsedTimer>
#include <QStringList>
#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCoreApplication>
#include <QStringList>

static QString asset(const QString &rel)
{
    const QString app=QCoreApplication::applicationDirPath();
    const QStringList cands={ app+"/assets/"+rel, app+"/../../src/hdapp3d/assets/"+rel, app+"/../../../src/hdapp3d/assets/"+rel,
                              QStringLiteral("E:/hexdivision/src/hdapp3d/assets/")+rel };
    for (const QString &c : cands) if (QFile::exists(c)) return c;
    return cands.last();
}


#include <QLineF>
#include <functional>
#include <QFontDatabase>
#include <QSvgRenderer>
#include <QPainter>
#include <QToolButton>
#include <QFrame>

#include "domain/battlefield.h"
#include "domain/snapshot.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"

struct SimUnit { QString id; QVector3D pos; float heading; int model; QVector3D color; Side side = Side::Red; QString targetId; };

struct Mesh { QOpenGLVertexArrayObject vao; QOpenGLBuffer vbo{QOpenGLBuffer::VertexBuffer}; int count=0; };
struct Model { Mesh mesh; float unitScale=1.0f; };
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
    QVector3D g(0.20f+0.05f*n,0.30f+0.06f*n,0.15f+0.03f*n);
    QVector3D t(0.26f,0.26f,0.25f);
    QVector3D c(town>0.5f?t:g);
    c=c*(1.0f-wrd)+QVector3D(0.33f,0.27f,0.18f)*wrd;
    const float shore=band(z-river,16.0f,12.0f);
    c=c*(1.0f-shore)+QVector3D(0.38f,0.34f,0.23f)*shore;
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

class GLW : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
public:
    explicit GLW(QWidget*p=nullptr):QOpenGLWidget(p){}
    void setUnits(const std::vector<SimUnit> &units) {
        m_simUnits = units;
        for (auto &u : m_simUnits) u.pos.setY(terrainHeight(u.pos.x(), u.pos.z()));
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
        applyFog();
    }
    void setFogEnabled(bool on) { m_fog = on; applyFog(); update(); }
    bool fogEnabled() const { return m_fog; }
    void setDeployMode(bool on) { m_deployMode = on; applyFog(); update(); }
    std::function<void(const QVector3D &)> onGroundClick;
    std::function<void(const QVector3D &)> onGroundRightClick;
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
  base *= 0.46 + 0.64*d;
  float sh=1.0;
  vec3 sp=vLightPos.xyz/max(vLightPos.w,0.0001)*0.5+0.5;
  if (sp.z<=1.0 && sp.x>0.0 && sp.x<1.0 && sp.y>0.0 && sp.y<1.0) {
    sh=0.0;
    for(int i=-1;i<=1;++i) for(int j=-1;j<=1;++j)
      sh += texture(uShadow, vec3(sp.xy+vec2(i,j)*uShadowTexel, sp.z-0.0012));
    sh/=9.0;
  }
  base *= 0.66 + 0.34*sh;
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
        const QString units[]={asset("/models/v_tank.obj"),asset("/models/v_apc.obj"),asset("/models/v_mlrs.obj"),asset("/models/v_radar.obj")};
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
        glEnable(GL_DEPTH_TEST);
    }
    void resizeGL(int w,int h) override { m_aspect=float(w)/qMax(1,h); }
    void paintGL() override {
        glViewport(0,0,width(),height());
        glClearColor(0.72f,0.77f,0.80f,1.0f); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glDisable(GL_DEPTH_TEST);
        m_skyProg.bind(); m_skyVao.bind(); m_skyVbo.bind();
        m_skyProg.enableAttributeArray(0); m_skyProg.setAttributeBuffer(0,GL_FLOAT,0,2,2*sizeof(float));
        glDrawArrays(GL_TRIANGLES,0,3);
        glEnable(GL_DEPTH_TEST);
        glClear(GL_DEPTH_BUFFER_BIT);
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

        // 深度 pass：从光源视角渲染
        glBindFramebuffer(GL_FRAMEBUFFER,m_shadowFbo);
        glViewport(0,0,kShadowSize,kShadowSize);
        glClear(GL_DEPTH_BUFFER_BIT);
        m_depthProg.bind();
        m_depthProg.setUniformValue(m_dLightVPLoc,m_lightVP);
        m_depthProg.setUniformValue(m_dModelLoc,QMatrix4x4());
        m_groundVao.bind(); m_groundVbo.bind(); m_groundIbo.bind();
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
        glDrawElements(GL_TRIANGLES,m_groundCount,GL_UNSIGNED_INT,nullptr);
        m_skirtVao.bind(); m_skirtVbo.bind();
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
        glDrawArrays(GL_TRIANGLES,0,m_skirtCount);
        for (const auto &h : m_hills) {
            QMatrix4x4 mm; mm.translate(h.pos); mm.scale(h.radius,h.height,h.radius);
            m_depthProg.setUniformValue(m_dModelLoc,mm);
            m_hill.mesh.vao.bind(); m_hill.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glDrawArrays(GL_TRIANGLES,0,m_hill.mesh.count);
        }
        for (const auto &b : m_boxes) {
            QMatrix4x4 mm; mm.translate(b.pos); mm.rotate(b.rot*57.29578f,0,1,0); mm.scale(b.size);
            m_depthProg.setUniformValue(m_dModelLoc,mm);
            m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
        }
        auto depthMount=[&](Model &mdl,const Mount &m){
            QMatrix4x4 mm; mm.translate(m.pos); mm.rotate(m.rot*57.29578f,0,1,0); mm.scale(m.radius*mdl.unitScale);
            m_depthProg.setUniformValue(m_dModelLoc,mm);
            mdl.mesh.vao.bind(); mdl.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glDrawArrays(GL_TRIANGLES,0,mdl.mesh.count);
        };
        for (const auto &m : m_bigMtnSpots) depthMount(m_bigMtn,m);
        for (const auto &m : m_smallMtnSpots) depthMount(m_smallMtn,m);

        auto depthModel=[&](Model &m,const QVector3D &pos,float rot,float size){
            QMatrix4x4 mm; mm.translate(pos); mm.rotate(rot,0,1,0); mm.scale(size*m.unitScale);
            m_depthProg.setUniformValue(m_dModelLoc,mm);
            m.mesh.vao.bind(); m.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glDrawArrays(GL_TRIANGLES,0,m.mesh.count);
        };
        for (const auto &p : m_plants) depthModel(*m_props[p.model],p.pos,p.rot,p.size);
        for (const auto &m : m_mounts) {
            QMatrix4x4 mm; mm.translate(m.pos); mm.rotate(m.rot,0,1,0); mm.scale(m.radius,m.height,m.radius);
            m_depthProg.setUniformValue(m_dModelLoc,mm);
            m_mountain.mesh.vao.bind(); m_mountain.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glDrawArrays(GL_TRIANGLES,0,m_mountain.mesh.count);
        }
        const float dusize[4]={10.0f,9.0f,8.5f,9.5f};
        for (const auto &u : m_simUnits) if (unitVisible(u)) depthModel(*m_units[u.model],u.pos,u.heading,dusize[u.model]);
        glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
        glViewport(0,0,width(),height());

        m_prog.bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,m_shadowTex);
        m_prog.setUniformValue(m_camLoc,eye());
        QMatrix4x4 proj; proj.perspective(45.0f,m_aspect,0.5f,4000.0f);
        QMatrix4x4 view; view.lookAt(eye(),QVector3D(0,0,0),QVector3D(0,1,0));
        m_lastProj=proj; m_lastView=view;
        QMatrix4x4 mvp=proj*view;
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_colorLoc,QVector3D(0.10f,0.14f,0.09f));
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
        for (const auto &p : m_plants) drawModel(*m_props[p.model],p.pos,p.rot,p.size,cols[p.model]);
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_useColorLoc,0.0f);
        m_prog.setUniformValue(m_colorLoc,QVector3D(0.40f,0.42f,0.40f));
        for (const auto &m : m_mounts) {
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
        for (const auto &m : m_bigMtnSpots) drawMount(m_bigMtn,m,QVector3D(0.36f,0.35f,0.33f));
        for (const auto &m : m_smallMtnSpots) drawMount(m_smallMtn,m,QVector3D(0.34f,0.33f,0.31f));

        for (const auto &b : m_boxes) {
            QMatrix4x4 mm; mm.translate(b.pos); mm.rotate(b.rot*57.29578f,0,1,0); mm.scale(b.size);
            m_prog.setUniformValue(m_modelLoc,mm);
            m_prog.setUniformValue(m_colorLoc,b.color);
            m_box.mesh.vao.bind(); m_box.mesh.vbo.bind();
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(3*sizeof(float)));
            glDisableVertexAttribArray(2);
            glDrawArrays(GL_TRIANGLES,0,m_box.mesh.count);
        }
        const float usize[4]={10.0f,9.0f,8.5f,9.5f};
        for (const auto &u : m_simUnits) if (unitVisible(u)) drawModel(*m_units[u.model],u.pos,u.heading,usize[u.model],u.color);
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
        } else if (e->button()==Qt::RightButton && m_deployMode) {
            QVector3D g;
            if (screenToGround(e->pos(), g) && onGroundRightClick) onGroundRightClick(g);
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
        m_yaw+=d.x()*0.4f; m_pitch=qBound(10.0f,m_pitch+d.y()*0.3f,85.0f); update();
    }
    void wheelEvent(QWheelEvent*e) override { m_dist=qBound(50.0f,m_dist-e->angleDelta().y()*0.05f,500.0f); update(); }
private:
    float fogRadiusAt(const SimUnit &u) const {
        return float(kFogRadius) + (terrainHeight(u.pos.x(),u.pos.z())>6.0f ? 35.0f : 0.0f);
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
        const float cy=cosf(qDegreesToRadians(m_yaw)),sy=sinf(qDegreesToRadians(m_yaw));
        const float cp=cosf(qDegreesToRadians(m_pitch)),sp=sinf(qDegreesToRadians(m_pitch));
        return QVector3D(m_dist*cp*cy,m_dist*sp,m_dist*cp*sy);
    }
    QOpenGLShaderProgram m_prog, m_skyProg, m_depthProg;
    GLuint m_shadowFbo=0, m_shadowTex=0; QMatrix4x4 m_lightVP;
    static const int kShadowSize=2048;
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
    float m_yaw=45,m_pitch=32,m_dist=300,m_aspect=16.0f/9.0f; QPoint m_last;
    QMatrix4x4 m_lastProj, m_lastView;
    int m_lightLoc=-1,m_colorLoc=-1,m_mvpLoc=-1,m_modelLoc=-1,m_useColorLoc=-1,m_camLoc=-1,m_fogLoc=-1;
};



class IconButton : public QAbstractButton {
public:
    IconButton(const QString &glyph, const QString &label, QWidget *parent=nullptr)
        : QAbstractButton(parent), m_glyph(glyph), m_label(label) {
        setCursor(Qt::PointingHandCursor);
        setFixedSize(96,50);
        setAttribute(Qt::WA_Hover, true);
    }
    void setLabel(const QString &label) { m_label=label; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
        QColor bg(0x11,0x1a,0x24), border(0x25,0x38,0x4a);
        if (isDown()) bg = QColor(0x0d,0x14,0x1b);
        else if (underMouse()) { bg = QColor(0x17,0x25,0x32); border = QColor(0x3c,0x5a,0x74); }
        p.setBrush(bg); p.setPen(QPen(border,1));
        p.drawRoundedRect(r,6,6);
        p.setPen(QColor(0xd9,0xb0,0x5c));
        QFont gf("ZCOOL QingKe HuangYou",14); gf.setBold(true); p.setFont(gf);
        p.drawText(QRectF(8,4,24,r.height()-8), Qt::AlignCenter, m_glyph);
        p.setPen(QColor(0xcc,0xd7,0xe3));
        QFont tf("ZCOOL QingKe HuangYou",11); tf.setBold(true); p.setFont(tf);
        p.drawText(QRectF(34,4,r.width()-38,r.height()-8), Qt::AlignVCenter|Qt::AlignLeft, m_label);
    }
private:
    QString m_glyph, m_label;
};

class StatChip : public QWidget {
public:
    StatChip(const QString &label, const QColor &color, QWidget *parent=nullptr)
        : QWidget(parent), m_label(label), m_color(color) { setFixedSize(130,52); }
    void setValue(const QString &value) { m_value=value; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
        p.setBrush(QColor(0x0f,0x17,0x20)); p.setPen(QPen(QColor(0x1e,0x2f,0x3f),1));
        p.drawRoundedRect(r,6,6);
        p.fillRect(QRectF(r.left()+1, r.top()+6, 3, r.height()-12), m_color);
        QFont lf("ZCOOL QingKe HuangYou",9); p.setFont(lf);
        p.setPen(QColor(0x7f,0x92,0xa5));
        p.drawText(QRectF(12,3,r.width()-16,18), Qt::AlignLeft|Qt::AlignVCenter, m_label);
        QFont vf("Rajdhani",17); vf.setBold(true); p.setFont(vf);
        p.setPen(QColor(0xe2,0xea,0xf2));
        p.drawText(QRectF(12,21,r.width()-16,20), Qt::AlignLeft|Qt::AlignVCenter, m_value);
    }
private:
    QString m_label, m_value, m_colorStr;
    QColor m_color;
};

class UnitCard : public QWidget {
public:
    explicit UnitCard(QWidget *parent=nullptr) : QWidget(parent) { setFixedHeight(226); }
    void setUnit(const UnitSnapshot &u) { m_has=true; m_u=u; update(); }
    void clear() { m_has=false; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
        p.setBrush(QColor(0x0f,0x17,0x20)); p.setPen(QPen(QColor(0x1e,0x2f,0x3f),1));
        p.drawRoundedRect(r,8,8);
        QFont tf("ZCOOL QingKe HuangYou",12); tf.setBold(true); p.setFont(tf);
        p.setPen(QColor(0xd9,0xb0,0x5c));
        p.drawText(QRectF(14,10,200,20), Qt::AlignLeft|Qt::AlignVCenter, QString::fromUtf8("单位信息"));
        if (!m_has) {
            p.setPen(QColor(0x6f,0x82,0x95));
            QFont f("Microsoft YaHei",9); p.setFont(f);
            p.drawText(QRectF(14,44,r.width()-28,30), Qt::AlignLeft, QString::fromUtf8("未选中单位"));
            return;
        }
        const QColor sideColor = (m_u.side==Side::Red) ? QColor(0xd0,0x4a,0x3a) : QColor(0x3f,0x78,0xd0);
        p.fillRect(QRectF(r.left()+8, 38, 3, r.height()-52), sideColor);
        QFont nf("ZCOOL QingKe HuangYou",13); nf.setBold(true); p.setFont(nf);
        p.setPen(QColor(0xe2,0xea,0xf2));
        p.drawText(QRectF(20,36,r.width()-30,18), Qt::AlignLeft|Qt::AlignVCenter, m_u.id);
        QFont sf("ZCOOL QingKe HuangYou",10); p.setFont(sf);
        p.setPen(QColor(0x9a,0xac,0xbf));
        p.drawText(QRectF(20,56,r.width()-30,16), Qt::AlignLeft, QString("%1 · %2/%3").arg(m_u.side==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方"), m_u.type, m_u.model));
        p.drawText(QRectF(20,76,r.width()-30,16), Qt::AlignLeft, QString::fromUtf8("位置 (%1, %2)   方向 %3°").arg(m_u.pos.x,0,'f',0).arg(m_u.pos.y,0,'f',0).arg(m_u.heading,0,'f',0));
        p.drawText(QRectF(20,96,r.width()-30,16), Qt::AlignLeft, QString::fromUtf8("目标 %1").arg(m_u.targetId.isEmpty()?QString::fromUtf8("无"):m_u.targetId));
        const int barX = 20, barW = int(r.width())-40;
        auto drawBar=[&](int y,const QString &label,double ratio,const QColor &c){
            p.setPen(QColor(0x7f,0x92,0xa5)); QFont f("ZCOOL QingKe HuangYou",9); p.setFont(f);
            p.drawText(QRectF(barX,y,barW,12), Qt::AlignLeft|Qt::AlignVCenter, label);
            const QRectF bg(barX,y+14,barW,7);
            p.setPen(Qt::NoPen); p.setBrush(QColor(0x1a,0x26,0x31)); p.drawRoundedRect(bg,3,3);
            QRectF fg=bg; fg.setWidth(bg.width()*qBound(0.0,ratio,1.0));
            p.setBrush(c); p.drawRoundedRect(fg,3,3);
        };
        drawBar(120, QString::fromUtf8("生命 %1/%2").arg(m_u.hp).arg(m_u.maxHp), m_u.maxHp>0?double(m_u.hp)/m_u.maxHp:0.0, sideColor);
        drawBar(158, QString::fromUtf8("弹药 %1/%2").arg(m_u.ammo).arg(m_u.maxAmmo), m_u.maxAmmo>0?double(m_u.ammo)/m_u.maxAmmo:0.0, QColor(0xd9,0xb0,0x5c));
    }
private:
    bool m_has=false;
    UnitSnapshot m_u;
};

class MiniMap : public QWidget {
public:
    explicit MiniMap(QWidget *parent=nullptr) : QWidget(parent) { setFixedHeight(170); }
    void setSnapshot(const Snapshot &s, const QString &selected) { m_snap=s; m_selected=selected; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
        p.setBrush(QColor(0x0b,0x12,0x18)); p.setPen(QPen(QColor(0x1e,0x2f,0x3f),1));
        p.drawRoundedRect(r,8,8);
        QFont f("ZCOOL QingKe HuangYou",10); f.setBold(true); p.setFont(f); p.setPen(QColor(0x8fa3b8));
        p.drawText(QRectF(12,8,140,16), Qt::AlignLeft|Qt::AlignVCenter, QString::fromUtf8("战场态势"));
        const QRectF field(r.left()+10, r.top()+28, r.width()-20, r.height()-38);
        p.setBrush(QColor(0x1c,0x28,0x1d)); p.setPen(QPen(QColor(0x2c,0x42,0x30),1));
        p.drawRect(field);
        p.setPen(QPen(QColor(0x3a,0x50,0x3a),1,Qt::DashLine));
        p.drawLine(QPointF(field.center().x(),field.top()), QPointF(field.center().x(),field.bottom()));
        for (const auto &u : m_snap.units) {
            const double x=field.left()+u.pos.x/2000.0*field.width();
            const double y=field.top()+u.pos.y/1200.0*field.height();
            const QColor c=(u.side==Side::Red)?QColor(0xe0,0x5a,0x4a):QColor(0x4a,0x8a,0xe8);
            p.setBrush(c); p.setPen(Qt::NoPen);
            const double rad=(u.id==m_selected)?4.5:2.6;
            p.drawEllipse(QPointF(x,y),rad,rad);
        }
    }
private:
    Snapshot m_snap;
    QString m_selected;
};

static IconButton *makeButton(QWidget *parent, const QString &symbol, const QString &text)
{
    return new IconButton(symbol, text, parent);
}

class MainWindow : public QWidget {
public:
    explicit MainWindow(QWidget *parent=nullptr) : QWidget(parent) {
        setWindowTitle("3D 战场");
        setStyleSheet(
            "QWidget{background:#0b1016;color:#c9d4e0;font-family:'ZCOOL QingKe HuangYou','Microsoft YaHei';font-size:14px;}"
            "QToolButton{background:transparent;border:1px solid transparent;border-radius:4px;padding:6px 12px;color:#cfdae6;}"
            "QToolButton:hover{background:#17222d;border-color:#2b3d4f;}"
            "QToolButton:pressed{background:#0f1720;}"
            "QLabel{background:transparent;}"
            "QPlainTextEdit{background:#080d12;border:1px solid #1d2b38;color:#8fa3b8;font-family:'Consolas';font-size:13px;}"
            "#logPanel{background:#0c1218;border:1px solid #1e2f3f;border-radius:8px;}"
            "QTextEdit{background:transparent;border:none;color:#93a6ba;font-family:'Consolas','ZCOOL QingKe HuangYou';font-size:13px;}"
            "#infoPanel{background:#0f1720;border:1px solid #1e2f3f;border-radius:6px;}"
            "#infoTitle{color:#e0a030;font-weight:bold;font-size:15px;letter-spacing:1px;}"
            "#status{color:#8fa3b8;font-size:14px;}"
            "QFrame{background:#1e2f3f;}");
        auto *top = new QHBoxLayout;
        m_btnPlay = makeButton(this,"▶","开始");
        m_btnStep = makeButton(this,"▷","单步");
        m_btnReset = makeButton(this,"↺","重置");
        m_btnFog = makeButton(this,QString::fromUtf8("◉"),QString::fromUtf8("己方视角"));
        top->addWidget(m_btnPlay); top->addWidget(m_btnStep); top->addWidget(m_btnReset);
        top->addSpacing(12); top->addWidget(m_btnFog);
        top->addStretch();
        m_chipStep = new StatChip(QString::fromUtf8("步数"), QColor(0x6f,0x8f,0xb0));
        m_chipRed = new StatChip(QString::fromUtf8("红方"), QColor(0xd0,0x4a,0x3a));
        m_chipBlue = new StatChip(QString::fromUtf8("蓝方"), QColor(0x3f,0x78,0xd0));
        top->addWidget(m_chipStep); top->addWidget(m_chipRed); top->addWidget(m_chipBlue);

        auto *deployRow = new QHBoxLayout;
        m_btnDeploy = makeButton(this, QString::fromUtf8("⚑"), QString::fromUtf8("部署"));
        deployRow->addWidget(m_btnDeploy);
        deployRow->addSpacing(12);
        struct TypeDef { const char *label; const char *type; const char *model; int cost; };
        static const TypeDef types[] = {
            {"坦克","tank","medium",160}, {"装甲","armor","ifv",120}, {"火炮","artillery","light",140},
            {"步兵","infantry","rifle",60}, {"反坦克","atgm","portable",100}
        };
        for (const auto &t : types) {
            auto *b = makeButton(this, QString::fromUtf8("▣"), QString::fromUtf8(t.label));
            b->setFixedWidth(96);
            const QString ty=QString::fromLatin1(t.type), mo=QString::fromLatin1(t.model);
            const int cost=t.cost;
            connect(b,&QAbstractButton::clicked,this,[this,ty,mo,cost]{ m_selType=ty; m_selModel=mo; m_selCost=cost; });
            m_typeBtns.push_back(b);
            deployRow->addWidget(b);
        }
        auto *btnClear = makeButton(this, QString::fromUtf8("✕"), QString::fromUtf8("清空"));
        btnClear->setFixedWidth(88);
        connect(btnClear,&QAbstractButton::clicked,this,[this]{ clearDeploy(); });
        deployRow->addWidget(btnClear);
        auto *btnExport = makeButton(this, QString::fromUtf8("⇩"), QString::fromUtf8("导出"));
        btnExport->setFixedWidth(88);
        connect(btnExport,&QAbstractButton::clicked,this,[this]{ exportDeploy(); });
        deployRow->addWidget(btnExport);
        deployRow->addStretch();
        m_budgetLabel = new QLabel(QString::fromUtf8("预算 1200"));
        m_budgetLabel->setObjectName("status");
        deployRow->addWidget(m_budgetLabel);

        m_gl = new GLW;
        auto *panel = new QWidget;
        panel->setObjectName("infoPanel");
        panel->setFixedWidth(320);
        auto *right = new QVBoxLayout(panel);
        right->setContentsMargins(12,12,12,12);
        right->setSpacing(10);
        m_card = new UnitCard;
        right->addWidget(m_card);
        auto *cmdGrid = new QGridLayout;
        cmdGrid->setSpacing(8);
        m_btnHold = new IconButton(QString::fromUtf8("■"), QString::fromUtf8("待命"));
        m_btnTurn = new IconButton(QString::fromUtf8("↻"), QString::fromUtf8("改向 90"));
        m_btnTarget = new IconButton(QString::fromUtf8("◎"), QString::fromUtf8("指定目标"));
        m_btnClear = new IconButton(QString::fromUtf8("✕"), QString::fromUtf8("取消覆盖"));
        for (auto *b : {m_btnHold,m_btnTurn,m_btnTarget,m_btnClear}) b->setFixedWidth(150);
        cmdGrid->addWidget(m_btnHold,0,0); cmdGrid->addWidget(m_btnTurn,0,1);
        cmdGrid->addWidget(m_btnTarget,1,0); cmdGrid->addWidget(m_btnClear,1,1);
        right->addLayout(cmdGrid);
        m_mini = new MiniMap;
        right->addWidget(m_mini);
        right->addStretch();
        auto *center = new QHBoxLayout;
        center->addWidget(m_gl,1);
        center->setSpacing(12);
        center->addWidget(panel);

        auto *logPanel = new QWidget;
        logPanel->setObjectName("logPanel");
        auto *logLay = new QVBoxLayout(logPanel);
        logLay->setContentsMargins(12,8,12,10);
        logLay->setSpacing(4);
        auto *logTitle = new QLabel(QString::fromUtf8("战报"));
        logTitle->setObjectName("infoTitle");
        logLay->addWidget(logTitle);
        m_log = new QTextEdit;
        m_log->setReadOnly(true);
        m_log->setFrameShape(QFrame::NoFrame);
        m_log->setMaximumHeight(96);
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(12,10,12,10);
        lay->setSpacing(10);
        lay->addLayout(top);
        lay->addLayout(deployRow);
        lay->addLayout(center,1);
        logLay->addWidget(m_log);
        lay->addWidget(logPanel);

        connect(m_btnPlay,&QAbstractButton::clicked,this,[this]{ if (m_deploy) startDeployRun(); else togglePlay(); });
        connect(m_btnDeploy,&QAbstractButton::clicked,this,[this]{ toggleDeploy(); });
        connect(m_btnStep,&QAbstractButton::clicked,this,[this]{ stepOnce(); });
        connect(m_btnReset,&QAbstractButton::clicked,this,[this]{ resetRun(); });
        connect(m_btnHold,&QAbstractButton::clicked,this,[this]{ sendCommand(CmdType::Hold); });
        connect(m_btnTurn,&QAbstractButton::clicked,this,[this]{ sendCommand(CmdType::SetHeading,90.0); });
        connect(m_btnTarget,&QAbstractButton::clicked,this,[this]{ sendCommand(CmdType::SetTarget); });
        connect(m_btnClear,&QAbstractButton::clicked,this,[this]{ sendCommand(CmdType::ClearOverride); });
        connect(m_btnFog,&QAbstractButton::clicked,this,[this]{
            const bool on=!m_gl->fogEnabled();
            m_gl->setFogEnabled(on);
            m_btnFog->setLabel(on?QString::fromUtf8("己方视角"):QString::fromUtf8("上帝视角"));
        });
        m_gl->onPick=[this](const QString &id){ m_selected=id; updateInfo(); };
        m_gl->onGroundClick=[this](const QVector3D &g){ onGroundClick(g); };
        m_gl->onGroundRightClick=[this](const QVector3D &g){ onGroundRightClick(g); };
        m_gl->setFogEnabled(true);
        m_btnFog->setLabel(QString::fromUtf8("己方视角"));

        m_timer=new QTimer(this);
        connect(m_timer,&QTimer::timeout,this,[this]{ stepOnce(); });
        loadScript(asset("/scripts/bigmap.json"));
    }
    void tick() { m_gl->update(); }
    QImage grabScene() { return m_gl->grabFramebuffer(); }
    void advance(int n) { for (int i=0;i<n;++i) stepOnce(); }
    void setGodView() { m_gl->setFogEnabled(false); if (m_btnFog) m_btnFog->setLabel(QString::fromUtf8("上帝视角")); }
    void demoDeploy() {
        m_deploy=true;
        m_gl->setDeployMode(true);
        m_gl->setFogEnabled(false);
        m_selType="tank"; m_selModel="medium"; m_selCost=160;
        onGroundClick(QVector3D(-120,0,-40));
        onGroundClick(QVector3D(-90,0,-10));
        onGroundClick(QVector3D(-60,0,30));
        if (m_btnDeploy) m_btnDeploy->setLabel(QString::fromUtf8("部署中"));
    }
private:
    void loadScript(const QString &path) {
        m_field=Battlefield(2000.0,1200.0);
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
            m_field.setObstacles(obs);
        }
        m_script=ScriptLoader::load(path,m_field);
        if (!m_script.ok) {
            m_log->setPlainText("脚本加载失败");
            for (const auto &e : m_script.errors) m_log->append(e.message.toHtmlEscaped());
            return;
        }
        m_runner.reset(new StepRunner(m_field,m_script));
        m_runner->setSeed(7);
        m_selected.clear();
        refresh();
    }
    void toggleDeploy() {
        m_deploy=!m_deploy;
        m_gl->setDeployMode(m_deploy);
        m_btnDeploy->setLabel(m_deploy?QString::fromUtf8("部署中"):QString::fromUtf8("部署"));
        if (m_deploy) {
            if (m_timer->isActive()) { m_timer->stop(); m_btnPlay->setText(QString::fromUtf8("▶  开始")); }
            m_gl->setFogEnabled(false);
            if (m_btnFog) m_btnFog->setLabel(QString::fromUtf8("上帝视角"));
            rebuildDeployView();
        } else {
            refresh();
        }
    }
    void rebuildDeployView() {
        std::vector<SimUnit> units;
        int i=0;
        for (const auto &d : m_deps) {
            int model=1;
            if (d.type=="tank") model=0;
            else if (d.type=="artillery"||d.type=="atgm") model=2;
            units.push_back({QString("D%1").arg(++i),
                QVector3D(float(d.x/4.0-250.0),0,float(d.y/4.0-150.0)),90.0f,model,
                QVector3D(0.62f,0.20f,0.16f),Side::Red,QString()});
        }
        m_gl->setUnits(units);
        m_gl->update();
        if (m_budgetLabel) m_budgetLabel->setText(QString::fromUtf8("预算 %1").arg(m_budgetLeft));
        if (m_chipStep) m_chipStep->setValue("0");
        if (m_chipRed) m_chipRed->setValue(QString("%1 / %2").arg(int(m_deps.size())).arg(1200-m_budgetLeft));
    }
    void onGroundClick(const QVector3D &g) {
        if (!m_deploy) return;
        const double bx=(g.x()+250.0)*4.0, by=(g.z()+150.0)*4.0;
        if (bx<40.0||bx>960.0||by<40.0||by>1160.0) return;
        if (m_field.blocked(Vec2{bx,by})) return;
        if (m_selCost>m_budgetLeft) return;
        double speed=2.0;
        if (m_selType=="armor") speed=3.0;
        else if (m_selType=="artillery") speed=1.6;
        else if (m_selType=="infantry") speed=1.4;
        else if (m_selType=="atgm") speed=2.2;
        m_deps.push_back({m_selType,m_selModel,bx,by,speed,m_selCost});
        m_budgetLeft-=m_selCost;
        rebuildDeployView();
    }
    void onGroundRightClick(const QVector3D &g) {
        if (!m_deploy) return;
        const double bx=(g.x()+250.0)*4.0, by=(g.z()+150.0)*4.0;
        int best=-1; double bestD=1e18;
        for (size_t i=0;i<m_deps.size();++i) {
            const double dx=m_deps[i].x-bx, dy=m_deps[i].y-by;
            const double d=dx*dx+dy*dy;
            if (d<bestD) { bestD=d; best=int(i); }
        }
        if (best<0 || bestD>60.0*60.0) return;
        m_budgetLeft+=m_deps[best].cost;
        m_deps.erase(m_deps.begin()+best);
        rebuildDeployView();
    }
    void clearDeploy() {
        m_deps.clear();
        m_budgetLeft=1200;
        rebuildDeployView();
    }
    void exportDeploy() {
        QJsonArray arr;
        for (const auto &d : m_deps) {
            QJsonObject o;
            o["side"]="red"; o["type"]=d.type; o["model"]=d.model;
            o["x"]=d.x; o["y"]=d.y; o["speed"]=d.speed; o["heading"]=90.0; o["spawnStep"]=0;
            arr.append(o);
        }
        QJsonObject root; root["budget"]=1200; root["units"]=arr;
        QFile f(asset("/scripts/deployed.json"));
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(root).toJson()); f.close(); }
        m_log->append(QString::fromUtf8("<span style='color:#e0a030'>已导出 %1 个单位</span>").arg(m_deps.size()));
    }
    void startDeployRun() {
        if (m_deps.empty()) return;
        LoadResult base=ScriptLoader::load(asset("/scripts/bigmap.json"),m_field);
        LoadResult script;
        script.ok=true; script.budget=1200;
        script.redCost=0; script.blueCost=base.blueCost;
        for (const auto &u : base.units) if (u.side==Side::Blue) script.units.push_back(u);
        for (const auto &d : m_deps) {
            ScriptUnit su;
            su.side=Side::Red; su.type=d.type; su.model=d.model;
            su.x=d.x; su.y=d.y; su.speed=d.speed; su.heading=90.0; su.spawnStep=0;
            script.units.push_back(su);
            script.redCost+=d.cost;
        }
        m_deploy=false;
        m_gl->setDeployMode(false);
        if (m_btnDeploy) m_btnDeploy->setLabel(QString::fromUtf8("部署"));
        m_runner.reset(new StepRunner(m_field,script));
        m_runner->setSeed(7);
        m_selected.clear();
        m_gl->setFogEnabled(true);
        refresh();
    }
    void refresh() {
        if (m_deploy) return;
        if (!m_runner) return;
        m_snap=m_runner->snapshot();
        std::vector<SimUnit> units;
        for (const auto &u : m_snap.units) {
            int model=1;
            if (u.type.contains("tank")) model=0;
            else if (u.type.contains("radar")) model=3;
            else if (u.type.contains("artillery")||u.type.contains("missile")||u.type.contains("atgm")||u.type.contains("antiair")) model=2;
            const QVector3D color=(u.side==Side::Red)?QVector3D(0.62f,0.20f,0.16f):QVector3D(0.18f,0.34f,0.62f);
            units.push_back({u.id,QVector3D(float(u.pos.x/4.0-250.0),0,float(u.pos.y/4.0-150.0)),float(u.heading),model,color,u.side,u.targetId});
        }
        m_gl->setUnits(units);
        m_gl->update();
        m_log->setHtml(QString("<div style='line-height:150%'>"
            "<span style='color:#e0a030;font-weight:bold'>第 %1 步</span>"
            "&nbsp;&nbsp;<span style='color:#e06a5a'>红 %2</span><span style='color:#7f92a5'> · 造价 %3</span>"
            "&nbsp;&nbsp;<span style='color:#5a8ae0'>蓝 %4</span><span style='color:#7f92a5'> · 造价 %5</span>"
            "&nbsp;&nbsp;<span style='color:#8fa3b8'>%6</span></div>")
            .arg(m_snap.stepNo).arg(m_snap.redAlive).arg(m_snap.redCost)
            .arg(m_snap.blueAlive).arg(m_snap.blueCost)
            .arg(m_runner->finished()?QString::fromUtf8("已结束"):QString::fromUtf8("进行中")));
        if (m_chipStep) m_chipStep->setValue(QString::number(m_snap.stepNo));
        if (m_chipRed) m_chipRed->setValue(QString("%1 / %2").arg(m_snap.redAlive).arg(m_snap.redCost));
        if (m_chipBlue) m_chipBlue->setValue(QString("%1 / %2").arg(m_snap.blueAlive).arg(m_snap.blueCost));
        updateInfo();
    }
    void updateInfo() {
        bool found=false;
        for (const auto &u : m_snap.units) {
            if (u.id!=m_selected) continue;
            m_card->setUnit(u);
            found=true;
        }
        if (!found) m_card->clear();
        if (m_mini) m_mini->setSnapshot(m_snap,m_selected);
    }
    void stepOnce() {
        if (!m_runner || m_runner->finished()) { m_timer->stop(); m_btnPlay->setText("开始"); return; }
        m_runner->step();
        refresh();
    }
    void togglePlay() {
        const bool running = m_timer->isActive();
        if (running) { m_timer->stop(); m_btnPlay->setText("▶  开始"); }
        else { m_timer->start(250); m_btnPlay->setText("‖  暂停"); }
    }
    void resetRun() {
        m_selected.clear();
        if (m_runner) m_runner->reset();
        refresh();
    }
    void sendCommand(CmdType type, double heading=0.0) {
        if (!m_runner || m_selected.isEmpty()) return;
        Side side=Side::Red;
        Vec2 selectPos;
        for (const auto &u : m_snap.units) if (u.id==m_selected) { side=u.side; selectPos=u.pos; }
        QString target;
        double best=1e18;
        if (type==CmdType::SetTarget) {
            for (const auto &u : m_snap.units) {
                if (u.side==side) continue;
                const double dx=u.pos.x-selectPos.x, dy=u.pos.y-selectPos.y;
                const double d=dx*dx+dy*dy;
                if (d<best) { best=d; target=u.id; }
            }
        }
        Command c;
        c.id=StepRunner::makeCommandId();
        c.side=side; c.unitId=m_selected; c.type=type; c.heading=heading; c.targetId=target;
        const CommandReceipt r=m_runner->submit(c);
        m_log->append(r.accepted
            ? QString("<span style='color:#e0a030'>指令 %1</span><span style='color:#8fa3b8'> 已受理，第 %2 步生效</span>").arg(c.id).arg(r.appliedStep)
            : QString("<span style='color:#e06a5a'>指令被拒：%1</span>").arg(r.reason));
    }
    GLW *m_gl=nullptr; QTextEdit *m_log=nullptr;
    UnitCard *m_card=nullptr; MiniMap *m_mini=nullptr;
    StatChip *m_chipStep=nullptr,*m_chipRed=nullptr,*m_chipBlue=nullptr;
    IconButton *m_btnPlay=nullptr,*m_btnStep=nullptr,*m_btnReset=nullptr,*m_btnHold=nullptr,*m_btnTurn=nullptr,*m_btnTarget=nullptr,*m_btnClear=nullptr,*m_btnFog=nullptr;
    QTimer *m_timer=nullptr;
    Battlefield m_field{2000.0,1200.0};
    LoadResult m_script;
    std::unique_ptr<StepRunner> m_runner;
    Snapshot m_snap;
    QString m_selected;
    struct Dep { QString type, model; double x, y, speed; int cost; };
    std::vector<Dep> m_deps;
    bool m_deploy=false;
    QString m_selType="tank", m_selModel="medium";
    int m_selCost=160, m_budgetLeft=1200;
    IconButton *m_btnDeploy=nullptr;
    QLabel *m_budgetLabel=nullptr;
    std::vector<IconButton*> m_typeBtns;
};

int main(int argc,char**argv){
    QSurfaceFormat fmt; fmt.setVersion(3,3); fmt.setProfile(QSurfaceFormat::CoreProfile); fmt.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(fmt);
    QApplication app(argc,argv);
    QFontDatabase::addApplicationFont(asset("/fonts/Rajdhani-SemiBold.ttf"));
    QFontDatabase::addApplicationFont(asset("/fonts/Rajdhani-Bold.ttf"));
    QFontDatabase::addApplicationFont(asset("/fonts/ZCOOLQingKeHuangYou-Regular.ttf"));

    QString shotPath, hudPath;
    const QStringList args = app.arguments();
    for (int i=0;i+1<args.size();++i) {
        if (args[i]=="--shot") shotPath=args[i+1];
        if (args[i]=="--hud") hudPath=args[i+1];
    }

    MainWindow w; w.resize(1160,760); w.show();
    QTimer t; QObject::connect(&t,&QTimer::timeout,[&]{ w.tick(); }); t.start(16);
    for (int i=1;i<args.size();++i) {
        if (args[i]=="--deploydemo") w.demoDeploy();
        if (args[i]=="--steps" && i+1<args.size()) w.advance(args[i+1].toInt());
        if (args[i]=="--god") w.setGodView();
    }
    if (!hudPath.isEmpty()) {
        QTimer::singleShot(3000,[&]{ w.grab().save(hudPath); app.quit(); });
    } else if (!shotPath.isEmpty()) {
        QTimer::singleShot(3000,[&]{ w.grabScene().save(shotPath); app.quit(); });
    } else {
        QTimer::singleShot(600000,&app,&QApplication::quit);
    }
    return app.exec();
}
