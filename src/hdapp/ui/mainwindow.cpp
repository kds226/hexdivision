#include "ui/mainwindow.h"

#include <QFileDialog>
#include <QInputDialog>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "sim/scriptloader.h"
#include "ui/battleview.h"
#include "ui/panels.h"
#include "ui/theme.h"

namespace {

constexpr int kStepIntervalMs = 60;  // 界面演示节拍，约每秒 16 步

}  // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QString::fromUtf8("可视化兵力部署与推演仿真系统"));
    resize(1280, 720);

    m_log.setLevel(LogLevel::Info);

    // 默认想定的障碍物。后续由想定文件提供。
    m_field.setObstacles({Rect{760.0, 300.0, 120.0, 260.0},
                          Rect{1000.0, 700.0, 160.0, 120.0},
                          Rect{1300.0, 240.0, 100.0, 200.0}});

    buildUi();
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi() {
    auto *central = new QWidget(this);
    auto *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(1);

    m_control = new ControlPanel(central);
    outer->addWidget(m_control);

    auto *middle = new QWidget(central);
    auto *middleLayout = new QHBoxLayout(middle);
    middleLayout->setContentsMargins(0, 0, 0, 0);
    middleLayout->setSpacing(1);

    m_view = new BattleView(middle);
    m_view->setField(m_field);
    m_info = new InfoPanel(middle);
    m_info->setFixedWidth(300);

    middleLayout->addWidget(m_view, 1);
    middleLayout->addWidget(m_info, 0);
    outer->addWidget(middle, 1);

    m_report = new ReportPanel(central);
    m_report->setFixedHeight(160);
    outer->addWidget(m_report);

    setCentralWidget(central);
    statusBar()->showMessage(QString::fromUtf8("就绪，请先载入脚本"));

    // 联机菜单
    QMenu *netMenu = menuBar()->addMenu(QString::fromUtf8("联机"));
    QAction *hostAction = netMenu->addAction(QString::fromUtf8("作为主机开房…"));
    QAction *joinAction = netMenu->addAction(QString::fromUtf8("作为客户端加入…"));
    netMenu->addSeparator();
    QAction *disconnectAction = netMenu->addAction(QString::fromUtf8("断开联机"));

    connect(hostAction, &QAction::triggered, this, &MainWindow::onHostGame);
    connect(joinAction, &QAction::triggered, this, &MainWindow::onJoinGame);
    connect(disconnectAction, &QAction::triggered, this, &MainWindow::onDisconnectNet);

    m_timer = new QTimer(this);
    m_timer->setInterval(kStepIntervalMs);

    connect(m_control, &ControlPanel::startRequested, this, &MainWindow::onStart);
    connect(m_control, &ControlPanel::pauseRequested, this, &MainWindow::onPause);
    connect(m_control, &ControlPanel::stepRequested, this, &MainWindow::onStep);
    connect(m_control, &ControlPanel::resetRequested, this, &MainWindow::onReset);
    connect(m_control, &ControlPanel::loadScriptRequested, this, &MainWindow::onLoadScript);
    connect(m_view, &BattleView::unitPicked, this, &MainWindow::onUnitPicked);
    connect(m_info, &InfoPanel::headingRequested, this, &MainWindow::onHeadingRequested);
    connect(m_info, &InfoPanel::holdRequested, this, &MainWindow::onHoldRequested);
    connect(m_info, &InfoPanel::pickTargetRequested, this, &MainWindow::onPickTargetRequested);
    connect(m_info, &InfoPanel::clearOverrideRequested, this,
            &MainWindow::onClearOverrideRequested);
    connect(m_timer, &QTimer::timeout, this, &MainWindow::onTick);
}

bool MainWindow::loadScript(const QString &path) {
    const LoadResult script = ScriptLoader::load(path, m_field);
    if (!script.ok) {
        for (const ScriptError &error : script.errors) {
            appendReport(QString::fromUtf8("脚本错误：") + error.message);
        }
        m_report->appendLine(QString::fromUtf8("载入失败，保留原战场"));
        return false;
    }

    m_scriptPath = path;
    m_runner = std::unique_ptr<StepRunner>(new StepRunner(m_field, script, &m_log));
    m_runner->setSeed(12345);
    m_timer->stop();
    m_control->setRunning(false);
    m_info->clear();

    appendReport(QString::fromUtf8("脚本已载入：红方造价 %1，蓝方造价 %2，上限 %3")
                     .arg(script.redCost)
                     .arg(script.blueCost)
                     .arg(script.budget));
    refresh();
    return true;
}

