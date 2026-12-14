#include "ui/cover.h"
#include "core/assets.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QTimer>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QKeyEvent>
#include <QFontMetrics>
#include <QtMath>
#include <cmath>

namespace {
constexpr int kCardCount = 2;

struct CardDef {
    const char *index;
    const char *title;
    const char *chinese;
    const char *desc;
    const char *meta;
    bool enabled;
    CoverWindow::Mode mode;
};

const CardDef kCards[kCardCount] = {
    {"01", "CAMPAIGN", "开始推演", "选阵营 · 摆兵 · 实时推演", "调试模式 / READY", true, CoverWindow::Mode::Single},
    {"02", "MULTIPLAYER", "联机对战", "两台机器开房 / 加入，同步推演", "开发中 / SOON", false, CoverWindow::Mode::Net},
};

QColor gold() { return QColor(226, 188, 118); }
QColor cyan() { return QColor(88, 198, 224); }

void drawChip(QPainter &p, const QRect &r, const QString &text, const QColor &accent)
{
    QPainterPath path;
    path.addRoundedRect(r, 13, 13);
    p.fillPath(path, QColor(8, 18, 26, 180));
    p.setPen(QPen(QColor(accent.red(), accent.green(), accent.blue(), 90), 1.0));
    p.drawPath(path);
    p.setPen(QColor(174, 196, 208));
    p.setFont(QFont(QString::fromUtf8("Microsoft YaHei"), 10));
    p.drawText(r, Qt::AlignCenter, text);
}
} // namespace

CoverWindow::CoverWindow(QWidget *parent) : QWidget(parent)
{
    setWindowTitle(QString::fromUtf8("HD 兵力部署与推演仿真"));
    setMinimumSize(960, 680);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_mouse = QPointF(640, 400);
    m_bg.load(asset("images/cover_hero.png"));

    m_anim = new QTimer(this);
    connect(m_anim, &QTimer::timeout, this, [this] {
        m_time += 0.016;
        if (m_hintLife > 0.0) { m_hintLife -= 0.016; }
        if (m_leaving) {
            m_leaveT += 0.016;
            if (!m_emitted && m_leaveT >= 0.55) {
                m_emitted = true;
                emit modeChosen(m_leaveMode);
            }
        }
        update();
    });
    m_anim->start(16);
}

void CoverWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layoutCards();
}

void CoverWindow::layoutCards()
{
    const int margin = qMax(46, int(width() * 0.062));
    const int cardW = qMin(438, int(width() * 0.37));
    const int cardH = qBound(108, int(height() * 0.152), 136);
    const int gap = 16;
    const int x = width() - margin - cardW;
    const int y = qMax(int(height() * 0.40), 292);
    for (int i = 0; i < kCardCount; ++i) {
        m_cardRect[i] = QRect(x, y + i * (cardH + gap), cardW, cardH);
    }
}

void CoverWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    drawBackground(p);
    drawHexGrid(p);
    drawRadar(p);
    drawParticles(p);
    drawTacticalRoutes(p);
    drawFrame(p);
    drawTitle(p, qMin<qreal>(1.0, m_time / 0.9));
    drawCards(p, qMin<qreal>(1.0, qMax<qreal>(0.0, (m_time - 0.30) / 0.70)));
    drawHud(p);
    drawIntro(p);
    drawTransition(p);
}

