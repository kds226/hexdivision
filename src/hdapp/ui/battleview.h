#pragma once

// 战场视图：用图形框架绘制战场、障碍物、单元与射程圈，并处理点选与缩放平移。
// 场景坐标即战场坐标，视图负责缩放到控件尺寸。

#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHash>

#include "domain/battlefield.h"
#include "domain/snapshot.h"

// 单个单元的图形项。绘制形状表示兵种，颜色表示阵营，边框形状作二次编码。
class UnitItem : public QGraphicsItem {
public:
    explicit UnitItem(const UnitSnapshot &snapshot);

    void applySnapshot(const UnitSnapshot &snapshot);
    const UnitSnapshot &snapshot() const { return m_snapshot; }

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

    enum { Type = UserType + 1 };
    int type() const override { return Type; }

    void setSelectedUnit(bool selected);
    bool isSelectedUnit() const { return m_selected; }

private:
    UnitSnapshot m_snapshot;
    bool m_selected = false;
};

class BattleView : public QGraphicsView {
    Q_OBJECT

public:
    explicit BattleView(QWidget *parent = nullptr);

    void setField(const Battlefield &field);
    void applySnapshot(const Snapshot &snapshot);

    // 当前选中的单元编号；无选中时为空。
    QString selectedUnitId() const { return m_selectedId; }

    // 以编程方式选中单元，用于截图与演示。
    void selectUnit(const QString &unitId);

signals:
    void unitPicked(const QString &unitId);

protected:
    // 背景在视图层绘制：网格、障碍物与中线都在此处，坐标即场景坐标。
    void drawBackground(QPainter *painter, const QRectF &rect) override;
    // 前景在选中单元处画射程圈。
    void drawForeground(QPainter *painter, const QRectF &rect) override;

    void mousePressEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void fitScene();

    QGraphicsScene *m_scene = nullptr;
    Battlefield m_field{2000.0, 1200.0};
    QHash<QString, UnitItem *> m_items;
    QString m_selectedId;
    bool m_fitted = false;
};
