#include "ui/mainwindow.h"
#include "ui/sideselect.h"
#include <QPainter>
#include "view/terrain.h"
#include "core/assets.h"
#include <QPropertyAnimation>
#include <QGraphicsOpacityEffect>
#include <QParallelAnimationGroup>
#include <QLabel>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QMenu>
#include <QTimer>
#include <QFile>
#include <QDir>
#include <QDateTime>
#include <QScreen>
#include <QGuiApplication>
#include <QNetworkInterface>
#include <QAction>
#include <QCursor>
#include <QCoreApplication>
#include <QTextStream>
#include <algorithm>
#include "net/client.h"
#include "net/server.h"
#include "net/discovery.h"
#include "ui/netlobby.h"
#include "ui/resultpanel.h"
#include "infra/recordstore.h"
#include "domain/weapon.h"
#include "nav/navgrid.h"

// 透明遮罩：画在 GL 视口上方，用于世界坐标标签。
class LabelOverlay : public QWidget {
public:
    explicit LabelOverlay(QWidget *parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TranslucentBackground);
        setAutoFillBackground(false);
    }
    std::function<void(QPainter &)> onPaint;
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (onPaint) { onPaint(p); }
    }
};

namespace {
// 方形战场：2000 × 2000 个领域坐标，红方在左上角、蓝方在右下角，
// 三处矿场落在两角连线的中垂线上，双方到任一矿场的路程相等。
constexpr int kGridCount = 50;          // 每边 50 个网格，与 terrain::kCells 一致
constexpr double kGridStep = 40.0;      // 每格 40 个领域单位
constexpr double kMapMin = 20.0;        // 网格中心的最小坐标
constexpr double kMapMax = 1980.0;      // 网格中心的最大坐标
constexpr double kHalfLine = 1000.0;    // 中线，增援投放仍按半场判定
constexpr double kCornerZone = 600.0;   // 角落部署区边长

// 领域 2000×2000 ↔ 世界 600×600：世界坐标 = 领域 * 0.3 - 300。
// 全程序只保留这一处换算，避免「鼠标指的格子、亮起来的格子、落下去的格子」三套坐标系。
constexpr double kWorldPerDomain = 600.0 / 2000.0;

QVector3D domainToWorld(double x, double y) {
    return QVector3D(float(x * kWorldPerDomain - 300.0), 0.0f,
                     float(y * kWorldPerDomain - 300.0));
}

Vec2 worldToDomain(const QVector3D &w) {
    return Vec2{(double(w.x()) + 300.0) / kWorldPerDomain,
                (double(w.z()) + 300.0) / kWorldPerDomain};
}

// 把 A* 折线加工成贴地、圆滑的展示路径：先加密，再做两轮 Chaikin 圆角，最后按地形高度抬起。
std::vector<QVector3D> terrainHuggingPath(const std::vector<QVector3D> &pts)
{
    if (pts.size() < 2) return pts;
    std::vector<QVector3D> dense;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const QVector3D a = pts[i], b = pts[i + 1];
        const float dx = b.x() - a.x(), dz = b.z() - a.z();
        const float len = std::sqrt(dx * dx + dz * dz);
        const int n = qMax(1, int(std::ceil(len / 10.0f)));
        for (int k = 0; k < n; ++k) {
            const float t = float(k) / float(n);
            dense.push_back(QVector3D(a.x() + dx * t, 0.0f, a.z() + dz * t));
        }
    }
    dense.push_back(pts.back());
    for (int iter = 0; iter < 2; ++iter) {
        std::vector<QVector3D> out;
        out.reserve(dense.size() * 2);
        out.push_back(dense.front());
        for (size_t i = 0; i + 1 < dense.size(); ++i) {
            const QVector3D &a = dense[i], &b = dense[i + 1];
            out.push_back(a * 0.75f + b * 0.25f);
            out.push_back(a * 0.25f + b * 0.75f);
        }
        out.push_back(dense.back());
        dense.swap(out);
    }
    for (QVector3D &p : dense) {
        p.setY(terrain::ground(p.x(), p.z()).y() + 0.55f);
    }
    return dense;
}

// 角落部署区：红方左上 (0,0) 一角，蓝方右下 (2000,2000) 一角
bool inDeployCorner(Side side, double x, double y) {
    if (x < kMapMin || x > kMapMax || y < kMapMin || y > kMapMax) {
        return false;
    }
    if (side == Side::Red) {
        return x <= kCornerZone && y <= kCornerZone;
    }
    return x >= kHalfLine * 2.0 - kCornerZone && y >= kHalfLine * 2.0 - kCornerZone;
}
}  // namespace

// 部署链路追踪：写到 %TEMP%/hdd3d_trace.log，出问题时直接看这个文件
// 诊断日志：默认不写盘，带 --clicktest/--pausetest/--flowtest 或显式设 HDD3D_TRACE=1 才开。
static bool hdTraceOn() {
    static const bool on = qEnvironmentVariableIsSet("HDD3D_TRACE");
    return on;
}

static void hdTrace(const QString &msg) {
    if (!hdTraceOn()) return;
    QFile f(QDir::tempPath() + "/hdd3d_trace.log");
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) return;
    QTextStream ts(&f);
    ts << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << "  " << msg << "\n";
}