void CoverWindow::drawBackground(QPainter &p)
{
    p.fillRect(rect(), QColor(6, 12, 18));
    if (!m_bg.isNull()) {
        const qreal intro = qBound<qreal>(0.0, m_time / 2.2, 1.0);
        const qreal ease = 1.0 - std::pow(1.0 - intro, 3.0);
        const qreal zoom = (1.18 - 0.18 * ease) * (1.0 + 0.010 * std::sin(m_time * 0.12));
        const QSize target(qMax(1, int(width() * zoom)), qMax(1, int(height() * zoom)));
        const QPixmap scaled = m_bg.scaled(target, Qt::KeepAspectRatioByExpanding,
                                           Qt::SmoothTransformation);
        const qreal px = (m_mouse.x() / qMax(1, width()) - 0.5) * 16.0;
        const qreal py = (m_mouse.y() / qMax(1, height()) - 0.5) * 10.0;
        const int sx = qBound(0, (scaled.width() - width()) / 2 + int(px), qMax(0, scaled.width() - width()));
        const int sy = qBound(0, (scaled.height() - height()) / 2 + int(py), qMax(0, scaled.height() - height()));
        p.drawPixmap(0, 0, scaled, sx, sy, width(), height());
    }

    // 左侧压暗，保证标题可读；右下角保留亮部
    QLinearGradient left(0, 0, width(), 0);
    left.setColorAt(0.0, QColor(4, 9, 13, 238));
    left.setColorAt(0.42, QColor(4, 9, 13, 196));
    left.setColorAt(0.70, QColor(4, 9, 13, 70));
    left.setColorAt(1.0, QColor(4, 9, 13, 118));
    p.fillRect(rect(), left);
    QLinearGradient down(0, 0, 0, height());
    down.setColorAt(0.0, QColor(3, 8, 12, 160));
    down.setColorAt(0.55, QColor(3, 8, 12, 30));
    down.setColorAt(1.0, QColor(2, 6, 10, 225));
    p.fillRect(rect(), down);
    QLinearGradient tint(width() * 0.25, 0, width(), height() * 0.7);
    tint.setColorAt(0.0, QColor(20, 70, 66, 0));
    tint.setColorAt(0.55, QColor(24, 92, 82, 28));
    tint.setColorAt(1.0, QColor(40, 120, 100, 18));
    p.fillRect(rect(), tint);

    // 斜向金色光带，缓慢扫过
    const qreal sweepX = std::fmod(m_time * 72.0, qreal(width() + 900.0)) - 450.0;
    QLinearGradient sweep(sweepX, 0, sweepX + 320, height());
    sweep.setColorAt(0.0, QColor(226, 188, 118, 0));
    sweep.setColorAt(0.45, QColor(226, 188, 118, 12));
    sweep.setColorAt(0.55, QColor(255, 235, 195, 18));
    sweep.setColorAt(1.0, QColor(226, 188, 118, 0));
    p.fillRect(rect(), sweep);

    // 战术网格
    p.setPen(QPen(QColor(115, 160, 180, 26), 1.0));
    for (int x = 0; x < width(); x += 56) p.drawLine(x, 0, x, height());
    for (int y = 0; y < height(); y += 56) p.drawLine(0, y, width(), y);

    // 斜向装饰线
    p.setPen(QPen(QColor(115, 160, 180, 18), 1.0));
    for (int i = -height(); i < width(); i += 220) p.drawLine(i, 0, i + height(), height());

    // 移动扫描带
    const qreal scanY = std::fmod(m_time * 42.0, qreal(height() + 180.0)) - 90.0;
    QLinearGradient scan(0, scanY - 60, 0, scanY + 60);
    scan.setColorAt(0.0, QColor(90, 210, 230, 0));
    scan.setColorAt(0.5, QColor(90, 210, 230, 28));
    scan.setColorAt(1.0, QColor(90, 210, 230, 0));
    p.fillRect(QRectF(0, scanY - 60, width(), 120), scan);

    // 暗角
    QRadialGradient vig(rect().center(), qMax(width(), height()) * 0.72);
    vig.setColorAt(0.55, QColor(0, 0, 0, 0));
    vig.setColorAt(1.0, QColor(0, 0, 0, 190));
    p.fillRect(rect(), vig);
}

