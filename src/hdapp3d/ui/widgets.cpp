#include "ui/widgets.h"
#include "view/terrain.h"

#include <QFont>
#include <QFontMetrics>
#include <QPainterPath>
#include <QPolygonF>
#include <QLineF>
#include <QPainter>
#include <QPen>
#include <QMouseEvent>
#include <cmath>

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

UnitCard::UnitCard(QWidget *parent) : QWidget(parent) { setFixedHeight(150); }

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
    p.drawText(QRectF(14,8,200,20), Qt::AlignLeft|Qt::AlignVCenter, QString::fromUtf8("单位信息"));
    if (!m_has) {
        p.setPen(QColor(0x8a,0x9c,0xae));
        QFont f("Microsoft YaHei",9); p.setFont(f);
        p.drawText(QRectF(14,40,r.width()-28,18), Qt::AlignLeft, QString::fromUtf8("未选中单位"));
        p.setPen(QColor(0x5f,0x75,0x88));
        QFont hf("Microsoft YaHei",8); p.setFont(hf);
        p.drawText(QRectF(14,64,r.width()-28,15), Qt::AlignLeft, QString::fromUtf8("左键点选 / 框选多单位，右键地面移动"));
        p.drawText(QRectF(14,82,r.width()-28,15), Qt::AlignLeft, QString::fromUtf8("右键敌人指定目标；移动路径贴地随地形起伏"));
        p.drawText(QRectF(14,100,r.width()-28,15), Qt::AlignLeft, QString::fromUtf8("黄圈射程 · 蓝圈视野 · 绿圈补给 · 金色移动路径"));
        return;
    }
    const QColor sideColor = (m_u.side==Side::Red) ? QColor(0xd0,0x4a,0x3a) : QColor(0x3f,0x78,0xd0);
    p.fillRect(QRectF(r.left()+8, 34, 3, r.height()-46), sideColor);
    QFont nf("ZCOOL QingKe HuangYou",12); nf.setBold(true); p.setFont(nf);
    p.setPen(QColor(0xe2,0xea,0xf2));
    p.drawText(QRectF(20,28,r.width()-30,16), Qt::AlignLeft|Qt::AlignVCenter, m_u.id);
    QFont sf("ZCOOL QingKe HuangYou",9); p.setFont(sf);
    p.setPen(QColor(0x9a,0xac,0xbf));
    const QString shownName = m_displayName.isEmpty() ? QString("%1/%2").arg(m_u.type, m_u.model) : m_displayName;
    p.drawText(QRectF(20,44,r.width()-30,14), Qt::AlignLeft, QString("%1 · %2").arg(m_u.side==Side::Red?QString::fromUtf8("红方"):QString::fromUtf8("蓝方"), shownName));
    p.drawText(QRectF(20,58,r.width()-30,14), Qt::AlignLeft, QString::fromUtf8("位置 (%1, %2)   方向 %3°").arg(m_u.pos.x,0,'f',0).arg(m_u.pos.y,0,'f',0).arg(m_u.heading,0,'f',0));
    p.drawText(QRectF(20,72,r.width()-30,14), Qt::AlignLeft, QString::fromUtf8("目标 %1").arg(m_u.targetId.isEmpty()?QString::fromUtf8("无"):m_u.targetId));
    const int barX = 20, barW = int(r.width())-40;
    auto drawBar=[&](int y,const QString &label,double ratio,const QColor &c){
        p.setPen(QColor(0x7f,0x92,0xa5)); QFont f("ZCOOL QingKe HuangYou",9); p.setFont(f);
        p.drawText(QRectF(barX,y,barW,12), Qt::AlignLeft|Qt::AlignVCenter, label);
        const QRectF bg(barX,y+14,barW,7);
        p.setPen(Qt::NoPen); p.setBrush(QColor(0x1a,0x26,0x31)); p.drawRoundedRect(bg,3,3);
        QRectF fg=bg; fg.setWidth(bg.width()*qBound(0.0,ratio,1.0));
        p.setBrush(c); p.drawRoundedRect(fg,3,3);
    };
    drawBar(88, QString::fromUtf8("生命 %1/%2").arg(m_u.hp).arg(m_u.maxHp), m_u.maxHp>0?double(m_u.hp)/m_u.maxHp:0.0, sideColor);
    drawBar(114, (m_u.type == QLatin1String("supply")
                      ? QString::fromUtf8("补给 %1/%2").arg(m_u.ammo).arg(m_u.maxAmmo)
                      : QString::fromUtf8("弹药 %1/%2").arg(m_u.ammo).arg(m_u.maxAmmo)),
            m_u.maxAmmo>0?double(m_u.ammo)/m_u.maxAmmo:0.0, QColor(0xd9,0xb0,0x5c));
}

