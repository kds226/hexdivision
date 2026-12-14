#include "ui/cover.h"
#include "core/assets.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QTimer>
#include <QMouseEvent>
#include <QResizeEvent>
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
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_bg.load(asset("images/cover_hero.png"));

    m_anim = new QTimer(this);
    connect(m_anim, &QTimer::timeout, this, [this] {
        m_time += 0.016;
        if (m_hintLife > 0.0) { m_hintLife -= 0.016; }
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
    const int cardW = qMin(420, int(width() * 0.36));
    const int cardH = qBound(92, int(height() * 0.135), 116);
    const int gap = 16;
    const int x = width() - margin - cardW;
    const int y = qMax(int(height() * 0.41), 300);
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
    drawRadar(p);
    drawParticles(p);
    drawTitle(p, qMin<qreal>(1.0, m_time / 0.9));
    drawCards(p, qMin<qreal>(1.0, qMax<qreal>(0.0, (m_time - 0.30) / 0.70)));
    drawHud(p);
}

void CoverWindow::drawBackground(QPainter &p)
{
    p.fillRect(rect(), QColor(6, 12, 18));
    if (!m_bg.isNull()) {
        const QPixmap scaled = m_bg.scaled(size(), Qt::KeepAspectRatioByExpanding,
                                           Qt::SmoothTransformation);
        const int sx = (scaled.width() - width()) / 2;
        const int sy = (scaled.height() - height()) / 2;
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

    QFont titleFont(QString::fromUtf8("Rajdhani"), qBound(38, int(width() * 0.037), 58), QFont::Bold);
    titleFont.setLetterSpacing(QFont::AbsoluteSpacing, 2.0);
    p.setFont(titleFont);
    p.setPen(QColor(236, 208, 150));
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
        QLinearGradient g(r.topLeft(), r.bottomRight());
        if (def.enabled) {
            g.setColorAt(0.0, hover ? QColor(24, 46, 57, 244) : QColor(14, 29, 38, 232));
            g.setColorAt(1.0, hover ? QColor(12, 30, 38, 244) : QColor(7, 17, 24, 232));
        } else {
            g.setColorAt(0.0, QColor(11, 20, 26, 205));
            g.setColorAt(1.0, QColor(7, 13, 18, 205));
        }
        p.fillPath(path, g);
        p.setPen(QPen(def.enabled ? (hover ? QColor(118, 218, 232, 210) : QColor(65, 104, 120, 155))
                                  : QColor(38, 53, 63, 140), 1.0));
        p.drawPath(path);

        QColor accent = def.enabled ? gold() : QColor(72, 88, 96);
        p.fillRect(QRect(r.left(), r.top() + 12, 3, r.height() - 24), accent);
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
        p.drawText(r.adjusted(18, 0, -18, -9), Qt::AlignLeft | Qt::AlignBottom,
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
            choose(kCards[i].mode);
        } else {
            m_hint = QString::fromUtf8("联网对战还在开发中，先用调试模式");
            m_hintLife = 2.4;
            update();
        }
        return;
    }
}

void CoverWindow::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    m_hover = -1;
    setCursor(Qt::ArrowCursor);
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