void CoverWindow::drawTitle(QPainter &p, qreal alpha)
{
    if (alpha <= 0.01) return;
    const int margin = qMax(46, int(width() * 0.062));
    int y = int(height() * 0.185);
    p.save();
    p.setOpacity(alpha);
    p.translate(0, (1.0 - alpha) * 18.0);

    p.setFont(QFont(QString::fromUtf8("Rajdhani"), 10, QFont::DemiBold));
    p.setPen(QColor(104, 172, 191));
    p.drawText(margin, y - 26, QString::fromUtf8("// TACTICAL COMMAND SYSTEM    BUILD 2026.12"));
    // 标题左侧的六边形标记
    p.save();
    p.translate(margin - 24, y + 16);
    p.setPen(QPen(QColor(226, 188, 118, 210), 1.4));
    QPolygonF hex;
    for (int k = 0; k < 6; ++k) {
        const qreal a = 3.14159265 / 3.0 * k + 3.14159265 / 6.0;
        hex << QPointF(std::cos(a) * 11.0, std::sin(a) * 11.0);
    }
    p.drawPolygon(hex);
    p.setFont(QFont(QString::fromUtf8("Rajdhani"), 7, QFont::Bold));
    p.drawText(QRectF(-11, -8, 22, 16), Qt::AlignCenter, QString::fromUtf8("HD"));
    p.restore();

    QFont titleFont(QString::fromUtf8("Rajdhani"), qBound(38, int(width() * 0.037), 58), QFont::Bold);
    titleFont.setLetterSpacing(QFont::AbsoluteSpacing, 2.0);
    p.setFont(titleFont);
    // 金色渐变 + 暗影 + 轻微辉光
    QLinearGradient titleGrad(margin, y - 10, margin + 500, y + 50);
    titleGrad.setColorAt(0.0, QColor(255, 240, 195));
    titleGrad.setColorAt(0.38, QColor(238, 202, 126));
    titleGrad.setColorAt(0.70, QColor(212, 160, 78));
    titleGrad.setColorAt(1.0, QColor(255, 225, 165));
    for (int off = 3; off >= 1; --off) {
        p.setPen(QColor(226, 170, 70, 22 / off));
        p.drawText(margin + off, y + 34 + off, QString::fromUtf8("HEX DIVISION"));
        p.drawText(margin - off, y + 34 - off, QString::fromUtf8("HEX DIVISION"));
    }
    p.setPen(QPen(QBrush(titleGrad), 1.0));
    p.drawText(margin, y + 34, QString::fromUtf8("HEX DIVISION"));

    QFont cn(QString::fromUtf8("Microsoft YaHei"), qBound(20, int(width() * 0.017), 27), QFont::DemiBold);
    p.setFont(cn);
    p.setPen(QColor(224, 231, 235));
    p.drawText(margin, y + 78, QString::fromUtf8("兵力部署与推演仿真"));

    p.setPen(QPen(QColor(226, 188, 118, 170), 1.4));
    p.drawLine(margin, y + 100, margin + 260, y + 100);

    p.setFont(QFont(QString::fromUtf8("Microsoft YaHei"), 11));
    p.setPen(QColor(158, 179, 190));
    p.drawText(margin, y + 130, QString::fromUtf8("在 2000×2000 的战场上完成部署、侦察、机动与交战。"));
    p.drawText(margin, y + 154, QString::fromUtf8("固定步长推演 · 战争迷雾 · 密林隐蔽 · 雷达与无人机侦察"));

    const int chipY = y + 180;
    drawChip(p, QRect(margin, chipY, 116, 28), QString::fromUtf8("33 个型号"), gold());
    drawChip(p, QRect(margin + 126, chipY, 124, 28), QString::fromUtf8("164 项测试"), cyan());
    drawChip(p, QRect(margin + 260, chipY, 116, 28), QString::fromUtf8("0 警告构建"), gold());
    p.restore();
}

