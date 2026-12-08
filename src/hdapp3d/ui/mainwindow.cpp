#include "ui/mainwindow.h"
#include "view/terrain.h"
#include "core/assets.h"
#include <QPropertyAnimation>
#include <QLabel>
#include <QInputDialog>
#include <QMessageBox>
#include <QCoreApplication>
#include "net/client.h"
#include "net/server.h"
#include "infra/recordstore.h"

MainWindow::MainWindow(QWidget *parent) : QWidget(parent) {
        setWindowTitle("3D 战场");
        setStyleSheet(
            "QWidget{background:#0b0f0c;color:#d8e6d2;font-family:'Microsoft YaHei','Rajdhani';font-size:13px;}"
            "QToolButton{background:#0f1712;border:1px solid #2a4032;border-radius:3px;padding:5px 9px;color:#cfe3d4;}"
            "QToolButton:hover{background:#162218;border-color:#4a6a4e;color:#7cffb2;}"
            "QToolButton:pressed{background:#0b120d;border-color:#7cffb2;}"
            "QLabel{background:transparent;}"
            "#brand{color:#7cffb2;font-family:'Rajdhani';font-size:20px;font-weight:bold;letter-spacing:2px;}"
            "#subbrand{color:#7e8f7c;font-size:11px;}"
            "#leftPanel{background:#0d1510;border:1px solid #2a4032;border-radius:3px;}"
            "#infoPanel{background:#0d1510;border:1px solid #2a4032;border-radius:3px;}"
            "#logPanel{background:#0a100c;border:1px solid #24382a;border-radius:3px;}"
            "#infoTitle{color:#7cffb2;font-weight:bold;font-size:14px;letter-spacing:1px;}"
            "#status{color:#7e8f7c;font-size:12px;}"
            "QTextEdit{background:transparent;border:none;color:#9fb59f;font-family:'Consolas','Microsoft YaHei';font-size:12px;}"
            "QFrame{background:#24382a;}"
            "QScrollBar:vertical{background:#0a100c;width:8px;margin:0;} QScrollBar::handle:vertical{background:#2a4032;min-height:20px;border-radius:4px;}"
            "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}");        auto *top = new QHBoxLayout;
        auto *titleBox = new QWidget;
        auto *titleLay = new QVBoxLayout(titleBox);
        titleLay->setContentsMargins(0,0,0,0); titleLay->setSpacing(0);
        auto *brand = new QLabel(QString::fromUtf8("TACTICAL COMMAND"));
        brand->setObjectName("brand");
        auto *subBrand = new QLabel(QString::fromUtf8("战术推演指挥系统  ·  PHASE 02 部署"));
        subBrand->setObjectName("subbrand");
        titleLay->addWidget(brand); titleLay->addWidget(subBrand);
        top->addWidget(titleBox); top->addSpacing(18);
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

        auto *deployRow = new QVBoxLayout;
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
            connect(b,&QAbstractButton::clicked,this,[this,ty,mo,cost]{
                m_selType=ty; m_selModel=mo; m_selCost=cost;
                refreshTypeButtons();
                if (m_deploy && m_gl) m_gl->setDeployPreview(unitModelIndex(ty,mo));
            });
            m_typeBtns.push_back(b);
            deployRow->addWidget(b);
        }
        auto *btnClear = makeButton(this, QString::fromUtf8("✕"), QString::fromUtf8("清空"));
        btnClear->setFixedWidth(88);
        connect(btnClear,&QAbstractButton::clicked,this,[this]{ clearDeploy(); });
        deployRow->addWidget(btnClear);
        auto *btnAuto = makeButton(this, QString::fromUtf8("★"), QString::fromUtf8("示例"));
        btnAuto->setFixedWidth(88);
        connect(btnAuto,&QAbstractButton::clicked,this,[this]{ autoDeploy(); });
        deployRow->addWidget(btnAuto);
        auto *btnExport = makeButton(this, QString::fromUtf8("⇩"), QString::fromUtf8("导出"));
        btnExport->setFixedWidth(88);
        connect(btnExport,&QAbstractButton::clicked,this,[this]{ exportDeploy(); });
        deployRow->addWidget(btnExport);
        deployRow->addStretch();
        auto *bHost=makeButton(this, QString::fromUtf8("⇧"), QString::fromUtf8("开房"));
        bHost->setFixedWidth(84);
        connect(bHost,&QAbstractButton::clicked,this,[this]{ hostGame(); });
        deployRow->addWidget(bHost);
        auto *bJoin=makeButton(this, QString::fromUtf8("⇩"), QString::fromUtf8("加入"));
        bJoin->setFixedWidth(84);
        connect(bJoin,&QAbstractButton::clicked,this,[this]{ joinGame(); });
        deployRow->addWidget(bJoin);
        auto *bReplay=makeButton(this, QString::fromUtf8("⟲"), QString::fromUtf8("回放"));
        bReplay->setFixedWidth(84);
        connect(bReplay,&QAbstractButton::clicked,this,[this]{ replayLast(); });
        deployRow->addWidget(bReplay);
        auto *bOff=makeButton(this, QString::fromUtf8("✕"), QString::fromUtf8("断开"));
        bOff->setFixedWidth(84);
        connect(bOff,&QAbstractButton::clicked,this,[this]{ disconnectNet(); });
        deployRow->addWidget(bOff);
        m_budgetLabel = new QLabel(QString::fromUtf8("预算 1200"));
        m_budgetLabel->setObjectName("status");
        deployRow->addWidget(m_budgetLabel);

        m_btnPlay->setIconFile(asset("ui/icons/play.png"));
        m_btnStep->setIconFile(asset("ui/icons/forward.png"));
        m_btnReset->setIconFile(asset("ui/icons/reset.png"));
        m_btnFog->setIconFile(asset("ui/icons/vision.png"));
        m_btnDeploy->setIconFile(asset("ui/icons/formation.png"));
        for (std::size_t i = 0; i < m_typeBtns.size(); ++i) {
            m_typeBtns[i]->setIconFile(asset(QString("ui/units/unit_%1.png").arg(int(i) + 1, 2, 10, QChar('0'))));
        }

        auto *leftPanel = new QWidget;
        leftPanel->setObjectName("leftPanel");
        leftPanel->setFixedWidth(198);
        auto *leftLay = new QVBoxLayout(leftPanel);
        leftLay->setContentsMargins(10,10,10,10);
        leftLay->setSpacing(7);
        auto *dTitle = new QLabel(QString::fromUtf8("DEPLOYMENT"));
        dTitle->setObjectName("infoTitle");
        auto *dSub = new QLabel(QString::fromUtf8("部署 / 编成"));
        dSub->setObjectName("status");
        leftLay->addWidget(dTitle); leftLay->addWidget(dSub);
        leftLay->addSpacing(4);
        leftLay->addLayout(deployRow);
        leftLay->addStretch();

        m_gl = createBattleScene();
        m_deployHint = new QLabel(m_gl->widget());
        m_deployHint->setStyleSheet("color:#ffd27a;background:rgba(10,16,22,215);padding:8px 12px;border:1px solid #3c5a74;font:13px 'ZCOOL QingKe HuangYou';");
        m_deployHint->move(16,16);
        m_deployHint->hide();
        m_scan = new ScanlineOverlay(m_gl->widget());
        m_scan->setGeometry(m_gl->widget()->rect());
        m_scan->show();
        m_deployHint->raise();
        m_gl->widget()->installEventFilter(this);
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
        m_btnHold->setIconFile(asset("ui/icons/stop.png"));
        m_btnTurn->setIconFile(asset("ui/icons/forward.png"));
        m_btnTarget->setIconFile(asset("ui/icons/attack.png"));
        m_btnClear->setIconFile(asset("ui/icons/stop.png"));
        cmdGrid->addWidget(m_btnHold,0,0); cmdGrid->addWidget(m_btnTurn,0,1);
        cmdGrid->addWidget(m_btnTarget,1,0); cmdGrid->addWidget(m_btnClear,1,1);
        right->addLayout(cmdGrid);
        m_mini = new MiniMap;
        right->addWidget(m_mini);
        auto *mission = new QLabel(QString::fromUtf8("任务：夺取 E4 渡口\n阶段：PHASE 02 部署\n无线电：正常"));
        mission->setObjectName("status");
        mission->setWordWrap(true);
        right->addWidget(mission);
        right->addStretch();
        auto *center = new QHBoxLayout;
        center->addWidget(leftPanel);
        center->addWidget(m_gl->widget(),1);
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
        m_log->setMinimumHeight(84);
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(12,10,12,10);
        lay->setSpacing(10);
        lay->addLayout(top);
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
        m_gl->setOnPick([this](const QString &id){
            m_selected=id;
            m_selection=QStringList{id};
            m_gl->setSelection(m_selection);
            updateInfo();
        });
        m_gl->setOnGroundClick([this](const QVector3D &g){ onGroundClick(g); });
        m_gl->setOnGroundRightClick([this](const QVector3D &g){ onGroundRightClick(g); });
        m_gl->setOnGroundOrder([this](const QVector3D &g){ onGroundOrder(g); });
        m_gl->setOnBoxSelect([this](const QStringList &ids){ onBoxSelect(ids); });
        m_gl->setOnTogglePlay([this]{ togglePlay(); });
        m_gl->setViewSide(Side::Red);
        m_gl->setCameraZoom(95.0f);
        m_gl->widget()->setFocusPolicy(Qt::StrongFocus);
        if (m_mini) m_mini->setOnFocus([this](double dx,double dy){ focusCameraAt(dx,dy); });
        m_gl->setFogEnabled(true);
        m_btnFog->setLabel(QString::fromUtf8("己方视角"));

        m_timer=new QTimer(this);
        connect(m_timer,&QTimer::timeout,this,[this]{ stepOnce(); });
        loadScript(asset("scripts/bigmap.json"));
        m_store=new RecordStore(QCoreApplication::applicationDirPath()+"/hddivision.db");
    }

