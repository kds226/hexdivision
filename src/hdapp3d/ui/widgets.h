#pragma once
#include <QAbstractButton>
#include <QWidget>
#include <QSet>
#include <QImage>
#include <QLabel>
#include <QVector3D>
#include <functional>
#include <QPlainTextEdit>
#include "domain/snapshot.h"
#include "domain/types.h"

class IconButton : public QAbstractButton {
public:
    IconButton(const QString &glyph, const QString &label, QWidget *parent = nullptr);
    void setLabel(const QString &label);
    void setGlyph(const QString &glyph);
    QString label() const { return m_label; }
    // 基类 setText 只改内部 text()，我们自绘用的是 m_label，必须一起改
    void setText(const QString &text) { setLabel(text); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_glyph, m_label;
};

class StatChip : public QWidget {
public:
    StatChip(const QString &label, const QColor &color, QWidget *parent = nullptr);
    void setValue(const QString &value);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_label, m_value;
    QColor m_color;
};

class UnitCard : public QWidget {
public:
    explicit UnitCard(QWidget *parent = nullptr);
    void setUnit(const UnitSnapshot &u);
    void setDisplayName(const QString &name) { m_displayName = name; update(); }
    void clear();
protected:
    void paintEvent(QPaintEvent *) override;
private:
    bool m_has = false;
    UnitSnapshot m_u;
    QString m_displayName;
};

class MiniMap : public QWidget {
public:
    explicit MiniMap(QWidget *parent = nullptr);
    void setSnapshot(const Snapshot &s, const QString &selected);
    void setSelectedRange(double range, double sight, double support = 0.0);
    void setVisibleUnits(const QSet<QString> &ids) { m_visibleUnits = ids; m_hasVisible = true; }
    void setCamera(const QVector3D &center, float halfHeight, float yawDeg);
    void setOnFocus(std::function<void(double,double)> f) { m_onFocus = std::move(f); }
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
private:
    QRectF mapRect() const;
    QImage m_terrain;
    Snapshot m_snap;
    QString m_selected;
    QSet<QString> m_visibleUnits;
    bool m_hasVisible = false;
    QVector3D m_camCenter;
    float m_camHalf = 0.0f;
    float m_camYaw = 45.0f;
    double m_selRange = 0.0;   // 领域单位
    double m_selSight = 0.0;
    double m_selSupport = 0.0; // 补给车绿圈半径（领域单位）
    std::function<void(double,double)> m_onFocus;
};

IconButton *makeButton(QWidget *parent, const QString &symbol, const QString &text);