void CoverWindow::drawCards(QPainter &p, qreal alpha)
{
    if (alpha <= 0.01) return;
    p.save();
    p.setOpacity(alpha);
    for (int i = 0; i < kCardCount; ++i) {
        const CardDef &def = kCards[i];
        QRect r = m_cardRect[i];
        r.translate(int((1.0 - alpha) * 26.0), 0);
        const bool hover = def.enabled && m_hover == i;

        QPainterPath path;
        path.addRoundedRect(r, 10, 10);
        p.fillPath(path, def.enabled
            ? (hover ? QColor(18, 38, 46, 245) : QColor(8, 19, 26, 240))
            : QColor(9, 17, 22, 224));
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0.0, def.enabled ? (hover ? QColor(55, 110, 112, 70) : QColor(28, 64, 70, 42))
                                       : QColor(30, 44, 50, 30));
        g.setColorAt(1.0, QColor(5, 12, 16, 0));
        // p.fillPath(path, g);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(def.enabled ? (hover ? QColor(132, 232, 242, 240) : QColor(94, 148, 164, 190))
                                  : QColor(38, 53, 63, 140), 1.0));
        p.drawPath(path);

        QColor accent = def.enabled ? gold() : QColor(72, 88, 96);
        if (def.enabled) {
            accent.setAlphaF(0.65f + 0.35f * float(0.5 + 0.5 * std::sin(m_time * 3.2)));
        }
        p.fillRect(QRect(r.left(), r.top() + 12, 4, r.height() - 24), accent);
        p.setFont(QFont(QString::fromUtf8("Rajdhani"), 9, QFont::DemiBold));
        p.setPen(QColor(accent.red(), accent.green(), accent.blue(), def.enabled ? 230 : 130));
        p.drawText(r.adjusted(18, 12, -18, 0), Qt::AlignLeft | Qt::AlignTop,
                   QString::fromLatin1(def.index) + QString::fromUtf8(" / ") + QString::fromLatin1(def.title));

        p.setFont(QFont(QString::fromUtf8("Microsoft YaHei"), 16, QFont::DemiBold));
        p.setPen(def.enabled ? QColor(232, 236, 238) : QColor(126, 140, 146));
        p.drawText(r.adjusted(18, 30, -18, 0), Qt::AlignLeft | Qt::AlignTop,
                   QString::fromUtf8(def.chinese));

        p.setFont(QFont(QString::fromUtf8("Microsoft YaHei"), 9));
        p.setPen(def.enabled ? QColor(137, 162, 174) : QColor(88, 103, 110));
        p.drawText(r.adjusted(18, 62, -18, -12), Qt::AlignLeft | Qt::AlignTop,
                   QString::fromUtf8(def.desc));

        p.setFont(QFont(QString::fromUtf8("Rajdhani"), 9, QFont::DemiBold));
        p.setPen(def.enabled ? QColor(105, 190, 205) : QColor(77, 91, 97));
        p.drawText(r.adjusted(18, 0, -18, -12), Qt::AlignLeft | Qt::AlignBottom,
                   QString::fromUtf8(def.meta));

        // 右侧箭头/锁定
        const QPointF c(r.right() - 27, r.center().y());
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(def.enabled ? QColor(226, 188, 118, 220) : QColor(70, 84, 91), 1.4));
        p.drawEllipse(c, 12, 12);
        p.setFont(QFont(QString::fromUtf8("Rajdhani"), 12, QFont::Bold));
        p.setPen(def.enabled ? QColor(226, 188, 118) : QColor(80, 95, 101));
        p.drawText(QRectF(c.x() - 12, c.y() - 10, 24, 20), Qt::AlignCenter,
                   def.enabled ? QString::fromUtf8("→") : QString::fromUtf8("·"));
    }
    p.restore();
}

void CoverWindow::drawHud(QPainter &p)
{
    const int margin = qMax(46, int(width() * 0.062));
    p.setFont(QFont(QString::fromUtf8("Rajdhani"), 9, QFont::DemiBold));
    p.setPen(QColor(104, 131, 143));
    p.drawText(margin, height() - 58, QString::fromUtf8("国防科技大学 · 智能科学学院 · 软件技术基础课程实践"));
    p.setPen(QColor(72, 98, 109));
    p.drawText(margin, height() - 38, QString::fromUtf8("鼠标左键选择 · 右键移动 · Q / E 旋转镜头 · 滚轮缩放"));

    p.setPen(QPen(QColor(73, 105, 118, 160), 1.0));
    p.drawLine(margin, height() - 22, width() - margin, height() - 22);
    p.setPen(QColor(116, 148, 160));
    p.drawText(QRect(margin, height() - 18, width() - margin * 2, 18),
               Qt::AlignRight | Qt::AlignVCenter,
               QString::fromUtf8("LOCAL BUILD · 2026.12.14  ·  READY"));

    if (m_hintLife > 0.0 && !m_hint.isEmpty()) {
        p.setFont(QFont(QString::fromUtf8("Microsoft YaHei"), 10));
        p.setPen(QColor(220, 135, 110, int(220 * qMin<qreal>(1.0, m_hintLife))));
        p.drawText(QRect(width() / 2 - 260, height() - 92, 520, 24), Qt::AlignCenter, m_hint);
    }
}

void CoverWindow::drawRadar(QPainter &p)
{
    const QPointF c(width() * 0.78, height() * 0.14);
    const qreal r = qMin<qreal>(190.0, width() * 0.13);
    p.save();
    p.setOpacity(0.42);
    p.setBrush(Qt::NoBrush);
    for (int i = 1; i <= 3; ++i) {
        p.setPen(QPen(QColor(85, 182, 202, 24 + i * 5), 1.0));
        p.drawEllipse(c, r * i / 3.0, r * i / 3.0);
    }
    p.setPen(QPen(QColor(85, 182, 202, 22), 1.0));
    p.drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));

    const qreal a = m_time * 0.9;
    QLinearGradient sweep(c, QPointF(c.x() + std::cos(a) * r, c.y() + std::sin(a) * r));
    sweep.setColorAt(0.0, QColor(90, 220, 235, 50));
    sweep.setColorAt(1.0, QColor(90, 220, 235, 0));
    p.setPen(QPen(QBrush(sweep), 2.0));
    p.drawLine(c, QPointF(c.x() + std::cos(a) * r, c.y() + std::sin(a) * r));
    p.restore();
}