void MainWindow::tick() { m_gl->requestUpdate(); }

QImage MainWindow::grabScene() { return m_gl->grab(); }

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (m_gl && m_scan && watched == m_gl->widget()
        && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        m_scan->setGeometry(m_gl->widget()->rect());
        m_scan->raise();
        if (m_deployHint) { m_deployHint->raise(); }
    }
    return QWidget::eventFilter(watched, event);
}

void MainWindow::advance(int n) { for (int i=0;i<n;++i) stepOnce(); }

void MainWindow::combatDemo() {
    auto spawnFx=[this]{
        std::vector<SimUnit> live;
        for (const auto &u : m_snap.units) {
            SimUnit su;
            su.id=u.id;
            su.pos=QVector3D(float(u.pos.x/4.0-250.0),0,float(u.pos.y/4.0-150.0));
            su.heading=float(u.heading);
            su.side=u.side;
            live.push_back(su);
        }
        for (const auto &r : live) {
            if (r.side!=Side::Red) continue;
            for (const auto &b : live) {
                if (b.side==Side::Blue) { m_gl->addShot(r.pos+QVector3D(0,3,0), b.pos+QVector3D(0,3,0)); break; }
            }
        }
        static int n=0;
        if (++n%2==0 && !live.empty()) m_gl->addExplosion(live[live.size()/2].pos+QVector3D(0,2,0));
    };
    spawnFx();
    auto *t=new QTimer(this);
    connect(t,&QTimer::timeout,this,spawnFx);
    t->start(200);
}