MainWindow::MainWindow(QWidget *parent) : QWidget(parent) {
        setWindowTitle("3D 战场");
        setStyleSheet(
            "QWidget{background:#0b0f0c;color:#d8e6d2;font-family:'Microsoft YaHei','Rajdhani';font-size:13px;}"
            "QToolButton{background:#0f1712;border:1px solid #2a4032;border-radius:3px;padding:5px 9px;color:#cfe3d4;}"
            "QToolButton:hover{background:#162218;border-color:#4a6a4e;color:#7cffb2;}"
            "QToolButton:pressed{background:#0b120d;border-color:#7cffb2;}"
            "QLabel{background:transparent;}"
            "QPlainTextEdit{background:#080d0a;border:1px solid #24382a;color:#9fb59f;font-family:'Consolas';font-size:12px;}"
            "#logPanel{background:#0a100c;border:1px solid #24382a;border-radius:3px;}"
            "QTextEdit{background:transparent;border:none;color:#9fb59f;font-family:'Consolas','Microsoft YaHei';font-size:12px;}"
            "#infoPanel{background:#0d1510;border:1px solid #2a4032;border-radius:3px;}"
            "#infoTitle{color:#7cffb2;font-weight:bold;font-size:14px;letter-spacing:1px;}"
            "#status{color:#7e8f7c;font-size:12px;}"
            "QFrame{background:#24382a;}"
            "QMenu{background:#0d1510;border:1px solid #2a4032;color:#d8e6d2;}"
            "QMenu::item:selected{background:#1a2a1e;color:#7cffb2;}"
            "QScrollBar:vertical{background:#0a100c;width:8px;margin:0;} QScrollBar::handle:vertical{background:#2a4032;min-height:20px;border-radius:4px;}"
            "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}");
        auto *top = new QHBoxLayout;
        m_btnPlay = makeButton(this,"▶","开始");
        m_btnPlay->setFixedWidth(120);
        m_btnStep = makeButton(this,"▷","单步");
        m_btnReset = makeButton(this,"↺","重置");
        m_btnFog = makeButton(this,QString::fromUtf8("◉"),QString::fromUtf8("己方视角"));
        m_btnEcon = makeButton(this,QString(),QString::fromUtf8("经济 开"));
        m_btnEcon->setToolTip(QString::fromUtf8("开关矿场收入与增援采买，推演中途切换也会立刻生效"));
        top->addWidget(m_btnPlay); top->addWidget(m_btnStep); top->addWidget(m_btnReset);
        m_btnFog->setFixedWidth(132);
        top->addSpacing(12); top->addWidget(m_btnFog); top->addWidget(m_btnEcon);
        m_btnAirstrike = makeButton(this, QString::fromUtf8("✈"), QString::fromUtf8("空中打击 250"));
        m_btnAirstrike->setFixedWidth(132);
        m_btnAirstrike->setToolTip(QString::fromUtf8("花 250 现金呼叫一架轰炸机：依次点击航线起点、终点，红色直线航线下方敌方地面单位会被轰炸"));
        connect(m_btnAirstrike, &QAbstractButton::clicked, this, [this]{ beginAirstrikePick(); });
        top->addSpacing(6);
        top->addWidget(m_btnAirstrike);
        m_modeTag = new QLabel(QString::fromUtf8("单人模式"), this);
        m_modeTag->setAlignment(Qt::AlignCenter);
        m_modeTag->setMinimumHeight(30);
        top->addSpacing(10);
        top->addWidget(m_modeTag);
        top->addStretch();
        // 步数上限：超时按积分判胜，所以这个数值直接决定一局多长（默认 1680 ≈ 7 分钟）
        m_maxLabel = new QLabel(QString::fromUtf8("上限"), this);
        m_maxLabel->setStyleSheet(QStringLiteral("color:#6f8092;font-size:11px;"));
        m_spinMaxSteps = new QSpinBox(this);
        m_spinMaxSteps->setRange(200, 20000);
        m_spinMaxSteps->setSingleStep(100);
        m_spinMaxSteps->setValue(m_maxSteps);
        m_spinMaxSteps->setFixedWidth(84);
        m_spinMaxSteps->setToolTip(QString::fromUtf8("推演步数上限，到点按积分（兵力造价 + 矿场×300 + 现金×0.2）判胜负"));
        m_spinMaxSteps->setStyleSheet(QStringLiteral(
            "QSpinBox{background:#0d151d;color:#cfdae6;border:1px solid #22303e;"
            "border-radius:5px;padding:2px 4px;font-size:12px;}"
            "QSpinBox::up-button,QSpinBox::down-button{width:14px;background:#16212b;"
            "border:1px solid #22303e;}"));
        connect(m_spinMaxSteps, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v){
            m_maxSteps = v;
            if (m_runner && !m_runner->finished()) {
                m_runner->setMaxSteps(v);
            }
        });
        top->addWidget(m_maxLabel); top->addWidget(m_spinMaxSteps);
        m_chipStep = new StatChip(QString::fromUtf8("步数"), QColor(0x6f,0x8f,0xb0));
        m_chipRed = new StatChip(QString::fromUtf8("红方"), QColor(0xd0,0x4a,0x3a));
        m_chipBlue = new StatChip(QString::fromUtf8("蓝方"), QColor(0x3f,0x78,0xd0));
        top->addWidget(m_chipStep); top->addWidget(m_chipRed); top->addWidget(m_chipBlue);

        auto *deployRow = new QHBoxLayout;
        // 阵容先选，部署后开：两个入口都做成菜单，省掉一整排兵种按钮
        m_btnSide = makeButton(this, QString::fromUtf8("●"), QString::fromUtf8("选择阵容"));
        m_btnSide->setFixedWidth(132);
        m_btnSide->setToolTip(QString::fromUtf8("先选自己带红方还是蓝方，选完才能部署"));
        connect(m_btnSide, &QAbstractButton::clicked, this, [this]{ openSideMenu(); });
        deployRow->addWidget(m_btnSide);

        m_btnDeploy = makeButton(this, QString::fromUtf8("⚑"), QString::fromUtf8("部署"));
        m_btnDeploy->setFixedWidth(110);
        m_btnDeploy->setToolTip(QString::fromUtf8("按大类 → 型号逐级选，选完型号再点地图放置"));
        connect(m_btnDeploy, &QAbstractButton::clicked, this, [this]{
            hdTrace(QString("btnDeploy clicked: sideChosen=%1 battle=%2 deploy=%3 reinforce=%4")
                        .arg(m_sideChosen).arg(m_battleStarted).arg(m_deploy).arg(m_reinforce));
            // 推演已经跑起来：先选兵种型号，再进增援放置；已经在增援中则点一下退出
            const bool inBattle = m_battleStarted && m_runner && !m_runner->finished();
            if (inBattle) {
                if (m_reinforce) { toggleReinforce(); return; }
                openDeployMenu(true);
                return;
            }
            // 还没选阵容就先问一句，选完直接接着弹兵种菜单，省得用户以为按钮坏了
            if (!m_sideChosen) {
                openSideMenu();
                if (!m_sideChosen) return;
                // 阵营菜单刚关掉，紧接着再 exec 一个容易被系统吞掉，排到下一轮事件循环
                QTimer::singleShot(0, this, [this]{ openDeployMenu(); });
                return;
            }
            openDeployMenu();
        });
        deployRow->addWidget(m_btnDeploy);

        m_btnClearDep = makeButton(this, QString::fromUtf8("✕"), QString::fromUtf8("清空"));
        m_btnClearDep->setFixedWidth(88);
        connect(m_btnClearDep,&QAbstractButton::clicked,this,[this]{ clearDeploy(); });
        deployRow->addWidget(m_btnClearDep);

        // 单人/联机均不再提供「示例」一键铺兵：己方单位必须手动部署（调试模式才自动生成）。

        m_btnExport = makeButton(this, QString::fromUtf8("⇩"), QString::fromUtf8("导出"));
        m_btnExport->setFixedWidth(88);
        connect(m_btnExport,&QAbstractButton::clicked,this,[this]{ exportDeploy(); });
        deployRow->addWidget(m_btnExport);
        m_btnRegen = makeButton(this, QString::fromUtf8("↻"), QString::fromUtf8("重生成"));
        m_btnRegen->setFixedWidth(98);
        m_btnRegen->setToolTip(QString::fromUtf8("调试模式：重新生成双方全兵种并开战"));
        connect(m_btnRegen,&QAbstractButton::clicked,this,[this]{ startDebugMode(); });
        deployRow->addWidget(m_btnRegen);
        m_btnDebugView = makeButton(this, QString::fromUtf8("◐"), QString::fromUtf8("观察蓝方"));
        m_btnDebugView->setFixedWidth(108);
        m_btnDebugView->setToolTip(QString::fromUtf8("调试模式：切换战争迷雾的观察方（红/蓝），双方 AI 都会同时行动"));
        connect(m_btnDebugView, &QAbstractButton::clicked, this, [this]{
            if (!m_gl) return;
            m_debugViewSide = (m_debugViewSide == Side::Red) ? Side::Blue : Side::Red;
            m_gl->setViewSide(m_debugViewSide);
            m_gl->requestUpdate();
            applyUiMode();
            refresh();
        });
        deployRow->addWidget(m_btnDebugView);
        m_btnBackCover = makeButton(this, QString::fromUtf8("⌂"), QString::fromUtf8("返回主界面"));
        m_btnBackCover->setFixedWidth(118);
        m_btnBackCover->setToolTip(QString::fromUtf8("退出当前调试对局，回到封面主界面"));
        connect(m_btnBackCover, &QAbstractButton::clicked, this, [this]{ exitDebugToCover(); });
        deployRow->addWidget(m_btnBackCover);
        m_modeHint = new QLabel(QString(), this);
        m_modeHint->setStyleSheet(QStringLiteral("color:#7f92a5;font-size:11px;padding-left:6px;"));
        m_modeHint->setMinimumHeight(30);
        deployRow->addWidget(m_modeHint);
        deployRow->addStretch();
        m_btnHost=makeButton(this, QString::fromUtf8("⇧"), QString::fromUtf8("开房"));
        m_btnHost->setFixedWidth(84);
        connect(m_btnHost,&QAbstractButton::clicked,this,[this]{ hostGame(); });
        deployRow->addWidget(m_btnHost);
        m_btnJoin=makeButton(this, QString::fromUtf8("⇩"), QString::fromUtf8("加入"));
        m_btnJoin->setFixedWidth(84);
        connect(m_btnJoin,&QAbstractButton::clicked,this,[this]{ joinGame(); });
        deployRow->addWidget(m_btnJoin);
        m_btnReplay=makeButton(this, QString::fromUtf8("⟲"), QString::fromUtf8("回放"));
        m_btnReplay->setFixedWidth(84);
        connect(m_btnReplay,&QAbstractButton::clicked,this,[this]{ replayLast(); });
        deployRow->addWidget(m_btnReplay);
        m_btnOff=makeButton(this, QString::fromUtf8("✕"), QString::fromUtf8("断开"));
        m_btnOff->setFixedWidth(84);
        connect(m_btnOff,&QAbstractButton::clicked,this,[this]{ exitNetLobby(); });
        deployRow->addWidget(m_btnOff);
        m_budgetLabel = new QLabel(QString::fromUtf8("预算 %1").arg(m_budgetCap));
        m_budgetLabel->setObjectName("status");
        deployRow->addWidget(m_budgetLabel);

        m_gl = createBattleScene();
        m_deployHint = new QLabel(m_gl->widget());
        m_deployHint->setStyleSheet("color:#ffd27a;background:rgba(10,16,22,215);padding:8px 12px;border:1px solid #3c5a74;font:13px 'ZCOOL QingKe HuangYou';");
        m_deployHint->move(16,16);
        m_deployHint->hide();
        auto *panel = new QWidget;
        panel->setObjectName("infoPanel");
        panel->setFixedWidth(320);
        auto *right = new QVBoxLayout(panel);
        right->setContentsMargins(10,10,10,10);
        right->setSpacing(8);
        m_card = new UnitCard;
        right->addWidget(m_card);
        auto *cmdGrid = new QGridLayout;
        cmdGrid->setSpacing(8);
        m_btnHold = new IconButton(QString::fromUtf8("■"), QString::fromUtf8("待命"));
        m_btnTurn = new IconButton(QString::fromUtf8("↻"), QString::fromUtf8("改向 90"));
        m_btnTarget = new IconButton(QString::fromUtf8("◎"), QString::fromUtf8("指定目标"));
        m_btnClear = new IconButton(QString::fromUtf8("✕"), QString::fromUtf8("取消覆盖"));
        for (auto *b : {m_btnHold,m_btnTurn,m_btnTarget,m_btnClear}) { b->setFixedWidth(150); b->setFixedHeight(44); }
        cmdGrid->addWidget(m_btnHold,0,0); cmdGrid->addWidget(m_btnTurn,0,1);
        cmdGrid->addWidget(m_btnTarget,1,0); cmdGrid->addWidget(m_btnClear,1,1);
        right->addLayout(cmdGrid);
        m_mini = new MiniMap;
        right->addWidget(m_mini);
        right->addStretch();
        auto *center = new QHBoxLayout;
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
        m_log->setMinimumHeight(62);
        logPanel->setFixedHeight(124);
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(12,10,12,10);
        lay->setSpacing(10);
        lay->addLayout(top);
        lay->addLayout(deployRow);
        lay->addLayout(center,1);
        logLay->addWidget(m_log);
        lay->addWidget(logPanel);

        auto *labelOverlay = new LabelOverlay(this);
        labelOverlay->onPaint = [this](QPainter &p) { paintWorldLabels(p); };
        labelOverlay->hide();
        m_labelOverlay = labelOverlay;

        connect(m_btnPlay,&QAbstractButton::clicked,this,[this]{
            if (m_deploy) {
                if (m_netClient) sendNetDeploy();
                else if (m_netHost) startNetBattle();
                else startDeployRun();
            } else {
                togglePlay();
            }
        });
        connect(m_btnStep,&QAbstractButton::clicked,this,[this]{ stepOnce(); });
        connect(m_btnReset,&QAbstractButton::clicked,this,[this]{ resetRun(); });
        connect(m_btnHold,&QAbstractButton::clicked,this,[this]{ sendCommand(CmdType::Hold); });
        connect(m_btnTurn,&QAbstractButton::clicked,this,[this]{ sendCommand(CmdType::SetHeading,90.0); });
        connect(m_btnTarget,&QAbstractButton::clicked,this,[this]{ beginTargetPick(); });
        connect(m_btnClear,&QAbstractButton::clicked,this,[this]{ sendCommand(CmdType::ClearOverride); });
        connect(m_btnFog,&QAbstractButton::clicked,this,[this]{
            const bool on=!m_gl->fogEnabled();
            m_gl->setFogEnabled(on);
            m_btnFog->setLabel(on?QString::fromUtf8("己方视角"):QString::fromUtf8("上帝视角"));
        });
        connect(m_btnEcon,&QAbstractButton::clicked,this,[this]{
            setEconomyEnabled(!m_economy);
        });
        m_gl->setOnPick([this](const QString &id){
            if (m_targeting) {
                m_targeting = false;
                if (m_gl) { m_gl->setTargetingMode(false); }
                if (m_btnTarget) { m_btnTarget->setLabel(QString::fromUtf8("指定目标")); }
                if (m_deployHint) { m_deployHint->hide(); }
                if (!id.isEmpty()) { sendTargetCommand(id); }
                return;
            }
            m_selected=id;
            m_selection=QStringList{id};
            m_gl->setSelection(m_selection);
            for (const auto &u : m_snap.units) {
                if (u.id == id && u.type == QLatin1String("artillery") &&
                    u.model == QLatin1String("rocket")) {
                    m_log->append(QString::fromUtf8("<span style='color:#e0a030'>固定火箭炮：点「指定目标」，再点敌方单位；它不会自动开火。</span>"));
                    break;
                }
            }
            updateInfo();
            if (!m_deploy) {
                for (const auto &u : m_snap.units) {
                    if (u.id == id && u.type == QLatin1String("artillery") &&
                        u.model == QLatin1String("rocket")) {
                        beginTargetPick();   // 固定火箭炮选中后直接进入指定目标，避免不知道下一步
                        break;
                    }
                }
            }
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
        m_log->append(QString::fromUtf8("<span style='color:#5a6b7c'>构建 %1 · 部署链路日志 %2</span>")
                          .arg(QString::fromLatin1(__DATE__) + " " + QString::fromLatin1(__TIME__),
                               QDir::tempPath() + "/hdd3d_trace.log"));
        m_log->append(QString::fromUtf8("<span style='color:#e0a030'>怎么开局：① 点「选择阵容」选红方/蓝方　"
            "② 点「部署」选大类、再选型号　③ 在绿色格子里点一下放兵（右键删除），放好点「开战」</span>"));
        m_store=new RecordStore(QCoreApplication::applicationDirPath()+"/hddivision.db");
        applyUiMode();
    }

void MainWindow::tick() {
    m_gl->requestUpdate();
    syncLabelOverlay();
}

void MainWindow::syncLabelOverlay() {
    if (m_labelOverlay == nullptr || m_gl == nullptr) { return; }
    QWidget *glw = m_gl->widget();
    if (glw == nullptr) { return; }
    const QRect r(glw->mapTo(this, QPoint(0, 0)), glw->size());
    if (m_labelOverlay->geometry() != r) { m_labelOverlay->setGeometry(r); }
    // 结算牌显示时把标签层压下去，否则悬停卡每帧 raise 会盖在结算牌上面
    if (m_resultShown) {
        m_labelOverlay->hide();
        return;
    }
    if (!m_labelOverlay->isVisible()) { m_labelOverlay->show(); }
    m_labelOverlay->raise();
    m_labelOverlay->update();
}

void MainWindow::paintWorldLabels(QPainter &p) {
    if (m_gl == nullptr || m_resultShown) { return; }
    auto drawUnitLabel = [&](const UnitSnapshot &u, bool selectedStyle) {
        const ModelSpec *spec = WeaponRegistry::instance().find(u.type, u.model);
        const QString title = spec ? spec->name : u.type;
        const QString info = QString::fromUtf8("生命 %1/%2  弹药 %3  射程 %4")
            .arg(u.hp).arg(u.maxHp).arg(u.ammo).arg(spec ? int(spec->range) : 0);
        const QVector3D world = domainToWorld(u.pos.x, u.pos.y) + QVector3D(0, 34, 0);
        const QPoint sp = m_gl->projectToScreen(world);
        if (sp.x() < 0 || sp.y() < 0) { return; }
        QFont f("ZCOOL QingKe HuangYou", 10);
        f.setBold(true);
        p.setFont(f);
        const QFontMetrics fm(f);
        const int w = qMax(fm.horizontalAdvance(title), fm.horizontalAdvance(info)) + 16;
        const int h = 38;
        const QRect box(sp.x() - w / 2, sp.y() - h, w, h);
        p.fillRect(box, QColor(8, 14, 10, selectedStyle ? 210 : 150));
        p.setPen(QPen(QColor(120, 220, 150, selectedStyle ? 190 : 100), 1));
        p.drawRect(box);
        p.setPen(QColor(170, 240, 190));
        p.drawText(box.adjusted(8, 3, -8, -20), Qt::AlignLeft | Qt::AlignVCenter, title);
        p.setPen(QColor(206, 226, 210));
        p.drawText(box.adjusted(8, 18, -8, -3), Qt::AlignLeft | Qt::AlignVCenter, info);
    };
    // 固定火箭炮始终带名字，避免和普通火炮混淆；但战争迷雾下被遮住的敌人不显示
    for (const auto &u : m_snap.units) {
        if (u.type == QLatin1String("artillery") && u.model == QLatin1String("rocket")) {
            if (m_gl && !m_gl->unitVisibleById(u.id)) continue;
            drawUnitLabel(u, u.id == m_selected);
        }
    }
    if (m_selected.isEmpty()) { return; }
    const UnitSnapshot *sel = nullptr;
    for (const auto &u : m_snap.units) {
        if (u.id == m_selected) { sel = &u; break; }
    }
    if (sel == nullptr) { return; }
    const ModelSpec *spec = WeaponRegistry::instance().find(sel->type, sel->model);
    const QVector3D world = domainToWorld(sel->pos.x, sel->pos.y) + QVector3D(0, 30, 0);
    const QPoint sp = m_gl->projectToScreen(world);
    if (sp.x() < 0 || sp.y() < 0) { return; }
    const QString title = spec ? spec->name : sel->type;
    const QString info = QString::fromUtf8("生命 %1/%2  弹药 %3  射程 %4")
        .arg(sel->hp).arg(sel->maxHp).arg(sel->ammo)
        .arg(spec ? int(spec->range) : 0);
    QFont f("ZCOOL QingKe HuangYou", 10);
    f.setBold(true);
    p.setFont(f);
    const QFontMetrics fm(f);
    const int w = qMax(fm.horizontalAdvance(title), fm.horizontalAdvance(info)) + 16;
    const int h = 38;
    const QRect box(sp.x() - w / 2, sp.y() - h, w, h);
    p.fillRect(box, QColor(8, 14, 10, 210));
    p.setPen(QPen(QColor(120, 220, 150, 190), 1));
    p.drawRect(box);
    p.setPen(QColor(170, 240, 190));
    p.drawText(box.adjusted(8, 3, -8, -20), Qt::AlignLeft | Qt::AlignVCenter, title);
    p.setPen(QColor(206, 226, 210));
    p.drawText(box.adjusted(8, 18, -8, -3), Qt::AlignLeft | Qt::AlignVCenter, info);
}

QImage MainWindow::grabScene() { return m_gl->grab(); }

void MainWindow::advance(int n) { for (int i=0;i<n;++i) stepOnce(); }

void MainWindow::combatDemo() {
    auto spawnFx=[this]{
        std::vector<SimUnit> live;
        for (const auto &u : m_snap.units) {
            SimUnit su;
            su.id=u.id;
            su.pos=domainToWorld(u.pos.x,u.pos.y);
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

// 经济系统开关：界面按钮与 --noeconomy 都走这里；
// 想定里写了 "economy": false 时，这个开关只能关不能再打开。
void MainWindow::setEconomyEnabled(bool on) {
    m_economy = on && m_scriptEconomy;
    if (m_btnEcon) {
        m_btnEcon->setLabel(m_economy ? QString::fromUtf8("经济 开") : QString::fromUtf8("经济 关"));
    }
    if (m_runner) {
        m_runner->setEconomyEnabled(m_economy);
    }
    if (m_log && m_runner) {
        m_log->append(QString::fromUtf8("<span style='color:#8fa3b8'>%1</span>")
                          .arg(m_economy ? QString::fromUtf8("经济系统已开启：矿场恢复产金，可花金钱投送增援")
                                         : QString::fromUtf8("经济系统已关闭：矿场不产金，无法投送增援")));
    }
}

// 把当前这步的战报打到标准输出，供命令行冒烟测试和日志核对用
void MainWindow::printReport() const {
    if (m_runner == nullptr) {
        return;
    }
    QTextStream out(stdout);
    out.setCodec("UTF-8");
    out << m_runner->reportText() << "\n";
    for (const UnitSnapshot &u : m_runner->snapshot().units) {
        out << QString::fromUtf8("  %1 %2/%3 (%4,%5) hp=%6/%7 ammo=%8 state=%9\n")
                   .arg(u.id, u.type, u.model)
                   .arg(u.pos.x, 0, 'f', 0)
                   .arg(u.pos.y, 0, 'f', 0)
                   .arg(u.hp)
                   .arg(u.maxHp)
                   .arg(u.ammo)
                   .arg(int(u.state));
    }
    out.flush();
}

void MainWindow::demoDeploy() {
        m_sideChosen=true;   // 命令行演示直接开局，等同玩家已选阵容
        m_deploy=true;
        m_gl->setDeployMode(true);
        m_gl->setFogEnabled(false);
        if (m_deployHint) m_deployHint->show();
        m_gl->widget()->setCursor(Qt::CrossCursor);
        m_selType="tank"; m_selModel="medium";
        const ModelSpec *selSpec=WeaponRegistry::instance().find(m_selType,m_selModel);
        m_selCost=selSpec?selSpec->cost:0;
        m_depSide=Side::Red;
        m_budgetRedLeft=m_budgetCap;
        m_budgetBlueLeft=m_budgetCap;
        refreshDeployButtons();
        refreshDeployCells();
        rebuildDeployView();
        focusDeployZone();
        // 双方各摆三个：从本方部署区的空闲格子里挑，避开障碍，保证都能放下
        const auto placeSome=[this](Side s){
            setDeploySide(s);
            std::vector<QVector3D> cells;
            for (int gx=0; gx<kGridCount; ++gx) {
                const double bx=gx*kGridStep+20.0;
                for (int gz=0; gz<kGridCount; ++gz) {
                    const double by=gz*kGridStep+20.0;
                    if (!inDeployCorner(s, bx, by)) continue;
                    if (m_field.blocked(Vec2{bx,by})) continue;
                    cells.push_back(domainToWorld(bx,by));
                }
            }
            if (cells.empty()) return;
            // 一次把每个大类都摆一辆，顺带演示「全部兵种都能部署」
            static const struct { const char *type; const char *model; } kShowcase[] = {
                {"tank","medium"}, {"armor","ifv"}, {"artillery","light"}, {"artillery","rocket"},
                {"infantry","rifle"}, {"radar","short"}, {"aircraft","uav"},
                {"supply","truck"}
            };
            const int n = int(sizeof(kShowcase)/sizeof(kShowcase[0]));
            for (int i=0; i<n; ++i) {
                m_selType = QString::fromLatin1(kShowcase[i].type);
                m_selModel = QString::fromLatin1(kShowcase[i].model);
                const ModelSpec *sp=WeaponRegistry::instance().find(m_selType,m_selModel);
                m_selCost=sp?sp->cost:0;
                const QVector3D c=cells[(size_t(i)*cells.size()/size_t(n))%cells.size()];
                onGroundClick(c);
            }
        };
        placeSome(Side::Red);
        placeSome(Side::Blue);
        m_selType="tank"; m_selModel="medium";
        m_selCost=WeaponRegistry::instance().find(m_selType,m_selModel)->cost;
        setDeploySide(Side::Red);
        if (m_btnDeploy) m_btnDeploy->setLabel(QString::fromUtf8("部署中"));
    }

static void sanitizeSpawns(QVector<ScriptUnit> &units, Battlefield &field) {
    for (ScriptUnit &u : units) {
        const auto freeAt = [&](double x, double y) {
            if (x < 40.0 || x > 1960.0 || y < 40.0 || y > 1960.0) return false;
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
        m_field=Battlefield(2000.0,2000.0);
        registerMapObstacles(m_field);
        // 矿场属于地图本身，与障碍物一起注册（领域层 + 渲染层各存一份）
        registerMapMines(m_field,m_gl);
    registerMapBases(m_field,m_gl);
        m_battleStarted=false;   // 刚载入想定，还没开战
        m_script=ScriptLoader::load(path,m_field);
        if (!m_script.ok) {
            m_log->setPlainText("脚本加载失败");
            for (const auto &e : m_script.errors) m_log->append(e.message.toHtmlEscaped());
            return;
        }
        sanitizeSpawns(m_script.units, m_field);
        // 单方造价上限以想定为准，部署界面与开战校验共用同一个值
        m_budgetCap = (m_script.budget > 0 ? m_script.budget : 2000);
        if (m_budgetLabel) m_budgetLabel->setText(QString::fromUtf8("预算 %1").arg(m_budgetCap));
        m_budgetRedLeft = m_budgetCap;
        m_budgetBlueLeft = m_budgetCap;
        // 想定自己写了 "economy": false，就把开关钉死在关。
        m_scriptEconomy = m_script.economy;
        m_runner.reset(new StepRunner(m_field,m_script));
        m_runner->setSeed(7);
        m_runner->setMaxSteps(m_maxSteps);
        m_runner->setEconomyEnabled(m_economy && m_scriptEconomy);
        if (!m_scriptEconomy && m_btnEcon) {
            m_btnEcon->setLabel(QString::fromUtf8("经济 关"));
        }
        m_selected.clear();
        refresh();
    }

// 单人模式：选方独立界面；选中后对手按脚本预先部署，己方必须手动部署。
void MainWindow::showSideSelect()
{
    setUiMode(UiMode::Single);
    if (m_timer) m_timer->stop();
    m_sideChosen = false;
    m_deploy = false;
    m_reinforce = false;
    if (m_gl) {
        m_gl->setDeployMode(false);
        m_gl->setLaneGuide(false);
        m_gl->setFogEnabled(true);
        m_gl->setViewSide(Side::Red);
    }
    if (m_sideSelect) { m_sideSelect->hide(); m_sideSelect->deleteLater(); m_sideSelect = nullptr; }
    m_sideSelect = new SideSelect(this);
    m_sideSelect->setGeometry(rect());
    m_sideSelect->show();
    m_sideSelect->raise();
    connect(m_sideSelect, &SideSelect::sideChosen, this, [this](Side s){ chooseSingleSide(s); });
    connect(m_sideSelect, &SideSelect::backRequested, this, [this]{ exitSideSelect(); });
    m_sideSelect->setFocus();
}

void MainWindow::focusSideSelect()
{
    if (m_sideSelect) {
        m_sideSelect->raise();
        m_sideSelect->setFocus();
    }
}

void MainWindow::exitSideSelect()
{
    if (m_sideSelect) {
        m_sideSelect->hide();
        m_sideSelect->deleteLater();
        m_sideSelect = nullptr;
    }
    m_sideChosen = false;
    m_deploy = false;
    m_reinforce = false;
    m_battleStarted = false;
    if (m_gl) {
        m_gl->setDeployMode(false);
        m_gl->setLaneGuide(false);
        m_gl->setFogEnabled(true);
        m_gl->setViewSide(Side::Red);
    }
    applyUiMode();
    refresh();
    if (m_onBackToCover) m_onBackToCover();
}

void MainWindow::predeployOpponent(Side player)
{
    m_deps.clear();
    m_budgetRedLeft = m_budgetCap;
    m_budgetBlueLeft = m_budgetCap;
    const LoadResult base = ScriptLoader::load(asset("scripts/bigmap.json"), m_field);
    for (const ScriptUnit &u : base.units) {
        if (u.side == player) continue;   // 己方必须手动部署，不自动生成
        const ModelSpec *spec = WeaponRegistry::instance().find(u.type, u.model);
        const int cost = spec ? spec->cost : 0;
        m_deps.push_back({u.type, u.model, u.x, u.y, u.speed, cost, u.side, true});
        if (u.side == Side::Red) m_budgetRedLeft -= cost;
        else m_budgetBlueLeft -= cost;
    }
}

void MainWindow::chooseSingleSide(Side side)
{
    if (m_sideSelect) {
        m_sideSelect->hide();
        m_sideSelect->deleteLater();
        m_sideSelect = nullptr;
    }
    setUiMode(UiMode::Single);
    if (m_timer) m_timer->stop();
    hideResultPanel();
    m_sideChosen = true;
    m_depSide = side;
    m_battleStarted = false;
    m_reinforce = false;
    m_externalSnapshot = false;
    m_selected.clear();
    m_selection.clear();
    m_silentSwap = true;
    m_lastIds.clear();
    m_lastHp.clear();
    m_lastPos.clear();
    if (m_gl) m_gl->clearFogMemory();
    predeployOpponent(side);
    m_selType = QStringLiteral("tank");
    m_selModel = QStringLiteral("medium");
    if (const ModelSpec *sp = WeaponRegistry::instance().find(m_selType, m_selModel)) m_selCost = sp->cost;
    m_deploy = true;
    m_gl->setDeployMode(true);
    m_gl->setFogEnabled(false);
    m_gl->setLaneGuide(false);
    m_gl->setViewSide(side);
    m_gl->setDeployPreview(unitModelIndex(m_selType, m_selModel));
    m_gl->widget()->setCursor(Qt::CrossCursor);
    if (m_deployHint) m_deployHint->show();
    if (m_btnPlay) { m_btnPlay->setEnabled(true); m_btnPlay->setLabel(QString::fromUtf8("开战")); }
    if (m_btnReset) m_btnReset->setEnabled(true);
    refreshDeployButtons();
    refreshDeployCells();
    rebuildDeployView();
    focusDeployZone();
    applyUiMode();
    updateDeployHint();
    if (m_log) {
        const int opp = int(std::count_if(m_deps.begin(), m_deps.end(), [](const Dep &d){ return d.scripted; }));
        m_log->append(QString::fromUtf8("<span style='color:#8fd08a'>已选择%1；%2已按脚本预部署 %3 个单位。请手动部署己方单位（至少 1 个），放好后点「开战」</span>")
                          .arg(side == Side::Red ? QString::fromUtf8("红方") : QString::fromUtf8("蓝方"),
                               side == Side::Red ? QString::fromUtf8("蓝方") : QString::fromUtf8("红方"))
                          .arg(opp));
    }
    m_gl->widget()->setFocus();
}

void MainWindow::exitDebugToCover()
{
    if (m_timer) m_timer->stop();
    hideResultPanel();
    m_battleStarted = false;
    m_deploy = false;
    m_reinforce = false;
    m_externalSnapshot = false;
    m_sideChosen = false;
    m_deps.clear();
    m_selected.clear();
    m_selection.clear();
    if (m_gl) {
        m_gl->setDeployMode(false);
        m_gl->setLaneGuide(false);
        m_gl->setFogEnabled(true);
        m_gl->setViewSide(Side::Red);
        m_gl->widget()->unsetCursor();
    }
    if (m_deployHint) m_deployHint->hide();
    setUiMode(UiMode::Single);
    applyUiMode();
    refresh();
    if (m_onBackToCover) m_onBackToCover();
}

void MainWindow::showNetLobby()
{
    setUiMode(UiMode::Net);
    if (m_netLobby) { m_netLobby->deleteLater(); m_netLobby = nullptr; }
    m_netLobby = new NetLobby(this);
    m_netLobby->setGeometry(rect());
    m_netLobby->show();
    m_netLobby->raise();
    connect(m_netLobby, &NetLobby::hostRequested, this, [this] {
        startNetHost(45454);
    });
    connect(m_netLobby, &NetLobby::joinRequested, this, [this](const QString &addr) {
        startNetJoin(addr);
    });
    connect(m_netLobby, &NetLobby::cancelRequested, this, [this] {
        disconnectNet();
        if (m_netLobby) m_netLobby->hideWaiting();
    });
    connect(m_netLobby, &NetLobby::exitRequested, this, [this] {
        exitNetLobby();
    });
    m_netLobby->setFocus();
}

void MainWindow::focusNetLobby()
{
    if (m_netLobby) {
        m_netLobby->raise();
        m_netLobby->setFocus();
    }
}

// 未正式开战前从联机大厅/等待页退出：断开房间和客户端，清掉联机状态，回到封面。
void MainWindow::exitNetLobby()
{
    disconnectNet();
    if (m_netLobby) {
        m_netLobby->hide();
        m_netLobby->deleteLater();
        m_netLobby = nullptr;
    }
    if (m_timer) m_timer->stop();
    m_battleStarted = false;
    m_externalSnapshot = false;
    m_sideChosen = false;
    m_deploy = false;
    m_reinforce = false;
    m_netDeploy = false;
    m_netHost = false;
    m_netClient = false;
    m_netDeploySent = false;
    m_netBlueDeps = QJsonArray();
    m_deps.clear();
    m_selected.clear();
    m_selection.clear();
    if (m_deployHint) m_deployHint->hide();
    if (m_gl) {
        m_gl->setDeployMode(false);
        m_gl->setDeployPreview(-1);
        m_gl->setViewSide(Side::Red);
        m_gl->setFogEnabled(true);
        m_gl->setLaneGuide(false);
        m_gl->widget()->unsetCursor();
    }
    if (m_btnPlay) { m_btnPlay->setEnabled(true); m_btnPlay->setLabel(QString::fromUtf8("开始")); }
    if (m_btnReset) m_btnReset->setEnabled(true);
    if (m_btnDeploy) m_btnDeploy->setEnabled(true);
    if (m_btnAuto) m_btnAuto->setEnabled(true);
    if (m_btnClearDep) m_btnClearDep->setEnabled(true);
    if (m_btnExport) m_btnExport->setEnabled(true);
    setWindowTitle(QString::fromUtf8("3D 战场"));
    setUiMode(UiMode::Single);
    refresh();
    if (m_onBackToCover) m_onBackToCover();
}

void MainWindow::beginRoomScan()
{
    m_netAddrs.clear();
    m_netLabels.clear();
    if (m_lobbyBeacon) { m_lobbyBeacon->deleteLater(); m_lobbyBeacon = nullptr; }
    m_lobbyBeacon = new LobbyBeacon(this);
    connect(m_lobbyBeacon, &LobbyBeacon::roomFound, this,
            [this](const QString &addr, quint16 port, const QString &name) {
        const QString target = QString("%1:%2").arg(addr).arg(port);
        if (m_netAddrs.contains(target)) return;
        m_netAddrs << target;
        m_netLabels << QString("%1    %2").arg(name, target);
    });
    connect(m_lobbyBeacon, &LobbyBeacon::scanFinished, this, [this] {
        if (m_netAddrs.isEmpty()) {
            netNote(QString::fromUtf8("没有搜到房间，尝试连接本机 127.0.0.1:45454"));
            startNetJoin(QStringLiteral("127.0.0.1:45454"));
            return;
        }
        if (m_netAddrs.size() == 1) {
            netNote(QString::fromUtf8("发现房间：%1").arg(m_netLabels.first()));
            startNetJoin(m_netAddrs.first());
            return;
        }
        bool ok = false;
        const QString picked = QInputDialog::getItem(this, QString::fromUtf8("加入房间"),
            QString::fromUtf8("选择要加入的房间"), m_netLabels, 0, false, &ok);
        if (!ok) return;
        const int idx = m_netLabels.indexOf(picked);
        if (idx >= 0 && idx < m_netAddrs.size()) startNetJoin(m_netAddrs.at(idx));
    });
    m_lobbyBeacon->scan(1600);
    netNote(QString::fromUtf8("正在搜索局域网房间…"));
}

QString MainWindow::prepareNetHost(int port)
{
    setUiMode(UiMode::Net);
    if (m_client != nullptr) { netNote(QString::fromUtf8("已是客户端，不能开房")); return QString(); }
    if (m_lobbyBeacon) { m_lobbyBeacon->deleteLater(); m_lobbyBeacon = nullptr; }
    m_sideChosen = true;
    m_depSide = Side::Red;
    m_deploy = false;
    m_externalSnapshot = false;
    m_netHost = true;
    m_netClient = false;
    m_netDeploy = false;
    m_netDeploySent = false;
    m_battleStarted = false;
    m_netBlueDeps = QJsonArray();
    if (m_gl) m_gl->setViewSide(Side::Red);
    for (int p = port; p < port + 10 && m_server == nullptr; ++p) hostAt(p);
    if (m_server == nullptr) return QString();
    connect(m_server, &GameServer::deployReceived, this, &MainWindow::onNetDeployReceived);
    connect(m_server, &GameServer::clientCountChanged, this, [this](int count) {
        if (count > 0) {
            if (m_netLobby) m_netLobby->markPeerConnected();
            if (!m_netDeploy && !m_battleStarted) beginNetHostDeploy();
        }
    });
    if (m_btnSide) m_btnSide->setLabel(QString::fromUtf8("◉ 红方 / 主机"));
    setWindowTitle(QString::fromUtf8("HD 兵力部署与推演仿真 · 联机主机（红方）"));
    QString ip = QStringLiteral("127.0.0.1");
    for (const QHostAddress &a : QNetworkInterface::allAddresses()) {
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback()) { ip = a.toString(); break; }
    }
    m_lobbyBeacon = new LobbyBeacon(this);
    m_lobbyBeacon->startAdvertising(m_server->serverPort(), QString::fromUtf8("HD 房间"));
    netNote(QString::fromUtf8("房间已创建：%1:%2，等待蓝方加入")
                .arg(ip).arg(m_server->serverPort()));
    qInfo("net host room=%s:%d", qPrintable(ip), int(m_server->serverPort()));
    return QString("%1:%2").arg(ip).arg(m_server->serverPort());
}

void MainWindow::startNetHost(int port)
{
    const QString addr = prepareNetHost(port);
    if (!addr.isEmpty() && m_netLobby) m_netLobby->showWaitingRoom(addr);
}

void MainWindow::beginHostedBattle()
{
    beginNetHostDeploy();
}

// 联机主机：对方接入后进入部署阶段，红方必须手动摆兵；收到蓝方部署后才允许开战。
void MainWindow::beginNetHostDeploy()
{
    setUiMode(UiMode::Net);
    if (m_battleStarted || m_netDeploy) return;
    if (m_netLobby) {
        m_netLobby->hide();
        m_netLobby->deleteLater();
        m_netLobby = nullptr;
    }
    m_netHost = true;
    m_netClient = false;
    m_netDeploy = true;
    m_netDeploySent = false;
    m_battleStarted = false;
    m_externalSnapshot = false;
    m_sideChosen = true;
    m_depSide = Side::Red;
    m_deps.clear();
    m_budgetRedLeft = m_budgetCap;
    m_budgetBlueLeft = m_budgetCap;
    m_netBlueDeps = QJsonArray();
    m_selected.clear();
    m_selection.clear();
    m_selType = QStringLiteral("tank");
    m_selModel = QStringLiteral("medium");
    if (const ModelSpec *sp = WeaponRegistry::instance().find(m_selType, m_selModel)) m_selCost = sp->cost;
    m_deploy = true;
    if (m_gl) {
        m_gl->clearFogMemory();
        m_gl->setDeployMode(true);
        m_gl->setFogEnabled(false);
        m_gl->setLaneGuide(false);
        m_gl->setViewSide(Side::Red);
        m_gl->setDeployPreview(unitModelIndex(m_selType, m_selModel));
        m_gl->widget()->setCursor(Qt::CrossCursor);
    }
    if (m_deployHint) m_deployHint->show();
    if (m_btnPlay) { m_btnPlay->setEnabled(true); m_btnPlay->setLabel(QString::fromUtf8("开战")); }
    refreshDeployButtons();
    refreshDeployCells();
    rebuildDeployView();
    focusDeployZone();
    applyUiMode();
    updateDeployHint();
    if (m_log) m_log->append(QString::fromUtf8("<span style='color:#86c8ff'>联机部署：对手已接入。请手动部署红方单位，等蓝方发送部署后点「开战」</span>"));
    m_gl->widget()->setFocus();
}

// 联机客户端：接入后进入蓝方部署阶段；点「发送部署」把蓝方列表交给主机，等主机开战。
void MainWindow::beginNetClientDeploy()
{
    setUiMode(UiMode::Net);
    if (m_netLobby) {
        m_netLobby->hide();
        m_netLobby->deleteLater();
        m_netLobby = nullptr;
    }
    m_netClient = true;
    m_netHost = false;
    m_netDeploy = true;
    m_netDeploySent = false;
    m_battleStarted = false;
    m_externalSnapshot = false;
    m_sideChosen = true;
    m_depSide = Side::Blue;
    m_deps.clear();
    m_budgetRedLeft = m_budgetCap;
    m_budgetBlueLeft = m_budgetCap;
    m_selected.clear();
    m_selection.clear();
    m_selType = QStringLiteral("tank");
    m_selModel = QStringLiteral("medium");
    if (const ModelSpec *sp = WeaponRegistry::instance().find(m_selType, m_selModel)) m_selCost = sp->cost;
    m_deploy = true;
    if (m_gl) {
        m_gl->clearFogMemory();
        m_gl->setDeployMode(true);
        m_gl->setFogEnabled(false);
        m_gl->setLaneGuide(false);
        m_gl->setViewSide(Side::Blue);
        m_gl->setDeployPreview(unitModelIndex(m_selType, m_selModel));
        m_gl->widget()->setCursor(Qt::CrossCursor);
    }
    if (m_deployHint) m_deployHint->show();
    if (m_btnPlay) { m_btnPlay->setEnabled(true); m_btnPlay->setLabel(QString::fromUtf8("发送部署")); }
    refreshDeployButtons();
    refreshDeployCells();
    rebuildDeployView();
    focusDeployZone();
    applyUiMode();
    updateDeployHint();
    if (m_log) m_log->append(QString::fromUtf8("<span style='color:#86c8ff'>联机部署：已接入主机，本端为蓝方。请手动部署蓝方单位，放好后点「发送部署」</span>"));
    m_gl->widget()->setFocus();
}

void MainWindow::sendNetDeploy()
{
    if (!m_netClient || !m_client || !m_client->isAccepted()) return;
    int own = 0;
    QJsonArray arr;
    for (const auto &d : m_deps) {
        if (d.side != Side::Blue || d.scripted) continue;
        QJsonObject o;
        o[QStringLiteral("type")] = d.type;
        o[QStringLiteral("model")] = d.model;
        o[QStringLiteral("x")] = d.x;
        o[QStringLiteral("y")] = d.y;
        o[QStringLiteral("speed")] = d.speed;
        arr.append(o);
        ++own;
    }
    if (own == 0) {
        if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>请先手动部署至少 1 个蓝方单位，再点「发送部署」</span>"));
        if (m_deployHint) { m_deployHint->show(); updateDeployHint(); }
        return;
    }
    m_client->sendDeploy(arr);
    m_netDeploySent = true;
    m_deploy = false;
    if (m_gl) {
        m_gl->setDeployMode(false);
        m_gl->setDeployPreview(-1);
        m_gl->widget()->unsetCursor();
    }
    if (m_deployHint) m_deployHint->hide();
    if (m_btnPlay) { m_btnPlay->setEnabled(false); m_btnPlay->setLabel(QString::fromUtf8("等待主机")); }
    if (m_btnDeploy) m_btnDeploy->setEnabled(false);
    if (m_btnClearDep) m_btnClearDep->setEnabled(false);
    if (m_btnExport) m_btnExport->setEnabled(false);
    applyUiMode();
    if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e0a030'>已发送蓝方部署（%1 个单位），等待主机开战</span>").arg(own));
}

void MainWindow::onNetDeployReceived(const QJsonArray &units)
{
    if (!m_netHost) return;
    m_netBlueDeps = units;
    if (m_log) m_log->append(QString::fromUtf8("<span style='color:#8fd08a'>收到蓝方部署：%1 个单位。红方部署完成后点「开战」</span>").arg(units.size()));
    applyUiMode();
}

// 主机开战：把本地红方部署 + 客户端发来的蓝方部署合并成开局想定，双方都不再自动生成单位。
void MainWindow::startNetBattle()
{
    if (!m_netHost || !m_netDeploy) return;
    int ownRed = 0;
    for (const auto &d : m_deps) if (d.side == Side::Red && !d.scripted) ++ownRed;
    if (ownRed == 0) {
        if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>请先手动部署至少 1 个红方单位，再点「开战」</span>"));
        if (m_deployHint) { m_deployHint->show(); updateDeployHint(); }
        return;
    }
    if (m_netBlueDeps.isEmpty()) {
        if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e0a030'>蓝方尚未发送部署，等待对方点「发送部署」后再开战</span>"));
        return;
    }
    int blueCost = 0;
    int blueCount = 0;
    for (const QJsonValue &v : m_netBlueDeps) {
        const QJsonObject o = v.toObject();
        const QString ty = o.value(QStringLiteral("type")).toString();
        const QString mo = o.value(QStringLiteral("model")).toString();
        const ModelSpec *sp = WeaponRegistry::instance().find(ty, mo);
        if (sp == nullptr) continue;
        const double x = o.value(QStringLiteral("x")).toDouble();
        const double y = o.value(QStringLiteral("y")).toDouble();
        const double speed = o.value(QStringLiteral("speed")).toDouble(sp->maxSpeed);
        m_deps.push_back({ty, mo, x, y, speed, sp->cost, Side::Blue, false});
        blueCost += sp->cost;
        ++blueCount;
    }
    if (blueCount == 0 || blueCost > m_budgetCap) {
        if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>蓝方部署无效或超预算（%1 / %2），无法开战</span>").arg(blueCost).arg(m_budgetCap));
        if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("开战"));
        return;
    }
    // 蓝方开局现金 = 预算 - 蓝方部署造价；红方余款沿用本地部署扣减后的值。
    m_budgetBlueLeft = qMax(0, m_budgetCap - blueCost);
    m_netDeploy = false;
    m_netDeploySent = false;
    m_deploy = false;
    startDeployRun();
    if (m_runner) m_runner->setAiEnabled(false);
    if (m_gl) m_gl->setFogEnabled(true);
    applyUiMode();
    refresh();
}

void MainWindow::startNetJoin(const QString &addr)
{
    setUiMode(UiMode::Net);
    if (m_server != nullptr) { netNote(QString::fromUtf8("已是主机，不能加入")); return; }
    if (m_lobbyBeacon) { m_lobbyBeacon->deleteLater(); m_lobbyBeacon = nullptr; }
    if (m_netLobby) m_netLobby->showJoining(addr);
    m_sideChosen = true;
    m_depSide = Side::Blue;
    m_deploy = false;
    m_externalSnapshot = false;
    m_battleStarted = false;
    m_netDeploy = false;
    m_netDeploySent = false;
    m_netHost = false;
    m_netClient = true;
    m_deps.clear();
    if (m_gl) {
        m_gl->setViewSide(Side::Blue);
        m_gl->focusAt(domainToWorld(1600.0, 1600.0));
        m_gl->setCameraZoom(80.0f);
    }
    joinAt(addr);
    setWindowTitle(QString::fromUtf8("HD 兵力部署与推演仿真 · 联机客户端（蓝方）"));
    netNote(QString::fromUtf8("正在加入主机 %1，本端为蓝方").arg(addr));
    qInfo("net join %s", qPrintable(addr));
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
        if (m_gl) m_gl->setViewSide(m_client->side());
        if (m_netLobby) m_netLobby->markClientConnected();
        netNote(QString::fromUtf8("已接入主机，本端指挥%1").arg(m_client->side()==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方")));
        qInfo("net client accepted side=%d", int(m_client->side()));
        beginNetClientDeploy();
    });
    connect(m_client,&GameClient::rejected,this,[this](const QString &r){ netNote(QString::fromUtf8("主机拒绝接入：%1").arg(r)); });
    connect(m_client,&GameClient::snapshotReceived,this,&MainWindow::applyRemoteSnapshot);
    connect(m_client,&GameClient::errorOccurred,this,[this](const QString &e){ netNote(QString::fromUtf8("联机错误：%1").arg(e)); });
    m_client->connectTo(parts.at(0),quint16(parts.at(1).toUShort()),Side::Blue);
}

void MainWindow::play() {
    if (m_timer) m_timer->start(250);
    if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("暂停"));
}

void MainWindow::hostGame() {
    if (m_client != nullptr) { netNote(QString::fromUtf8("客户端模式下不能开房")); return; }
    bool ok=false;
    const int port=QInputDialog::getInt(this,QString::fromUtf8("作为主机开房"),QString::fromUtf8("监听端口"),45454,1024,65535,1,&ok);
    if (!ok) return;
    startNetHost(port);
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
        if (m_gl) m_gl->setViewSide(m_client->side());
        if (m_netLobby) m_netLobby->markClientConnected();
        netNote(QString::fromUtf8("已接入主机，本端指挥%1").arg(m_client->side()==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方")));
        qInfo("net client accepted side=%d", int(m_client->side()));
        beginNetClientDeploy();
    });
    connect(m_client,&GameClient::rejected,this,[this](const QString &r){ netNote(QString::fromUtf8("主机拒绝接入：%1").arg(r)); });
    connect(m_client,&GameClient::snapshotReceived,this,&MainWindow::applyRemoteSnapshot);
    connect(m_client,&GameClient::errorOccurred,this,[this](const QString &e){ netNote(QString::fromUtf8("联机错误：%1").arg(e)); });
    connect(m_client,&GameClient::disconnected,this,[this]{ netNote(QString::fromUtf8("与主机断开")); });
    m_client->connectTo(parts.at(0),quint16(parts.at(1).toUShort()),Side::Blue);
    netNote(QString::fromUtf8("正在连接 %1 …").arg(addr));
}

void MainWindow::disconnectNet() {
    if (m_lobbyBeacon) { m_lobbyBeacon->deleteLater(); m_lobbyBeacon = nullptr; }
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
    if (m_client && (m_netDeploy || m_deploy || !m_battleStarted)) {
        // 主机已收到双方部署并开战：客户端退出本地部署/等待态，转入联机观战与指挥。
        m_deploy = false;
        m_netDeploy = false;
        m_netDeploySent = true;
        m_battleStarted = true;
        if (m_gl) {
            m_gl->setDeployMode(false);
            m_gl->setDeployPreview(-1);
            m_gl->widget()->unsetCursor();
        }
        if (m_deployHint) m_deployHint->hide();
        if (m_btnPlay) { m_btnPlay->setEnabled(false); m_btnPlay->setLabel(QString::fromUtf8("联机中")); }
        if (m_btnDeploy) m_btnDeploy->setEnabled(false);
        if (m_btnClearDep) m_btnClearDep->setEnabled(false);
        if (m_btnExport) m_btnExport->setEnabled(false);
        applyUiMode();
    }
    m_viewSnap=snap; m_externalSnapshot=true;
    if (m_client && m_gl) m_gl->setViewSide(m_client->side());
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

// 阵营没选定之前，「部署 / 示例 / 清空 / 导出」都保持灰掉。
void MainWindow::refreshDeployButtons() {
    if (m_client != nullptr && !(m_netClient && m_netDeploy && !m_battleStarted && !m_netDeploySent)) {
        if (m_btnDeploy) { m_btnDeploy->setEnabled(false); m_btnDeploy->setLabel(QString::fromUtf8("联机")); }
        if (m_btnAuto) m_btnAuto->setEnabled(false);
        if (m_btnClearDep) m_btnClearDep->setEnabled(false);
        if (m_btnExport) m_btnExport->setEnabled(false);
        if (m_btnSide) m_btnSide->setLabel(QString::fromUtf8("◎ 蓝方 / 联机"));
        return;
    }
    const bool inBattle = m_battleStarted && m_runner && !m_runner->finished();
    const bool ready = m_sideChosen || inBattle;
    if (m_btnDeploy) {
        m_btnDeploy->setEnabled(true);
        m_btnDeploy->setLabel(inBattle
            ? (m_reinforce ? QString::fromUtf8("增援中")
                           : QString::fromUtf8("增援"))
            : (m_deploy ? QString::fromUtf8("部署中")
                        : QString::fromUtf8("部署")));
        m_btnDeploy->setToolTip(inBattle
            ? (m_economy ? QString::fromUtf8("按大类 → 型号选兵，花金钱在自己半场投放")
                         : QString::fromUtf8("经济系统已关，推演中不能增援"))
            : QString::fromUtf8("按大类 → 型号逐级选，选完型号再点地图放置"));
    }
    if (m_btnAuto) m_btnAuto->setEnabled(ready && !inBattle);
    if (m_btnClearDep) m_btnClearDep->setEnabled(ready && !inBattle);
    if (m_btnExport) m_btnExport->setEnabled(ready && !inBattle);
    if (m_btnSide) {
        m_btnSide->setLabel(ready
            ? (m_depSide == Side::Red ? QString::fromUtf8("◉ 红方")
                                      : QString::fromUtf8("◉ 蓝方"))
            : QString::fromUtf8("● 选择阵容"));
        m_btnSide->setToolTip(ready ? QString::fromUtf8("点这里换阵营")
                                    : QString::fromUtf8("先选自己带红方还是蓝方，选完才能部署"));
    }
}

// 阵营菜单：红方 / 蓝方二选一。
void MainWindow::openSideMenu() {
    if (!m_autoPickType.isEmpty()) {   // --clicktest 自检：不弹菜单，直接当红方
        m_sideChosen = true;
        setDeploySide(Side::Red);
        hdTrace("autoPick side: red");
        return;
    }
    QMenu menu(this);
    menu.setToolTipsVisible(true);
    menu.setStyleSheet("QMenu{background:#0f1720;border:1px solid #2b3d4f;color:#cfdae6;padding:6px;}"
                       "QMenu::item{padding:8px 28px 8px 16px;border-radius:4px;}"
                       "QMenu::item:selected{background:#1d3346;}");
    QAction *red = menu.addAction(QString::fromUtf8("红方　左上部署区"));
    QAction *blue = menu.addAction(QString::fromUtf8("蓝方　右下部署区"));
    QAction *picked = menu.exec(QCursor::pos());
    if (picked == nullptr) return;
    const Side s = (picked == red) ? Side::Red : ((picked == blue) ? Side::Blue : m_depSide);
    m_sideChosen = true;
    setDeploySide(s);
    refreshDeployButtons();
    if (m_runner && !m_runner->finished()) {
        m_gl->setViewSide(s);
    } else {
        toggleDeploy();   // 选完阵容直接进部署态，省一次点击
    }
}

// 部署菜单：一级列表，分组标题 + 可直接点的型号。
void MainWindow::buildDeployMenu(QMenu &menu, QString *wantType, QString *wantModel, bool reinforce) {
    struct Cat { const char *type; const char *label; };
    // 先把常规兵种测稳：暂时只开放坦克、装甲、火炮、步兵；其余类型保留在领域层，后续再放出。
    static const Cat cats[] = {
        {"tank","坦克"}, {"armor","装甲"}, {"artillery","火炮"}, {"infantry","步兵"},
        {"atgm","反坦克"}, {"radar","雷达"}, {"aircraft","飞机"},
        {"supply","支援"}
    };
    const WeaponRegistry &reg = WeaponRegistry::instance();
    for (const Cat &c : cats) {
        const QString ty = QString::fromLatin1(c.type);
        const QString head = QString::fromUtf8(c.label);
        if (&c != &cats[0]) menu.addSeparator();   // 分组之间用分隔线，标题在深色样式下容易看不见
        Q_UNUSED(head);
        for (const QString &m : reg.modelsOf(ty)) {
            if (ty == QLatin1String("aircraft") && m != QLatin1String("uav")) continue;   // 飞机不部署：空中打击按钮呼叫轰炸机
            const ModelSpec *spec = reg.find(ty, m);
            if (spec == nullptr) continue;
            QAction *a = menu.addAction(QString::fromUtf8("%1　%2").arg(spec->name).arg(spec->cost));
            QString role = QString::fromUtf8("常规单位");
            if (ty == QLatin1String("tank")) { role = QString::fromUtf8("主战坦克：正面装甲，直射"); }
            else if (ty == QLatin1String("armor")) { role = QString::fromUtf8("装甲车：速度快，机枪/轻炮"); }
            else if (ty == QLatin1String("artillery")) {
                role = (m == QLatin1String("rocket"))
                    ? QString::fromUtf8("固定火箭炮：全图射程，四发，需手动指定目标")
                    : QString::fromUtf8("自行火炮：曲射，射程远");
            }
            else if (ty == QLatin1String("infantry")) { role = QString::fromUtf8("步兵：便宜，近距火力"); }
            else if (ty == QLatin1String("radar")) { role = QString::fromUtf8("雷达：不攻击，远距离探测，唯一能发现密林/为远火点亮的单位之一"); }
            else if (ty == QLatin1String("aircraft")) {
                role = QString::fromUtf8("无人机：便宜、视野 200，能发现密林；不攻击");
            }
            else if (ty == QLatin1String("supply")) { role = QString::fromUtf8("补给车：靠近友军补满弹药，优先找最缺弹的"); }
            a->setToolTip(QString::fromUtf8("%1；射程%2，造价%3").arg(role).arg(int(spec->range)).arg(spec->cost));
            hdTrace(QString("menu action added: %1 / %2").arg(ty).arg(m));
            connect(a, &QAction::triggered, this, [wantType, wantModel, ty, m]{
                hdTrace(QString("action triggered: %1 / %2").arg(ty).arg(m));
                *wantType = ty;
                *wantModel = m;
            });
            // 推演中增援：钱不够的型号直接置灰，别让人点了才看到「金钱不足」
            if (reinforce) {
                const int cash = (m_depSide == Side::Red) ? m_snap.redCash : m_snap.blueCash;
                if (spec->cost > cash) {
                    a->setEnabled(false);
                    a->setText(QString::fromUtf8("%1　%2（余 %3）")
                                   .arg(spec->name).arg(spec->cost).arg(cash));
                }
            }
        }
    }
}

void MainWindow::openDeployMenu(bool reinforce) {
    const bool inBattle = m_battleStarted && m_runner && !m_runner->finished();
    if (!m_sideChosen && !inBattle) {
        netNote(QString::fromUtf8("先选阵容，再部署"));
        return;
    }
    QMenu menu(this);
    menu.setStyleSheet("QMenu{background:#0f1720;border:1px solid #2b3d4f;color:#cfdae6;padding:6px;}"
                       "QMenu::item{padding:7px 26px 7px 14px;border-radius:4px;}"
                       "QMenu::item:selected{background:#1d3346;}"
                       "QMenu::item:disabled{color:#5a6b7c;}"
                       "QMenu::separator{height:1px;background:#22323f;margin:4px 8px;}");
    QString wantType, wantModel;
    buildDeployMenu(menu, &wantType, &wantModel, reinforce);
    if (!m_autoPickType.isEmpty()) {
        wantType = m_autoPickType;
        wantModel = m_autoPickModel;
        hdTrace(QString("autoPick model: %1 / %2").arg(wantType).arg(wantModel));
    } else {
        menu.exec(QCursor::pos());
    }
    hdTrace(QString("menu exec returned: wantType=%1").arg(wantType));
    if (wantType.isEmpty()) return;
    if (wantType != m_selType || wantModel != m_selModel) {
        m_selType = wantType;
        selectModel(wantModel);
    }
    if (reinforce) {
        if (!m_reinforce) toggleReinforce();
    } else if (!m_deploy && !m_reinforce) {
        toggleDeploy();
        if (m_deploy) {
            netNote(QString::fromUtf8("部署模式：在本方绿色网格里点一下放兵，右键删除，放好点「开战」"));
        }
    }
    refreshDeployButtons();
}

// 调试用：把部署菜单弹出来截屏，证明菜单里到底有什么。
void MainWindow::debugShowDeployMenu(const QString &shotPath) {
    m_sideChosen = true;
    m_depSide = Side::Red;
    auto *menu = new QMenu(this);
    menu->setStyleSheet("QMenu{background:#0f1720;border:1px solid #2b3d4f;color:#cfdae6;padding:6px;}"
                        "QMenu::item{padding:7px 26px 7px 14px;border-radius:4px;}"
                        "QMenu::item:selected{background:#1d3346;}"
                        "QMenu::item:disabled{color:#8fa3b8;}");
    QString wantType, wantModel;
    buildDeployMenu(*menu, &wantType, &wantModel, false);
    menu->popup(QPoint(300, 110));
    QTimer::singleShot(800, this, [menu, shotPath]{
        if (QScreen *scr = QGuiApplication::primaryScreen()) {
            scr->grabWindow(0).save(shotPath);
        }
        menu->close();
        qApp->quit();
    });
}

// 选大类：默认取该类第一个型号。
void MainWindow::selectType(const QString &type) {
    const QStringList models = WeaponRegistry::instance().modelsOf(type);
    if (models.isEmpty()) return;
    m_selType = type;
    m_selModel = models.first();
    selectModel(models.first());
}

// 选型号：更新造价、部署预览与绿色格子。
void MainWindow::selectModel(const QString &model) {
    const ModelSpec *spec = WeaponRegistry::instance().find(m_selType, model);
    if (spec == nullptr) return;
    m_selModel = model;
    m_selCost = spec->cost;
    if (m_deploy && m_gl) m_gl->setDeployPreview(unitModelIndex(m_selType, m_selModel));
    rebuildDeployView();
}

// 部署格子只生成当前部署方半场内的格点：红方 x<1000，蓝方 x>=1000。
void MainWindow::refreshDeployCells() {
    std::vector<QVector3D> cells;
    for (int gx=0; gx<kGridCount; ++gx) {
        const double bx=gx*kGridStep+20.0;
        for (int gz=0; gz<kGridCount; ++gz) {
            const double by=gz*kGridStep+20.0;
            // 增援按半场铺格子，初始部署只认角落部署区
            const bool inZone = m_reinforce
                ? (m_depSide == Side::Blue ? bx >= kHalfLine : bx < kHalfLine)
                : inDeployCorner(m_depSide, bx, by);
            if (!inZone) continue;
            if (m_selType == QLatin1String("artillery") && m_selModel == QLatin1String("rocket")
                && !m_field.inOwnBase(m_depSide, Vec2{bx,by})) continue;
            if (m_field.blocked(Vec2{bx,by})) continue;
            cells.push_back(domainToWorld(bx,by));
        }
    }
    m_deployCellsCount = int(cells.size());
    hdTrace(QString("cells=%1 side=%2 reinforce=%3").arg(cells.size()).arg(int(m_depSide)).arg(m_reinforce));
    m_gl->setDeployCells(cells);
}

int MainWindow::spentOn(Side s) const {
    int sum=0;
    for (const auto &d : m_deps) if (d.side==s) sum+=d.cost;
    return sum;
}

void MainWindow::setDeploySide(Side s) {
    m_depSide=s;
    if (m_deploy && m_gl) m_gl->setViewSide(s);   // 脚本/命令行直接指定阵营时也算已选，按钮跟着解锁
    refreshDeployButtons();
    if (m_deploy) { refreshDeployCells(); rebuildDeployView(); focusDeployZone(); }
}

// 把镜头挪到当前部署方的角落，省得进去以后找不到自己的部署区
void MainWindow::focusDeployZone() {
    if (!m_gl) return;
    const double cx = (m_depSide==Side::Red) ? 320.0 : 1680.0;
    m_gl->focusAt(domainToWorld(cx, cx));
    m_gl->setCameraZoom(80.0f);
}

void MainWindow::autoDeploy() {
    struct P { const char *type; const char *model; };
    // 常规兵种自检阵容（8 个作战/支援单位，预算 1800 花掉 1580）；固定火箭炮单独放一辆。
    static const P ps[] = {
        {"tank","medium"}, {"armor","ifv"},
        {"artillery","light"}, {"artillery","rocket"},
        {"infantry","rifle"}, {"radar","short"}, {"aircraft","uav"},
        {"supply","truck"}
    };
    std::vector<QVector3D> cells;
    std::vector<QVector3D> baseCells;
    // 红蓝使用同一组「镜像格」：红 (rx,ry) ↔ 蓝 (2000-rx,2000-ry)，保证自动部署完全对称。
    for (int gx=0; gx<15; ++gx) {
        const double rx = 20.0 + gx * kGridStep;
        for (int gz=0; gz<15; ++gz) {
            const double ry = 20.0 + gz * kGridStep;
            const Vec2 rp{rx, ry}, bp{2000.0 - rx, 2000.0 - ry};
            if (m_field.blocked(rp) || m_field.blocked(bp)) continue;
            const double bx = (m_depSide == Side::Red) ? rx : bp.x;
            const double by = (m_depSide == Side::Red) ? ry : bp.y;
            cells.push_back(domainToWorld(bx, by));
            if (m_field.inOwnBase(m_depSide, Vec2{bx, by})) baseCells.push_back(domainToWorld(bx, by));
        }
    }
    // 只重置当前部署方，另一方的部署与预算保持不动
    const Side s=m_depSide;
    m_deps.erase(std::remove_if(m_deps.begin(), m_deps.end(),
                                [s](const Dep &d){ return d.side==s; }),
                 m_deps.end());
    budgetLeft()=m_budgetCap;
    const int want=qMin(int(sizeof(ps)/sizeof(ps[0])), int(cells.size()));
    int placed=0;
    for (int i=0; i<want; ++i) {
        const auto &p=ps[i];
        const QString ty=QString::fromLatin1(p.type), mo=QString::fromLatin1(p.model);
        const ModelSpec *spec=WeaponRegistry::instance().find(ty,mo);
        const int price=spec?spec->cost:0;
        if (price>budgetLeft()) continue;
        const bool fixedRocket = (ty==QLatin1String("artillery") && mo==QLatin1String("rocket"));
        const QVector3D c = (fixedRocket && !baseCells.empty())
            ? baseCells.front()
            : cells[(size_t(i)*cells.size()/size_t(want))%cells.size()];
        const Vec2 dp=worldToDomain(c); double bx=dp.x, by=dp.y;
        m_deps.push_back({ty,mo,bx,by,spec?spec->maxSpeed:2.0,price,s});
        budgetLeft()-=price;
        ++placed;
    }
    rebuildDeployView();
    m_log->append(QString::fromUtf8("<span style='color:#e0a030'>%1已示例部署 %2 个单位，点「开战」开始推演</span>")
                      .arg(s==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方"))
                      .arg(placed));
}

void MainWindow::toggleDeploy() {
    m_silentSwap = true;   // 换兵不炸
        m_deploy=!m_deploy;
        hdTrace(QString("toggleDeploy -> deploy=%1 side=%2 type=%3 model=%4")
                    .arg(m_deploy).arg(int(m_depSide)).arg(m_selType).arg(m_selModel));
        m_gl->setDeployMode(m_deploy);
        if (m_deploy) {
            if (m_timer->isActive()) { m_timer->stop(); m_btnPlay->setLabel(QString::fromUtf8("开始")); }
            // 保留当前视野：默认只看己方，想看全图自己切「上帝视角」
            m_gl->setViewSide(m_depSide);
            if (m_btnFog) {
                m_btnFog->setLabel(m_gl->fogEnabled() ? QString::fromUtf8("上帝视角")
                                                      : QString::fromUtf8("关闭上帝视角"));
            }
            m_gl->widget()->setCursor(Qt::CrossCursor);
            if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("暂停"));
            if (m_deployHint) m_deployHint->show();
            refreshDeployButtons();
            refreshDeployButtons();
            refreshDeployCells();
            m_gl->setDeployPreview(unitModelIndex(m_selType,m_selModel));
            if (m_battleStarted) {
                refresh();          // 增援：只画正在打的那批单位
                focusDeployZone();
            } else {
                rebuildDeployView();
                focusDeployZone();
            }
        } else {
            m_gl->setDeployPreview(-1);
            refresh();
        }
    }

void MainWindow::debugSetAutoPick(const QString &type, const QString &model) {
    m_autoPickType = type;
    m_autoPickModel = model;
}

// 自检：等价于用户点一次「部署」按钮
void MainWindow::debugClickDeploy() {
    hdTrace("---- clicktest: click 部署 ----");
    if (m_btnDeploy) QMetaObject::invokeMethod(m_btnDeploy, "click", Qt::DirectConnection);
    hdTrace(QString("after click: deploy=%1 cells=%2 deps=%3")
                .arg(m_deploy).arg(m_deployCellsCount).arg(m_deps.size()));
}

void MainWindow::debugClickPlay() {
    hdTrace("---- pausetest: click 开始/暂停 ----");
    if (m_btnPlay) QMetaObject::invokeMethod(m_btnPlay, "click", Qt::DirectConnection);
}

void MainWindow::debugPlayState(const char *tag) {
    const int step = m_runner ? m_runner->stepNo() : -1;
    hdTrace(QString("state %1: step=%2 timerActive=%3 label=%4")
                .arg(QString::fromLatin1(tag)).arg(step)
                .arg(m_timer && m_timer->isActive() ? 1 : 0)
                .arg(m_btnPlay ? m_btnPlay->label() : QString()));
}

void MainWindow::debugPlaceAt(double x, double y) {
    onGroundClick(domainToWorld(x, y));
    hdTrace(QString("after place at (%1,%2): deps=%3").arg(x).arg(y).arg(m_deps.size()));
}

void MainWindow::debugDumpUnits(const char *tag) {
    QStringList ids;
    if (m_runner) for (const auto &u : m_runner->snapshot().units)
        ids << QString("%1(%2hp)").arg(u.id).arg(u.hp);
    hdTrace(QString("units %1: n=%2 [%3] deps=%4 events=%5 battle=%6 runner=%7 step=%8")
                .arg(QString::fromLatin1(tag)).arg(ids.size())
                .arg(ids.join(",")).arg(m_deps.size()).arg(m_eventLog.size())
                .arg(m_battleStarted ? 1 : 0)
                .arg(quintptr(m_runner.get()), 0, 16)
                .arg(m_runner ? m_runner->stepNo() : -1));
    hdTrace(QString("events: %1").arg(m_eventLog.join(QString(" | "))));
}

void MainWindow::debugCamera(double domainX, double domainY, float zoom) {
    if (!m_gl) return;
    m_gl->focusAt(domainToWorld(domainX, domainY));
    m_gl->setCameraZoom(zoom);
}

void MainWindow::debugEnterReinforce() {
    m_sideChosen = true;
    m_depSide = Side::Red;
    m_selType = "infantry";
    selectModel("rifle");
    if (!m_reinforce) toggleReinforce();
    if (m_gl) {
        m_gl->focusAt(domainToWorld(520.0, 780.0));
        m_gl->setCameraZoom(150.0f);
    }
    // 走一遍真实投放路径（和点击地图同一入口），顺带验证金钱扣减与战报
    onGroundClick(domainToWorld(620.0, 900.0));
}

void MainWindow::toggleReinforce() {
    m_silentSwap = true;   // 换兵不炸
        m_reinforce=!m_reinforce;
        m_gl->setDeployMode(m_reinforce);
        if (m_reinforce) {
            if (m_timer->isActive()) { m_timer->stop(); m_btnPlay->setLabel(QString::fromUtf8("继续")); }
            // 保留当前视野：默认只看己方，想看全图自己切「上帝视角」
            m_gl->setViewSide(m_depSide);
            if (m_btnFog) {
                m_btnFog->setLabel(m_gl->fogEnabled() ? QString::fromUtf8("上帝视角")
                                                      : QString::fromUtf8("关闭上帝视角"));
            }
            m_gl->widget()->setCursor(Qt::CrossCursor);
            if (m_deployHint) m_deployHint->show();
            refreshDeployButtons();
            refreshDeployButtons();
            refreshDeployCells();
            m_gl->setDeployPreview(unitModelIndex(m_selType,m_selModel));
            updateDeployHint();
            refresh();
        } else {
            m_gl->setDeployPreview(-1);
            m_gl->widget()->unsetCursor();
            if (m_deployHint) m_deployHint->hide();
            refresh();
            if (m_timer && m_runner && !m_runner->finished()) {
                m_timer->start(250);
                if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("暂停"));
            }
        }
    }

void MainWindow::rebuildDeployView() {
        std::vector<SimUnit> units;
        // 正在推演的单位照常显示：进部署模式只是加个「摆兵」图层，
        // 原来不是「一点部署就把战场清空重新生成」。
        if (m_runner && m_battleStarted) {
            for (const auto &u : m_runner->snapshot().units) {
                SimUnit su;
                su.id=u.id;
                su.pos=domainToWorld(u.pos.x,u.pos.y);
                su.heading=float(u.heading);
                su.model=unitModelIndex(u.type,u.model);
                su.color=(u.side==Side::Red)?QVector3D(0.62f,0.20f,0.16f):QVector3D(0.18f,0.34f,0.62f);
                su.side=u.side; su.targetId=u.targetId;
                su.hp=u.hp; su.maxHp=u.maxHp;
                su.ammo=u.ammo; su.maxAmmo=u.maxAmmo;
                su.type=u.type; su.modelName=u.model;
                if (const ModelSpec *spec = WeaponRegistry::instance().find(u.type, u.model)) {
                    su.sight = float(spec->sight * kWorldPerDomain);
                }
                units.push_back(su);
            }
        }
        int i=0;
        // 开战之后 m_deps 已经被灌进 StepRunner，不再当幽灵单位重画；
        // 否则一进「增援」就在原部署点刷出一排坦克，下一次 refresh 又把它们抹掉。
        for (const auto &d : m_deps) {
            if (m_battleStarted) break;
            SimUnit su;
            su.id=QString("D%1").arg(++i);
            su.pos=domainToWorld(d.x,d.y);
            su.heading=(d.side==Side::Red?45.0f:225.0f);
            su.model=unitModelIndex(d.type,d.model);
            su.color=(d.side==Side::Red)?QVector3D(0.62f,0.20f,0.16f):QVector3D(0.20f,0.36f,0.72f);
            su.side=d.side;
            su.hp=100; su.maxHp=100; su.ammo=8; su.maxAmmo=8;
            su.type=d.type; su.modelName=d.model;
            // 部署幽灵单位同样按型号表填视野；缺省 0 会按旧渲染兜底把迷雾点亮。
            if (const ModelSpec *spec = WeaponRegistry::instance().find(d.type, d.model)) {
                su.sight = float(spec->sight * kWorldPerDomain);
            }
            units.push_back(su);
        }
        if (m_silentSwap && m_gl != nullptr) {
        // 换一拨兵（部署预览→真单位/重开一局）：不让旧 id 集体“阵亡”炸一片
        m_gl->setUnitsSilent();
        m_silentSwap = false;
    }
    m_gl->setUnits(units);
        m_gl->setSelection(m_selection);
        m_gl->requestUpdate();
        const int redN=int(std::count_if(m_deps.begin(), m_deps.end(), [](const Dep &d){ return d.side==Side::Red; }));
        const int blueN=int(m_deps.size())-redN;
        if (m_budgetLabel) {
            m_budgetLabel->setText(QString::fromUtf8("预算 %1（%2）")
                .arg(budgetLeft())
                .arg(m_depSide==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方")));
        }
        if (m_chipStep) m_chipStep->setValue("0");
    if (m_log) {
        // 部署阶段的战报：只统计自己摆的兵，别提想定脚本那批（它们开战才登场）
        m_log->setHtml(QString("<div style='line-height:150%'>"
            "<span style='color:#e0a030;font-weight:bold'>部署中</span>"
            "&nbsp;&nbsp;<span style='color:#e06a5a'>红 %1</span><span style='color:#7f92a5'> · 造价 %2</span>"
            "&nbsp;&nbsp;<span style='color:#5a8ae0'>蓝 %3</span><span style='color:#7f92a5'> · 造价 %4</span>"
            "&nbsp;&nbsp;<span style='color:#8fa3b8'>绿格子里点一下放兵，右键删除己方，脚本预部署的对手不可删；放好点「开战」</span></div>")
            .arg(redN).arg(spentOn(Side::Red)).arg(blueN).arg(spentOn(Side::Blue)));
    }
        if (m_chipRed) m_chipRed->setValue(QString("%1 / %2").arg(redN).arg(spentOn(Side::Red)));
        if (m_chipBlue) m_chipBlue->setValue(QString("%1 / %2").arg(blueN).arg(spentOn(Side::Blue)));
        updateDeployHint();
    }

// 提示条文案：部署模式看剩余预算，增援模式看可用金钱。
void MainWindow::updateDeployHint() {
    if (m_deployHint) {
        const QStringList names={QString::fromUtf8("坦克"),QString::fromUtf8("装甲"),QString::fromUtf8("火炮"),QString::fromUtf8("步兵"),QString::fromUtf8("反坦克"),QString::fromUtf8("雷达"),QString::fromUtf8("飞机"),QString::fromUtf8("补给车")};
        const QStringList types={"tank","armor","artillery","infantry","atgm","radar","aircraft","supply"};
        const int idx=qMax(0,types.indexOf(m_selType));
        const QString sideName = m_depSide==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方");
        const bool fixedRocket = (m_selType == QLatin1String("artillery") && m_selModel == QLatin1String("rocket"));
        const QString rocketTip = fixedRocket
            ? QString::fromUtf8("\n固定火箭炮只能部署在基地圈内；无视野、4 发打完不补弹，靠队友点亮目标")
            : QString();
        if (m_reinforce) {
            const int cash = (m_depSide==Side::Red) ? m_snap.redCash : m_snap.blueCash;
            m_deployHint->setText(QString::fromUtf8("增援模式　当前：%1　待投：%2（%3）　可用金钱 %4\n在%1半场的绿色网格内点击投放；想换兵种就再点一次「增援」")
                .arg(sideName).arg(names.value(idx)).arg(m_selCost).arg(cash) + rocketTip);
        } else {
            m_deployHint->setText(QString::fromUtf8("部署模式　当前：%1　兵种：%2（%3）　剩余预算 %4\n在%1部署区（红方左上、蓝方右下）的绿色网格内点击放置，右键删除；放好后点「开战」\n开战后己方作战单位不会自动移动：右键地面指挥移动、待命/改向，索敌开火仍自动；采矿队会自动前往矿场")
                .arg(sideName).arg(names.value(idx)).arg(m_selCost).arg(budgetLeft()) + rocketTip);
        }
        m_deployHint->adjustSize();
    }
}

void MainWindow::onGroundClick(const QVector3D &g) {
        if (m_airstrikePick) {
            const Vec2 p = worldToDomain(g);
            if (!m_airstrikeHaveStart) {
                m_airstrikeStart = p;
                m_airstrikeHaveStart = true;
                if (m_deployHint) {
                    m_deployHint->setText(QString::fromUtf8("空中打击：点击航线终点（右键取消；起点 (%1, %2)）")
                                              .arg(p.x, 0, 'f', 0).arg(p.y, 0, 'f', 0));
                    m_deployHint->adjustSize();
                    m_deployHint->show();
                }
                return;
            }
            const Vec2 from = m_airstrikeStart;
            const Vec2 to = p;
            m_airstrikePick = false;
            m_airstrikeHaveStart = false;
            if (m_deployHint) m_deployHint->hide();
            if (m_gl) m_gl->widget()->unsetCursor();
            if (std::hypot(to.x - from.x, to.y - from.y) < 150.0) {
                if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>航线太短（至少 150），已取消空中打击</span>"));
                return;
            }
            const bool dbg = (m_uiMode == UiMode::Debug);
            const Side side = dbg ? m_debugViewSide : ((m_client && m_client->isAccepted()) ? m_client->side() : m_depSide);
            Command c;
            c.id = StepRunner::makeCommandId();
            c.side = side;
            c.unitId = QStringLiteral("airstrike");
            c.type = CmdType::Airstrike;
            c.pointX = from.x; c.pointY = from.y;
            c.point2X = to.x; c.point2Y = to.y;
            if (dbg) {
                QString reason;
                const bool ok = m_runner && m_runner->callAirstrike(side, from, to, &reason, true);
                if (m_log) m_log->append(ok
                    ? QString::fromUtf8("<span style='color:#e0a030'>调试空中打击（免费，%1）：(%2,%3) → (%4,%5)</span>")
                          .arg(side == Side::Red ? QString::fromUtf8("红方") : QString::fromUtf8("蓝方"))
                          .arg(from.x,0,'f',0).arg(from.y,0,'f',0).arg(to.x,0,'f',0).arg(to.y,0,'f',0)
                    : QString::fromUtf8("<span style='color:#e06a5a'>空中打击被拒：%1</span>").arg(reason));
            } else if (m_client && m_client->isAccepted()) {
                m_client->sendCommand(c);
                if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e0a030'>空中打击指令已发往主机：(%1,%2) → (%3,%4)</span>")
                    .arg(from.x,0,'f',0).arg(from.y,0,'f',0).arg(to.x,0,'f',0).arg(to.y,0,'f',0));
            } else if (m_runner) {
                const CommandReceipt r = m_runner->submit(c);
                if (m_log) m_log->append(r.accepted
                    ? QString::fromUtf8("<span style='color:#e0a030'>已呼叫空中打击（花费 %1）：(%2,%3) → (%4,%5)</span>")
                          .arg(StepRunner::kAirstrikeCost).arg(from.x,0,'f',0).arg(from.y,0,'f',0).arg(to.x,0,'f',0).arg(to.y,0,'f',0)
                    : QString::fromUtf8("<span style='color:#e06a5a'>空中打击被拒：%1</span>").arg(r.reason));
            }
            return;
        }
        if (!m_deploy && !m_reinforce) return;
        const Vec2 dp=worldToDomain(g); double bx=dp.x, by=dp.y;
        bx=std::floor(bx/kGridStep)*kGridStep+kMapMin;
        by=std::floor(by/kGridStep)*kGridStep+kMapMin;
        const bool rightHalf=(m_depSide==Side::Blue);
        // 增援按半场放（打起来以后哪半边都能补），初始部署只认角落的部署区
        const bool inZone = m_reinforce
            ? (rightHalf ? (bx >= kHalfLine) : (bx < kHalfLine))
            : inDeployCorner(m_depSide, bx, by);
        if (m_selType == QLatin1String("artillery") && m_selModel == QLatin1String("rocket")
            && !m_field.inOwnBase(m_depSide, Vec2{bx,by})) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>固定火箭炮只能部署在基地圈内</span>"));
            return;
        }
        if (!inZone) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>只能放在%1</span>")
                .arg(m_reinforce
                         ? (rightHalf?QString::fromUtf8("蓝方半场"):QString::fromUtf8("红方半场"))
                         : (rightHalf?QString::fromUtf8("蓝方右下角部署区"):QString::fromUtf8("红方左上角部署区"))));
            return;
        }
        if (m_field.blocked(Vec2{bx,by})) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>该位置有障碍，放不下</span>"));
            return;
        }
        if (m_reinforce) {
            // 增援：钱由 StepRunner 管，这里只转发请求并报结果
            if (!m_runner) return;
            const StepRunner::ReinforcementResult r =
                m_runner->requestReinforcement(m_depSide,m_selType,m_selModel,Vec2{bx,by});
            if (r.ok) {
                m_log->append(QString::fromUtf8("<span style='color:#8fd08a'>增援 %1 已投放，余款 %2</span>")
                                  .arg(r.unitId).arg(m_runner->cash(m_depSide)));
            } else {
                m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>增援失败：%1</span>")
                                  .arg(r.reason));
            }
            refresh();
            return;
        }
        if (m_selCost>budgetLeft()) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>预算不足</span>"));
            return;
        }
        // 速度同样取型号表，避免面板另存一套数值
        const ModelSpec *spec=WeaponRegistry::instance().find(m_selType,m_selModel);
        const double speed=spec?spec->maxSpeed:2.0;
        m_deps.push_back({m_selType,m_selModel,bx,by,speed,m_selCost,m_depSide,false});
        budgetLeft()-=m_selCost;
        rebuildDeployView();
    }