void CoverWindow::drawParticles(QPainter &p)
{
    p.save();
    for (int i = 0; i < 34; ++i) {
        const qreal baseX = std::fmod(qreal(i) * 173.7, qreal(width()));
        const qreal speed = 7.0 + qreal(i % 7) * 2.5;
        const qreal y = std::fmod(qreal(i) * 97.3 + m_time * speed, qreal(height() + 20)) - 10.0;
        const qreal alpha = 34.0 + (i % 5) * 13.0;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(148, 205, 216, int(alpha)));
        p.drawEllipse(QPointF(baseX, y), 1.2, 1.2);
    }
    p.restore();
}

void CoverWindow::mouseMoveEvent(QMouseEvent *event)
{
    m_mouse = event->pos();
    int hover = -1;
    for (int i = 0; i < kCardCount; ++i) {
        if (kCards[i].enabled && m_cardRect[i].contains(event->pos())) { hover = i; break; }
    }
    if (hover != m_hover) {
        m_hover = hover;
        setCursor(hover >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void CoverWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    for (int i = 0; i < kCardCount; ++i) {
        if (!m_cardRect[i].contains(event->pos())) continue;
        if (kCards[i].enabled) {
            beginEnter(kCards[i].mode);
        } else {
            m_hint = QString::fromUtf8("联网对战还在开发中，先用调试模式");
            m_hintLife = 2.4;
            update();
        }
        return;
    }
}

void CoverWindow::mouseReleaseEvent(QMouseEvent *)
{
    update();
}

void CoverWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
        || event->key() == Qt::Key_Space) {
        choose(Mode::Single);
        return;
    }
    QWidget::keyPressEvent(event);
}

void CoverWindow::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    m_hover = -1;
    setCursor(Qt::ArrowCursor);
    update();
}

void CoverWindow::drawHexGrid(QPainter &p)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    const qreal size = 46.0;
    const qreal w = std::sqrt(3.0) * size;
    const qreal h = 1.5 * size;
    const qreal ox = width() * 0.36 + std::fmod(m_time * 6.0, w);
    const qreal oy = height() * 0.10 + std::fmod(m_time * 3.0, h * 2.0);
    for (int row = -1; row < 12; ++row) {
        for (int col = -1; col < 10; ++col) {
            const qreal cx = ox + col * w + ((row & 1) ? w * 0.5 : 0.0);
            const qreal cy = oy + row * h;
            if (cx < width() * 0.30 || cx > width() * 1.05 || cy > height() * 0.90) continue;
            const qreal dist = std::hypot(cx - width() * 0.72, cy - height() * 0.42);
            const int alpha = int(qBound(0.0, 48.0 * (1.0 - dist / (width() * 0.72)), 0.0));
            if (alpha <= 1) continue;
            p.setPen(QPen(QColor(78, 176, 190, alpha), 1.0));
            QPolygonF hex;
            for (int k = 0; k < 6; ++k) {
                const qreal a = 3.14159265 / 3.0 * k;
                hex << QPointF(cx + std::cos(a) * size, cy + std::sin(a) * size);
            }
            p.drawPolygon(hex);
            if ((row + col) % 7 == 0) {
                p.setBrush(QColor(90, 220, 220, alpha / 2));
                p.drawEllipse(QPointF(cx, cy), 2.0, 2.0);
                p.setBrush(Qt::NoBrush);
            }
        }
    }
    p.restore();
}

