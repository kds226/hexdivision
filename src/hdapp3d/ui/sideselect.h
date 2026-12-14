#pragma once
#include <QWidget>
#include <QRectF>
#include <QString>
#include "domain/types.h"

class QTimer;

// 单人模式选方界面：先选红/蓝，再进入部署；另一方按脚本预部署。
class SideSelect : public QWidget {
    Q_OBJECT
public:
    explicit SideSelect(QWidget *parent = nullptr);

signals:
    void sideChosen(Side side);
    void backRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRectF redCard() const;
    QRectF blueCard() const;
    QRectF backRect() const;
    void choose(Side side);

    QTimer *m_anim = nullptr;
    qreal m_time = 0.0;
    int m_hover = 0;      // 0 无 / 1 红 / 2 蓝
    bool m_backHover = false;
    bool m_leaving = false;
};
