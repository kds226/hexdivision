#pragma once
#include <QWidget>
#include <functional>
#include "domain/snapshot.h"

// 结算牌：封面风格的整块战术报告，直接绘制以保证大字号与排版。
class ResultPanel : public QWidget {
public:
    explicit ResultPanel(QWidget *parent = nullptr);

    void setResult(const Snapshot &snapshot, bool timeout);
    void setContinueCallback(std::function<void()> callback) { m_onContinue = std::move(callback); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QRectF continueRect() const;
    void drawTeamCard(QPainter &p, const QRectF &r, bool red, bool winner) const;

    Snapshot m_snap;
    bool m_timeout = false;
    bool m_hoverContinue = false;
    std::function<void()> m_onContinue;
};