void CoverWindow::drawFrame(QPainter &p)
{
    const int m = qMax(28, int(width() * 0.035));
    p.setPen(QPen(QColor(118, 170, 185, 75), 1.0));
    // 四角括号
    p.drawLine(m, m + 26, m, m);
    p.drawLine(m, m, m + 26, m);
    p.drawLine(width() - m - 26, m, width() - m, m);
    p.drawLine(width() - m, m, width() - m, m + 26);
    p.drawLine(m, height() - m - 26, m, height() - m);
    p.drawLine(m, height() - m, m + 26, height() - m);
    p.drawLine(width() - m - 26, height() - m, width() - m, height() - m);
    p.drawLine(width() - m, height() - m, width() - m, height() - m - 26);

    // 右侧刻度
    p.setPen(QPen(QColor(88, 140, 154, 70), 1.0));
    for (int y = m + 40; y < height() - m; y += 22) {
        p.drawLine(width() - m, y, width() - m - ((y / 22) % 5 == 0 ? 10 : 5), y);
    }
    // 顶部状态
    p.setFont(QFont(QString::fromUtf8("Rajdhani"), 9, QFont::DemiBold));
    p.setPen(QColor(94, 176, 190));
    p.drawText(QRect(width() - m - 300, m + 2, 300, 18), Qt::AlignRight | Qt::AlignVCenter,
               QString::fromUtf8("LINK SECURE   //   FOG OF WAR ONLINE"));
    const qreal blink = 0.35 + 0.65 * (0.5 + 0.5 * std::sin(m_time * 4.0));
    p.setBrush(QColor(88, 220, 140, int(180 * blink)));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(width() - m - 310, m + 11), 3.0, 3.0);
    p.setBrush(Qt::NoBrush);

    // 右侧数据块
    p.setFont(QFont(QString::fromUtf8("Rajdhani"), 8, QFont::DemiBold));
    p.setPen(QColor(92, 126, 138, 150));
    p.drawText(QRect(width() - m - 300, m + 34, 300, 60), Qt::AlignRight | Qt::AlignTop,
               QString::fromUtf8("SECTOR 07-ALPHA\nCONTACTS 18 / 18\nVERIFIED BUILD 2026.12"));
}

