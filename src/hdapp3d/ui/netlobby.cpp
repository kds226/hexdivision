#include "ui/netlobby.h"
#include "net/discovery.h"
#include "core/assets.h"

#include <QPainter>
#include <QLinearGradient>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QStyle>
#include <QMovie>
#include <QPainterPath>
#include <cmath>
#include <QConicalGradient>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>

namespace {
QString btnStyle(bool primary = false)
{
    return primary
        ? "QPushButton{background:qlineargradient(x1:0,y1:0,x2:1,y2:0,"
          "stop:0 #8d6a32,stop:1 #b18442);color:#f7edda;border:1px solid #e2bc76;"
          "border-radius:6px;padding:11px 22px;font:600 14px 'Microsoft YaHei';}"
          "QPushButton:hover{background:#c39a50;color:#fff8e8;}"
        : "QPushButton{background:rgba(12,28,36,230);color:#cfe0e6;border:1px solid #3d5f70;"
          "border-radius:6px;padding:10px 18px;font:13px 'Microsoft YaHei';}"
          "QPushButton:hover{background:#193540;border-color:#7cb3c2;}";
}
}

NetLobby::NetLobby(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet("NetLobby{background:#071018;} QLabel{background:transparent;}"
                  "QFrame#netCard{background:rgba(7,19,25,235);border:1px solid #35525f;"
                  "border-left:4px solid #d8b26a;border-radius:10px;}"
                  "QFrame#slot{background:rgba(9,24,31,190);border:1px solid #294653;"
                  "border-radius:6px;}");
    m_bgMovie = new QMovie(asset("images/cover_loop.gif"), QByteArray(), this);
    if (m_bgMovie->isValid()) {
        connect(m_bgMovie, &QMovie::frameChanged, this, [this] {
            m_bgFrame = m_bgMovie->currentPixmap();
            update();
        });
        m_bgMovie->start();
    }

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(84, 62, 84, 52);
    outer->setSpacing(20);

    auto *eyebrow = new QLabel(QString::fromUtf8("// MULTIPLAYER COMMAND"), this);
    eyebrow->setStyleSheet("color:#62c6d8;background:transparent;font:600 11px 'Rajdhani';letter-spacing:2px;");
    outer->addWidget(eyebrow);

    auto *titleRow = new QHBoxLayout;
    titleRow->setSpacing(18);
    auto *latin = new QLabel(QStringLiteral("HEX DIVISION"), this);
    latin->setStyleSheet("color:#e8c47a;background:transparent;font:600 40px 'Rajdhani';"
                         "letter-spacing:2px;");
    auto *divider = new QLabel(QStringLiteral("/"), this);
    divider->setStyleSheet("color:#6a838c;background:transparent;font:300 34px 'Rajdhani';");
    auto *cn = new QLabel(QString::fromUtf8("联机对战"), this);
    cn->setStyleSheet("color:#f1e6d2;background:transparent;font:700 36px 'Microsoft YaHei';"
                      "letter-spacing:2px;");
    titleRow->addWidget(latin);
    titleRow->addWidget(divider);
    titleRow->addWidget(cn);
    titleRow->addStretch();
    outer->addLayout(titleRow);
    auto *rule = new QFrame(this);
    rule->setFixedHeight(1);
    rule->setStyleSheet("background:qlineargradient(x1:0,y1:0,x2:1,y2:0,"
                        "stop:0 #d8b26a,stop:0.55 #d8b26a,stop:1 transparent);border:none;");
    outer->addWidget(rule);

    auto *sub = new QLabel(QString::fromUtf8("创建房间后自动广播；同一局域网下点「扫描」即可发现并加入。"), this);
    sub->setStyleSheet("color:#8fa8b3;background:transparent;font:13px 'Microsoft YaHei';");
    outer->addWidget(sub);

    auto *columns = new QHBoxLayout;
    columns->setSpacing(18);

    auto makePanel = [&](const QString &index, const QString &heading) {
        auto *panel = new QFrame(this);
        panel->setObjectName("netCard");
        auto *v = new QVBoxLayout(panel);
        v->setContentsMargins(24, 20, 24, 20);
        v->setSpacing(10);
        auto *idx = new QLabel(index, panel);
        idx->setStyleSheet("color:#5fb8c8;background:transparent;font:600 11px 'Rajdhani';"
                           "letter-spacing:2px;border:none;");
        v->addWidget(idx);
        auto *h = new QLabel(heading, panel);
        h->setStyleSheet("color:#f0d29a;background:transparent;font:700 25px 'Microsoft YaHei';border:none;");
        v->addWidget(h);
        return std::pair<QFrame *, QVBoxLayout *>(panel, v);
    };

    auto [hostPanel, hostLay] = makePanel(QStringLiteral("01 / CREATE ROOM"), QString::fromUtf8("创建房间"));
    auto *hostDesc = new QLabel(QString::fromUtf8("作为红方主机开房，房间会自动广播到局域网。"), hostPanel);
    hostDesc->setStyleSheet("color:#8fa8b3;background:transparent;font:12px 'Microsoft YaHei';border:none;");
    hostDesc->setWordWrap(true);
    hostLay->addWidget(hostDesc);
    hostLay->addSpacing(8);
    auto makeSlot = [&](const QString &side, const QString &role, const QString &state, bool ready) {
        auto *slot = new QFrame(hostPanel);
        slot->setObjectName("slot");
        auto *sv = new QHBoxLayout(slot);
        sv->setContentsMargins(14, 10, 14, 10);
        auto *dot = new QLabel(ready ? QStringLiteral("●") : QStringLiteral("○"), slot);
        dot->setStyleSheet(QString("color:%1;background:transparent;font:16px 'Microsoft YaHei';border:none;")
                               .arg(ready ? "#8fe0b4" : "#66808c"));
        auto *name = new QLabel(QString("%1  %2").arg(side, role), slot);
        name->setStyleSheet("color:#dbe8ec;background:transparent;font:600 13px 'Microsoft YaHei';border:none;");
        auto *st = new QLabel(state, slot);
        st->setStyleSheet(QString("color:%1;background:transparent;font:12px 'Microsoft YaHei';border:none;")
                              .arg(ready ? "#8fe0b4" : "#8fa8b3"));
        sv->addWidget(dot);
        sv->addWidget(name);
        sv->addStretch();
        sv->addWidget(st);
        hostLay->addWidget(slot);
    };
    makeSlot(QStringLiteral("RED"), QString::fromUtf8("主机"), QString::fromUtf8("已就位"), true);
    makeSlot(QStringLiteral("BLUE"), QString::fromUtf8("对手"), QString::fromUtf8("等待加入"), false);
    hostLay->addStretch();
    auto *hostBtn = new QPushButton(QString::fromUtf8("创建房间"), hostPanel);
    hostBtn->setStyleSheet(btnStyle(true));
    hostBtn->setCursor(Qt::PointingHandCursor);
    hostBtn->setMinimumHeight(44);
    connect(hostBtn, &QPushButton::clicked, this, &NetLobby::hostRequested);
    hostLay->addWidget(hostBtn);
    columns->addWidget(hostPanel, 2);

    auto [joinPanel, joinLay] = makePanel(QStringLiteral("02 / JOIN ROOM"), QString::fromUtf8("加入房间"));
    m_status = new QLabel(QString::fromUtf8("准备扫描局域网…"), joinPanel);
    m_status->setStyleSheet("color:#83a7b4;background:transparent;font:12px 'Microsoft YaHei';border:none;");
    joinLay->addWidget(m_status);
    m_rooms = new QListWidget(joinPanel);
    m_rooms->setMinimumHeight(150);
    m_rooms->setStyleSheet(
        "QListWidget{background:rgba(4,14,19,220);border:1px solid #294653;color:#cfe0e6;"
        "font:13px 'Microsoft YaHei';padding:4px;}"
        "QListWidget::item{padding:10px 8px;border-bottom:1px solid #162a34;}"
        "QListWidget::item:selected{background:#21404d;color:#ffe0a0;}");
    joinLay->addWidget(m_rooms, 1);
    auto *scanRow = new QHBoxLayout;
    auto *scanBtn = new QPushButton(QString::fromUtf8("扫描局域网"), joinPanel);
    scanBtn->setStyleSheet(btnStyle(false));
    connect(scanBtn, &QPushButton::clicked, this, &NetLobby::beginScan);
    scanRow->addWidget(scanBtn);
    m_join = new QPushButton(QString::fromUtf8("加入选中房间"), joinPanel);
    m_join->setStyleSheet(btnStyle(true));
    m_join->setEnabled(false);
    connect(m_join, &QPushButton::clicked, this, &NetLobby::joinSelected);
    scanRow->addWidget(m_join);
    joinLay->addLayout(scanRow);

    auto *manualRow = new QHBoxLayout;
    m_manual = new QLineEdit(QStringLiteral("127.0.0.1:45454"), joinPanel);
    m_manual->setStyleSheet("QLineEdit{background:#061018;border:1px solid #243c49;color:#cfe0e6;"
                            "padding:8px;font:12px 'Consolas';}");
    auto *manualBtn = new QPushButton(QString::fromUtf8("直接连接"), joinPanel);
    manualBtn->setStyleSheet(btnStyle(false));
    connect(manualBtn, &QPushButton::clicked, this, [this] {
        const QString addr = m_manual->text().trimmed();
        if (!addr.isEmpty()) emit joinRequested(addr);
    });
    manualRow->addWidget(m_manual, 1);
    manualRow->addWidget(manualBtn);
    joinLay->addLayout(manualRow);
    columns->addWidget(joinPanel, 3);

    connect(m_rooms, &QListWidget::itemSelectionChanged, this, [this] {
        m_join->setEnabled(m_rooms->currentItem() != nullptr);
    });
    connect(m_rooms, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) { joinSelected(); });
    for (QFrame *card : {hostPanel, joinPanel}) {
        auto *eff = new QGraphicsOpacityEffect(card);
        eff->setOpacity(0.0);
        card->setGraphicsEffect(eff);
        auto *anim = new QPropertyAnimation(eff, "opacity", card);
        anim->setDuration(650);
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->start(QPropertyAnimation::DeleteWhenStopped);
    }
    outer->addLayout(columns, 1);

    auto *foot = new QLabel(QString::fromUtf8("主机为红方，加入方为蓝方；创建房间后端口自动选择，无需手动配置。"), this);
    foot->setStyleSheet("color:#5f7a86;background:transparent;font:11px 'Microsoft YaHei';");
    outer->addWidget(foot);

    // 房间等待页：盖住大厅，等对手进来后才由主机开始推演
    m_wait = new QWidget(this);
    m_wait->setObjectName("waitOverlay");
    m_wait->setStyleSheet("QWidget#waitOverlay{background:rgba(3,9,13,225);}"
                          "QLabel{background:transparent;}");
    auto *wl = new QVBoxLayout(m_wait);
    wl->setContentsMargins(0, 0, 0, 0);
    auto *wcard = new QFrame(m_wait);
    wcard->setObjectName("netCard");
    wcard->setFixedWidth(560);
    auto *wv = new QVBoxLayout(wcard);
    wv->setContentsMargins(34, 30, 34, 30);
    wv->setSpacing(12);
    m_waitTitle = new QLabel(QString::fromUtf8("房间已创建"), wcard);
    m_waitTitle->setStyleSheet("color:#f0d29a;background:transparent;font:700 28px 'Microsoft YaHei';");
    m_waitAddr = new QLabel(wcard);
    m_waitAddr->setStyleSheet("color:#9fc4d0;background:transparent;font:14px 'Consolas';");
    m_waitStatus = new QLabel(QString::fromUtf8("等待对手加入…"), wcard);
    m_waitStatus->setStyleSheet("color:#78d8b0;background:transparent;font:14px 'Microsoft YaHei';");
    m_waitPlayers = new QLabel(QString::fromUtf8("红方：1 / 2    蓝方：等待中"), wcard);
    m_waitPlayers->setStyleSheet("color:#8fa8b3;background:transparent;font:12px 'Microsoft YaHei';");
    auto *wCancel = new QPushButton(QString::fromUtf8("取消房间"), wcard);
    wCancel->setStyleSheet(btnStyle(false));
    connect(wCancel, &QPushButton::clicked, this, &NetLobby::cancelRequested);
    wv->addWidget(m_waitTitle);
    wv->addWidget(m_waitAddr);
    wv->addSpacing(8);
    wv->addWidget(m_waitStatus);
    wv->addWidget(m_waitPlayers);
    wv->addSpacing(8);
    wv->addWidget(wCancel, 0, Qt::AlignLeft);
    wl->addStretch();
    wl->addWidget(wcard, 0, Qt::AlignHCenter);
    wl->addStretch();
    m_wait->hide();

    m_anim = new QTimer(this);
    m_anim->setInterval(40);
    connect(m_anim, &QTimer::timeout, this, [this] {
        m_phase += 0.035;
        if (m_scanning) {
            const int dots = int(m_phase * 2.0) % 4;
            m_status->setText(QString::fromUtf8("正在扫描局域网") + QString(dots, QLatin1Char('.')));
        }
        update();
    });
    m_anim->start();

    QTimer::singleShot(120, this, &NetLobby::beginScan);
}

