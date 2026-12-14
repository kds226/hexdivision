#include "ui/netlobby.h"
#include "net/discovery.h"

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

namespace {
QString btnStyle(bool primary = false)
{
    return primary
        ? "QPushButton{background:#8d6a32;color:#f4e6c8;border:1px solid #d2ae72;"
          "border-radius:6px;padding:11px 22px;font:600 14px 'Microsoft YaHei';}"
          "QPushButton:hover{background:#a17a38;}"
        : "QPushButton{background:#101f29;color:#cfe0e6;border:1px solid #345263;"
          "border-radius:6px;padding:10px 18px;font:13px 'Microsoft YaHei';}"
          "QPushButton:hover{background:#18303d;border-color:#5b8ea3;}";
}
}

NetLobby::NetLobby(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet("QLabel{background:transparent;}");

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(84, 62, 84, 52);
    outer->setSpacing(20);

    auto *eyebrow = new QLabel(QString::fromUtf8("// MULTIPLAYER COMMAND"), this);
    eyebrow->setStyleSheet("color:#62c6d8;background:transparent;font:600 11px 'Microsoft YaHei';letter-spacing:1px;");
    outer->addWidget(eyebrow);

    auto *title = new QLabel(QString::fromUtf8("联机对战"), this);
    title->setStyleSheet("color:#f0d29a;background:transparent;font:700 36px 'Microsoft YaHei';");
    outer->addWidget(title);

    auto *sub = new QLabel(QString::fromUtf8("创建房间后自动广播；同一局域网下点「扫描」即可发现并加入。"), this);
    sub->setStyleSheet("color:#8fa8b3;background:transparent;font:13px 'Microsoft YaHei';");
    outer->addWidget(sub);

    auto *columns = new QHBoxLayout;
    columns->setSpacing(18);

    auto makePanel = [&](const QString &heading) {
        auto *panel = new QFrame(this);
        panel->setStyleSheet("QFrame{background:rgba(8,20,27,230);border:1px solid #294251;border-radius:10px;}");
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

void NetLobby::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QLinearGradient g(0, 0, width(), height());
    g.setColorAt(0.0, QColor(4, 10, 14));
    g.setColorAt(0.55, QColor(7, 18, 24));
    g.setColorAt(1.0, QColor(10, 26, 31));
    p.fillRect(rect(), g);
    p.setPen(QPen(QColor(78, 140, 155, 30), 1.0));
    for (int x = 0; x < width(); x += 56) p.drawLine(x, 0, x, height());
    for (int y = 0; y < height(); y += 56) p.drawLine(0, y, width(), y);
    QRadialGradient v(rect().center(), qMax(width(), height()) * 0.72);
    v.setColorAt(0.55, QColor(0, 0, 0, 0));
    v.setColorAt(1.0, QColor(0, 0, 0, 180));
    p.fillRect(rect(), v);
}
