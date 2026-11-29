#pragma once

#include <QMainWindow>

// 主窗口：承载战场视图、单元信息面板、推演控制区与状态报告区四块布局（SRS FR-UI-01）。
// 当前为零号骨架，仅验证工程可构建、可运行。
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override = default;
};