void NetLobby::beginScan()
{
    if (m_beacon) { m_beacon->deleteLater(); m_beacon = nullptr; }
    m_rooms->clear();
    m_roomCount = 0;
    m_join->setEnabled(false);
    m_scanning = true;
    m_status->setText(QString::fromUtf8("正在扫描局域网…"));
    m_beacon = new LobbyBeacon(this);
    connect(m_beacon, &LobbyBeacon::roomFound, this, [this](const QString &addr, quint16 port, const QString &name) {
        addRoom(addr, port, name);
    });
    connect(m_beacon, &LobbyBeacon::scanFinished, this, [this] {
        m_scanning = false;
        if (m_roomCount == 0) {
            m_status->setText(QString::fromUtf8("没有发现房间：确认主机已创建，或直接输入地址连接。"));
        } else {
            m_status->setText(QString::fromUtf8("发现 %1 个房间，选中后加入。").arg(m_roomCount));
            if (m_rooms->count() == 1) m_rooms->setCurrentRow(0);
        }
    });
    m_beacon->scan(1600);
}

void NetLobby::addRoom(const QString &address, quint16 port, const QString &name)
{
    const QString addr = QString("%1:%2").arg(address).arg(port);
    for (int i = 0; i < m_rooms->count(); ++i) {
        if (m_rooms->item(i)->data(Qt::UserRole).toString() == addr) return;
    }
    auto *item = new QListWidgetItem(QString("%1    %2").arg(name, addr), m_rooms);
    item->setData(Qt::UserRole, addr);
    ++m_roomCount;
}