void MainWindow::setGodView() { m_gl->setFogEnabled(false); if (m_btnFog) m_btnFog->setLabel(QString::fromUtf8("上帝视角")); }

void MainWindow::demoDeploy() {
        m_deploy=true;
        m_gl->setDeployMode(true);
        m_gl->setFogEnabled(false);
        if (m_deployHint) m_deployHint->show();
        m_gl->widget()->setCursor(Qt::CrossCursor);
        m_selType="tank"; m_selModel="medium"; m_selCost=160;
        refreshTypeButtons();
        refreshDeployCells();
        rebuildDeployView();
        onGroundClick(QVector3D(-120,0,-40));
        onGroundClick(QVector3D(-90,0,-10));
        onGroundClick(QVector3D(-60,0,30));
        if (m_btnDeploy) m_btnDeploy->setLabel(QString::fromUtf8("部署中"));
    }

static void sanitizeSpawns(QVector<ScriptUnit> &units, Battlefield &field) {
    for (ScriptUnit &u : units) {
        const auto freeAt = [&](double x, double y) {
            if (x < 40.0 || x > 1960.0 || y < 40.0 || y > 1160.0) return false;
            if (terrain::isWater(terrain::worldX(x), terrain::worldZ(y))) return false;
            if (field.blocked(Vec2{x, y})) return false;
            return true;
        };
        if (freeAt(u.x, u.y)) continue;
        bool placed = false;
        for (double r = 40.0; r <= 320.0 && !placed; r += 40.0) {
            for (int k = 0; k < 12 && !placed; ++k) {
                const double a = 6.2831853 * double(k) / 12.0;
                const double nx = u.x + std::cos(a) * r;
                const double ny = u.y + std::sin(a) * r;
                if (freeAt(nx, ny)) { u.x = nx; u.y = ny; placed = true; }
            }
        }
    }
}

void MainWindow::loadScript(const QString &path) {
        m_field=Battlefield(2000.0,1200.0);
        registerMapObstacles(m_field);
        m_script=ScriptLoader::load(path,m_field);
        if (!m_script.ok) {
            m_log->setPlainText("脚本加载失败");
            for (const auto &e : m_script.errors) m_log->append(e.message.toHtmlEscaped());
            return;
        }
        sanitizeSpawns(m_script.units, m_field);
        m_runner.reset(new StepRunner(m_field,m_script));
        m_runner->setSeed(7);
        m_selected.clear();
        refresh();
    }

void MainWindow::hostAt(int port) {
    if (m_server != nullptr) return;
    m_server=new GameServer(this);
    if (!m_server->listen(quint16(port))) { netNote(QString::fromUtf8("监听端口失败")); delete m_server; m_server=nullptr; return; }
    connect(m_server,&GameServer::commandReceived,this,[this](const Command &c){
        if (!m_runner) return;
        const CommandReceipt r=m_runner->submit(c);
        m_server->broadcastReceipt(r);
    });
    netNote(QString::fromUtf8("已开房，监听端口 %1").arg(m_server->serverPort()));
}