void CoverWindow::drawTacticalRoutes(QPainter &p)
{
    const qreal n[5][2] = {{0.28, 0.79}, {0.38, 0.70}, {0.46, 0.77}, {0.55, 0.68}, {0.61, 0.74}};
    std::vector<QPointF> base;
    for (int i = 0; i < 5; ++i) base.push_back(QPointF(width() * n[i][0], height() * n[i][1]));
    std::vector<QPointF> curve;
    for (size_t i = 0; i + 1 < base.size(); ++i) {
        const QPointF p0 = base[i == 0 ? 0 : i - 1];
        const QPointF p1 = base[i];
        const QPointF p2 = base[i + 1];
        const QPointF p3 = base[i + 2 < base.size() ? i + 2 : base.size() - 1];
        for (int k = 0; k < 10; ++k) {
            const qreal t = qreal(k) / 10.0;
            const qreal t2 = t * t, t3 = t2 * t;
            const QPointF q = 0.5 * ((2.0 * p1) + (-p0 + p2) * t +
                (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
                (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
            curve.push_back(q);
        }
    }
    curve.push_back(base.back());
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(80, 215, 225, 26), 7.0));
    for (size_t i = 1; i < curve.size(); ++i) p.drawLine(curve[i - 1], curve[i]);
    p.setPen(QPen(QColor(80, 215, 225, 120), 2.0));
    for (size_t i = 1; i < curve.size(); ++i) p.drawLine(curve[i - 1], curve[i]);

    // 沿曲线跑的亮头
    const qreal head = std::fmod(m_time * 0.10, 1.0) * qreal(curve.size() - 1);
    const int h0 = int(head);
    const qreal hf = head - h0;
    const QPointF hp = curve[std::min<size_t>(h0, curve.size() - 1)] +
                       (curve[std::min<size_t>(h0 + 1, curve.size() - 1)] - curve[std::min<size_t>(h0, curve.size() - 1)]) * hf;
    p.setPen(QPen(QColor(255, 232, 156, 80), 9.0));
    p.drawEllipse(hp, 5.0, 5.0);
    p.setBrush(QColor(255, 238, 176, 235));
    p.setPen(Qt::NoPen);
    p.drawEllipse(hp, 2.5, 2.5);
    p.setBrush(Qt::NoBrush);

    // 箭头
    p.setPen(QPen(QColor(226, 198, 130, 170), 1.5));
    for (size_t i = 9; i + 1 < curve.size(); i += 10) {
        const QPointF d = curve[i] - curve[i - 1];
        const qreal len = std::hypot(d.x(), d.y());
        if (len < 1.0) continue;
        const QPointF u = d / len;
        const QPointF nrm(-u.y(), u.x());
        const QPointF tip = curve[i];
        p.drawLine(tip, tip - u * 11.0 + nrm * 5.5);
        p.drawLine(tip, tip - u * 11.0 - nrm * 5.5);
    }
    p.restore();
}

void CoverWindow::drawIntro(QPainter &p)
{
    if (m_time > 1.55) return;
    const int cx = width() / 2;
    const qreal fade = qMin<qreal>(1.0, m_time / 0.20) * qMin<qreal>(1.0, qMax<qreal>(0.0, (1.55 - m_time) / 0.30));
    if (fade <= 0.0) return;
    p.save();
    p.setOpacity(fade);
    p.fillRect(QRect(cx - 190, int(height() * 0.075) - 4, 380, 46), QColor(3, 10, 14, 150));
    p.setFont(QFont(QString::fromUtf8("Rajdhani"), 10, QFont::DemiBold));
    p.setPen(QColor(110, 226, 236, 230));
    const QString label = m_time < 1.05 ? QString::fromUtf8("BOOTING TACTICAL CORE") : QString::fromUtf8("SYSTEM READY");
    p.drawText(QRect(cx - 170, int(height() * 0.075), 340, 18), Qt::AlignCenter, label);
    const qreal progress = qMin<qreal>(1.0, m_time / 1.05);
    p.fillRect(QRectF(cx - 130, height() * 0.075 + 24, 260, 2), QColor(35, 68, 76, 150));
    p.fillRect(QRectF(cx - 130, height() * 0.075 + 24, 260 * progress, 2), QColor(90, 220, 225, 220));
    const qreal ringT = qMin<qreal>(1.0, m_time / 1.6);
    for (int r = 0; r < 3; ++r) {
        const qreal rad = 26.0 + ringT * (90.0 + r * 36.0);
        const int a = int(100 * (1.0 - ringT) / (r + 1));
        if (a <= 0) continue;
        p.setPen(QPen(QColor(90, 210, 225, a), 1.2));
        QPolygonF hex;
        const QPointF c(width() * 0.5, height() * 0.28);
        for (int k = 0; k < 6; ++k) {
            const qreal ang = 3.14159265 / 3.0 * k + m_time * 0.25;
            hex << QPointF(c.x() + std::cos(ang) * rad, c.y() + std::sin(ang) * rad);
        }
        p.drawPolygon(hex);
    }
    p.restore();
}

void CoverWindow::drawTransition(QPainter &p)
{
    if (!m_leaving) return;
    const qreal t = qBound<qreal>(0.0, m_leaveT / 0.55, 1.0);
    const qreal fade = std::pow(t, 1.6);
    p.fillRect(rect(), QColor(2, 6, 9, int(235 * fade)));
    const qreal lineW = width() * 0.72 * std::min<qreal>(1.0, t * 2.2);
    p.fillRect(QRectF(width() * 0.5 - lineW / 2, height() * 0.5, lineW, 2),
               QColor(226, 188, 118, int(240 * (1.0 - t * 0.3))));
    if (t > 0.18) {
        p.setOpacity(qMin<qreal>(1.0, (t - 0.18) / 0.25));
        p.setFont(QFont(QString::fromUtf8("Rajdhani"), 11, QFont::DemiBold));
        p.setPen(QColor(190, 215, 220));
        p.drawText(QRect(0, height() * 0.5 + 18, width(), 24), Qt::AlignCenter,
                   QString::fromUtf8("ENTERING BATTLEFIELD"));
        p.setOpacity(1.0);
    }
}

void CoverWindow::beginEnter(Mode mode)
{
    if (m_leaving) return;
    if (mode != Mode::Single) {
        m_hint = QString::fromUtf8("联网对战还在开发中，先用调试模式");
        m_hintLife = 2.4;
        update();
        return;
    }
    m_leaving = true;
    m_leaveMode = mode;
    m_leaveT = 0.0;
    m_emitted = false;
    update();
}

void CoverWindow::choose(Mode mode)
{
    if (mode == Mode::Single) {
        emit modeChosen(mode);
        return;
    }
    m_hint = QString::fromUtf8("联网对战还在开发中，先用调试模式");
    m_hintLife = 2.4;
    update();
}
