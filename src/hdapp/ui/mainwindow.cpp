#include "ui/mainwindow.h"

#include <QFileDialog>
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

    m_timer = new QTimer(this);
    m_timer->setInterval(kStepIntervalMs);

    connect(m_control, &ControlPanel::startRequested, this, &MainWindow::onStart);
    connect(m_control, &ControlPanel::pauseRequested, this, &MainWindow::onPause);
    connect(m_control, &ControlPanel::stepRequested, this, &MainWindow::onStep);
    connect(m_control, &ControlPanel::resetRequested, this, &MainWindow::onReset);
    connect(m_control, &ControlPanel::loadScriptRequested, this, &MainWindow::onLoadScript);
    connect(m_view, &BattleView::unitPicked, this, &MainWindow::onUnitPicked);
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
    for (const UnitSnapshot &u : s.units) {
        if (u.id == unitId) {
            m_info->showUnit(u);
            return;
        }
    }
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
    m_control->setStepNo(s.stepNo);
    m_control->setFinished(s.finished);
    m_report->appendLine(m_runner->reportText());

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

void MainWindow::appendReport(const QString &line) {
    m_report->appendLine(line);
}
