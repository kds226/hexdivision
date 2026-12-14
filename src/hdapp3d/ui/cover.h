#pragma once
#include <QWidget>
#include <QPixmap>
#include <QRect>
#include <QString>

class QTimer;
class QPainter;
class QMouseEvent;
class QResizeEvent;
class QEvent;

// 封面：战场实景底图 + 战术扫描动画 + 模式卡片。
// 当前开放「调试模式」（内部即人机对战），联网对战显示为开发中。
class CoverWindow : public QWidget {
    Q_OBJECT
public:
    enum class Mode { Ai, Single, Net };
    explicit CoverWindow(QWidget *parent = nullptr);

signals:
    void modeChosen(CoverWindow::Mode mode);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void choose(Mode mode);
    void layoutCards();
    void drawBackground(QPainter &p);
    void drawTitle(QPainter &p, qreal alpha);
    void drawCards(QPainter &p, qreal alpha);
    void drawHud(QPainter &p);
    void drawRadar(QPainter &p);
    void drawParticles(QPainter &p);

    QPixmap m_bg;
    QTimer *m_anim = nullptr;
    qreal m_time = 0.0;
    int m_hover = -1;
    QRect m_cardRect[2];
    QString m_hint;
    qreal m_hintLife = 0.0;
};
