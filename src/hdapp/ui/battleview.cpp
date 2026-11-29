#include "ui/battleview.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include "domain/weapon.h"
#include "ui/theme.h"

namespace {

constexpr double kUnitSize = 60.0;   // 单元符号直径，战场坐标单位（视野缩放到约 22 像素）
constexpr double kGridStep = 100.0;  // 背景网格间距
constexpr double kHitRadius = 60.0;   // 点选命中半径

// 按兵种画内部图形。形状本身承载语义，颜色只作阵营区分。
void drawTypeGlyph(QPainter *p, const QString &type, double half) {
    const double r = half * 0.55;

    if (type == QLatin1String("tank")) {
        p->drawEllipse(QPointF(0, 0), r, r * 0.72);
    } else if (type == QLatin1String("armor")) {
        QPolygonF diamond;
        diamond << QPointF(0, -r) << QPointF(r, 0) << QPointF(0, r) << QPointF(-r, 0);
        p->drawPolygon(diamond);
    } else if (type == QLatin1String("artillery")) {
        p->setBrush(p->pen().color());
        p->drawEllipse(QPointF(0, 0), r * 0.62, r * 0.62);
        p->setBrush(Qt::NoBrush);
    } else if (type == QLatin1String("missile") || type == QLatin1String("atgm")) {
        QPolygonF arrow;
        arrow << QPointF(0, -r) << QPointF(r * 0.7, r * 0.6) << QPointF(0, r * 0.2)
              << QPointF(-r * 0.7, r * 0.6);
        p->drawPolygon(arrow);
    } else if (type == QLatin1String("infantry")) {
        p->drawLine(QPointF(-r * 0.7, -r * 0.7), QPointF(r * 0.7, r * 0.7));
        p->drawLine(QPointF(-r * 0.7, r * 0.7), QPointF(r * 0.7, -r * 0.7));
    } else if (type == QLatin1String("radar")) {
        QRectF arc(-r, -r, 2 * r, 2 * r);
        p->drawArc(arc, 30 * 16, 120 * 16);
        p->drawLine(QPointF(0, 0), QPointF(r * 0.87, -r * 0.5));
        p->drawLine(QPointF(0, 0), QPointF(r * 0.87, r * 0.5));
    } else if (type == QLatin1String("aircraft")) {
        QPolygonF tri;
        tri << QPointF(0, -r) << QPointF(r, r * 0.7) << QPointF(-r, r * 0.7);
        p->drawPolygon(tri);
    } else if (type == QLatin1String("antiair")) {
        QPolygonF tri;
        tri << QPointF(0, r) << QPointF(r, -r * 0.7) << QPointF(-r, -r * 0.7);
        p->drawPolygon(tri);
    } else if (type == QLatin1String("engineer")) {
        p->drawLine(QPointF(-r, 0), QPointF(r, 0));
        p->drawLine(QPointF(0, -r), QPointF(0, r * 0.2));
    } else {
        p->drawEllipse(QPointF(0, 0), r * 0.5, r * 0.5);
    }
}

}  // namespace

// ===== UnitItem =====

UnitItem::UnitItem(const UnitSnapshot &snapshot) : m_snapshot(snapshot) {
    setZValue(10);
    setAcceptedMouseButtons(Qt::NoButton);  // 由视图统一处理点选
}

void UnitItem::applySnapshot(const UnitSnapshot &snapshot) {
    m_snapshot = snapshot;
    update();
}

QRectF UnitItem::boundingRect() const {
    const double pad = kUnitSize * 0.9;
    return QRectF(-pad, -pad, 2 * pad, 2 * pad);
}

void UnitItem::setSelectedUnit(bool selected) {
    m_selected = selected;
    update();
}

void UnitItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
    painter->setRenderHint(QPainter::Antialiasing, true);

    const bool isRed = m_snapshot.side == Side::Red;
    const QColor color = theme::sideColor(isRed);
    const double half = kUnitSize / 2.0;

    // 选中高亮环
    if (m_selected) {
        QPen ringPen(theme::accent());
        ringPen.setWidthF(2.0);
        painter->setPen(ringPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(QPointF(0, 0), half + kUnitSize * 0.14, half + kUnitSize * 0.14);
    }

    // 阵营边框：红方直角框，蓝方圆角框（形状与颜色双编码）
    QPen border(color);
    border.setWidthF(kUnitSize * 0.05);
    painter->setPen(border);
    QColor fill = color;
    fill.setAlpha(60);
    painter->setBrush(fill);

    const QRectF box(-half, -half, kUnitSize, kUnitSize);
    if (isRed) {
        painter->drawRect(box);
    } else {
        painter->drawRoundedRect(box, kUnitSize * 0.16, kUnitSize * 0.16);
    }

    // 兵种图形
    painter->setBrush(Qt::NoBrush);
    drawTypeGlyph(painter, m_snapshot.type, half);

    // 生命值条
    const double barWidth = kUnitSize;
    const double barHeight = kUnitSize * 0.10;
    const double barY = half + kUnitSize * 0.12;
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 110));
    painter->drawRect(QRectF(-barWidth / 2.0, barY, barWidth, barHeight));

    if (m_snapshot.maxHp > 0) {
        const double ratio =
            qBound(0.0, static_cast<double>(m_snapshot.hp) / m_snapshot.maxHp, 1.0);
        QColor hpColor = theme::red();
        if (ratio > 0.6) {
            hpColor = QColor(0x5C, 0xB8, 0x5C);
        } else if (ratio > 0.3) {
            hpColor = theme::accent();
        }
        painter->setBrush(hpColor);
        painter->drawRect(QRectF(-barWidth / 2.0, barY, barWidth * ratio, barHeight));
    }

    // 弹药：右下角三个点，每点代表满弹量的三分之一
    if (m_snapshot.maxAmmo > 0) {
        const int dots = m_snapshot.ammo * 3 / m_snapshot.maxAmmo;
        painter->setBrush(m_snapshot.ammo == 0 ? theme::warning() : theme::textMuted());
        for (int i = 0; i < 3; ++i) {
            const QColor c = i < dots ? theme::textMuted() : QColor(0x3A, 0x4D, 0x57);
            painter->setBrush(c);
            painter->drawEllipse(QPointF(half - kUnitSize * 0.04 - i * kUnitSize * 0.13,
                                         half + kUnitSize * 0.30),
                                 kUnitSize * 0.045, kUnitSize * 0.045);
        }
    }
}

// ===== BattleView =====

