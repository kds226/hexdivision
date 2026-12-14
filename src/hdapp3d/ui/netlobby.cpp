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
                  "border-left:4px solid #d8b26a;border-radius:10px;}");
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
    eyebrow->setStyleSheet("color:#62c6d8;background:transparent;font:600 11px 'Microsoft YaHei';letter-spacing:1px;");
    outer->addWidget(eyebrow);

    auto *title = new QLabel(QString::fromUtf8("HEX DIVISION  /  联机对战"), this);
    title->setStyleSheet("color:#f0d29a;background:transparent;font:700 34px 'Microsoft YaHei';"
                         "letter-spacing:1px;");
    outer->addWidget(title);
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

    auto makePanel = [&](const QString &heading) {
        auto *panel = new QFrame(this);
        panel->setObjectName("netCard");
        auto *v = new QVBoxLayout(panel);
        v->setContentsMargins(22, 20, 22, 20);
        v->setSpacing(12);
        auto *h = new QLabel(heading, panel);
        h->setStyleSheet("color:#e6c078;background:transparent;font:600 17px 'Microsoft YaHei';border:none;");
        v->addWidget(h);
        return std::pair<QFrame *, QVBoxLayout *>(panel, v);
    };

    auto [hostPanel, hostLay] = makePanel(QString::fromUtf8("创建房间"));
    auto *hostDesc = new QLabel(QString::fromUtf8("作为红方主机开房，\n自动广播到局域网。"), hostPanel);
    hostDesc->setStyleSheet("color:#8fa8b3;background:transparent;font:12px 'Microsoft YaHei';border:none;");
    hostLay->addWidget(hostDesc);
    auto *hostBtn = new QPushButton(QString::fromUtf8("创建房间"), hostPanel);
    hostBtn->setStyleSheet(btnStyle(true));
    hostBtn->setCursor(Qt::PointingHandCursor);
    connect(hostBtn, &QPushButton::clicked, this, &NetLobby::hostRequested);
    hostLay->addWidget(hostBtn);
    hostLay->addStretch();
    columns->addWidget(hostPanel, 2);

    auto [joinPanel, joinLay] = makePanel(QString::fromUtf8("加入房间"));
    m_status = new QLabel(QString::fromUtf8("准备扫描局域网…"), joinPanel);
    m_status->setStyleSheet("color:#83a7b4;background:transparent;font:12px 'Microsoft YaHei';border:none;");
    joinLay->addWidget(m_status);
    m_rooms = new QListWidget(joinPanel);
    m_rooms->setMinimumHeight(150);
    m_rooms->setStyleSheet(
        "QListWidget{background:#061018;border:1px solid #243c49;color:#cfe0e6;"
        "font:13px 'Microsoft YaHei';padding:4px;}"
        "QListWidget::item{padding:8px 6px;border-bottom:1px solid #162a34;}"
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

    QTimer::singleShot(120, this, &NetLobby::beginScan);
}

void NetLobby::beginScan()
{
    if (m_beacon) { m_beacon->deleteLater(); m_beacon = nullptr; }
    m_rooms->clear();
    m_roomCount = 0;
    m_join->setEnabled(false);
    m_status->setText(QString::fromUtf8("正在扫描局域网…"));
    m_beacon = new LobbyBeacon(this);
    connect(m_beacon, &LobbyBeacon::roomFound, this, [this](const QString &addr, quint16 port, const QString &name) {
        addRoom(addr, port, name);
    });
    connect(m_beacon, &LobbyBeacon::scanFinished, this, [this] {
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
    QRadialGradient v(rect().center(), qMax(width(), height()) * 0.72);
    v.setColorAt(0.55, QColor(0, 0, 0, 0));
    v.setColorAt(1.0, QColor(0, 0, 0, 180));
    p.fillRect(rect(), v);
}
