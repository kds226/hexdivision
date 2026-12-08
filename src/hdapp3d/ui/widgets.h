#pragma once
#include <QAbstractButton>
#include <QWidget>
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
    void setIconFile(const QString &path);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_glyph, m_label, m_iconPath;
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
    void clear();
protected:
    void paintEvent(QPaintEvent *) override;
private:
    bool m_has = false;
    UnitSnapshot m_u;
};

class MiniMap : public QWidget {
public:
    explicit MiniMap(QWidget *parent = nullptr);
    void setSnapshot(const Snapshot &s, const QString &selected);
    void setCamera(const QVector3D &center, float halfHeight, float yawDeg);
    void setOnFocus(std::function<void(double,double)> f) { m_onFocus = std::move(f); }
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
private:
    Snapshot m_snap;
    QString m_selected;
    QVector3D m_camCenter;
    float m_camHalf = 0.0f;
    float m_camYaw = 45.0f;
    std::function<void(double,double)> m_onFocus;
};

class ScanlineOverlay : public QWidget {
public:
    explicit ScanlineOverlay(QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
};

IconButton *makeButton(QWidget *parent, const QString &symbol, const QString &text);