void MainWindow::moveTest() {
    selectFirstUnit();
    if (m_selected.isEmpty()) return;
    // 走真实右键指令入口，顺带显示贴地起伏的 A* 路径。
    onGroundOrder(domainToWorld(400.0, 600.0));
}

void MainWindow::onGroundOrder(const QVector3D &world) {
    if (m_deploy) return;
    if (m_selected.isEmpty()) { netNote(QString::fromUtf8("先选中一个单位再右键点地面")); return; }
    double ux=0, uy=0; bool found=false;
    for (const auto &u : m_snap.units) if (u.id==m_selected) { ux=u.pos.x; uy=u.pos.y; found=true; }
    if (!found) return;
    const Vec2 dp=worldToDomain(world); double bx=dp.x, by=dp.y;
    const double dx=bx-ux, dy=by-uy;
    if (dx*dx+dy*dy < 1.0) return;
    // A* 路径提示：先算出实际 waypoints，再下发 MoveTo
    if (m_gl) {
        NavGrid grid(m_field, 40.0, 10.0);
        std::vector<Vec2> path;
        std::vector<QVector3D> worldPath;
        if (grid.findPath(Vec2{ux, uy}, Vec2{bx, by}, path) && !path.empty()) {
            worldPath.push_back(domainToWorld(ux, uy));
            for (const Vec2 &p : path) {
                worldPath.push_back(domainToWorld(p.x, p.y));
            }
        } else {
            worldPath.push_back(domainToWorld(ux, uy));
            worldPath.push_back(world);
        }
        m_gl->setOrderPath(terrainHuggingPath(worldPath), m_selected);
    }
    if (m_targeting) {
        m_targeting = false;
        if (m_gl) { m_gl->setTargetingMode(false); }
        if (m_btnTarget) { m_btnTarget->setLabel(QString::fromUtf8("指定目标")); }
    }
    Command c;
    c.id=StepRunner::makeCommandId();
    c.side=(m_client && m_client->isAccepted()) ? m_client->side() : Side::Red;
    c.unitId=m_selected;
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

// 呼叫空中打击：先检查现金，再进入“点起点 → 点终点”的航线选择；右键或再点按钮取消。
// 截图/回归用：走与按钮+两次地面点击相同的逻辑，呼叫一条固定航线。
void MainWindow::debugAirstrikeTest()
{
    beginAirstrikePick();
    onGroundClick(domainToWorld(650.0, 650.0));
    onGroundClick(domainToWorld(1350.0, 1350.0));
}

void MainWindow::beginAirstrikePick()
{
    if (m_deploy || !m_battleStarted) {
        netNote(QString::fromUtf8("开战后才能呼叫空中打击"));
        return;
    }
    if (m_airstrikePick) { cancelAirstrikePick(); return; }
    const bool dbg = (m_uiMode == UiMode::Debug);
    const Side side = dbg ? m_debugViewSide : ((m_client && m_client->isAccepted()) ? m_client->side() : m_depSide);
    const int cash = (side == Side::Red) ? m_snap.redCash : m_snap.blueCash;
    if (!dbg && cash < StepRunner::kAirstrikeCost) {
        if (m_log) m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>金钱不足：空中打击需要 %1，现有 %2</span>")
                                      .arg(StepRunner::kAirstrikeCost).arg(cash));
        netNote(QString::fromUtf8("金钱不足：空中打击需要 %1，现有 %2").arg(StepRunner::kAirstrikeCost).arg(cash));
        return;
    }
    m_targeting = false;
    if (m_gl) {
        m_gl->setTargetingMode(false);
        m_gl->widget()->setCursor(Qt::CrossCursor);
    }
    if (m_btnTarget) m_btnTarget->setLabel(QString::fromUtf8("指定目标"));
    m_airstrikePick = true;
    m_airstrikeHaveStart = false;
    if (m_deployHint) {
        m_deployHint->setText(dbg
            ? QString::fromUtf8("空中打击（调试免费，当前观察方：%1）：点击航线起点（右键取消）")
                  .arg(side == Side::Red ? QString::fromUtf8("红方") : QString::fromUtf8("蓝方"))
            : QString::fromUtf8("空中打击（花费 %1）：点击航线起点（右键取消）").arg(StepRunner::kAirstrikeCost));
        m_deployHint->adjustSize();
        m_deployHint->show();
    }
    netNote(dbg
        ? QString::fromUtf8("调试空中打击：依次点击航线起点、终点（免费，按当前观察方呼叫轰炸机）")
        : QString::fromUtf8("空中打击：依次点击航线起点、终点，轰炸机将沿红色直线航线轰炸下方敌方地面单位"));
}