void MainWindow::onLoadScript() {
    const QString path = QFileDialog::getOpenFileName(
        this, QString::fromUtf8("选择脚本"), QString(), QStringLiteral("JSON (*.json)"));
    if (!path.isEmpty()) {
        loadScript(path);
    }
}

void MainWindow::onStart() {
    if (!m_runner) {
        onLoadScript();
        if (!m_runner) {
            return;
        }
    }
    m_control->setRunning(true);
    m_timer->start();
}

void MainWindow::onPause() {
    m_timer->stop();
    m_control->setRunning(false);
    appendReport(QString::fromUtf8("推演已暂停"));
}

void MainWindow::onStep() {
    if (!m_runner) {
        onLoadScript();
        if (!m_runner) {
            return;
        }
    }
    m_runner->step();
    refresh();
}

void MainWindow::onReset() {
    m_timer->stop();
    m_control->setRunning(false);
    if (m_runner) {
        m_runner->reset();
    }
    m_report->clearReport();
    m_info->clear();
    if (!m_scriptPath.isEmpty()) {
        loadScript(m_scriptPath);
    } else {
        refresh();
    }
}

void MainWindow::onUnitPicked(const QString &unitId) {
    if (!m_runner) {
        return;
    }
    const Snapshot s = m_runner->snapshot();
    const UnitSnapshot *picked = nullptr;
    for (const UnitSnapshot &u : s.units) {
        if (u.id == unitId) {
            picked = &u;
            break;
        }
    }
    if (picked == nullptr) {
        return;
    }

    // 指定目标模式：这一下点选用来选目标，不改变当前选中的单元
    if (m_pickingTarget) {
        m_pickingTarget = false;
        statusBar()->showMessage(QString::fromUtf8("就绪"));
        submitCommand(static_cast<int>(CmdType::SetTarget), 0.0, picked->id);
        return;
    }

    m_selectedUnitId = unitId;
    m_info->showUnit(*picked);
    m_info->setCommandEnabled(picked->state != UnitState::Dead);
}

const UnitSnapshot *MainWindow::selectedUnit() const {
    if (!m_runner || m_selectedUnitId.isEmpty()) {
        return nullptr;
    }
    const Snapshot s = m_runner->snapshot();
    for (const UnitSnapshot &u : s.units) {
        if (u.id == m_selectedUnitId) {
            static UnitSnapshot cache;
            cache = u;
            return &cache;
        }
    }
    return nullptr;
}

void MainWindow::submitCommand(int type, double heading, const QString &targetId) {
    const UnitSnapshot *unit = selectedUnit();
    if (unit == nullptr) {
        appendReport(QString::fromUtf8("请先选中一个在场单元"));
        return;
    }

    Command command;
    command.id = StepRunner::makeCommandId();
    command.side = unit->side;
    command.unitId = unit->id;
    command.type = static_cast<CmdType>(type);
    command.heading = heading;
    command.targetId = targetId;

    if (isClientMode()) {
        command.side = m_client->side();
        m_client->sendCommand(command);
        appendReport(QString::fromUtf8("指令 %1 已发送给主机").arg(command.id));
        return;
    }
    if (m_runner == nullptr) {
        return;
    }

    const CommandReceipt receipt = m_runner->submit(command);
    if (receipt.accepted) {
        appendReport(QString::fromUtf8("指令 %1 已接受，将于第 %2 步生效")
                         .arg(command.id)
                         .arg(receipt.appliedStep));
    } else {
        appendReport(QString::fromUtf8("指令 %1 被拒绝：%2").arg(command.id, receipt.reason));
    }
}

void MainWindow::onHeadingRequested(double degrees) {
    submitCommand(static_cast<int>(CmdType::SetHeading), degrees, QString());
}

