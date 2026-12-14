#include "ui/sideselect.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QStringList>
#include <QTimer>
#include <cmath>

#include "domain/types.h"

SideSelect::SideSelect(QWidget *parent) : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
    m_anim = new QTimer(this);
    m_anim->setInterval(33);
    connect(m_anim, &QTimer::timeout, this, [this] {
        m_time += 0.033;
        update();
    });
    m_anim->start();
}

QRectF SideSelect::redCard() const
{
    const qreal w = qMin<qreal>(420.0, width() * 0.28);
    const qreal h = qMin<qreal>(360.0, height() * 0.48);
    return QRectF(width() * 0.5 - w - 34.0, height() * 0.5 - h * 0.5 + 8.0, w, h);
}

QRectF SideSelect::blueCard() const
{
    const qreal w = qMin<qreal>(420.0, width() * 0.28);
    const qreal h = qMin<qreal>(360.0, height() * 0.48);
    return QRectF(width() * 0.5 + 34.0, height() * 0.5 - h * 0.5 + 8.0, w, h);
}

QRectF SideSelect::backRect() const
{
    return QRectF(34.0, height() - 78.0, 190.0, 42.0);
}

void SideSelect::choose(Side side)
{
    if (m_leaving) return;
    m_leaving = true;
    m_anim->stop();
    emit sideChosen(side);
}

void SideSelect::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF p = event->pos();
    int h = 0;
    if (redCard().contains(p)) h = 1;
    else if (blueCard().contains(p)) h = 2;
    if (h != m_hover) { m_hover = h; update(); }
    const bool bh = backRect().contains(p);
    if (bh != m_backHover) { m_backHover = bh; update(); }
    setCursor((h != 0 || bh) ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void SideSelect::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    if (backRect().contains(event->pos())) { emit backRequested(); return; }
    if (redCard().contains(event->pos())) { choose(Side::Red); return; }
    if (blueCard().contains(event->pos())) { choose(Side::Blue); return; }
}

void SideSelect::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) { emit backRequested(); return; }
    if (event->key() == Qt::Key_1) { choose(Side::Red); return; }
    if (event->key() == Qt::Key_2) { choose(Side::Blue); return; }
    QWidget::keyPressEvent(event);
}