void MainWindow::cancelAirstrikePick()
{
    m_airstrikePick = false;
    m_airstrikeHaveStart = false;
    if (m_deployHint) m_deployHint->hide();
    if (m_gl) m_gl->widget()->unsetCursor();
    netNote(QString::fromUtf8("已取消空中打击"));
}

void MainWindow::onGroundRightClick(const QVector3D &g) {
        if (m_airstrikePick) { cancelAirstrikePick(); return; }
        if (!m_deploy) return;
        const Vec2 dp=worldToDomain(g); double bx=dp.x, by=dp.y;
        int best=-1; double bestD=1e18;
        for (size_t i=0;i<m_deps.size();++i) {
            if (m_deps[i].scripted) continue;   // 脚本预部署的对手单位不可删除
            const double dx=m_deps[i].x-bx, dy=m_deps[i].y-by;
            const double d=dx*dx+dy*dy;
            if (d<bestD) { bestD=d; best=int(i); }
        }
        if (best<0 || bestD>60.0*60.0) return;
        if (m_deps[best].side==Side::Red) m_budgetRedLeft+=m_deps[best].cost;
        else m_budgetBlueLeft+=m_deps[best].cost;
        m_deps.erase(m_deps.begin()+best);
        rebuildDeployView();
    }

void MainWindow::clearDeploy() {
        // 只清玩家自己摆的单位；脚本预部署的对手单位保留。
        m_deps.erase(std::remove_if(m_deps.begin(), m_deps.end(),
                                    [](const Dep &d){ return !d.scripted; }), m_deps.end());
        budgetLeft() = m_budgetCap;
        rebuildDeployView();
    }