void MainWindow::joinAt(const QString &addr) {
    if (m_client != nullptr) return;
    const QStringList parts=addr.split(QLatin1Char(':'));
    if (parts.size()!=2) { netNote(QString::fromUtf8("地址格式应为 主机:端口")); return; }
    m_client=new GameClient(this);
    connect(m_client,&GameClient::accepted,this,[this]{
        netNote(QString::fromUtf8("已接入主机，本端指挥%1").arg(m_client->side()==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方")));
    });
    connect(m_client,&GameClient::rejected,this,[this](const QString &r){ netNote(QString::fromUtf8("主机拒绝接入：%1").arg(r)); });
    connect(m_client,&GameClient::snapshotReceived,this,&MainWindow::applyRemoteSnapshot);
    connect(m_client,&GameClient::errorOccurred,this,[this](const QString &e){ netNote(QString::fromUtf8("联机错误：%1").arg(e)); });
    m_client->connectTo(parts.at(0),quint16(parts.at(1).toUShort()),Side::Blue);
}

void MainWindow::play() {
    if (m_timer) m_timer->start(250);
    if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("‖  暂停"));
}

void MainWindow::hostGame() {
    if (m_client != nullptr) { netNote(QString::fromUtf8("客户端模式下不能开房")); return; }
    bool ok=false;
    const int port=QInputDialog::getInt(this,QString::fromUtf8("作为主机开房"),QString::fromUtf8("监听端口"),45454,1024,65535,1,&ok);
    if (!ok) return;
    if (m_server==nullptr) m_server=new GameServer(this);
    if (!m_server->listen(quint16(port))) { netNote(QString::fromUtf8("监听端口失败")); return; }
    netNote(QString::fromUtf8("已开房，监听端口 %1").arg(m_server->serverPort()));
}

void MainWindow::joinGame() {
    if (m_server != nullptr) { netNote(QString::fromUtf8("主机模式下不能加入")); return; }
    bool ok=false;
    const QString addr=QInputDialog::getText(this,QString::fromUtf8("作为客户端加入"),QString::fromUtf8("主机地址与端口"),QLineEdit::Normal,QStringLiteral("127.0.0.1:45454"),&ok);
    if (!ok || addr.isEmpty()) return;
    const QStringList parts=addr.split(QLatin1Char(':'));
    if (parts.size()!=2) { netNote(QString::fromUtf8("地址格式应为 主机:端口")); return; }
    if (m_client==nullptr) m_client=new GameClient(this);
    connect(m_client,&GameClient::accepted,this,[this]{
        netNote(QString::fromUtf8("已接入主机，本端指挥%1").arg(m_client->side()==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方")));
    });
    connect(m_client,&GameClient::rejected,this,[this](const QString &r){ netNote(QString::fromUtf8("主机拒绝接入：%1").arg(r)); });
    connect(m_client,&GameClient::snapshotReceived,this,&MainWindow::applyRemoteSnapshot);
    connect(m_client,&GameClient::errorOccurred,this,[this](const QString &e){ netNote(QString::fromUtf8("联机错误：%1").arg(e)); });
    connect(m_client,&GameClient::disconnected,this,[this]{ netNote(QString::fromUtf8("与主机断开")); });
    m_client->connectTo(parts.at(0),quint16(parts.at(1).toUShort()),Side::Blue);
    netNote(QString::fromUtf8("正在连接 %1 …").arg(addr));
}

void MainWindow::disconnectNet() {
    if (m_server) { m_server->close(); m_server->deleteLater(); m_server=nullptr; }
    if (m_client) { m_client->disconnectFromHost(); m_client->deleteLater(); m_client=nullptr; }
    if (m_replayTimer) { m_replayTimer->stop(); m_replayTimer->deleteLater(); m_replayTimer=nullptr; }
    m_externalSnapshot=false;
    netNote(QString::fromUtf8("已断开联机"));
}

void MainWindow::netNote(const QString &message) {
    m_eventLog << QString::fromUtf8("联机：")+message;
    while (m_eventLog.size() > 8) m_eventLog.removeFirst();
    refresh();
}

void MainWindow::applyRemoteSnapshot(const Snapshot &snap) {
    m_viewSnap=snap; m_externalSnapshot=true;
    refresh();
}

void MainWindow::replayLast() {
    RecordStore store(QCoreApplication::applicationDirPath()+"/hddivision.db");
    const QVector<RunInfo> runs=store.listRuns();
    if (runs.isEmpty()) { netNote(QString::fromUtf8("没有可回放的记录")); return; }
    RunInfo chosen;
    for (const auto &r : runs) {
        m_replay=store.loadRun(r.id);
        if (!m_replay.isEmpty()) { chosen=r; break; }
    }
    if (m_replay.isEmpty()) { netNote(QString::fromUtf8("记录为空")); return; }
    m_replayPos=0; m_externalSnapshot=true; m_viewSnap=m_replay.first(); refresh();
    if (m_replayTimer==nullptr) {
        m_replayTimer=new QTimer(this);
        connect(m_replayTimer,&QTimer::timeout,this,[this]{
            if (m_replayPos>=m_replay.size()) { m_replayTimer->stop(); return; }
            m_viewSnap=m_replay[m_replayPos++]; refresh();
        });
    }
    m_replayTimer->start(250);
    netNote(QString::fromUtf8("回放第 %1 局，共 %2 步").arg(chosen.id).arg(m_replay.size()));
}

void MainWindow::refreshTypeButtons() {
    const QStringList names={QString::fromUtf8("坦克"),QString::fromUtf8("装甲"),QString::fromUtf8("火炮"),QString::fromUtf8("步兵"),QString::fromUtf8("反坦克")};
    const QStringList types={"tank","armor","artillery","infantry","atgm"};
    for (int i=0;i<int(m_typeBtns.size()) && i<types.size();++i) {
        const bool sel = types[i]==m_selType;
        m_typeBtns[i]->setLabel(QString(sel?QString::fromUtf8("● "):QString())+names[i]);
    }
}

void MainWindow::refreshDeployCells() {
    std::vector<QVector3D> cells;
    for (int gx=0; gx<50; ++gx) {
        const double bx=gx*40.0+20.0;
        if (bx>900.0) break;
        for (int gz=0; gz<30; ++gz) {
            const double by=gz*40.0+20.0;
            if (by>700.0) continue;
            if (m_field.blocked(Vec2{bx,by})) continue;
            cells.push_back(QVector3D(float(bx/4.0-250.0),0,float(by/4.0-150.0)));
        }
    }
    m_gl->setDeployCells(cells);
}

void MainWindow::autoDeploy() {
    struct P { const char *type; const char *model; int cost; double speed; };
    static const P ps[] = {
        {"tank","medium",160,2.0}, {"tank","medium",160,2.0},
        {"armor","ifv",120,3.0}, {"artillery","light",140,1.6},
        {"infantry","rifle",60,1.4}, {"atgm","portable",100,2.2}
    };
    std::vector<QVector3D> cells;
    for (int gx=0; gx<50; ++gx) {
        const double bx=gx*40.0+20.0;
        if (bx>900.0) break;
        for (int gz=0; gz<30; ++gz) {
            const double by=gz*40.0+20.0;
            if (by>700.0) continue;
            if (m_field.blocked(Vec2{bx,by})) continue;
            cells.push_back(QVector3D(float(bx/4.0-250.0),0,float(by/4.0-150.0)));
        }
    }
    m_deps.clear();
    m_budgetLeft=1200;
    const int want=qMin(int(sizeof(ps)/sizeof(ps[0])), int(cells.size()));
    for (int i=0; i<want; ++i) {
        const auto &p=ps[i];
        if (p.cost>m_budgetLeft) continue;
        const QVector3D c=cells[(size_t(i)*cells.size()/size_t(want))%cells.size()];
        const double bx=double(c.x()+250.0)*4.0, by=double(c.z()+150.0)*4.0;
        m_deps.push_back({QString::fromLatin1(p.type),QString::fromLatin1(p.model),bx,by,p.speed,p.cost});
        m_budgetLeft-=p.cost;
    }
    rebuildDeployView();
    m_log->append(QString::fromUtf8("<span style='color:#e0a030'>已示例部署 %1 个单位，点「开始」开战</span>").arg(m_deps.size()));
}

void MainWindow::toggleDeploy() {
        m_deploy=!m_deploy;
        m_gl->setDeployMode(m_deploy);
        m_btnDeploy->setLabel(m_deploy?QString::fromUtf8("部署中"):QString::fromUtf8("部署"));
        if (m_deploy) {
            if (m_timer->isActive()) { m_timer->stop(); m_btnPlay->setText(QString::fromUtf8("▶  开始")); }
            m_gl->setFogEnabled(false);
            if (m_btnFog) m_btnFog->setLabel(QString::fromUtf8("上帝视角"));
            m_gl->widget()->setCursor(Qt::CrossCursor);
            if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("⚔  开战"));
            if (m_deployHint) m_deployHint->show();
            refreshTypeButtons();
            refreshDeployCells();
            m_gl->setDeployPreview(unitModelIndex(m_selType,m_selModel));
            rebuildDeployView();
        } else {
            m_gl->setDeployPreview(-1);
            refresh();
        }
    }

void MainWindow::rebuildDeployView() {
        std::vector<SimUnit> units;
        int i=0;
        for (const auto &d : m_deps) {
            SimUnit su;
            su.id=QString("D%1").arg(++i);
            su.pos=QVector3D(float(d.x/4.0-250.0),0,float(d.y/4.0-150.0));
            su.heading=45.0f;
            su.model=unitModelIndex(d.type,d.model);
            su.color=QVector3D(0.62f,0.20f,0.16f);
            su.side=Side::Red;
            su.hp=100; su.maxHp=100; su.ammo=8; su.maxAmmo=8;
            su.type=d.type; su.modelName=d.model;
            units.push_back(su);
        }
        m_gl->setUnits(units);
        m_gl->setSelection(m_selection);
        m_gl->requestUpdate();
        if (m_budgetLabel) m_budgetLabel->setText(QString::fromUtf8("预算 %1").arg(m_budgetLeft));
        if (m_chipStep) m_chipStep->setValue("0");
        if (m_chipRed) m_chipRed->setValue(QString("%1 / %2").arg(int(m_deps.size())).arg(1200-m_budgetLeft));
        if (m_deployHint) {
            const QStringList names={QString::fromUtf8("坦克"),QString::fromUtf8("装甲"),QString::fromUtf8("火炮"),QString::fromUtf8("步兵"),QString::fromUtf8("反坦克")};
            const QStringList types={"tank","armor","artillery","infantry","atgm"};
            const int idx=qMax(0,types.indexOf(m_selType));
            m_deployHint->setText(QString::fromUtf8("部署模式　当前兵种：%1（%2）　剩余预算 %3\n点击红方左上部署区放置，右键删除，放好后点「开始」开战")
                .arg(names.value(idx)).arg(m_selCost).arg(m_budgetLeft));
            m_deployHint->adjustSize();
        }
    }

void MainWindow::onGroundClick(const QVector3D &g) {
        if (!m_deploy) return;
        double bx=(g.x()+250.0)*4.0, by=(g.z()+150.0)*4.0;
        bx=std::floor(bx/40.0)*40.0+20.0;
        by=std::floor(by/40.0)*40.0+20.0;
        if (bx<20.0||bx>980.0||by<20.0||by>1180.0) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>只能放在红方左半场</span>"));
            return;
        }
        if (m_field.blocked(Vec2{bx,by})) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>该位置有障碍，放不下</span>"));
            return;
        }
        if (m_selCost>m_budgetLeft) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>预算不足</span>"));
            return;
        }
        double speed=2.0;
        if (m_selType=="armor") speed=3.0;
        else if (m_selType=="artillery") speed=1.6;
        else if (m_selType=="infantry") speed=1.4;
        else if (m_selType=="atgm") speed=2.2;
        m_deps.push_back({m_selType,m_selModel,bx,by,speed,m_selCost});
        m_budgetLeft-=m_selCost;
        rebuildDeployView();
    }