void MainWindow::onHoldRequested() {
    submitCommand(static_cast<int>(CmdType::Hold), 0.0, QString());
}

void MainWindow::onPickTargetRequested() {
    if (selectedUnit() == nullptr) {
        appendReport(QString::fromUtf8("请先选中一个在场单元"));
        return;
    }
    m_pickingTarget = true;
    statusBar()->showMessage(QString::fromUtf8("请点击战场上的敌方单元作为目标"));
}

void MainWindow::onClearOverrideRequested() {
    submitCommand(static_cast<int>(CmdType::ClearOverride), 0.0, QString());
}

void MainWindow::onTick() {
    if (!m_runner) {
        m_timer->stop();
        return;
    }
    m_runner->step();
    refresh();
}

void MainWindow::advanceSteps(int count) {
    if (!m_runner) {
        return;
    }
    for (int i = 0; i < count && !m_runner->finished(); ++i) {
        m_runner->step();
    }
    refresh();
}

void MainWindow::selectFirstUnit() {
    if (!m_runner) {
        return;
    }
    const Snapshot s = m_runner->snapshot();
    if (s.units.isEmpty()) {
        return;
    }
    m_view->selectUnit(s.units.first().id);
}

void MainWindow::refresh() {
    if (!m_runner) {
        return;
    }

    const Snapshot s = m_runner->snapshot();
    m_view->applySnapshot(s);

    // 指令执行回执
    for (const CommandReceipt &receipt : m_runner->takeReceipts()) {
        if (receipt.accepted) {
            appendReport(QString::fromUtf8("指令 %1 已在第 %2 步生效")
                             .arg(receipt.id)
                             .arg(receipt.appliedStep));
        } else {
            appendReport(
                QString::fromUtf8("指令 %1 未执行：%2").arg(receipt.id, receipt.reason));
        }
    }

    // 选中单元失效后清理状态
    if (!m_selectedUnitId.isEmpty()) {
        bool stillAlive = false;
        for (const UnitSnapshot &u : s.units) {
            if (u.id == m_selectedUnitId) {
                stillAlive = true;
                m_info->showUnit(u);
                break;
            }
        }
        if (!stillAlive) {
            m_selectedUnitId.clear();
            m_info->clear();
            m_info->setCommandEnabled(false);
        }
    }
    m_control->setStepNo(s.stepNo);
    m_control->setFinished(s.finished);
    m_report->appendLine(m_runner->reportText());

    // 主机模式把快照广播给客户端
    if (m_hosting && m_server != nullptr) {
        m_server->broadcastSnapshot(s);
    }

    if (s.finished) {
        m_timer->stop();
        m_control->setRunning(false);
        statusBar()->showMessage(QString::fromUtf8("推演结束"));
    } else {
        statusBar()->showMessage(QString::fromUtf8("第 %1 步，红方 %2 / 蓝方 %3")
                                     .arg(s.stepNo)
                                     .arg(s.redAlive)
                                     .arg(s.blueAlive));
    }
}

bool MainWindow::isClientMode() const {
    return m_client != nullptr && m_client->isAccepted();
}

// 作为主机开房：本机继续跑推演，每步把快照广播出去。
void MainWindow::onHostGame() {
    if (isClientMode()) {
        QMessageBox::information(this, QString::fromUtf8("联机"),
                                 QString::fromUtf8("客户端模式下不能开房，请先断开"));
        return;
    }
    if (m_hosting) {
        QMessageBox::information(this, QString::fromUtf8("联机"),
                                 QString::fromUtf8("已经在开房状态"));
        return;
    }

    bool ok = false;
    const int port = QInputDialog::getInt(this, QString::fromUtf8("作为主机开房"),
                                          QString::fromUtf8("监听端口"), 45454, 1024, 65535, 1, &ok);
    if (!ok) {
        return;
    }

    m_server = new GameServer(this);
    if (!m_server->listen(static_cast<quint16>(port))) {
        appendReport(QString::fromUtf8("监听端口 %1 失败").arg(port));
        delete m_server;
        m_server = nullptr;
        return;
    }

    connect(m_server, &GameServer::commandReceived, this, [this](const Command &command) {
        if (!m_runner) {
            return;
        }
        const CommandReceipt receipt = m_runner->submit(command);
        m_server->broadcastReceipt(receipt);
        appendReport(QString::fromUtf8("远端指令 %1 %2")
                         .arg(receipt.id, receipt.accepted ? QString::fromUtf8("已接受")
                                                           : receipt.reason));
    });

    connect(m_server, &GameServer::clientCountChanged, this, [this](int count) {
        statusBar()->showMessage(QString::fromUtf8("联机中，%1 个客户端").arg(count));
    });

    m_hosting = true;
    appendReport(QString::fromUtf8("已开房，监听端口 %1").arg(m_server->serverPort()));
    statusBar()->showMessage(QString::fromUtf8("主机模式，等待客户端接入"));
}