MiniMap::MiniMap(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(250);
    terrain::build();
    m_terrain = QImage(160, 160, QImage::Format_RGB888);
    if (!m_terrain.isNull()) {
        terrain::sampleMiniMap(160, 160, m_terrain.bits());
    }
}

void MiniMap::setSnapshot(const Snapshot &s, const QString &selected) { m_snap=s; m_selected=selected; update(); }

void MiniMap::setSelectedRange(double range, double sight, double support) {
    m_selRange = range;
    m_selSight = sight;
    m_selSupport = support;
    update();
}

void MiniMap::setCamera(const QVector3D &center, float halfHeight, float yawDeg)
{
    m_camCenter = center;
    m_camHalf = halfHeight;
    m_camYaw = yawDeg;
    update();
}

QRectF MiniMap::mapRect() const
{
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    const qreal side = qMin<qreal>(160.0, r.height() - 88.0);
    return QRectF(r.left() + 10.0, r.top() + 28.0, side, side);
}

void MiniMap::mousePressEvent(QMouseEvent *e)
{
    if (!m_onFocus) { return; }
    const QRectF field = mapRect();
    if (!field.contains(e->pos())) { return; }
    m_onFocus((e->pos().x() - field.left()) / field.width() * 2000.0,
              (e->pos().y() - field.top()) / field.height() * 2000.0);
}

