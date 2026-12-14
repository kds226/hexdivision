#include "ui/resultpanel.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <cmath>

namespace {
const QColor kGold(232, 196, 122);
const QColor kGoldBright(248, 222, 168);
const QColor kIvory(239, 230, 210);
const QColor kMuted(143, 168, 179);
const QColor kDim(95, 122, 134);
const QColor kRed(224, 112, 94);
const QColor kBlue(109, 155, 234);

QFont latin(int px, bool bold = true, qreal spacing = 0.0)
{
    QFont f(QStringLiteral("Rajdhani"));
    f.setPixelSize(px);
    f.setWeight(bold ? QFont::Bold : QFont::Normal);
    if (spacing > 0.0) f.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
    return f;
}

QFont chinese(int px, bool bold = false, const char *family = "Microsoft YaHei")
{
    QFont f(QString::fromLatin1(family));
    f.setPixelSize(px);
    f.setWeight(bold ? QFont::Bold : QFont::Normal);
    return f;
}

QFont display(int px)
{
    QFont f(QStringLiteral("ZCOOL QingKe HuangYou"));
    f.setPixelSize(px);
    return f;
}

QColor cellValueColor(bool winner, int index)
{
    if (winner && index == 0) return kGoldBright;
    return kIvory;
}
}

ResultPanel::ResultPanel(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);
}

void ResultPanel::setResult(const Snapshot &snapshot, bool timeout)
{
    m_snap = snapshot;
    m_timeout = timeout;
    update();
}

QRectF ResultPanel::continueRect() const
{
    return QRectF(width() - 56.0 - 220.0, height() - 42.0 - 48.0, 220.0, 48.0);
}

void ResultPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const qreal W = width();
    const qreal H = height();
    const bool redWin = m_snap.result == Result::RedWin;
    const bool blueWin = m_snap.result == Result::BlueWin;
    const bool draw = !redWin && !blueWin;
    const QColor winColor = redWin ? kRed : (blueWin ? kBlue : kGold);
    const QString title = redWin ? QString::fromUtf8("红方胜利")
                                 : (blueWin ? QString::fromUtf8("蓝方胜利") : QString::fromUtf8("平局"));
    const QString tag = redWin ? QStringLiteral("RED VICTORY")
                               : (blueWin ? QStringLiteral("BLUE VICTORY") : QStringLiteral("DRAW"));

    // 底板：暗色渐变 + 细网格 + 胜方色调的柔光
    QPainterPath panelPath;
    panelPath.addRoundedRect(QRectF(0.5, 0.5, W - 1.0, H - 1.0), 12.0, 12.0);
    p.save();
    p.setClipPath(panelPath);
    QLinearGradient bg(0, 0, W, H);
    bg.setColorAt(0.0, QColor(9, 25, 33, 249));
    bg.setColorAt(0.55, QColor(6, 17, 23, 250));
    bg.setColorAt(1.0, QColor(4, 11, 16, 252));
    p.fillRect(rect(), bg);

    QRadialGradient glow(W * (redWin ? 0.18 : 0.82), 0.0, H * 0.95);
    glow.setColorAt(0.0, QColor(winColor.red(), winColor.green(), winColor.blue(), 34));
    glow.setColorAt(1.0, QColor(winColor.red(), winColor.green(), winColor.blue(), 0));
    p.fillRect(rect(), glow);
    QRadialGradient glow2(W * 0.5, H * 1.05, W * 0.55);
    glow2.setColorAt(0.0, QColor(232, 196, 122, 18));
    glow2.setColorAt(1.0, QColor(232, 196, 122, 0));
    p.fillRect(rect(), glow2);

    p.setPen(QPen(QColor(80, 140, 156, 18), 1.0));
    for (int x = 0; x < int(W); x += 56) p.drawLine(x, 0, x, int(H));
    for (int y = 0; y < int(H); y += 56) p.drawLine(0, y, int(W), y);

    // 右上角低亮度雷达，呼应封面
    const QPointF radar(W - 146.0, 126.0);
    const qreal R = 120.0;
    p.setBrush(Qt::NoBrush);
    for (int i = 1; i <= 4; ++i) {
        p.setPen(QPen(QColor(88, 184, 202, 20), 1.0));
        p.drawEllipse(radar, R * i / 4.0, R * i / 4.0);
    }
    p.setPen(QPen(QColor(88, 184, 202, 26), 1.0));
    p.drawLine(QPointF(radar.x() - R, radar.y()), QPointF(radar.x() + R, radar.y()));
    p.drawLine(QPointF(radar.x(), radar.y() - R), QPointF(radar.x(), radar.y() + R));
    p.restore();

    // 外框：金色左侧竖条、细边、四角角标
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(61, 95, 112), 1.0));
    p.drawRoundedRect(QRectF(0.5, 0.5, W - 1.0, H - 1.0), 12.0, 12.0);
    p.setPen(Qt::NoPen);
    p.setBrush(kGold);
    QPainterPath leftBar;
    leftBar.addRoundedRect(QRectF(0.0, 12.0, 4.0, H - 24.0), 2.0, 2.0);
    p.drawPath(leftBar);
    p.setBrush(kGold);
    p.setPen(Qt::NoPen);
    const qreal cm = 26.0;
    const qreal cl = 22.0;
    p.setPen(QPen(QColor(232, 196, 122, 150), 1.1));
    p.drawLine(QPointF(W - cm - cl, cm), QPointF(W - cm, cm));
    p.drawLine(QPointF(W - cm, cm), QPointF(W - cm, cm + cl));
    p.drawLine(QPointF(W - cm - cl, H - cm), QPointF(W - cm, H - cm));
    p.drawLine(QPointF(W - cm, H - cm), QPointF(W - cm, H - cm - cl));

    // 顶部眉题与结果标记
    p.setFont(latin(12, true, 2.6));
    p.setPen(QColor(96, 196, 212));
    p.drawText(QRectF(58, 34, 600, 22), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("// AFTER ACTION REPORT"));

    p.setFont(latin(15, true, 1.0));
    p.setPen(kMuted);
    p.drawText(QRectF(W - 400, 34, 342, 22), Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("FINAL STEP  %1").arg(m_snap.stepNo));

    // 大标题与右侧英文结果
    p.setFont(display(72));
    p.setPen(kGoldBright);
    p.drawText(QRectF(54, 56, W - 300, 92), Qt::AlignLeft | Qt::AlignVCenter, title);

    p.setFont(latin(42, true, 1.5));
    p.setPen(winColor);
    p.drawText(QRectF(W - 430, 76, 372, 54), Qt::AlignRight | Qt::AlignVCenter, tag);
    p.setFont(latin(11, true, 2.2));
    p.setPen(kGold);
    p.drawText(QRectF(W - 430, 130, 372, 18), Qt::AlignRight | Qt::AlignVCenter,
               draw ? QStringLiteral("SCORES EQUAL") : QStringLiteral("TACTICAL VICTORY"));

    // 金色分隔线
    QLinearGradient rule(0, 0, W, 0);
    rule.setColorAt(0.0, kGold);
    rule.setColorAt(0.62, QColor(232, 196, 122, 150));
    rule.setColorAt(1.0, QColor(232, 196, 122, 0));
    p.fillRect(QRectF(56, 158, W - 112, 1.2), rule);

    // 双方记分卡
    const qreal gap = 30.0;
    const qreal cardW = (W - 112.0 - gap) / 2.0;
    const QRectF redCard(56.0, 184.0, cardW, 296.0);
    const QRectF blueCard(56.0 + cardW + gap, 184.0, cardW, 296.0);
    drawTeamCard(p, redCard, true, redWin);
    drawTeamCard(p, blueCard, false, blueWin);

    // 结束原因与积分公式
    const qreal footY = H - 112.0;
    QString reason;
    if (draw) reason = QString::fromUtf8("双方积分完全相同，判为平局");
    else if (m_timeout) reason = QString::fromUtf8("抵达步数上限，按积分判定胜负");
    else reason = QString::fromUtf8("一方兵力被全部歼灭");
    p.setFont(chinese(15, true));
    p.setPen(kIvory);
    p.drawText(QRectF(58, footY, W - 420, 26), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8("结束于第 %1 步  ·  %2").arg(m_snap.stepNo).arg(reason));
    p.setFont(chinese(11));
    p.setPen(kDim);
    p.drawText(QRectF(58, footY + 28, W - 420, 20), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8("积分 = 剩余兵力造价 + 矿场 × 300 + 现金 × 0.2"));

    // 继续按钮
    const QRectF br = continueRect();
    QLinearGradient bgBtn(br.topLeft(), br.topRight());
    if (m_hoverContinue) {
        bgBtn.setColorAt(0.0, QColor(190, 148, 82));
        bgBtn.setColorAt(1.0, QColor(224, 184, 112));
    } else {
        bgBtn.setColorAt(0.0, QColor(136, 102, 48));
        bgBtn.setColorAt(1.0, QColor(176, 132, 64));
    }
    p.setPen(QPen(m_hoverContinue ? kGoldBright : QColor(226, 188, 118), 1.0));
    p.setBrush(bgBtn);
    p.drawRoundedRect(br, 5.0, 5.0);
    p.setFont(chinese(14, true));
    p.setPen(m_hoverContinue ? QColor(255, 250, 238) : QColor(247, 237, 218));
    p.drawText(br, Qt::AlignCenter, QString::fromUtf8("继续看战场  →"));
}