void MainWindow::moveTest() {
    selectFirstUnit();
    if (m_selected.isEmpty()) return;
    Command c;
    c.id=StepRunner::makeCommandId();
    c.side=Side::Red; c.unitId=m_selected;
    c.type=CmdType::MoveTo; c.pointX=400.0; c.pointY=600.0;
    if (m_runner) m_runner->submit(c);
}

void MainWindow::onGroundOrder(const QVector3D &world) {
    if (m_deploy) return;
    if (m_selected.isEmpty()) { netNote(QString::fromUtf8("先选中一个单位再右键点地面")); return; }
    double ux=0, uy=0; bool found=false;
    for (const auto &u : m_snap.units) if (u.id==m_selected) { ux=u.pos.x; uy=u.pos.y; found=true; }
    if (!found) return;
    const double bx=(world.x()+250.0)*4.0, by=(world.z()+150.0)*4.0;
    const double dx=bx-ux, dy=by-uy;
    if (dx*dx+dy*dy < 1.0) return;
    Command c;
    c.id=StepRunner::makeCommandId();
    c.side=Side::Red; c.unitId=m_selected;
    c.type=CmdType::MoveTo; c.pointX=bx; c.pointY=by;
    if (m_client && m_client->isAccepted()) {
        m_client->sendCommand(c);
        m_log->append(QString::fromUtf8("<span style='color:#e0a030'>移动指令已发往主机</span>"));
        return;
    }
    const CommandReceipt r=m_runner->submit(c);
    m_log->append(r.accepted
        ? QString::fromUtf8("<span style='color:#e0a030'>已下达移动指令</span><span style='color:#8fa3b8'> 目标 (%1, %2)</span>").arg(bx,0,'f',0).arg(by,0,'f',0)
        : QString::fromUtf8("<span style='color:#e06a5a'>移动指令被拒：%1</span>").arg(r.reason));
}