BattleView::BattleView(QWidget *parent) : QGraphicsView(parent) {
    m_scene = new QGraphicsScene(this);
    setScene(m_scene);

    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    setBackgroundBrush(theme::battlefield());
    setFrameShape(QFrame::NoFrame);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

void BattleView::setField(const Battlefield &field) {
    m_field = field;
    m_scene->setSceneRect(0, 0, m_field.width(), m_field.height());
    m_fitted = false;
    viewport()->update();
}

void BattleView::applySnapshot(const Snapshot &snapshot) {
    QSet<QString> alive;

    for (const UnitSnapshot &u : snapshot.units) {
        alive.insert(u.id);
        UnitItem *item = m_items.value(u.id, nullptr);
        if (item == nullptr) {
            item = new UnitItem(u);
            m_scene->addItem(item);
            m_items.insert(u.id, item);
        }
        item->setPos(u.pos.x, u.pos.y);
        item->applySnapshot(u);
        item->setSelectedUnit(u.id == m_selectedId);
    }

    // 移除已失效的单元
    for (auto it = m_items.begin(); it != m_items.end();) {
        if (!alive.contains(it.key())) {
            m_scene->removeItem(it.value());
            delete it.value();
            it = m_items.erase(it);
        } else {
            ++it;
        }
    }
}

void BattleView::mousePressEvent(QMouseEvent *event) {
    const QPointF scenePos = mapToScene(event->pos());

    // 命中测试：以点为中心、边长 kUnitSize 的方框
    QString picked;
    double bestDistance = 0.0;
    for (auto it = m_items.constBegin(); it != m_items.constEnd(); ++it) {
        const Vec2 p = it.value()->snapshot().pos;
        const double dx = p.x - scenePos.x();
        const double dy = p.y - scenePos.y();
        const double d2 = dx * dx + dy * dy;
        if (d2 <= kHitRadius * kHitRadius && (picked.isEmpty() || d2 < bestDistance)) {
            picked = it.key();
            bestDistance = d2;
        }
    }

    if (!picked.isEmpty()) {
        m_selectedId = picked;
        for (auto it = m_items.constBegin(); it != m_items.constEnd(); ++it) {
            it.value()->setSelectedUnit(it.key() == m_selectedId);
        }
        emit unitPicked(picked);
        return;
    }

    QGraphicsView::mousePressEvent(event);
}

void BattleView::wheelEvent(QWheelEvent *event) {
    const double factor = event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
    scale(factor, factor);
    event->accept();
}

void BattleView::showEvent(QShowEvent *event) {
    QGraphicsView::showEvent(event);
    if (!m_fitted) {
        fitScene();
        m_fitted = true;
    }
}

// 背景：底色、网格、障碍物与中线。rect 为场景坐标。
void BattleView::drawBackground(QPainter *painter, const QRectF &rect) {
    painter->fillRect(rect, theme::battlefield());

    const double w = m_field.width();
    const double h = m_field.height();

    // 网格
    QPen grid(QColor(0x1E, 0x2A, 0x31));
    grid.setWidthF(0.8);
    grid.setCosmetic(true);
    painter->setPen(grid);
    for (double x = 0; x <= w; x += kGridStep) {
        painter->drawLine(QPointF(x, 0), QPointF(x, h));
    }
    for (double y = 0; y <= h; y += kGridStep) {
        painter->drawLine(QPointF(0, y), QPointF(w, y));
    }

    // 障碍物
    QPen edge(QColor(0x3A, 0x4D, 0x57));
    edge.setWidthF(1.2);
    edge.setCosmetic(true);
    painter->setPen(edge);
    painter->setBrush(theme::obstacle());
    for (const Rect &r : m_field.obstacles()) {
        painter->drawRoundedRect(QRectF(r.x, r.y, r.w, r.h), 6.0, 6.0);
    }

    // 中线
    QPen mid(theme::textMuted());
    mid.setWidthF(1.0);
    mid.setStyle(Qt::DashLine);
    mid.setCosmetic(true);
    painter->setPen(mid);
    painter->setBrush(Qt::NoBrush);
    painter->drawLine(QPointF(w / 2.0, 0), QPointF(w / 2.0, h));
}

// 前景：选中单元的射程圈。
void BattleView::drawForeground(QPainter *painter, const QRectF &rect) {
    Q_UNUSED(rect)
    UnitItem *item = m_items.value(m_selectedId, nullptr);
    if (item == nullptr) {
        return;
    }

    const ModelSpec *spec =
        WeaponRegistry::instance().find(item->snapshot().type, item->snapshot().model);
    if (spec == nullptr || spec->range <= 0.0) {
        return;
    }

    painter->setRenderHint(QPainter::Antialiasing, true);
    QPen pen(theme::accent());
    pen.setStyle(Qt::DashLine);
    pen.setWidthF(1.0);
    pen.setCosmetic(true);
    painter->setPen(pen);

    QColor fill = theme::accent();
    fill.setAlpha(16);
    painter->setBrush(fill);

    const Vec2 p = item->snapshot().pos;
    painter->drawEllipse(QPointF(p.x, p.y), spec->range, spec->range);
}

void BattleView::selectUnit(const QString &unitId) {
    m_selectedId = unitId;
    for (auto it = m_items.constBegin(); it != m_items.constEnd(); ++it) {
        it.value()->setSelectedUnit(it.key() == m_selectedId);
    }
    if (m_items.contains(unitId)) {
        emit unitPicked(unitId);
    }
    viewport()->update();
}

// 等比缩放到控件大小，留一点边距。
void BattleView::fitScene() {
    if (m_scene->sceneRect().isEmpty()) {
        return;
    }
    fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
}