void MainWindow::exportDeploy() {
        QJsonArray arr;
        for (const auto &d : m_deps) {
            QJsonObject o;
            o["side"]=(d.side==Side::Red?"red":"blue");
            o["type"]=d.type; o["model"]=d.model;
            o["x"]=d.x; o["y"]=d.y; o["speed"]=d.speed;
            o["heading"]=(d.side==Side::Red?45.0:225.0); o["spawnStep"]=0;
            arr.append(o);
        }
        QJsonObject root; root["budget"]=m_budgetCap; root["units"]=arr;
        QFile f(asset("scripts/deployed.json"));
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(root).toJson()); f.close(); }
        m_log->append(QString::fromUtf8("<span style='color:#e0a030'>已导出 %1 个单位（红 %2 / 蓝 %3）</span>")
                          .arg(m_deps.size())
                          .arg(std::count_if(m_deps.begin(), m_deps.end(), [](const Dep &d){ return d.side==Side::Red; }))
                          .arg(std::count_if(m_deps.begin(), m_deps.end(), [](const Dep &d){ return d.side==Side::Blue; })));
    }

void MainWindow::setUiMode(UiMode mode) {
    m_uiMode = mode;
    applyUiMode();
}

// 三种模式只保留各自用得上的顶栏控件：单人摆兵、联机开房/加入、调试重生成。
void MainWindow::applyUiMode() {
    const bool single = (m_uiMode == UiMode::Single);
    const bool net = (m_uiMode == UiMode::Net);
    const bool dbg = (m_uiMode == UiMode::Debug);
    auto vis = [](QWidget *w, bool on) { if (w) w->setVisible(on); };

    const bool netDeploying = net && m_netDeploy && !m_battleStarted && !m_netDeploySent;
    vis(m_btnPlay, single || dbg || net);
    vis(m_btnStep, single || dbg);
    vis(m_btnReset, single || dbg);
    vis(m_btnFog, true);
    vis(m_btnEcon, true);
    vis(m_btnAirstrike, single || net || dbg);
    if (m_btnAirstrike) {
        m_btnAirstrike->setLabel(dbg ? QString::fromUtf8("调试空袭") : QString::fromUtf8("空中打击 250"));
        m_btnAirstrike->setToolTip(dbg
            ? QString::fromUtf8("调试模式：免费呼叫轰炸机，按当前观察方（红/蓝）出动；依次点航线起点、终点")
            : QString::fromUtf8("花 250 现金呼叫一架轰炸机：依次点击航线起点、终点，红色直线航线下方敌方地面单位会被轰炸"));
    }
    vis(m_maxLabel, single || dbg);
    vis(m_spinMaxSteps, single || dbg);

    vis(m_btnSide, false);   // 选方改到独立界面，顶栏不再留换阵营入口
    vis(m_btnDeploy, single || netDeploying);
    vis(m_btnClearDep, single || netDeploying);
    vis(m_btnAuto, false);
    vis(m_btnExport, single || netDeploying);
    vis(m_btnReplay, single);
    vis(m_btnHost, net && !m_netDeploy && !m_battleStarted);
    vis(m_btnJoin, net && !m_netDeploy && !m_battleStarted);
    vis(m_btnOff, net);
    vis(m_btnRegen, dbg);
    vis(m_btnDebugView, dbg);
    vis(m_btnBackCover, dbg);
    vis(m_budgetLabel, single || netDeploying);

    if (m_btnDebugView) {
        m_btnDebugView->setLabel(m_debugViewSide == Side::Red ? QString::fromUtf8("观察蓝方")
                                                              : QString::fromUtf8("观察红方"));
    }
    if (m_modeHint) {
        if (single) {
            m_modeHint->setText(m_sideChosen
                ? QString::fromUtf8("单人：己方作战单位开局静止，右键地面/改向，开火自动；采矿队自动去矿场；补给车点「指定目标」选我方单位，进绿圈补给（10 秒冷却/4 次）；对手 AI 行动")
                : QString::fromUtf8("请在选方界面选择红方或蓝方"));
        } else if (net) {
            if (m_netDeploy && !m_battleStarted && !m_netDeploySent) {
                if (m_netHost) {
                    m_modeHint->setText(m_netBlueDeps.isEmpty()
                        ? QString::fromUtf8("联机部署：手动摆红方，等蓝方发送部署后点「开战」")
                        : QString::fromUtf8("联机部署：蓝方已就绪（%1 个单位）；确认红方部署后点「开战」").arg(m_netBlueDeps.size()));
                } else {
                    m_modeHint->setText(QString::fromUtf8("联机部署：手动摆蓝方（预算 1800），放好后点「发送部署」等待主机"));
                }
            } else if (m_netClient && m_netDeploySent && !m_battleStarted) {
                m_modeHint->setText(QString::fromUtf8("联机：蓝方部署已发送，等待主机开战"));
            } else if (m_battleStarted) {
                m_modeHint->setText(QString::fromUtf8("联机对战：双方作战单位手操移动（右键/改向），开火自动；采矿队自动往返；补给车指定我方单位进绿圈补给（10 秒冷却/4 次）；断开可退出"));
            } else {
                m_modeHint->setText(QString::fromUtf8("开房 / 加入后双方各自手动部署己方单位；开战前按 Esc 返回封面"));
            }
        } else {
            m_modeHint->setText(QString::fromUtf8("双方 AI 同阵容、镜像路线；当前观察：%1（可切换，迷雾保持开启）；「调试空袭」免费，按当前观察方呼叫轰炸机")
                                    .arg(m_debugViewSide == Side::Red ? QString::fromUtf8("红方") : QString::fromUtf8("蓝方")));
        }
    }

    if (m_modeTag) {
        QString text, color, border;
        if (single) {
            text = m_sideChosen
                ? (m_depSide == Side::Red ? QString::fromUtf8("单人模式 · 红方")
                                          : QString::fromUtf8("单人模式 · 蓝方"))
                : QString::fromUtf8("单人模式");
            color = QString::fromUtf8("#ffd27a"); border = QString::fromUtf8("#6a5630");
        }
        else if (net) {
            text = m_netHost ? QString::fromUtf8("联机对战 · 主机（红方）")
                 : (m_netClient ? QString::fromUtf8("联机对战 · 客户端（蓝方）") : QString::fromUtf8("联机对战"));
            color = QString::fromUtf8("#86c8ff"); border = QString::fromUtf8("#2f5674");
        }
        else { text = QString::fromUtf8("调试模式"); color = QString::fromUtf8("#8fe0a8"); border = QString::fromUtf8("#356a45"); }
        m_modeTag->setText(text);
        m_modeTag->setStyleSheet(QStringLiteral("QLabel{color:%1;background:rgba(10,16,22,220);border:1px solid %2;border-radius:4px;padding:5px 12px;font-weight:bold;letter-spacing:1px;}")
                                    .arg(color, border));
    }
}

