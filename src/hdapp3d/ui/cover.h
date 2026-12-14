#pragma once
#include <QWidget>
#include <QPixmap>
#include <QRect>
#include <QPointF>
#include <QString>

class QTimer;
class QMovie;
class QPainter;
class QMouseEvent;
class QKeyEvent;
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
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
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
    void drawHexGrid(QPainter &p);
    void drawFrame(QPainter &p);
    void drawIntro(QPainter &p);
    void drawTacticalRoutes(QPainter &p);
    void drawTransition(QPainter &p);
    void beginEnter(Mode mode);

    QPixmap m_bg;
    QPixmap m_movieFrame;
    class QMovie *m_movie = nullptr;
    QTimer *m_anim = nullptr;
    qreal m_time = 0.0;
    int m_hover = -1;
    QPointF m_mouse;
    QRect m_cardRect[2];
    QString m_hint;
    qreal m_hintLife = 0.0;
    bool m_leaving = false;
    bool m_emitted = false;
    qreal m_leaveT = 0.0;
    Mode m_leaveMode = Mode::Single;
};