// 作为客户端加入：本机不再跑推演，只渲染主机下发的快照。
void MainWindow::onJoinGame() {
    if (m_hosting) {
        QMessageBox::information(this, QString::fromUtf8("联机"),
                                 QString::fromUtf8("主机模式下不能作为客户端加入，请先断开"));
        return;
    }

    bool ok = false;
    const QString address = QInputDialog::getText(
        this, QString::fromUtf8("作为客户端加入"), QString::fromUtf8("主机地址与端口"),
        QLineEdit::Normal, QStringLiteral("127.0.0.1:45454"), &ok);
    if (!ok || address.isEmpty()) {
        return;
    }

    const QStringList parts = address.split(QLatin1Char(':'));
    if (parts.size() != 2) {
        appendReport(QString::fromUtf8("地址格式应为 主机:端口"));
        return;
    }

    m_timer->stop();
    m_control->setRunning(false);

    m_client = new GameClient(this);
    connect(m_client, &GameClient::accepted, this, [this]() {
        appendReport(QString::fromUtf8("已接入主机，本端指挥%1")
                         .arg(m_client->side() == Side::Red ? QString::fromUtf8("红方")
                                                            : QString::fromUtf8("蓝方")));
        statusBar()->showMessage(QString::fromUtf8("客户端模式"));
    });
    connect(m_client, &GameClient::rejected, this, [this](const QString &reason) {
        appendReport(QString::fromUtf8("主机拒绝接入：%1").arg(reason));
    });
    connect(m_client, &GameClient::snapshotReceived, this, &MainWindow::applyRemoteSnapshot);
    connect(m_client, &GameClient::receiptReceived, this,
            [this](const CommandReceipt &receipt) {
                appendReport(QString::fromUtf8("指令 %1 %2")
                                 .arg(receipt.id, receipt.accepted
                                                      ? QString::fromUtf8("已生效")
                                                      : receipt.reason));
            });
    connect(m_client, &GameClient::disconnected, this, [this]() {
        appendReport(QString::fromUtf8("与主机断开"));
    });

    m_client->connectTo(parts.at(0), static_cast<quint16>(parts.at(1).toUShort()), Side::Blue);
    appendReport(QString::fromUtf8("正在连接 %1 …").arg(address));
}

void MainWindow::onDisconnectNet() {
    if (m_server != nullptr) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    if (m_client != nullptr) {
        m_client->disconnectFromHost();
        m_client->deleteLater();
        m_client = nullptr;
    }
    m_hosting = false;
    appendReport(QString::fromUtf8("已断开联机"));
    statusBar()->showMessage(QString::fromUtf8("就绪"));
}

// 客户端收到快照后只做渲染，不本地推演。
void MainWindow::applyRemoteSnapshot(const Snapshot &snapshot) {
    m_view->applySnapshot(snapshot);
    m_control->setStepNo(snapshot.stepNo);
    m_control->setFinished(snapshot.finished);
    m_report->appendLine(
        QString::fromUtf8("第 %1 步　红方 %2 / 蓝方 %3")
            .arg(snapshot.stepNo)
            .arg(snapshot.redAlive)
            .arg(snapshot.blueAlive));
    if (snapshot.finished) {
        statusBar()->showMessage(QString::fromUtf8("推演结束"));
    }
}

void MainWindow::appendReport(const QString &line) {
    m_report->appendLine(line);
}