void MainWindow::startDebugMode() {
    // 调试模式：双方都自动生成完整兵种，直接开战并开全图视野，用于讲解/排障。
    if (!m_gl) return;
    setUiMode(UiMode::Debug);
    m_sideChosen = true;
    m_deploy = false;
    m_gl->setDeployMode(false);
    m_depSide = Side::Red;
    m_debugViewSide = Side::Red;
    m_gl->clearFogMemory();
    m_gl->setViewSide(Side::Red);
    autoDeploy();
    m_depSide = Side::Blue;
    autoDeploy();
    m_depSide = Side::Red;
    m_gl->setViewSide(Side::Red);
    startDeployRun();
    if (m_runner) {
        m_runner->setMaxSteps(m_maxSteps);
    }
    // 调试模式也保持战争迷雾，上帝视角只由顶部按钮手动切换
    m_gl->setFogEnabled(true);
    if (m_btnFog) m_btnFog->setLabel(QString::fromUtf8("己方视角"));
    m_gl->focusAt(domainToWorld(1000.0, 1000.0));
    m_gl->setCameraZoom(130.0f);
    if (m_log) {
        m_log->append(QString::fromUtf8("<span style='color:#8fd08a'>调试模式：双方全兵种已自动生成，直接开战</span>"));
    }
    refresh();
}