void SideSelect::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF all(rect());

    QLinearGradient bg(0, 0, 0, height());
    bg.setColorAt(0.0, QColor(0x0a, 0x10, 0x16));
    bg.setColorAt(0.55, QColor(0x0c, 0x16, 0x1a));
    bg.setColorAt(1.0, QColor(0x08, 0x0e, 0x12));
    p.fillRect(all, bg);

    // 斜向战术网格
    p.setPen(QPen(QColor(0x4e, 0x7a, 0x72, 20), 1));
    for (int x = -height(); x < width() + height(); x += 54) {
        p.drawLine(x, 0, x + height() / 2, height());
    }
    for (int y = 0; y < height(); y += 54) {
        p.drawLine(0, y, width(), y);
    }

    // 标题
    QFont tf("ZCOOL QingKe HuangYou");
    tf.setPixelSize(46);
    tf.setBold(true);
    p.setFont(tf);
    p.setPen(QColor(0xe8, 0xef, 0xf4));
    p.drawText(QRectF(0, 62, width(), 58), Qt::AlignHCenter | Qt::AlignVCenter,
               QString::fromUtf8("单人模式"));
    QFont subFont("ZCOOL QingKe HuangYou");
    subFont.setPixelSize(24);
    subFont.setBold(true);
    p.setFont(subFont);
    p.setPen(QColor(0xd9, 0xb0, 0x5c));
    p.drawText(QRectF(0, 126, width(), 36), Qt::AlignHCenter | Qt::AlignVCenter,
               QString::fromUtf8("先选择你要指挥的阵营"));

    QFont sf("Microsoft YaHei");
    sf.setPixelSize(13);
    p.setFont(sf);
    p.setPen(QColor(0x8f, 0xa3, 0xb6));
    p.drawText(QRectF(0, 170, width(), 26), Qt::AlignHCenter | Qt::AlignVCenter,
               QString::fromUtf8("选方后进入部署：己方单位全部手动摆放，另一方由脚本预先部署；预算 1800"));

    auto drawCard = [&](const QRectF &r, bool red, bool hover) {
        const QColor accent = red ? QColor(0xe0, 0x6a, 0x5a) : QColor(0x6a, 0x9a, 0xe8);
        const QColor dim = red ? QColor(0x4a, 0x24, 0x20) : QColor(0x1e, 0x30, 0x4c);
        const float pulse = 0.5f + 0.5f * float(std::sin(m_time * 2.2 + (red ? 0.0 : 1.7)));
        QPainterPath path;
        path.addRoundedRect(r, 12, 12);
        QLinearGradient grad(r.topLeft(), r.bottomLeft());
        grad.setColorAt(0.0, hover ? QColor(0x18, 0x24, 0x2c) : QColor(0x10, 0x18, 0x20));
        grad.setColorAt(1.0, hover ? dim.lighter(112) : QColor(0x0b, 0x12, 0x18));
        p.fillPath(path, grad);
        p.setPen(QPen(hover ? accent : accent.darker(150), hover ? 2.4 : 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        if (hover) {
            p.setPen(QPen(QColor(accent.red(), accent.green(), accent.blue(), int(40 + 40 * pulse)), 7));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(3, 3, -3, -3), 10, 10);
        }

        const qreal x = r.left() + 30.0;
        const qreal w = r.width() - 60.0;
        QFont nf("ZCOOL QingKe HuangYou");
        nf.setPixelSize(44);
        nf.setBold(true);
        p.setFont(nf);
        p.setPen(accent.lighter(118));
        p.drawText(QRectF(x, r.top() + 28.0, w, 54), Qt::AlignLeft | Qt::AlignVCenter,
                   red ? QString::fromUtf8("红方") : QString::fromUtf8("蓝方"));
        QFont tag("Microsoft YaHei");
        tag.setPixelSize(13);
        p.setFont(tag);
        p.setPen(QColor(0xa8, 0xb8, 0xc8));
        p.drawText(QRectF(x, r.top() + 86.0, w, 24), Qt::AlignLeft | Qt::AlignVCenter,
                   red ? QString::fromUtf8("左上部署区 · 先手视角") : QString::fromUtf8("右下部署区 · 后手视角"));
        p.setPen(QPen(QColor(0x2c, 0x3c, 0x4c), 1));
        p.drawLine(QPointF(x, r.top() + 122.0), QPointF(x + w, r.top() + 122.0));

        QFont bf("Microsoft YaHei");
        bf.setPixelSize(13);
        p.setFont(bf);
        const QStringList lines = red
            ? QStringList{QString::fromUtf8("你：手动部署红方全部单位"),
                          QString::fromUtf8("对手：蓝方脚本预部署 6 个单位"),
                          QString::fromUtf8("脚本蓝图：轻/中坦、侦察车、自行炮、步兵、步战"),
                          QString::fromUtf8("基地 1 + 免费采矿队 3（自动配发）")}
            : QStringList{QString::fromUtf8("你：手动部署蓝方全部单位"),
                          QString::fromUtf8("对手：红方脚本预部署 6 个单位"),
                          QString::fromUtf8("脚本蓝图：中/重坦、步战、自行炮、步兵、反坦克"),
                          QString::fromUtf8("基地 1 + 免费采矿队 3（自动配发）")};
        qreal y = r.top() + 140.0;
        for (const QString &line : lines) {
            p.setPen(QColor(0xc2, 0xd0, 0xdc));
            p.drawText(QRectF(x, y, w, 24), Qt::AlignLeft | Qt::AlignVCenter, line);
            y += 30.0;
        }

        const QRectF btn(x, r.bottom() - 64.0, w, 40.0);
        p.setPen(Qt::NoPen);
        p.setBrush(hover ? accent : accent.darker(135));
        p.drawRoundedRect(btn, 5, 5);
        QFont btnFont("ZCOOL QingKe HuangYou");
        btnFont.setPixelSize(18);
        btnFont.setBold(true);
        p.setFont(btnFont);
        p.setPen(hover ? QColor(0x0c, 0x12, 0x16) : QColor(0xf0, 0xf4, 0xf8));
        p.drawText(btn, Qt::AlignCenter,
                   red ? QString::fromUtf8("选择红方  [1]") : QString::fromUtf8("选择蓝方  [2]"));
    };
    drawCard(redCard(), true, m_hover == 1);
    drawCard(blueCard(), false, m_hover == 2);

    // 退回主界面
    const QRectF br = backRect();
    p.setPen(QPen(m_backHover ? QColor(0xe8, 0xc4, 0x7a) : QColor(0x3c, 0x52, 0x64), 1));
    p.setBrush(m_backHover ? QColor(0x1a, 0x26, 0x2e) : QColor(0x0e, 0x16, 0x1c));
    p.drawRoundedRect(br, 6, 6);
    QFont bf("ZCOOL QingKe HuangYou");
    bf.setPixelSize(16);
    p.setFont(bf);
    p.setPen(m_backHover ? QColor(0xf4, 0xe2, 0xb8) : QColor(0xc0, 0xcf, 0xdb));
    p.drawText(br, Qt::AlignCenter, QString::fromUtf8("← 返回主界面  [Esc]"));

    QFont footer("Microsoft YaHei");
    footer.setPixelSize(13);
    p.setFont(footer);
    p.setPen(QColor(0x5f, 0x78, 0x8a));
    p.drawText(QRectF(240, height() - 78.0, width() - 280, 42), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8("部署阶段可右键删除己方单位；脚本预部署的对手单位不可编辑"));
}
