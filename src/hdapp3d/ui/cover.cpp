#include "ui/cover.h"
#include "core/assets.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QTimer>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QMovie>
#include <QFile>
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
    const QString moviePath = asset("images/cover_loop.gif");
    if (QFile::exists(moviePath)) {
        m_movie = new QMovie(moviePath, QByteArray(), this);
        m_movie->setCacheMode(QMovie::CacheAll);
        connect(m_movie, &QMovie::frameChanged, this, [this] {
            m_movieFrame = m_movie->currentPixmap();
            update();
        });
        if (m_movie->isValid()) {
            m_movie->start();
        }
    }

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
    const QPixmap &source = !m_movieFrame.isNull() ? m_movieFrame : m_bg;
    if (!source.isNull()) {
        const qreal intro = qBound<qreal>(0.0, m_time / 2.2, 1.0);
        const qreal ease = 1.0 - std::pow(1.0 - intro, 3.0);
        const qreal zoom = (1.18 - 0.18 * ease) * (1.0 + 0.010 * std::sin(m_time * 0.12));
        const QSize target(qMax(1, int(width() * zoom)), qMax(1, int(height() * zoom)));
        const QPixmap scaled = source.scaled(target, Qt::KeepAspectRatioByExpanding,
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
    p.setFont(QFont(QString::fromUtf8("Microsoft YaHei"), 9));
    p.setPen(QColor(96, 120, 130));
    p.drawText(margin, height() - 40, QString::fromUtf8("国防科技大学 · 智能科学学院 · 软件技术基础课程实践"));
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
    p.setPen(QPen(QColor(118, 170, 185, 70), 1.0));
    p.drawLine(m, m + 26, m, m);
    p.drawLine(m, m, m + 26, m);
    p.drawLine(width() - m - 26, m, width() - m, m);
    p.drawLine(width() - m, m, width() - m, m + 26);
    p.drawLine(m, height() - m - 26, m, height() - m);
    p.drawLine(m, height() - m, m + 26, height() - m);
    p.drawLine(width() - m - 26, height() - m, width() - m, height() - m);
    p.drawLine(width() - m, height() - m, width() - m, height() - m - 26);
}

void CoverWindow::drawTacticalRoutes(QPainter &p)
{
    // 中程火箭炮打击：左下发射车、抛物线飞行的粗导弹、长尾迹、命中装甲目标
    const QPointF A(width() * 0.18, height() * 0.78);
    const QPointF B(width() * 0.58, height() * 0.38);
    const QPointF C(width() * 0.34, height() * 0.15);
    auto bezier = [&](qreal t) {
        const qreal u = 1.0 - t;
        return QPointF(u * u * A.x() + 2.0 * u * t * C.x() + t * t * B.x(),
                       u * u * A.y() + 2.0 * u * t * C.y() + t * t * B.y());
    };
    auto tangent = [&](qreal t) {
        const qreal u = 1.0 - t;
        return QPointF(2.0 * u * (C.x() - A.x()) + 2.0 * t * (B.x() - C.x()),
                       2.0 * u * (C.y() - A.y()) + 2.0 * t * (B.y() - C.y()));
    };

    p.save();
    p.setBrush(Qt::NoBrush);

    // 目标装甲车
    p.save();
    p.translate(B);
    p.scale(1.5, 1.5);
    const qreal hitShake = (m_time * 0.16 > 0.90) ? std::sin(m_time * 70.0) * 2.0 : 0.0;
    p.translate(hitShake, 0.0);
    p.setPen(QPen(QColor(226, 188, 118, 180), 1.2));
    p.setBrush(QColor(22, 28, 26, 230));
    p.drawRoundedRect(QRectF(-20, -7, 40, 14), 2, 2);
    p.drawEllipse(QPointF(-2, -2), 7, 5);
    p.drawLine(QPointF(3, -4), QPointF(22, -11));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(104, 190, 150, 160), 1.0));
    p.drawRect(QRectF(-20, -18, 34, 4));
    p.setBrush(QColor(104, 190, 150, 180));
    p.drawRect(QRectF(-20, -18, 26, 4));
    p.setBrush(Qt::NoBrush);
    p.restore();

    // 发射车
    p.save();
    p.translate(A);
    p.scale(1.45, 1.45);
    p.setPen(QPen(QColor(226, 188, 118, 180), 1.2));
    p.setBrush(QColor(18, 28, 30, 235));
    p.drawRoundedRect(QRectF(-34, -8, 60, 16), 3, 3);
    p.setBrush(QColor(10, 17, 19, 235));
    p.drawEllipse(QPointF(-22, 9), 5, 5);
    p.drawEllipse(QPointF(-4, 9), 5, 5);
    p.drawEllipse(QPointF(14, 9), 5, 5);
    p.setBrush(QColor(26, 36, 34, 235));
    p.save();
    p.translate(4, -13);
    p.rotate(-28);
    for (int i = 0; i < 3; ++i) {
        p.drawRoundedRect(QRectF(-20, -4 + i * 7, 42, 5), 1.5, 1.5);
    }
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.restore();

    // 淡弹道
    p.setPen(QPen(QColor(226, 188, 118, 38), 1.0));
    QPointF prev = A + QPointF(14, -16);
    for (int i = 1; i <= 52; ++i) {
        const QPointF q = bezier(qreal(i) / 52.0);
        p.drawLine(prev, q);
        prev = q;
    }

    const qreal t = std::fmod(m_time * 0.16, 1.0);
    const bool flying = t < 0.92;
    const QPointF head = bezier(t);
    const QPointF dir = tangent(t);
    const qreal ang = std::atan2(dir.y(), dir.x());

    // 尾迹：粗烟 + 橙色余烬
    const int trailSteps = 36;
    for (int i = 0; i <= trailSteps; ++i) {
        const qreal f = qreal(i) / trailSteps;
        if (f > t) break;
        const QPointF q = bezier(f);
        const qreal fade = qBound<qreal>(0.0, (t - f) / 0.45, 1.0);
        const qreal size = 6.0 + 18.0 * fade;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(226, 216, 196, int(150.0 * (1.0 - fade) + 30.0)));
        p.drawEllipse(q + QPointF(0, 2.0 * std::sin(f * 30.0)), size, size * 0.8);
        if (i % 3 == 0) {
            p.setBrush(QColor(255, 148, 52, int(150.0 * (1.0 - fade))));
            p.drawEllipse(q, 2.6, 2.6);
        }
    }
    p.setBrush(Qt::NoBrush);

    // 已飞过的一段亮尾
    prev = bezier(0.0);
    for (int i = 1; i <= 36; ++i) {
        const qreal f = qreal(i) / 36.0;
        if (f > t) break;
        const QPointF q = bezier(f);
        p.setPen(QPen(QColor(255, 120, 30, 45), 18.0));
        p.drawLine(prev, q);
        p.setPen(QPen(QColor(255, 184, 78, 235), 4.8));
        p.drawLine(prev, q);
        prev = q;
    }

    if (flying) {
        // 大导弹弹体
        p.save();
        p.translate(head);
        p.rotate(ang * 180.0 / 3.14159265);
        p.scale(1.75, 1.75);
        p.setPen(QPen(QColor(255, 218, 146, 220), 1.0));
        p.setBrush(QColor(196, 196, 182, 255));
        p.drawRoundedRect(QRectF(-20, -5, 30, 10), 2, 2);
        p.setBrush(QColor(240, 240, 226, 255));
        QPolygonF nose;
        nose << QPointF(10, -5) << QPointF(23, 0) << QPointF(10, 5);
        p.drawPolygon(nose);
        p.setBrush(QColor(120, 122, 112, 255));
        QPolygonF fin1, fin2;
        fin1 << QPointF(-15, -5) << QPointF(-25, -14) << QPointF(-10, -5);
        fin2 << QPointF(-15, 5) << QPointF(-25, 14) << QPointF(-10, 5);
        p.drawPolygon(fin1);
        p.drawPolygon(fin2);
        // 尾焰
        QLinearGradient flame(-22, 0, -58, 0);
        flame.setColorAt(0.0, QColor(255, 246, 190, 245));
        flame.setColorAt(0.35, QColor(255, 154, 42, 230));
        flame.setColorAt(1.0, QColor(255, 70, 20, 0));
        p.setBrush(flame);
        p.setPen(Qt::NoPen);
        QPolygonF plume;
        plume << QPointF(-20, -7) << QPointF(-54 - 8.0 * std::sin(m_time * 30.0), 0) << QPointF(-20, 7);
        p.drawPolygon(plume);
        p.restore();
        p.setPen(QPen(QColor(255, 246, 204, 150), 10.0));
        p.drawPoint(head);
        for (int k = 0; k < 6; ++k) {
            const qreal life = std::fmod(m_time * 2.2 + k * 0.17, 1.0);
            const QPointF back = head - QPointF(std::cos(ang), std::sin(ang)) * (22.0 + 26.0 * life);
            const QPointF side(-std::sin(ang), std::cos(ang));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 180 + int(40 * life), 80, int(180 * (1.0 - life))));
            p.drawEllipse(back + side * (std::sin(m_time * 9.0 + k) * 7.0), 1.5, 1.5);
        }
    }

    // 命中爆炸
    if (t >= 0.88 && t < 0.98) {
        const qreal e = qBound<qreal>(0.0, (t - 0.88) / 0.10, 1.0);
        const qreal rr = 14.0 + 60.0 * e;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 160, 56, int(190 * (1.0 - e))));
        p.drawEllipse(B, 12.0 + 18.0 * e, 12.0 + 18.0 * e);
        p.setBrush(QColor(255, 225, 150, int(190 * (1.0 - e))));
        p.drawEllipse(B, 3.0 + 5.0 * e, 3.0 + 5.0 * e);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 170, 72, int(180 * (1.0 - e))), 2.0));
        p.drawEllipse(B, rr, rr);
        p.setPen(QPen(QColor(255, 226, 160, int(230 * (1.0 - e))), 1.2));
        for (int k = 0; k < 14; ++k) {
            const qreal a = 6.2831853 * k / 14.0 + 0.2;
            p.drawLine(B, B + QPointF(std::cos(a) * rr * 1.4, std::sin(a) * rr * 1.4));
        }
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