void MainWindow::selectFirstUnit() {
    m_selected.clear();
    for (const auto &u : m_snap.units) if (u.side==Side::Red) { m_selected=u.id; break; }
    m_selection=m_selected.isEmpty()?QStringList():QStringList{m_selected};
    if (m_gl) m_gl->setSelection(m_selection);
    updateInfo();
}

void MainWindow::onBoxSelect(const QStringList &ids) {
    m_selection=ids;
    m_selected=ids.isEmpty()?QString():ids.first();
    if (m_gl) m_gl->setSelection(m_selection);
    if (ids.isEmpty()) {
        netNote(QString::fromUtf8("框选结果为空"));
    } else {
        netNote(QString::fromUtf8("已选中 %1 个单位").arg(ids.size()));
    }
    updateInfo();
}

void MainWindow::focusCameraAt(double domainX, double domainY) {
    if (!m_gl) return;
    m_gl->focusAt(QVector3D(float(domainX*0.3-300.0),0.0f,float(domainY*0.3-180.0)));
}

void MainWindow::onGroundRightClick(const QVector3D &g) {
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

void MainWindow::clearDeploy() {
        m_deps.clear();
        m_budgetLeft=1200;
        rebuildDeployView();
    }

void MainWindow::exportDeploy() {
        QJsonArray arr;
        for (const auto &d : m_deps) {
            QJsonObject o;
            o["side"]="red"; o["type"]=d.type; o["model"]=d.model;
            o["x"]=d.x; o["y"]=d.y; o["speed"]=d.speed; o["heading"]=45.0; o["spawnStep"]=0;
            arr.append(o);
        }
        QJsonObject root; root["budget"]=1200; root["units"]=arr;
        QFile f(asset("scripts/deployed.json"));
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(root).toJson()); f.close(); }
        m_log->append(QString::fromUtf8("<span style='color:#e0a030'>已导出 %1 个单位</span>").arg(m_deps.size()));
    }

