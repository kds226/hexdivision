#pragma once
#include <QAbstractButton>
#include <QWidget>
#include <QPainter>
#include <QFont>
#include <QLabel>
#include <QLineF>
#include <QPlainTextEdit>
#include "domain/snapshot.h"
#include "domain/types.h"

class IconButton : public QAbstractButton {
public:
    IconButton(const QString &glyph, const QString &label, QWidget *parent=nullptr)
        : QAbstractButton(parent), m_glyph(glyph), m_label(label) {
        setCursor(Qt::PointingHandCursor);
        setFixedSize(96,50);
        setAttribute(Qt::WA_Hover, true);
    }
    void setLabel(const QString &label) { m_label=label; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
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
        p.drawText(QRectF(8,4,24,r.height()-8), Qt::AlignCenter, m_glyph);
        p.setPen(QColor(0xcc,0xd7,0xe3));
        QFont tf("ZCOOL QingKe HuangYou",11); tf.setBold(true); p.setFont(tf);
        p.drawText(QRectF(34,4,r.width()-38,r.height()-8), Qt::AlignVCenter|Qt::AlignLeft, m_label);
    }
private:
    QString m_glyph, m_label;
};

class StatChip : public QWidget {
public:
    StatChip(const QString &label, const QColor &color, QWidget *parent=nullptr)
        : QWidget(parent), m_label(label), m_color(color) { setFixedSize(130,52); }
    void setValue(const QString &value) { m_value=value; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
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
private:
    QString m_label, m_value, m_colorStr;
    QColor m_color;
};

class UnitCard : public QWidget {
public:
    explicit UnitCard(QWidget *parent=nullptr) : QWidget(parent) { setFixedHeight(226); }
    void setUnit(const UnitSnapshot &u) { m_has=true; m_u=u; update(); }
    void clear() { m_has=false; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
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
private:
    bool m_has=false;
    UnitSnapshot m_u;
};

class MiniMap : public QWidget {
public:
    explicit MiniMap(QWidget *parent=nullptr) : QWidget(parent) { setFixedHeight(170); }
    void setSnapshot(const Snapshot &s, const QString &selected) { m_snap=s; m_selected=selected; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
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
        for (const auto &u : m_snap.units) {
            const double x=field.left()+u.pos.x/2000.0*field.width();
            const double y=field.top()+u.pos.y/1200.0*field.height();
            const QColor c=(u.side==Side::Red)?QColor(0xe0,0x5a,0x4a):QColor(0x4a,0x8a,0xe8);
            p.setBrush(c); p.setPen(Qt::NoPen);
            const double rad=(u.id==m_selected)?4.5:2.6;
            p.drawEllipse(QPointF(x,y),rad,rad);
        }
    }
private:
    Snapshot m_snap;
    QString m_selected;
};

static IconButton *makeButton(QWidget *parent, const QString &symbol, const QString &text)
{
    return new IconButton(symbol, text, parent);
}