void NetLobby::joinSelected()
{
    if (m_rooms->currentItem() == nullptr) return;
    emit joinRequested(m_rooms->currentItem()->data(Qt::UserRole).toString());
}

void NetLobby::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_wait) m_wait->setGeometry(rect());
}

void NetLobby::showWaitingRoom(const QString &address)
{
    m_waitTitle->setText(QString::fromUtf8("房间已创建"));
    m_waitAddr->setText(QString::fromUtf8("房间地址    %1").arg(address));
    m_waitStatus->setText(QString::fromUtf8("等待对手加入…"));
    m_waitPlayers->setText(QString::fromUtf8("红方：1 / 2    蓝方：等待中"));
    m_wait->setGeometry(rect());
    m_wait->show();
    m_wait->raise();
}

void NetLobby::showJoining(const QString &address)
{
    m_waitTitle->setText(QString::fromUtf8("正在加入房间"));
    m_waitAddr->setText(QString::fromUtf8("目标地址    %1").arg(address));
    m_waitStatus->setText(QString::fromUtf8("正在连接主机…"));
    m_waitPlayers->setText(QString::fromUtf8("连接成功后等待主机开局"));
    m_wait->setGeometry(rect());
    m_wait->show();
    m_wait->raise();
}

void NetLobby::markPeerConnected()
{
    m_waitStatus->setText(QString::fromUtf8("对手已加入，正在进入战场…"));
    m_waitPlayers->setText(QString::fromUtf8("红方：1 / 2    蓝方：1 / 2    准备开局"));
}