void MainWindow::startDeployRun() {
        if (m_deps.empty()) return;
        LoadResult base=ScriptLoader::load(asset("scripts/bigmap.json"),m_field);
        LoadResult script;
        script.ok=true; script.budget=1200;
        script.redCost=0; script.blueCost=base.blueCost;
        for (const auto &u : base.units) if (u.side==Side::Blue) script.units.push_back(u);
        for (const auto &d : m_deps) {
            ScriptUnit su;
            su.side=Side::Red; su.type=d.type; su.model=d.model;
            su.x=d.x; su.y=d.y; su.speed=d.speed; su.heading=45.0; su.spawnStep=0;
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
        if (m_deployHint) m_deployHint->hide();
        m_gl->widget()->unsetCursor();
        if (m_timer) m_timer->start(250);
        if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("‖  暂停"));
        netNote(QString::fromUtf8("战斗开始：红方 %1 个单位").arg(m_deps.size()));
    }

void MainWindow::refresh() {
        if (m_deploy) return;
        if (!m_externalSnapshot && !m_runner) return;
        m_snap = m_externalSnapshot ? m_viewSnap : m_runner->snapshot();
        std::vector<SimUnit> units;
        for (const auto &u : m_snap.units) {
            SimUnit su;
            su.id=u.id;
            su.pos=QVector3D(float(u.pos.x/4.0-250.0),0,float(u.pos.y/4.0-150.0));
            su.heading=float(u.heading);
            su.model=unitModelIndex(u.type,u.model);
            su.color=(u.side==Side::Red)?QVector3D(0.62f,0.20f,0.16f):QVector3D(0.18f,0.34f,0.62f);
            su.side=u.side;
            su.targetId=u.targetId;
            su.hp=u.hp; su.maxHp=u.maxHp;
            su.ammo=u.ammo; su.maxAmmo=u.maxAmmo;
            su.type=u.type; su.modelName=u.model;
            units.push_back(su);
        }
        m_gl->setUnits(units);
        m_gl->setSelection(m_selection);
        m_gl->requestUpdate();
        QStringList fresh;
        QSet<QString> nowIds;
        QHash<QString,QVector3D> nowPos;
        for (const auto &u : m_snap.units) {
            nowIds.insert(u.id);
            const QVector3D wp(float(u.pos.x/4.0-250.0), 5.0f, float(u.pos.y/4.0-150.0));
            nowPos.insert(u.id, wp);
            auto it = m_lastHp.find(u.id);
            if (it != m_lastHp.end() && u.hp < it.value()) {
                const int dmg = it.value()-u.hp;
                fresh << QString::fromUtf8("%1 损失 %2 HP（余 %3/%4）")
                              .arg(u.id).arg(dmg).arg(u.hp).arg(u.maxHp);
                const QPoint sp = m_gl->projectToScreen(wp);
                if (sp.x()>=0 && m_gl->widget()) {
                    auto *lab = new QLabel(QString("-%1").arg(dmg), m_gl->widget());
                    lab->setStyleSheet("color:#ffd27a;font:bold 15px 'Rajdhani';background:transparent;");
                    lab->adjustSize();
                    lab->move(sp.x()-12, sp.y()-18);
                    lab->show();
                    auto *anim = new QPropertyAnimation(lab,"pos",lab);
                    anim->setDuration(750);
                    anim->setStartValue(lab->pos());
                    anim->setEndValue(lab->pos()-QPoint(0,46));
                    connect(anim,&QPropertyAnimation::finished,lab,&QLabel::deleteLater);
                    anim->start(QAbstractAnimation::DeleteWhenStopped);
                }
            }
            m_lastHp[u.id] = u.hp;
        }
        for (const auto &oldId : m_lastIds)
            if (!nowIds.contains(oldId)) {
                fresh << QString::fromUtf8("%1 被击毁").arg(oldId);
                if (m_lastPos.contains(oldId)) m_gl->addExplosion(m_lastPos.value(oldId));
            }
        m_lastIds = nowIds;
        m_lastPos = nowPos;
        for (const auto &e : fresh) {
            m_eventLog << e;
            while (m_eventLog.size() > 8) m_eventLog.removeFirst();
        }
        QString html = QString("<div style='line-height:150%'>"
            "<span style='color:#e0a030;font-weight:bold'>第 %1 步</span>"
            "&nbsp;&nbsp;<span style='color:#e06a5a'>红 %2</span><span style='color:#7f92a5'> · 造价 %3</span>"
            "&nbsp;&nbsp;<span style='color:#5a8ae0'>蓝 %4</span><span style='color:#7f92a5'> · 造价 %5</span>"
            "&nbsp;&nbsp;<span style='color:#8fa3b8'>%6</span>"
            "&nbsp;&nbsp;<span style='color:#8fa3b8'>单位 %7</span>")
            .arg(m_snap.stepNo).arg(m_snap.redAlive).arg(m_snap.redCost)
            .arg(m_snap.blueAlive).arg(m_snap.blueCost)
            .arg((m_externalSnapshot?m_viewSnap.finished:m_runner->finished())?QString::fromUtf8("已结束"):QString::fromUtf8("进行中"))
            .arg(m_snap.units.size());
        for (const auto &e : m_eventLog)
            html += QString("<br><span style='color:#e06a5a'>交战</span> <span style='color:#c8d2dd'>%1</span>").arg(e.toHtmlEscaped());
        html += "</div>";
        m_log->setHtml(html);
        if (m_chipStep) m_chipStep->setValue(QString::number(m_snap.stepNo));
        if (m_chipRed) m_chipRed->setValue(QString("%1 / %2").arg(m_snap.redAlive).arg(m_snap.redCost));
        if (m_chipBlue) m_chipBlue->setValue(QString("%1 / %2").arg(m_snap.blueAlive).arg(m_snap.blueCost));
        updateInfo();
    }

