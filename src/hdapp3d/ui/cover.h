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
// 三个独立入口：单人模式、联机对战、调试模式。
class CoverWindow : public QWidget {
    Q_OBJECT
public:
    enum class Mode { Single, Net, Debug };
    explicit CoverWindow(QWidget *parent = nullptr);
    void reopen();   // 从联机大厅退出时重新显示封面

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
    QRect m_cardRect[3];
    QString m_hint;
    qreal m_hintLife = 0.0;
    bool m_leaving = false;
    bool m_emitted = false;
    qreal m_leaveT = 0.0;
    Mode m_leaveMode = Mode::Single;
};
