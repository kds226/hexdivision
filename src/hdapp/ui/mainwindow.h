#pragma once

// 主窗口：装配四块区域并把推演驱动的信号接到各面板。
// 推演以固定节拍推进，一步完成后刷新界面。

#include <QMainWindow>

#include <memory>

#include "core/log.h"
#include "domain/battlefield.h"
#include "domain/command.h"
#include "net/client.h"
#include "net/server.h"
#include "sim/steprunner.h"

class BattleView;
class ControlPanel;
class InfoPanel;
class QTimer;
class ReportPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // 加载脚本并重置推演。失败时把错误写进报告区并返回 false。
    bool loadScript(const QString &path);

    // 命令行截图模式使用：推进若干步后刷新界面。
    void advanceSteps(int count);

    // 选中第一个在场单元，用于截图与演示。
    void selectFirstUnit();

private slots:
    void onStart();
    void onPause();
    void onStep();
    void onReset();
    void onLoadScript();
    void onUnitPicked(const QString &unitId);
    void onTick();
    void onHeadingRequested(double degrees);
    void onHoldRequested();
    void onPickTargetRequested();
    void onClearOverrideRequested();

    // 联机
    void onHostGame();
    void onJoinGame();
    void onDisconnectNet();

private:
    void buildUi();
    void refresh();
    void submitCommand(int type, double heading, const QString &targetId);
    void applyRemoteSnapshot(const Snapshot &snapshot);
    bool isClientMode() const;
    const UnitSnapshot *selectedUnit() const;
    void appendReport(const QString &line);

    BattleView *m_view = nullptr;
    InfoPanel *m_info = nullptr;
    ControlPanel *m_control = nullptr;
    ReportPanel *m_report = nullptr;
    QTimer *m_timer = nullptr;

    Battlefield m_field{2000.0, 1200.0};
    Log m_log{LogLevel::Info};
    std::unique_ptr<StepRunner> m_runner;
    QString m_scriptPath;
    QString m_selectedUnitId;
    bool m_pickingTarget = false;

    GameServer *m_server = nullptr;
    GameClient *m_client = nullptr;
    bool m_hosting = false;
};