void MainWindow::startDeployRun() {
        int ownUnits = 0;
        for (const auto &d : m_deps) {
            if (d.side == m_depSide && !d.scripted) ++ownUnits;
        }
        if (ownUnits == 0) {
            if (m_log) m_log->append(QString::fromUtf8(
                "<span style='color:#e06a5a'>请先手动部署己方单位（至少 1 个）：点上方「部署」选型号，在绿色格子里放兵后再开战</span>"));
            if (m_deployHint) { m_deployHint->show(); updateDeployHint(); }
            return;
        }
        if (m_deps.empty()) return;
        LoadResult base=ScriptLoader::load(asset("scripts/bigmap.json"),m_field);
        LoadResult script;
        script.ok=true;
        script.budget=(base.budget>0?base.budget:m_budgetCap);
        // 逐方处理：该方有手动部署就用部署结果，否则回退到想定脚本里的该方兵力
        for (Side s : {Side::Red, Side::Blue}) {
            bool deployed=false;
            for (const auto &d : m_deps) if (d.side==s) { deployed=true; break; }
            if (deployed) {
                for (const auto &d : m_deps) {
                    if (d.side!=s) continue;
                    ScriptUnit su;
                    su.side=s; su.type=d.type; su.model=d.model;
                    su.x=d.x; su.y=d.y; su.speed=d.speed;
                    su.heading=(s==Side::Red?45.0:225.0); su.spawnStep=0;
                    script.units.push_back(su);
                    // 造价一律按型号表重算，不信任部署时缓存的数字
                    const ModelSpec *spec=WeaponRegistry::instance().find(d.type,d.model);
                    if (spec) (s==Side::Red?script.redCost:script.blueCost)+=spec->cost;
                }
            } else {
                for (const auto &u : base.units) if (u.side==s) script.units.push_back(u);
                (s==Side::Red?script.redCost:script.blueCost)+=
                    (s==Side::Red?base.redCost:base.blueCost);
            }
        }
        // 固定采矿队：每方 3 支，不占预算、不能部署/增援；开局各自去东北角、西南角、中央矿。
        for (Side s : {Side::Red, Side::Blue}) {
            const double bx = (s == Side::Red) ? 300.0 : 1700.0;
            const double by = bx;
            static const double offs[3][2] = {{-90.0, 24.0}, {44.0, -96.0}, {112.0, 96.0}};
            for (int k = 0; k < 3; ++k) {
                ScriptUnit mu;
                mu.side = s;
                mu.type = QStringLiteral("miner");
                mu.model = QStringLiteral("standard");
                mu.x = qBound(70.0, bx + offs[k][0], 1930.0);
                mu.y = qBound(70.0, by + offs[k][1], 1930.0);
                mu.speed = 3.0;
                mu.heading = (s == Side::Red) ? 0.0 : 180.0;
                mu.spawnStep = 0;
                script.units.push_back(mu);
            }
        }
        // 手动部署也要过造价校验：与 ScriptLoader 用同一套型号表数字和同一个上限
        const int cap=script.budget;
        if (cap>0 && (script.redCost>cap || script.blueCost>cap)) {
            m_log->append(QString::fromUtf8("<span style='color:#e06a5a'>造价超限：红方 %1、蓝方 %2，单方上限 %3，无法开战</span>")
                              .arg(script.redCost).arg(script.blueCost).arg(cap));
            return;
        }
        m_deploy=false;
        m_gl->setDeployMode(false);
        if (m_btnDeploy) m_btnDeploy->setLabel(QString::fromUtf8("部署"));
        m_runner.reset(new StepRunner(m_field,script));
        // 单人：玩家一方完全手操（开局静止、右键移动/改向，开火自动），对手仍由 AI 行动；
        // 联机：双方都手操（AI 全关）；调试：双方 AI 自动，保持原样。
        if (m_uiMode == UiMode::Single) {
            m_runner->setManualSide(m_depSide);
        } else if (m_uiMode == UiMode::Net) {
            m_runner->setAiEnabled(false);
        }
        m_runner->setMinerWavesEnabled(true);   // 三路采矿队自动往返 + 阵亡后每路 10 秒补员
        hdTrace(QString("new runner %1 units=%2").arg(quintptr(m_runner.get()), 0, 16)
                    .arg(m_runner->snapshot().units.size()));
        // 这里就换了一套单位（id 会重排），旧 id 快照必须现在清；
        // 放到下面 refresh() 之后清的话，第一帧就会把「旧 id 不见了」当成被击毁，原地炸一片。
        m_silentSwap = true;
    m_lastIds.clear();
        m_lastHp.clear();
        m_lastPos.clear();
        // 先按部署记录算开局现金，再清 m_deps（清完再查会误判双方都没部署，全部走脚本回退）。
        int redStart = m_budgetRedLeft;
        int blueStart = m_budgetBlueLeft;
        {
            bool redDeployed = false, blueDeployed = false;
            for (const auto &d : m_deps) {
                if (d.side == Side::Red) redDeployed = true;
                else blueDeployed = true;
            }
            if (!redDeployed) redStart = qMax(0, script.budget - base.redCost);
            if (!blueDeployed) blueStart = qMax(0, script.budget - base.blueCost);
        }
        m_deps.clear();          // 已经灌进 Runner，留着只会在增援时画出幽灵单位
        m_runner->setSeed(7);
        m_runner->setStartingCash(qMax(0, redStart), qMax(0, blueStart));
        m_runner->setMaxSteps(m_maxSteps);
        hideResultPanel();
        m_runner->setEconomyEnabled(m_economy && m_scriptEconomy);
        m_reinforce=false;
        m_selected.clear();
        m_gl->setFogEnabled(true);
        m_gl->setLaneGuide(true);
        refresh();
        if (m_deployHint) m_deployHint->hide();
        m_gl->widget()->unsetCursor();
        if (m_timer) m_timer->start(250);
        m_battleStarted=true;
        refreshDeployButtons();
        if (m_btnPlay) m_btnPlay->setLabel(QString::fromUtf8("暂停"));
        int redN=0, blueN=0;
        for (const auto &u : script.units) (u.side==Side::Red?redN:blueN)++;
        hdTrace(QString("startRun: script units red=%1 blue=%2 cost=%3/%4 cap=%5")
                    .arg(redN).arg(blueN).arg(script.redCost).arg(script.blueCost).arg(cap));
        if (qEnvironmentVariableIsSet("HD_DEPLOY_DEBUG")) qInfo("deploy: red=%d blue=%d budget=%d", redN, blueN, script.budget);
        netNote(QString::fromUtf8("战斗开始：红方 %1 个单位（造价 %2），蓝方 %3 个单位（造价 %4）")
                    .arg(redN).arg(script.redCost).arg(blueN).arg(script.blueCost));
        if (m_log) {
            if (m_uiMode == UiMode::Single) {
                m_log->append(QString::fromUtf8("<span style='color:#8fd08a'>己方作战单位开局静止：右键地面移动、或用「改向 / 待命 / 指定目标」；索敌与开火自动（固定火箭炮需手动指定目标）。采矿队自动前往三路矿场，每路最多 1 支，阵亡后该路 10 秒补员、不耗经济。补给车：选中后点「指定目标」点我方单位，靠近进入绿圈补满其弹药；每次补满后冷却 10 秒，库存 4 次，回基地补满。</span>"));
            } else if (m_uiMode == UiMode::Net) {
                m_log->append(QString::fromUtf8("<span style='color:#8fd08a'>联机对战：双方作战单位都由玩家手动移动（右键地面 / 改向 / 待命），索敌与开火自动；采矿队自动往返，阵亡后每路 10 秒补员。</span>"));
            } else {
                m_log->append(QString::fromUtf8("<span style='color:#8fa3b8'>调试模式：双方仍由 AI 自动行动，便于观察对局。</span>"));
            }
        }
    }

// 战报第一行的状态文案：打完了直接说谁赢，别只留一句“已结束”
QString MainWindow::stateText() const
{
    const Snapshot &snap = m_externalSnapshot ? m_viewSnap : m_snap;
    if (!snap.finished) return QString::fromUtf8("进行中");
    switch (snap.result) {
    case Result::RedWin:  return QString::fromUtf8("红方胜");
    case Result::BlueWin: return QString::fromUtf8("蓝方胜");
    case Result::Draw:    return QString::fromUtf8("平局");
    default:              return QString::fromUtf8("已结束");
    }
}

