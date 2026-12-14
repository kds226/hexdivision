#pragma once
#include <QWidget>
#include <QLabel>
#include "ui/widgets.h"

// 封面：一张占位图 + 模式入口。
// 当前只有「调试模式」接进战场（内部即人机对战），联网对战暂未开放。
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