void ResultPanel::drawTeamCard(QPainter &p, const QRectF &r, bool red, bool winner) const
{
    const QColor sideColor = red ? kRed : kBlue;
    p.save();
    QPainterPath path;
    path.addRoundedRect(r, 9.0, 9.0);
    p.setClipPath(path);

    QLinearGradient bg(r.topLeft(), r.bottomRight());
    bg.setColorAt(0.0, QColor(10, 27, 35, 240));
    bg.setColorAt(1.0, QColor(5, 14, 19, 240));
    p.fillRect(r, bg);
    QRadialGradient glow(r.left() + (red ? 0.0 : r.width()), r.top(), r.width() * 0.95);
    glow.setColorAt(0.0, QColor(sideColor.red(), sideColor.green(), sideColor.blue(), 34));
    glow.setColorAt(1.0, QColor(sideColor.red(), sideColor.green(), sideColor.blue(), 0));
    p.fillRect(r, glow);
    p.setPen(QPen(QColor(80, 140, 156, 16), 1.0));
    for (qreal x = r.left() + 28; x < r.right(); x += 36) p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    p.restore();

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(winner ? QColor(232, 196, 122, 210) : QColor(55, 86, 99, 200), winner ? 1.8 : 1.0));
    p.drawRoundedRect(r.adjusted(0.8, 0.8, -0.8, -0.8), 9.0, 9.0);
    if (winner) {
        p.setPen(Qt::NoPen);
        p.setBrush(kGold);
        p.drawRoundedRect(QRectF(r.left(), r.top() + 10, 3.0, r.height() - 20), 1.5, 1.5);
    }

    // 队伍名与胜负标签
    p.setFont(latin(24, true, 1.4));
    p.setPen(sideColor);
    p.drawText(QRectF(r.left() + 26, r.top() + 18, 160, 30), Qt::AlignLeft | Qt::AlignVCenter,
               red ? QStringLiteral("RED") : QStringLiteral("BLUE"));
    p.setFont(chinese(17, true));
    p.setPen(kIvory);
    p.drawText(QRectF(r.left() + 94, r.top() + 20, 120, 28), Qt::AlignLeft | Qt::AlignVCenter,
               red ? QString::fromUtf8("红方") : QString::fromUtf8("蓝方"));

    p.setFont(latin(11, true, 2.0));
    p.setPen(winner ? kGoldBright : kDim);
    p.drawText(QRectF(r.right() - 150, r.top() + 22, 124, 22), Qt::AlignRight | Qt::AlignVCenter,
               winner ? QStringLiteral("WINNER") : QStringLiteral("DEFEATED"));

    // 大号积分
    const int score = red ? m_snap.redScore : m_snap.blueScore;
    p.setFont(chinese(11, true));
    p.setPen(kGold);
    p.drawText(QRectF(r.left() + 26, r.top() + 58, 100, 18), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8("积分  SCORE"));
    p.setFont(latin(64));
    p.setPen(winner ? kGoldBright : QColor(214, 222, 228));
    p.drawText(QRectF(r.left() + 24, r.top() + 72, r.width() - 120, 74), Qt::AlignLeft | Qt::AlignVCenter,
               QString::number(score));
    p.setFont(latin(12, true, 1.5));
    p.setPen(kMuted);
    p.drawText(QRectF(r.right() - 138, r.top() + 108, 112, 22), Qt::AlignRight | Qt::AlignVCenter,
               winner ? QStringLiteral("VICTORY") : QStringLiteral("SCORE"));
    p.setPen(QPen(QColor(80, 140, 156, 50), 1.0));
    p.drawLine(QPointF(r.left() + 26, r.top() + 148), QPointF(r.right() - 26, r.top() + 148));

    // 四项数据 2×2
    struct Cell { const char *label; int value; };
    const Cell cells[4] = {
        {"剩余兵力", red ? m_snap.redAlive : m_snap.blueAlive},
        {"剩余造价", red ? m_snap.redCost : m_snap.blueCost},
        {"矿场", red ? m_snap.redMines : m_snap.blueMines},
        {"现金", red ? m_snap.redCash : m_snap.blueCash},
    };
    const qreal cellW = (r.width() - 52.0) / 2.0;
    for (int i = 0; i < 4; ++i) {
        const qreal cx = r.left() + 26.0 + (i % 2) * cellW;
        const qreal cy = r.top() + 162.0 + (i / 2) * 62.0;
        p.setFont(chinese(12));
        p.setPen(kMuted);
        p.drawText(QRectF(cx, cy, cellW - 12, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::fromUtf8(cells[i].label));
        p.setFont(latin(26));
        p.setPen(cellValueColor(winner, i));
        p.drawText(QRectF(cx, cy + 18, cellW - 12, 34), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::number(cells[i].value));
    }
}

void ResultPanel::mouseMoveEvent(QMouseEvent *event)
{
    const bool hover = continueRect().contains(event->pos());
    if (hover != m_hoverContinue) {
        m_hoverContinue = hover;
        setCursor(hover ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void ResultPanel::leaveEvent(QEvent *event)
{
    if (m_hoverContinue) {
        m_hoverContinue = false;
        setCursor(Qt::ArrowCursor);
        update();
    }
    QWidget::leaveEvent(event);
}

void ResultPanel::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && continueRect().contains(event->pos())) {
        if (m_onContinue) m_onContinue();
        return;
    }
    QWidget::mousePressEvent(event);
}