void NetLobby::markClientConnected()
{
    m_waitStatus->setText(QString::fromUtf8("已连接主机，等待主机开局…"));
    m_waitPlayers->setText(QString::fromUtf8("本端：蓝方    主机：红方"));
}

void NetLobby::hideWaiting()
{
    m_wait->hide();
}

void NetLobby::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (!m_bgFrame.isNull()) {
        const QPixmap scaled = m_bgFrame.scaled(size(), Qt::KeepAspectRatioByExpanding,
                                                Qt::SmoothTransformation);
        const int sx = (scaled.width() - width()) / 2;
        const int sy = (scaled.height() - height()) / 2;
        p.drawPixmap(0, 0, scaled, sx, sy, width(), height());
    }
    QLinearGradient g(0, 0, width(), height());
    g.setColorAt(0.0, QColor(3, 8, 12, 220));
    g.setColorAt(0.55, QColor(4, 12, 17, 165));
    g.setColorAt(1.0, QColor(3, 10, 14, 210));
    p.fillRect(rect(), g);
    QLinearGradient left(0, 0, width(), 0);
    left.setColorAt(0.0, QColor(3, 8, 12, 210));
    left.setColorAt(0.55, QColor(3, 8, 12, 80));
    left.setColorAt(1.0, QColor(3, 8, 12, 120));
    p.fillRect(rect(), left);
    p.setPen(QPen(QColor(78, 140, 155, 30), 1.0));
    for (int x = 0; x < width(); x += 56) p.drawLine(x, 0, x, height());
    for (int y = 0; y < height(); y += 56) p.drawLine(0, y, width(), y);
    p.setPen(QPen(QColor(216, 178, 106, 110), 1.0));
    const int m = 38;
    p.drawLine(m, m + 22, m, m); p.drawLine(m, m, m + 22, m);
    p.drawLine(width() - m - 22, m, width() - m, m); p.drawLine(width() - m, m, width() - m, m + 22);
    p.drawLine(m, height() - m - 22, m, height() - m); p.drawLine(m, height() - m, m + 22, height() - m);
    p.drawLine(width() - m - 22, height() - m, width() - m, height() - m);
    p.drawLine(width() - m, height() - m, width() - m, height() - m - 22);

    // 右上角低亮度雷达扫描，与封面 HUD 呼应
    const QPointF radar(width() - 252.0, 178.0);
    const qreal R = 104.0;
    p.setBrush(Qt::NoBrush);
    for (int i = 1; i <= 4; ++i) {
        p.setPen(QPen(QColor(88, 184, 202, 26), 1.0));
        p.drawEllipse(radar, R * i / 4.0, R * i / 4.0);
    }
    p.setPen(QPen(QColor(88, 184, 202, 34), 1.0));
    p.drawLine(QPointF(radar.x() - R, radar.y()), QPointF(radar.x() + R, radar.y()));
    p.drawLine(QPointF(radar.x(), radar.y() - R), QPointF(radar.x(), radar.y() + R));
    QConicalGradient sweep(radar, -m_phase * 70.0);
    sweep.setColorAt(0.0, QColor(120, 226, 236, 0));
    sweep.setColorAt(0.12, QColor(120, 226, 236, 42));
    sweep.setColorAt(0.20, QColor(120, 226, 236, 0));
    sweep.setColorAt(1.0, QColor(120, 226, 236, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(sweep);
    p.drawPie(QRectF(radar.x() - R, radar.y() - R, R * 2, R * 2), 0, 360 * 16);
    p.setBrush(QColor(226, 188, 118, 150));
    const QPointF blips[3] = {radar + QPointF(38, -24), radar + QPointF(-52, 30), radar + QPointF(12, 58)};
    for (const QPointF &b : blips) p.drawEllipse(b, 2.0, 2.0);

    // 缓慢移动的扫描线
    const qreal scanY = std::fmod(m_phase * 64.0, qreal(height() + 220)) - 110.0;
    QLinearGradient scan(0, scanY - 80, 0, scanY + 80);
    scan.setColorAt(0.0, QColor(120, 226, 236, 0));
    scan.setColorAt(0.5, QColor(120, 226, 236, 15));
    scan.setColorAt(1.0, QColor(120, 226, 236, 0));
    p.fillRect(QRectF(0, scanY - 80, width(), 160), scan);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(120, 226, 236, 30), 1.0));
    p.drawLine(QPointF(0, scanY), QPointF(width(), scanY));

    // 卡片外侧金色角标
    p.setPen(QPen(QColor(216, 178, 106, 120), 1.0));
    for (QFrame *card : findChildren<QFrame *>(QStringLiteral("netCard"))) {
        if (!card->isVisibleTo(this) || card->height() < 80) continue;
        const QRect g = card->geometry();
        const int c = 12;
        p.drawLine(g.left() + 8, g.top(), g.left() + 8 + c, g.top());
        p.drawLine(g.left(), g.top() + 8, g.left(), g.top() + 8 + c);
        p.drawLine(g.right() - 8 - c, g.bottom(), g.right() - 8, g.bottom());
        p.drawLine(g.right(), g.bottom() - 8, g.right(), g.bottom() - 8 - c);
    }

    QRadialGradient v(rect().center(), qMax(width(), height()) * 0.72);
    v.setColorAt(0.55, QColor(0, 0, 0, 0));
    v.setColorAt(1.0, QColor(0, 0, 0, 180));
    p.fillRect(rect(), v);
}