void MiniMap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    p.setBrush(QColor(0x0b, 0x12, 0x18));
    p.setPen(QPen(QColor(0x1e, 0x2f, 0x3f), 1));
    p.drawRoundedRect(r, 8, 8);

    QFont titleFont("ZCOOL QingKe HuangYou");
    titleFont.setPixelSize(12);
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.setPen(QColor(0xd9, 0xb0, 0x5c));
    p.drawText(QRectF(12, 7, 170, 18), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("战场态势"));
    p.setPen(QColor(0x5f, 0x7a, 0x88));
    QFont smallFont("Microsoft YaHei");
    smallFont.setPixelSize(9);
    p.setFont(smallFont);
    p.drawText(QRectF(110, 7, 170, 18), Qt::AlignRight | Qt::AlignVCenter, QString::fromUtf8("地形沙盘 · 经济对比"));

    const QRectF field = mapRect();
    const qreal side = field.width();
    auto toMap = [&](double dx, double dy) {
        return QPointF(field.left() + dx / 2000.0 * side, field.top() + dy / 2000.0 * side);
    };

    {
        QPainterPath clip;
        clip.addRoundedRect(field, 4, 4);
        p.save();
        p.setClipPath(clip);
        if (!m_terrain.isNull()) {
            p.drawImage(field, m_terrain);
        } else {
            p.fillRect(field, QColor(0x1c, 0x28, 0x1d));
        }
        p.fillRect(field, QColor(4, 9, 12, 34));
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0x35, 0x50, 0x57), 1));
        p.drawRoundedRect(field, 4, 4);
    }

    // 地图上的圈/点/镜头框全部裁在沙盘内，避免大射程圈或镜头框画到图例/经济栏上。
    p.save();
    p.setClipRect(field);
    for (int i = 0; i < 2; ++i) {
        const Side sd = (i == 0) ? Side::Red : Side::Blue;
        const QPointF c = toMap((i == 0 ? 300.0 : 1700.0), (i == 0 ? 300.0 : 1700.0));
        const qreal rad = 240.0 / 2000.0 * side;
        p.setBrush(sd == Side::Red ? QColor(0xd0, 0x4a, 0x3a, 40) : QColor(0x3f, 0x78, 0xd0, 40));
        p.setPen(QPen(sd == Side::Red ? QColor(0xe0, 0x6a, 0x5a, 170) : QColor(0x6a, 0x9a, 0xe8, 170), 1.2));
        p.drawEllipse(c, rad, rad);
    }

    static const double kMinePos[3][2] = {{1800.0, 200.0}, {200.0, 1800.0}, {1000.0, 1000.0}};
    for (const auto &mp : kMinePos) {
        int redMiners = 0, blueMiners = 0;
        for (const auto &u : m_snap.units) {
            if (u.type != QLatin1String("miner")) continue;
            if (m_hasVisible && !m_visibleUnits.contains(u.id)) continue;
            if (std::hypot(u.pos.x - mp[0], u.pos.y - mp[1]) <= 100.0) {
                (u.side == Side::Red ? redMiners : blueMiners) += 1;
            }
        }
        const QPointF c = toMap(mp[0], mp[1]);
        const qreal rad = qMax<qreal>(3.0, 100.0 / 2000.0 * side);
        QColor edge(0xe8, 0xc4, 0x7a, 220);
        if (redMiners > 0 && blueMiners == 0) edge = QColor(0xe8, 0x6a, 0x5a, 235);
        else if (blueMiners > 0 && redMiners == 0) edge = QColor(0x6a, 0x9a, 0xf0, 235);
        p.setBrush(QColor(0xe8, 0xc4, 0x7a, redMiners + blueMiners > 0 ? 70 : 28));
        p.setPen(QPen(edge, 1.4));
        p.drawEllipse(c, rad, rad);
        p.setBrush(edge);
        p.setPen(Qt::NoPen);
        p.drawEllipse(c, 1.5, 1.5);
    }

    if (!m_selected.isEmpty() && (m_selRange > 0.0 || m_selSight > 0.0 || m_selSupport > 0.0)) {
        for (const auto &u : m_snap.units) {
            if (u.id != m_selected) continue;
            const QPointF c = toMap(u.pos.x, u.pos.y);
            if (m_selRange > 0.0) {
                const qreal rad = m_selRange / 2000.0 * side;
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(255, 196, 72, 210), 1.3));
                p.drawEllipse(c, rad, rad);
            }
            if (m_selSight > 0.0) {
                const qreal rad = m_selSight / 2000.0 * side;
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(82, 214, 255, 190), 1.1));
                p.drawEllipse(c, rad, rad);
            }
            if (m_selSupport > 0.0) {
                const qreal rad = m_selSupport / 2000.0 * side;
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(96, 226, 132, 220), 1.4));
                p.drawEllipse(c, rad, rad);
            }
            break;
        }
    }

    for (const auto &u : m_snap.units) {
        if (m_hasVisible && !m_visibleUnits.contains(u.id)) continue;
        const QPointF c = toMap(u.pos.x, u.pos.y);
        const bool sel = (u.id == m_selected);
        const QColor col = (u.side == Side::Red) ? QColor(0xe8, 0x62, 0x50) : QColor(0x62, 0x96, 0xf0);
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        if (sel) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(255, 238, 160, 240), 1.4));
            p.drawEllipse(c, 4.8, 4.8);
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawEllipse(c, 2.8, 2.8);
        } else {
            p.drawEllipse(c, 2.4, 2.4);
        }
    }

    if (m_camHalf > 0.0f) {
        const double dx = (m_camCenter.x() + 300.0) / 600.0 * 2000.0;
        const double dy = (m_camCenter.z() + 300.0) / 600.0 * 2000.0;
        const double half = m_camHalf * 3.3333;
        const QPointF center = toMap(dx, dy);
        const qreal rx = half / 2000.0 * side;
        const qreal ry = rx;
        QPolygonF poly;
        poly << QPointF(center.x() - rx, center.y()) << QPointF(center.x(), center.y() - ry)
             << QPointF(center.x() + rx, center.y()) << QPointF(center.x(), center.y() + ry);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(220, 230, 245, 180), 1.1));
        p.drawPolygon(poly);
    }

    p.restore();

    // 地图右侧图例
    {
        const qreal lx = field.right() + 10.0;
        QFont lf("Microsoft YaHei");
        lf.setPixelSize(9);
        p.setFont(lf);
        auto legendDot = [&](qreal y, const QColor &c, const QString &text) {
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(QPointF(lx + 4, y + 6), 3.0, 3.0);
            p.setPen(QColor(0xa8, 0xb8, 0xc6));
            p.drawText(QRectF(lx + 13, y, 100, 13), Qt::AlignLeft | Qt::AlignVCenter, text);
        };
        legendDot(field.top() + 4.0, QColor(0xe0, 0x6a, 0x5a), QString::fromUtf8("红方基地"));
        legendDot(field.top() + 22.0, QColor(0x6a, 0x9a, 0xe8), QString::fromUtf8("蓝方基地"));
        legendDot(field.top() + 40.0, QColor(0xe8, 0xc4, 0x7a), QString::fromUtf8("矿场 · 染色=占矿"));
        p.setPen(QPen(QColor(220, 230, 245, 190), 1.1));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(QPolygonF() << QPointF(lx + 4, field.top() + 57)
                                  << QPointF(lx + 8, field.top() + 62)
                                  << QPointF(lx + 4, field.top() + 67)
                                  << QPointF(lx, field.top() + 62));
        p.setPen(QColor(0xa8, 0xb8, 0xc6));
        p.drawText(QRectF(lx + 13, field.top() + 56.0, 100, 13), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("镜头范围"));
        p.setPen(QColor(0x5f, 0x7a, 0x88));
        p.drawText(QRectF(lx, field.top() + 82.0, 100, 30), Qt::AlignLeft | Qt::TextWordWrap,
                   QString::fromUtf8("点击沙盘跳转\n镜头；敌人只在当前视野显示"));
    }

    // 地图下方：双方经济/积分
    QFont f("Microsoft YaHei");
    f.setPixelSize(10);
    QFont fs("Microsoft YaHei");
    fs.setPixelSize(9);
    auto sgn = [](int v) { return QString("%1%2").arg(v >= 0 ? "+" : "").arg(v); };
    const qreal y0 = field.bottom() + 7.0;
    const qreal lx = 10.0, rx = 150.0;
    auto text = [&](qreal x, qreal y, qreal w, const QColor &c, const QString &t, const QFont &font) {
        p.setFont(font);
        p.setPen(c);
        p.drawText(QRectF(x, y, w, 12), Qt::AlignLeft | Qt::AlignVCenter, t);
    };
    text(lx, y0, 136, QColor(0xf0, 0x7a, 0x68),
         QString::fromUtf8("红 金%1 +%2/s").arg(m_snap.redCash).arg(m_snap.redIncome), f);
    text(rx, y0, 136, QColor(0x7a, 0xa8, 0xf5),
         QString::fromUtf8("蓝 金%1 +%2/s").arg(m_snap.blueCash).arg(m_snap.blueIncome), f);
    text(lx, y0 + 14.0, 136, QColor(0xa8, 0x8f, 0x8a),
         QString::fromUtf8("矿%1 兵%2 分%3").arg(m_snap.redMines).arg(m_snap.redCost).arg(m_snap.redScore), fs);
    text(rx, y0 + 14.0, 136, QColor(0x8f, 0x9f, 0xb8),
         QString::fromUtf8("矿%1 兵%2 分%3").arg(m_snap.blueMines).arg(m_snap.blueCost).arg(m_snap.blueScore), fs);
    p.setPen(QPen(QColor(0x24, 0x38, 0x44), 1));
    p.drawLine(QPointF(lx, y0 + 28.0), QPointF(r.right() - 8.0, y0 + 28.0));
    text(lx, y0 + 32.0, 276, QColor(0xf2, 0xd2, 0x8a),
         QString::fromUtf8("差额  金%1   收入%2/s   矿%3   积分%4")
             .arg(sgn(m_snap.redCash - m_snap.blueCash))
             .arg(sgn(m_snap.redIncome - m_snap.blueIncome))
             .arg(sgn(m_snap.redMines - m_snap.blueMines))
             .arg(sgn(m_snap.redScore - m_snap.blueScore)), fs);
}

IconButton *makeButton(QWidget *parent, const QString &symbol, const QString &text)
{
    return new IconButton(symbol, text, parent);
}
