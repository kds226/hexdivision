#pragma once
#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QFrame>
#include <QFile>
#include <QTimer>
#include <QLabel>
#include <QTextEdit>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <memory>
#include <vector>
#include "domain/battlefield.h"
#include "domain/snapshot.h"
#include "domain/command.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"
#include "view/scene.h"
#include "ui/widgets.h"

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

