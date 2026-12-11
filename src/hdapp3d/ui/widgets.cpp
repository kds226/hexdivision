#include "ui/widgets.h"

#include <QFont>
#include <QLineF>
#include <QPainter>
#include <QPen>
#include <QMouseEvent>

IconButton::IconButton(const QString &glyph, const QString &label, QWidget *parent)
    : QAbstractButton(parent), m_glyph(glyph), m_label(label)
{
    setCursor(Qt::PointingHandCursor);
    setFixedSize(96,50);
    setAttribute(Qt::WA_Hover, true);
}

void IconButton::setLabel(const QString &label) { m_label=label; update(); }

void IconButton::setGlyph(const QString &glyph) { m_glyph=glyph; update(); }

void IconButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
    QColor bg(0x11,0x1a,0x24), border(0x25,0x38,0x4a);
    if (isDown()) bg = QColor(0x0d,0x14,0x1b);
    else if (underMouse()) { bg = QColor(0x17,0x25,0x32); border = QColor(0x3c,0x5a,0x74); }
    p.setBrush(bg); p.setPen(QPen(border,1));
    p.drawRoundedRect(r,6,6);
    p.setPen(QColor(0xd9,0xb0,0x5c));
    QFont gf("ZCOOL QingKe HuangYou",14); gf.setBold(true); p.setFont(gf);
    // 图标按实际字宽量，⚔ 这种宽符号不再压到标题上
    const QFontMetrics gm(gf);
    const int gw = m_glyph.isEmpty() ? 0 : qBound(10, gm.horizontalAdvance(m_glyph), 22);
    if (gw > 0) {
        p.drawText(QRectF(8,4,gw,r.height()-8), Qt::AlignCenter, m_glyph);
    }
    p.setPen(QColor(0xcc,0xd7,0xe3));
    QFont tf("ZCOOL QingKe HuangYou",11); tf.setBold(true); p.setFont(tf);
    // 没有图标时文字从左边距起排，省下 26px 给两个汉字，按钮不必再为「✕/★」留白
    const qreal textX = gw > 0 ? (8 + gw + 3) : 8;
    p.drawText(QRectF(textX,4,r.width()-textX-4,r.height()-8), Qt::AlignVCenter|Qt::AlignLeft, m_label);
}

StatChip::StatChip(const QString &label, const QColor &color, QWidget *parent)
    : QWidget(parent), m_label(label), m_color(color)
{
    setFixedSize(130,52);
}

void StatChip::setValue(const QString &value) { m_value=value; update(); }

void StatChip::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
    p.setBrush(QColor(0x0f,0x17,0x20)); p.setPen(QPen(QColor(0x1e,0x2f,0x3f),1));
    p.drawRoundedRect(r,6,6);
    p.fillRect(QRectF(r.left()+1, r.top()+6, 3, r.height()-12), m_color);
    QFont lf("ZCOOL QingKe HuangYou",9); p.setFont(lf);
    p.setPen(QColor(0x7f,0x92,0xa5));
    p.drawText(QRectF(12,3,r.width()-16,18), Qt::AlignLeft|Qt::AlignVCenter, m_label);
    QFont vf("Rajdhani",17); vf.setBold(true); p.setFont(vf);
    p.setPen(QColor(0xe2,0xea,0xf2));
    p.drawText(QRectF(12,21,r.width()-16,20), Qt::AlignLeft|Qt::AlignVCenter, m_value);
}

UnitCard::UnitCard(QWidget *parent) : QWidget(parent) { setFixedHeight(226); }

void UnitCard::setUnit(const UnitSnapshot &u) { m_has=true; m_u=u; update(); }

void UnitCard::clear() { m_has=false; update(); }

void UnitCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
    p.setBrush(QColor(0x0f,0x17,0x20)); p.setPen(QPen(QColor(0x1e,0x2f,0x3f),1));
    p.drawRoundedRect(r,8,8);
    QFont tf("ZCOOL QingKe HuangYou",12); tf.setBold(true); p.setFont(tf);
    p.setPen(QColor(0xd9,0xb0,0x5c));
    p.drawText(QRectF(14,10,200,20), Qt::AlignLeft|Qt::AlignVCenter, QString::fromUtf8("单位信息"));
    if (!m_has) {
        p.setPen(QColor(0x6f,0x82,0x95));
        QFont f("Microsoft YaHei",9); p.setFont(f);
        p.drawText(QRectF(14,44,r.width()-28,30), Qt::AlignLeft, QString::fromUtf8("未选中单位"));
        return;
    }
    const QColor sideColor = (m_u.side==Side::Red) ? QColor(0xd0,0x4a,0x3a) : QColor(0x3f,0x78,0xd0);
    p.fillRect(QRectF(r.left()+8, 38, 3, r.height()-52), sideColor);
    QFont nf("ZCOOL QingKe HuangYou",13); nf.setBold(true); p.setFont(nf);
    p.setPen(QColor(0xe2,0xea,0xf2));
    p.drawText(QRectF(20,36,r.width()-30,18), Qt::AlignLeft|Qt::AlignVCenter, m_u.id);
    QFont sf("ZCOOL QingKe HuangYou",10); p.setFont(sf);
    p.setPen(QColor(0x9a,0xac,0xbf));
    p.drawText(QRectF(20,56,r.width()-30,16), Qt::AlignLeft, QString("%1 · %2/%3").arg(m_u.side==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方"), m_u.type, m_u.model));
    p.drawText(QRectF(20,76,r.width()-30,16), Qt::AlignLeft, QString::fromUtf8("位置 (%1, %2)   方向 %3°").arg(m_u.pos.x,0,'f',0).arg(m_u.pos.y,0,'f',0).arg(m_u.heading,0,'f',0));
    p.drawText(QRectF(20,96,r.width()-30,16), Qt::AlignLeft, QString::fromUtf8("目标 %1").arg(m_u.targetId.isEmpty()?QString::fromUtf8("无"):m_u.targetId));
    const int barX = 20, barW = int(r.width())-40;
    auto drawBar=[&](int y,const QString &label,double ratio,const QColor &c){
        p.setPen(QColor(0x7f,0x92,0xa5)); QFont f("ZCOOL QingKe HuangYou",9); p.setFont(f);
        p.drawText(QRectF(barX,y,barW,12), Qt::AlignLeft|Qt::AlignVCenter, label);
        const QRectF bg(barX,y+14,barW,7);
        p.setPen(Qt::NoPen); p.setBrush(QColor(0x1a,0x26,0x31)); p.drawRoundedRect(bg,3,3);
        QRectF fg=bg; fg.setWidth(bg.width()*qBound(0.0,ratio,1.0));
        p.setBrush(c); p.drawRoundedRect(fg,3,3);
    };
    drawBar(120, QString::fromUtf8("生命 %1/%2").arg(m_u.hp).arg(m_u.maxHp), m_u.maxHp>0?double(m_u.hp)/m_u.maxHp:0.0, sideColor);
    drawBar(158, QString::fromUtf8("弹药 %1/%2").arg(m_u.ammo).arg(m_u.maxAmmo), m_u.maxAmmo>0?double(m_u.ammo)/m_u.maxAmmo:0.0, QColor(0xd9,0xb0,0x5c));
}

MiniMap::MiniMap(QWidget *parent) : QWidget(parent) { setFixedHeight(170); }

void MiniMap::setSnapshot(const Snapshot &s, const QString &selected) { m_snap=s; m_selected=selected; update(); }

void MiniMap::setSelectedRange(double range, double sight) {
    m_selRange = range;
    m_selSight = sight;
    update();
}

void MiniMap::setCamera(const QVector3D &center, float halfHeight, float yawDeg)
{
    m_camCenter = center;
    m_camHalf = halfHeight;
    m_camYaw = yawDeg;
    update();
}

void MiniMap::mousePressEvent(QMouseEvent *e)
{
    if (!m_onFocus) { return; }
    const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
    const QRectF field(r.left()+10, r.top()+28, r.width()-20, r.height()-38);
    if (!field.contains(e->pos())) { return; }
    m_onFocus((e->pos().x()-field.left()) / field.width() * 2000.0,
              (e->pos().y()-field.top()) / field.height() * 2000.0);
}

void MiniMap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1,1,-1,-1);
    p.setBrush(QColor(0x0b,0x12,0x18)); p.setPen(QPen(QColor(0x1e,0x2f,0x3f),1));
    p.drawRoundedRect(r,8,8);
    QFont f("ZCOOL QingKe HuangYou",10); f.setBold(true); p.setFont(f); p.setPen(QColor(0x8fa3b8));
    p.drawText(QRectF(12,8,140,16), Qt::AlignLeft|Qt::AlignVCenter, QString::fromUtf8("战场态势"));
    const QRectF field(r.left()+10, r.top()+28, r.width()-20, r.height()-38);
    p.setBrush(QColor(0x1c,0x28,0x1d)); p.setPen(QPen(QColor(0x2c,0x42,0x30),1));
    p.drawRect(field);
    p.setPen(QPen(QColor(0x3a,0x50,0x3a),1,Qt::DashLine));
    p.drawLine(QPointF(field.center().x(),field.top()), QPointF(field.center().x(),field.bottom()));
    // 选中单位的射程/视野圈：小地图上也给一个大概范围
    if (!m_selected.isEmpty() && (m_selRange > 0.0 || m_selSight > 0.0)) {
        for (const auto &u : m_snap.units) {
            if (u.id != m_selected) { continue; }
            const double cx = field.left() + u.pos.x / 2000.0 * field.width();
            const double cy = field.top() + u.pos.y / 2000.0 * field.height();
            if (m_selSight > 0.0) {
                const double rx = m_selSight / 2000.0 * field.width();
                const double ry = m_selSight / 2000.0 * field.height();
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(80, 175, 235, 120), 1.0, Qt::DashLine));
                p.drawEllipse(QPointF(cx, cy), rx, ry);
            }
            if (m_selRange > 0.0) {
                const double rx = m_selRange / 2000.0 * field.width();
                const double ry = m_selRange / 2000.0 * field.height();
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(255, 190, 70, 210), 1.4));
                p.drawEllipse(QPointF(cx, cy), rx, ry);
            }
            break;
        }
    }
    for (const auto &u : m_snap.units) {
        const double x=field.left()+u.pos.x/2000.0*field.width();
        const double y=field.top()+u.pos.y/2000.0*field.height();
        const QColor c=(u.side==Side::Red)?QColor(0xe0,0x5a,0x4a):QColor(0x4a,0x8a,0xe8);
        p.setBrush(c); p.setPen(Qt::NoPen);
        const double rad=(u.id==m_selected)?4.5:2.6;
        p.drawEllipse(QPointF(x,y),rad,rad);
    }
    if (m_camHalf > 0.0f) {
        const double dx=(m_camCenter.x()+300.0)/600.0*2000.0;
        const double dy=(m_camCenter.z()+300.0)/600.0*2000.0;
        const double half=m_camHalf*3.3333;
        const QPointF center(field.left()+dx/2000.0*field.width(), field.top()+dy/2000.0*field.height());
        const double rx=half/2000.0*field.width();
        const double ry=half/2000.0*field.height();
        QPolygonF poly;
        poly << QPointF(center.x()-rx,center.y()) << QPointF(center.x(),center.y()-ry)
             << QPointF(center.x()+rx,center.y()) << QPointF(center.x(),center.y()+ry);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(220,230,245,190),1.2));
        p.drawPolygon(poly);
    }
}

IconButton *makeButton(QWidget *parent, const QString &symbol, const QString &text)
{
    return new IconButton(symbol, text, parent);
}