void MainWindow::refresh() {
        if (m_deploy) return;
        if (!m_externalSnapshot && !m_runner) return;
        m_snap = m_externalSnapshot ? m_viewSnap : m_runner->snapshot();
        if (int(m_snap.units.size()) != m_lastLoggedUnits) {
            m_lastLoggedUnits = int(m_snap.units.size());
            hdTrace(QString("refresh: units=%1 runner=%2 step=%3 battle=%4")
                        .arg(m_lastLoggedUnits)
                        .arg(quintptr(m_runner.get()), 0, 16)
                        .arg(m_runner ? m_runner->stepNo() : -1)
                        .arg(m_battleStarted ? 1 : 0));
        }
        std::vector<SimUnit> units;
        const Side viewer = m_sideChosen ? m_depSide : Side::Red;
        bool forestReveal = false;
        for (const auto &u : m_snap.units) {
            SimUnit su;
            su.id=u.id;
            su.pos=domainToWorld(u.pos.x,u.pos.y);
            su.heading=float(u.heading);
            su.model=unitModelIndex(u.type,u.model);
            su.color=(u.side==Side::Red)?QVector3D(0.62f,0.20f,0.16f):QVector3D(0.18f,0.34f,0.62f);
            su.side=u.side;
            su.targetId=u.targetId;
            if (u.hasTargetPos) {
                su.targetPos = domainToWorld(u.targetX, u.targetY) + QVector3D(0, 12, 0);
                su.hasTargetPos = true;
            }
            su.inForest = m_field.inDenseForest(Vec2{u.pos.x, u.pos.y});
            su.forestDetected = false;
            if (su.inForest) {
                // 密林：只有雷达车或无人机能发现林中单位；普通目视不算。
                for (const auto &o : m_snap.units) {
                    if (o.side != viewer || o.id == u.id) { continue; }
                    const bool radar = (o.type == QLatin1String("radar"));
                    const bool uav = (o.type == QLatin1String("aircraft") && o.model == QLatin1String("uav"));
                    if (!radar && !uav) continue;
                    const ModelSpec *os = WeaponRegistry::instance().find(o.type, o.model);
                    if (os == nullptr || os->sight <= 0.0) continue;
                    const double dx = o.pos.x - u.pos.x;
                    const double dy = o.pos.y - u.pos.y;
                    if (std::sqrt(dx * dx + dy * dy) <= os->sight) { su.forestDetected = true; break; }
                }
                if (u.side != viewer && su.forestDetected) { forestReveal = true; }
            }
            su.hp=u.hp; su.maxHp=u.maxHp;
            su.ammo=u.ammo; su.maxAmmo=u.maxAmmo;
            su.type=u.type; su.modelName=u.model;
            if (const ModelSpec *spec = WeaponRegistry::instance().find(u.type, u.model)) {
                su.displayName = spec->name;
                su.range = float(spec->range * kWorldPerDomain);
                su.sight = float(spec->sight * kWorldPerDomain);
            }
            if (u.type == QLatin1String("supply")) {
                su.support = float((m_runner ? m_runner->supplyRadius() : 120.0) * kWorldPerDomain);
            }
            su.shotsFired=u.shotsFired;
            units.push_back(su);
        }
        if (m_silentSwap && m_gl != nullptr) {
        // 换一拨兵（部署预览→真单位/重开一局）：不让旧 id 集体“阵亡”炸一片
        m_gl->setUnitsSilent();
        m_silentSwap = false;
    }
    m_gl->setForestReveal(forestReveal);
    m_gl->setUnits(units);
        m_gl->setSelection(m_selection);
        m_gl->requestUpdate();
        QStringList fresh;
        QSet<QString> nowIds;
        QHash<QString,QVector3D> nowPos;
        for (const auto &u : m_snap.units) {
            nowIds.insert(u.id);
            QVector3D wp=domainToWorld(u.pos.x,u.pos.y); wp.setY(5.0f);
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
            "&nbsp;&nbsp;<span style='color:#e0c060'>金 %8（+%10/s）</span><span style='color:#8fa3b8'> · 矿 %12</span>"
            "&nbsp;&nbsp;<span style='color:#5a8ae0'>蓝 %4</span><span style='color:#7f92a5'> · 造价 %5</span>"
            "&nbsp;&nbsp;<span style='color:#e0c060'>金 %9（+%11/s）</span><span style='color:#8fa3b8'> · 矿 %13</span>"
            "&nbsp;&nbsp;<span style='color:#8fa3b8'>%6</span>"
            "&nbsp;&nbsp;<span style='color:#8fa3b8'>单位 %7</span>")
            .arg(m_snap.stepNo).arg(m_snap.redAlive).arg(m_snap.redCost)
            .arg(m_snap.blueAlive).arg(m_snap.blueCost)
            .arg(stateText())
            .arg(m_snap.units.size())
            .arg(m_snap.redCash)
            .arg(m_snap.blueCash)
            .arg(m_snap.redIncome)
            .arg(m_snap.blueIncome)
            .arg(m_snap.redMines)
            .arg(m_snap.blueMines);
        for (const auto &e : m_eventLog)
            html += QString("<br><span style='color:#e06a5a'>交战</span> <span style='color:#c8d2dd'>%1</span>").arg(e.toHtmlEscaped());
        html += "</div>";
        m_log->setHtml(html);
        if (m_chipStep) m_chipStep->setValue(QString::number(m_snap.stepNo));
        if (m_chipRed) m_chipRed->setValue(QString("%1 / %2").arg(m_snap.redAlive).arg(m_snap.redCost));
        if (m_chipBlue) m_chipBlue->setValue(QString("%1 / %2").arg(m_snap.blueAlive).arg(m_snap.blueCost));
        refreshDeployButtons();
        // 空中打击红色航线（双方都看得到；轰炸机离场后自动消失）
        if (m_gl) {
            if (m_snap.hasAirstrike) {
                QVector3D a = domainToWorld(m_snap.airstrikeFromX, m_snap.airstrikeFromY);
                QVector3D b = domainToWorld(m_snap.airstrikeToX, m_snap.airstrikeToY);
                a.setY(terrain::ground(a.x(), a.z()).y() + 0.55f);
                b.setY(terrain::ground(b.x(), b.z()).y() + 0.55f);
                m_gl->setOrderPath({a, b}, QStringLiteral("__airstrike__"));
                m_airstrikeRouteShown = true;
            } else if (m_airstrikeRouteShown) {
                m_gl->setOrderPath({}, QString());
                m_airstrikeRouteShown = false;
            }
        }
        // 打完就弹结算面板；重开一局时自动收起
        if (m_snap.finished && !m_resultShown) {
            showResultPanel(m_snap);
        } else if (m_snap.finished && m_resultShown && m_resultPanel != nullptr) {
            m_resultPanel->raise();   // 悬停提示卡每帧都会 raise，这里抢回最上层
        } else if (!m_snap.finished && m_resultShown) {
            hideResultPanel();
        }
    if (m_reinforce && m_budgetLabel) {
            m_budgetLabel->setText(QString::fromUtf8("金钱 红 %1 · 蓝 %2")
                .arg(m_snap.redCash).arg(m_snap.blueCash));
        }
        updateInfo();
    }

// 结算面板：推演结束后盖在战场中央的一块牌子，说明谁赢、凭什么赢。
// 做成子控件而不是对话框，是为了让用户还能看到背后的战场，截图也好看。
void MainWindow::buildResultPanel() {
    if (m_resultPanel != nullptr) {
        return;
    }
    m_resultDim = new QWidget(this);
    m_resultDim->setObjectName(QStringLiteral("resultDim"));
    m_resultDim->setAttribute(Qt::WA_StyledBackground, true);
    m_resultDim->setStyleSheet(QStringLiteral(
        "QWidget#resultDim{background:rgba(2,6,9,190);}"));
    m_resultDim->hide();

    m_resultPanel = new ResultPanel(this);
    m_resultPanel->setFixedSize(1120, 640);
    m_resultPanel->setContinueCallback([this]{ hideResultPanel(); });
    m_resultPanel->hide();
}

void MainWindow::showResultPanel(const Snapshot &snap) {
    buildResultPanel();
    if (m_resultPanel == nullptr) {
        return;
    }
    m_resultPanel->setResult(snap, m_runner && snap.stepNo >= m_maxSteps);

    // 整块结算牌居中于窗口，先压暗再展开
    const QSize ps = m_resultPanel->size();
    const QRect target((width() - ps.width()) / 2, (height() - ps.height()) / 2,
                       ps.width(), ps.height());
    m_resultShown = true;

    m_resultDim->setGeometry(rect());
    m_resultDim->show();
    m_resultDim->raise();
    auto *dimEffect = new QGraphicsOpacityEffect(m_resultDim);
    dimEffect->setOpacity(0.0);
    m_resultDim->setGraphicsEffect(dimEffect);
    auto *dimAnim = new QPropertyAnimation(dimEffect, "opacity", m_resultDim);
    dimAnim->setDuration(340);
    dimAnim->setStartValue(0.0);
    dimAnim->setEndValue(1.0);
    dimAnim->setEasingCurve(QEasingCurve::OutCubic);
    dimAnim->start(QPropertyAnimation::DeleteWhenStopped);

    m_resultPanel->setGeometry(target.adjusted(86, 46, -86, -46));
    m_resultPanel->show();
    m_resultPanel->raise();
    auto *effect = new QGraphicsOpacityEffect(m_resultPanel);
    effect->setOpacity(0.0);
    m_resultPanel->setGraphicsEffect(effect);
    QTimer::singleShot(160, this, [this, target] {
        if (!m_resultShown || m_resultPanel == nullptr) return;
        auto *opacity = new QPropertyAnimation(m_resultPanel->graphicsEffect(), "opacity", m_resultPanel);
        opacity->setDuration(500);
        opacity->setStartValue(0.0);
        opacity->setEndValue(1.0);
        opacity->setEasingCurve(QEasingCurve::OutCubic);
        auto *expand = new QPropertyAnimation(m_resultPanel, "geometry", m_resultPanel);
        expand->setDuration(620);
        expand->setStartValue(m_resultPanel->geometry());
        expand->setEndValue(target);
        expand->setEasingCurve(QEasingCurve::OutCubic);
        auto *group = new QParallelAnimationGroup(m_resultPanel);
        group->addAnimation(opacity);
        group->addAnimation(expand);
        group->start(QAbstractAnimation::DeleteWhenStopped);
    });
}

void MainWindow::hideResultPanel() {
    m_resultShown = false;
    if (m_resultPanel != nullptr) {
        m_resultPanel->setGraphicsEffect(nullptr);
        m_resultPanel->hide();
    }
    if (m_resultDim != nullptr) {
        m_resultDim->setGraphicsEffect(nullptr);
        m_resultDim->hide();
    }
}

void MainWindow::updateInfo() {        bool found=false;
        for (const auto &u : m_snap.units) {
            if (u.id!=m_selected) continue;
            m_card->setUnit(u);
            if (const ModelSpec *spec = WeaponRegistry::instance().find(u.type, u.model)) {
                m_card->setDisplayName(spec->name);
            }
            found=true;
        }
        if (!found) m_card->clear();
        if (m_mini) {
            m_mini->setSnapshot(m_snap,m_selected);
            double selRange = 0.0;
            double selSight = 0.0;
            double selSupport = 0.0;
            for (const auto &u : m_snap.units) {
                if (u.id != m_selected) { continue; }
                if (u.type == QLatin1String("supply")) {
                    // 补给车只显示绿圈（补给范围），不画蓝圈视野
                    selSupport = m_runner ? m_runner->supplyRadius() : 120.0;
                    break;
                }
                if (const ModelSpec *spec = WeaponRegistry::instance().find(u.type, u.model)) {
                    selRange = spec->range;
                    selSight = spec->sight;
                    // 固定火箭炮射程 1000 超出全图，小地图也不画射程圈（否则会画到图例/经济栏上）。
                    if (u.type == QLatin1String("artillery") && u.model == QLatin1String("rocket")) {
                        selRange = 0.0;
                        selSight = 0.0;
                    }
                }
                break;
            }
            m_mini->setSelectedRange(selRange, selSight, selSupport);
            if (m_gl) {
                QSet<QString> visible;
                for (const auto &u : m_snap.units) {
                    if (m_gl->unitVisibleById(u.id)) visible.insert(u.id);
                }
                m_mini->setVisibleUnits(visible);
                m_mini->setCamera(m_gl->cameraCenter(),m_gl->cameraHalfHeight(),m_gl->cameraYawDegrees());
            }
        }
    }

void MainWindow::stepOnce() {
        if (!m_runner || m_runner->finished()) { m_timer->stop(); m_btnPlay->setLabel("开始"); return; }
        m_runner->step();
        refresh();
        if (m_store && !m_externalSnapshot) {
            if (m_runId<0) m_runId=m_store->beginRun(6,6);
            m_store->appendSnapshot(m_runId,m_snap);
        }
        if (m_server) {
            m_server->broadcastSnapshot(m_snap);
        }
    }

void MainWindow::togglePlay() {
        const bool running = m_timer->isActive();
        if (running) {
            m_timer->stop();
            m_btnPlay->setLabel(QString::fromUtf8("继续"));
        } else {
            m_timer->start(250);
            m_btnPlay->setLabel(QString::fromUtf8("暂停"));
        }
        hdTrace(QString("togglePlay -> running=%1 timerActive=%2")
                    .arg(running ? 0 : 1).arg(m_timer->isActive() ? 1 : 0));
    }

void MainWindow::resetRun() {
        m_selected.clear();
        m_selection.clear();
        if (m_runner) m_runner->reset();
        refresh();
    }

void MainWindow::beginTargetPick() {
    if (m_selected.isEmpty()) {
        netNote(QString::fromUtf8("先选中一个单位，再指定目标"));
        return;
    }
    bool supplySelected = false;
    for (const auto &u : m_snap.units) {
        if (u.id == m_selected && u.type == QLatin1String("supply")) { supplySelected = true; break; }
    }
    m_targeting = true;
    if (m_gl) { m_gl->setTargetingMode(true); }
    if (m_btnTarget) { m_btnTarget->setLabel(supplySelected ? QString::fromUtf8("点我方") : QString::fromUtf8("点敌方")); }
    if (m_deployHint) {
        m_deployHint->setText(supplySelected
            ? QString::fromUtf8("指定补给对象：点击我方单位；补给车会靠近它，进入绿圈后补满弹药")
            : QString::fromUtf8("指定目标：点击敌方单位，蓝色圈为视野，橙色弧线为弹道"));
        m_deployHint->adjustSize();
        m_deployHint->show();
    }
    netNote(supplySelected
        ? QString::fromUtf8("指定补给对象：点击我方单位（右键或空点取消）")
        : QString::fromUtf8("指定目标：点击敌方单位（右键或空点取消）"));
}

void MainWindow::sendTargetCommand(const QString &targetId) {
    const UnitSnapshot *target = nullptr;
    for (const auto &u : m_snap.units) {
        if (u.id == targetId) { target = &u; break; }
    }
    if (target == nullptr) { netNote(QString::fromUtf8("目标不存在")); return; }
    int accepted = 0, rejected = 0;
    QString firstReason;
    for (const QString &unitId : m_selection) {
        Side side = Side::Red;
        bool found = false;
        for (const auto &u : m_snap.units) {
            if (u.id == unitId) { side = u.side; found = true; break; }
        }
        if (!found) { continue; }
        QString unitType;
        for (const auto &u : m_snap.units) if (u.id == unitId) { unitType = u.type; break; }
        const bool isSupply = (unitType == QLatin1String("supply"));
        if (isSupply && target->side != side) {
            firstReason = QString::fromUtf8("补给车只能指定我方单位");
            continue;
        }
        if (!isSupply && target->side == side) {
            firstReason = QString::fromUtf8("目标不是敌方单元");
            continue;
        }
        Command c;
        c.id = StepRunner::makeCommandId();
        c.side = side;
        c.unitId = unitId;
        c.type = CmdType::SetTarget;
        c.targetId = targetId;
        if (m_client && m_client->isAccepted()) {
            m_client->sendCommand(c);
            ++accepted;
            continue;
        }
        if (!m_runner) { continue; }
        const CommandReceipt r = m_runner->submit(c);
        if (r.accepted) { ++accepted; } else { ++rejected; if (firstReason.isEmpty()) firstReason = r.reason; }
    }
    if (accepted == 0) {
        netNote(firstReason.isEmpty() ? QString::fromUtf8("目标指令未生效") : firstReason);
    }
    if (m_gl) { m_gl->setTargetingMode(false); }
    if (m_btnTarget) { m_btnTarget->setLabel(QString::fromUtf8("指定目标")); }
    if (m_deployHint) { m_deployHint->hide(); }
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
