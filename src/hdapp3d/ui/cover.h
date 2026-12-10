#pragma once
#include <QWidget>
#include <QLabel>
#include "ui/widgets.h"

// 封面：一张占位图 + 三个模式入口。
// 目前只有「单人模拟」接进战场，人机对战与联网对战先给提示占位。
class CoverWindow : public QWidget {
    Q_OBJECT
public:
    enum class Mode { Ai, Single, Net };
    explicit CoverWindow(QWidget *parent = nullptr);
signals:
    void modeChosen(CoverWindow::Mode mode);
private:
    void choose(Mode mode);
    QLabel *m_note = nullptr;
};