void MainWindow::updateInfo() {
        bool found=false;
        for (const auto &u : m_snap.units) {
            if (u.id!=m_selected) continue;
            m_card->setUnit(u);
            found=true;
        }
        if (!found) m_card->clear();
        if (m_mini) {
            m_mini->setSnapshot(m_snap,m_selected);
            if (m_gl) m_mini->setCamera(m_gl->cameraCenter(),m_gl->cameraHalfHeight(),m_gl->cameraYawDegrees());
        }
    }

void MainWindow::stepOnce() {
        if (!m_runner || m_runner->finished()) { m_timer->stop(); m_btnPlay->setText("开始"); return; }
        m_runner->step();
        refresh();
        if (m_store && !m_externalSnapshot) {
            if (m_runId<0) m_runId=m_store->beginRun(6,6);
            m_store->appendSnapshot(m_runId,m_snap);
        }
        if (m_server) m_server->broadcastSnapshot(m_snap);
    }

void MainWindow::togglePlay() {
        const bool running = m_timer->isActive();
        if (running) { m_timer->stop(); m_btnPlay->setText("▶  开始"); }
        else { m_timer->start(250); m_btnPlay->setText("‖  暂停"); }
    }

void MainWindow::resetRun() {
        m_selected.clear();
        m_selection.clear();
        if (m_runner) m_runner->reset();
        refresh();
    }

void MainWindow::sendCommand(CmdType type, double heading) {
        if (m_runner==nullptr || m_selected.isEmpty()) return;
        if (m_externalSnapshot) return;
        QStringList ids=m_selection;
        if (ids.isEmpty()) ids=QStringList{m_selected};
        ids.removeAll(QString());
        if (ids.isEmpty()) return;
        int accepted=0, rejected=0;
        QString firstReason;
        for (const QString &unitId : ids) {
            Side side=Side::Red;
            Vec2 selectPos;
            bool found=false;
            for (const auto &u : m_snap.units) if (u.id==unitId) { side=u.side; selectPos=u.pos; found=true; }
            if (!found) continue;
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
            c.side=side; c.unitId=unitId; c.type=type; c.heading=heading; c.targetId=target;
            if (m_client && m_client->isAccepted()) {
                m_client->sendCommand(c);
                accepted++;
                continue;
            }
            const CommandReceipt r=m_runner->submit(c);
            if (r.accepted) accepted++; else { rejected++; if (firstReason.isEmpty()) firstReason=r.reason; }
        }
        if (m_client && m_client->isAccepted()) {
            netNote(QString::fromUtf8("指令已发往主机（%1 个单位）").arg(accepted));
            return;
        }
        if (rejected==0)
            netNote(QString::fromUtf8("指令已受理（%1 个单位）").arg(accepted));
        else
            netNote(QString::fromUtf8("指令部分被拒：%1 个成功，%2 个失败（%3）").arg(accepted).arg(rejected).arg(firstReason));
    }
