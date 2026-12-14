#include "ui/netlobby.h"
#include "net/discovery.h"
#include "core/assets.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QConicalGradient>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QMovie>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QMouseEvent>
#include <QShortcut>
#include <QKeySequence>
#include <cmath>
#include <functional>

namespace {
QString btnStyle(bool primary = false)
{
    return primary
        ? "QPushButton{background:qlineargradient(x1:0,y1:0,x2:1,y2:0,"
          "stop:0 #8d6a32,stop:1 #b18442);color:#f7edda;border:1px solid #e2bc76;"
          "border-radius:5px;padding:11px 22px;font:600 14px 'Microsoft YaHei';}"
          "QPushButton:hover{background:#c39a50;color:#fff8e8;}"
        : "QPushButton{background:rgba(10,24,31,235);color:#cfe0e6;border:1px solid #3d5f70;"
          "border-radius:5px;padding:10px 18px;font:13px 'Microsoft YaHei';}"
          "QPushButton:hover{background:#193540;border-color:#7cb3c2;}";
}

// 封面式大菜单卡：整块可点，悬停时金色描边与箭头点亮。
class MenuCard : public QFrame {
public:
    MenuCard(QString index, QString title, QString sub, std::function<void()> onClick, QWidget *parent)
        : QFrame(parent), m_index(std::move(index)), m_title(std::move(title)),
          m_sub(std::move(sub)), m_onClick(std::move(onClick))
    {
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAutoFillBackground(false);
        setCursor(Qt::PointingHandCursor);
        setMinimumHeight(158);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        QLinearGradient g(r.topLeft(), r.bottomRight());
        if (m_hover) {
            g.setColorAt(0.0, QColor(13, 32, 41, 244));
            g.setColorAt(1.0, QColor(8, 20, 27, 244));
        } else {
            g.setColorAt(0.0, QColor(8, 21, 28, 224));
            g.setColorAt(1.0, QColor(5, 14, 20, 224));
        }
        p.setPen(QPen(m_hover ? QColor(226, 188, 118, 190) : QColor(59, 94, 106, 190), 1.0));
        p.setBrush(g);
        p.drawRoundedRect(r, 8.0, 8.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(226, 188, 118, m_hover ? 255 : 190));
        p.drawRect(QRectF(r.left(), r.top() + 1, 3.0, r.height() - 2));

        QFont idxFont(QStringLiteral("Rajdhani"));
        idxFont.setPixelSize(11);
        idxFont.setBold(true);
        idxFont.setLetterSpacing(QFont::AbsoluteSpacing, 2.0);
        p.setFont(idxFont);
        p.setPen(QColor(96, 196, 212, 210));
        p.drawText(QRectF(24, 16, r.width() - 48, 18), Qt::AlignLeft | Qt::AlignVCenter, m_index);

        QFont titleFont(QStringLiteral("ZCOOL QingKe HuangYou"));
        titleFont.setPixelSize(30);
        p.setFont(titleFont);
        p.setPen(QColor(242, 224, 182));
        p.drawText(QRectF(24, 40, r.width() - 100, 42), Qt::AlignLeft | Qt::AlignVCenter, m_title);

        QFont subFont(QStringLiteral("Microsoft YaHei"));
        subFont.setPixelSize(12);
        p.setFont(subFont);
        p.setPen(QColor(138, 166, 178));
        p.drawText(QRectF(24, 92, r.width() - 100, 24), Qt::AlignLeft | Qt::AlignVCenter, m_sub);

        const QPointF c(r.right() - 44.0, r.center().y());
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(m_hover ? QColor(242, 206, 138) : QColor(102, 139, 153), 1.2));
        p.drawEllipse(c, 17.0, 17.0);
        QFont arrow(QStringLiteral("Rajdhani"));
        arrow.setPixelSize(22);
        p.setFont(arrow);
        p.setPen(m_hover ? QColor(255, 230, 178) : QColor(118, 157, 170));
        p.drawText(QRectF(c.x() - 9, c.y() - 15, 18, 30), Qt::AlignCenter, QStringLiteral("→"));

        if (m_hover) {
            p.setPen(QPen(QColor(226, 188, 118, 160), 1.0));
            p.drawLine(QPointF(24, r.bottom() - 18), QPointF(r.right() - 76, r.bottom() - 18));
        }
    }

    void enterEvent(QEvent *) override { m_hover = true; update(); }
    void leaveEvent(QEvent *) override { m_hover = false; update(); }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && rect().contains(e->pos()) && m_onClick) m_onClick();
        QFrame::mouseReleaseEvent(e);
    }

private:
    QString m_index;
    QString m_title;
    QString m_sub;
    std::function<void()> m_onClick;
    bool m_hover = false;
};
}

NetLobby::NetLobby(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet("QLabel{background:transparent;}"
                  "QFrame#browserPanel{background:rgba(6,17,23,242);border:1px solid #35525f;"
                  "border-left:4px solid #d8b26a;border-radius:10px;}");

    m_bgMovie = new QMovie(asset("images/cover_loop.gif"), QByteArray(), this);
    if (m_bgMovie->isValid()) {
        connect(m_bgMovie, &QMovie::frameChanged, this, [this] {
            m_bgFrame = m_bgMovie->currentPixmap();
            update();
        });
        m_bgMovie->start();
    }

    /* ---------------- 主菜单页：左侧封面标题，右侧大菜单卡 ---------------- */
    m_menuPage = new QWidget(this);
    m_menuPage->setAttribute(Qt::WA_TranslucentBackground, true);
    m_menuPage->setStyleSheet("background:transparent;");
    auto *menuOuter = new QVBoxLayout(m_menuPage);
    menuOuter->setContentsMargins(84, 56, 84, 44);
    menuOuter->setSpacing(0);

    auto *eyebrow = new QLabel(QStringLiteral("// MULTIPLAYER COMMAND"), m_menuPage);
    eyebrow->setStyleSheet("color:#62c6d8;background:transparent;font:600 11px 'Rajdhani';"
                           "letter-spacing:2px;");
    menuOuter->addWidget(eyebrow);
    menuOuter->addSpacing(12);

    auto *title = new QLabel(QStringLiteral("HEX DIVISION"), m_menuPage);
    title->setStyleSheet("color:#e8c47a;background:transparent;font:600 62px 'Rajdhani';"
                         "letter-spacing:2px;");
    menuOuter->addWidget(title);

    auto *cnTitle = new QLabel(QString::fromUtf8("联 机 对 战"), m_menuPage);
    cnTitle->setStyleSheet("color:#f1e6d2;background:transparent;font:400 36px 'ZCOOL QingKe HuangYou';"
                           "letter-spacing:6px;");
    menuOuter->addWidget(cnTitle);
    menuOuter->addSpacing(10);

    auto *rule = new QFrame(m_menuPage);
    rule->setFixedHeight(1);
    rule->setStyleSheet("background:qlineargradient(x1:0,y1:0,x2:1,y2:0,"
                        "stop:0 #d8b26a,stop:0.5 #d8b26a,stop:1 transparent);border:none;");
    menuOuter->addWidget(rule);
    menuOuter->addSpacing(14);

    auto *sub = new QLabel(QString::fromUtf8("同一局域网自动发现房间 · 主机红方 · 加入方蓝方"), m_menuPage);
    sub->setStyleSheet("color:#8fa8b3;background:transparent;font:13px 'Microsoft YaHei';");
    menuOuter->addWidget(sub);
    menuOuter->addStretch(1);

    auto *content = new QHBoxLayout;
    content->setSpacing(48);
    auto *leftCol = new QVBoxLayout;
    leftCol->setSpacing(10);
    auto *netTag = new QLabel(QStringLiteral("LOCAL AREA NETWORK  /  READY"), m_menuPage);
    netTag->setStyleSheet("color:#5fb8c8;background:transparent;font:600 11px 'Rajdhani';"
                          "letter-spacing:2px;");
    leftCol->addWidget(netTag);
    auto *netDesc = new QLabel(QString::fromUtf8("创建房间后自动广播，\n对手在大厅里点一下即可加入。"), m_menuPage);
    netDesc->setStyleSheet("color:#9db6c0;background:transparent;font:12px 'Microsoft YaHei';");
    leftCol->addWidget(netDesc);
    leftCol->addSpacing(8);
    auto *tiny = new QLabel(QString::fromUtf8("无需输入 IP，无需端口映射"), m_menuPage);
    tiny->setStyleSheet("color:#5f7a86;background:transparent;font:11px 'Microsoft YaHei';");
    leftCol->addWidget(tiny);
    leftCol->addStretch();
    content->addLayout(leftCol, 5);

    auto *rightCol = new QVBoxLayout;
    rightCol->setSpacing(18);
    rightCol->addStretch();
    QVector<MenuCard *> cards;
    cards << new MenuCard(QStringLiteral("01 / HOST"),
                          QString::fromUtf8("创建房间"),
                          QString::fromUtf8("作为红方主机，自动广播房间"),
                          [this] { emit hostRequested(); }, m_menuPage);
    cards << new MenuCard(QStringLiteral("02 / JOIN"),
                          QString::fromUtf8("加入房间"),
                          QString::fromUtf8("扫描同一局域网，选择房间加入"),
                          [this] { showBrowser(); }, m_menuPage);
    for (MenuCard *card : cards) rightCol->addWidget(card);
    rightCol->addStretch();
    content->addLayout(rightCol, 4);
    menuOuter->addLayout(content, 1);

    auto *backRow = new QHBoxLayout;
    auto *backCover = new QPushButton(QString::fromUtf8("← 返回封面（Esc）"), m_menuPage);
    backCover->setStyleSheet(btnStyle(false));
    backCover->setCursor(Qt::PointingHandCursor);
    connect(backCover, &QPushButton::clicked, this, &NetLobby::exitRequested);
    backRow->addWidget(backCover);
    backRow->addStretch();
    menuOuter->addLayout(backRow);
    menuOuter->addSpacing(8);
    auto *foot = new QLabel(QString::fromUtf8("主机端口自动选择 · 房间自动广播 · 等待对手就位后开局 · Esc 返回封面"), m_menuPage);
    foot->setStyleSheet("color:#5f7a86;background:transparent;font:11px 'Microsoft YaHei';");
    menuOuter->addWidget(foot);

    for (MenuCard *card : cards) {
        auto *eff = new QGraphicsOpacityEffect(card);
        eff->setOpacity(0.0);
        card->setGraphicsEffect(eff);
        auto *anim = new QPropertyAnimation(eff, "opacity", card);
        anim->setDuration(620);
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->start(QPropertyAnimation::DeleteWhenStopped);
    }

    /* ---------------- 加入页：房间列表 ---------------- */
    m_browserPage = new QWidget(this);
    m_browserPage->setStyleSheet("background:rgba(3,9,13,228);");
    auto *bpOuter = new QVBoxLayout(m_browserPage);
    bpOuter->setContentsMargins(150, 74, 150, 74);
    auto *panel = new QFrame(m_browserPage);
    panel->setObjectName("browserPanel");
    auto *panelLay = new QVBoxLayout(panel);
    panelLay->setContentsMargins(28, 22, 28, 22);
    panelLay->setSpacing(12);

    auto *headRow = new QHBoxLayout;
    auto *back = new QPushButton(QString::fromUtf8("← 返回"), panel);
    back->setStyleSheet(btnStyle(false));
    connect(back, &QPushButton::clicked, this, &NetLobby::hideBrowser);
    headRow->addWidget(back);
    auto *browserTitle = new QLabel(QString::fromUtf8("加入房间"), panel);
    browserTitle->setStyleSheet("color:#f0d29a;background:transparent;font:400 30px 'ZCOOL QingKe HuangYou';");
    headRow->addSpacing(14);
    headRow->addWidget(browserTitle);
    headRow->addStretch();
    panelLay->addLayout(headRow);

    m_status = new QLabel(QString::fromUtf8("正在扫描局域网…"), panel);
    m_status->setStyleSheet("color:#8fb3c0;background:transparent;font:12px 'Microsoft YaHei';");
    panelLay->addWidget(m_status);

    m_rooms = new QListWidget(panel);
    m_rooms->setStyleSheet(
        "QListWidget{background:rgba(3,12,17,235);border:1px solid #294653;color:#cfe0e6;"
        "font:13px 'Microsoft YaHei';padding:4px;}"
        "QListWidget::item{padding:10px 10px;border-bottom:1px solid #162a34;}"
        "QListWidget::item:selected{background:#21404d;color:#ffe0a0;}");
    panelLay->addWidget(m_rooms, 1);
    connect(m_rooms, &QListWidget::itemSelectionChanged, this, [this] {
        m_join->setEnabled(m_rooms->currentItem() != nullptr);
    });
    connect(m_rooms, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) { joinSelected(); });

    auto *scanRow = new QHBoxLayout;
    auto *scanBtn = new QPushButton(QString::fromUtf8("扫描局域网"), panel);
    scanBtn->setStyleSheet(btnStyle(false));
    connect(scanBtn, &QPushButton::clicked, this, &NetLobby::beginScan);
    scanRow->addWidget(scanBtn);
    m_join = new QPushButton(QString::fromUtf8("加入选中房间"), panel);
    m_join->setStyleSheet(btnStyle(true));
    m_join->setEnabled(false);
    connect(m_join, &QPushButton::clicked, this, &NetLobby::joinSelected);
    scanRow->addWidget(m_join, 1);
    panelLay->addLayout(scanRow);

    auto *manualRow = new QHBoxLayout;
    m_manual = new QLineEdit(QStringLiteral("127.0.0.1:45454"), panel);
    m_manual->setStyleSheet("QLineEdit{background:#061018;border:1px solid #243c49;color:#cfe0e6;"
                            "padding:8px;font:12px 'Consolas';}");
    auto *manualBtn = new QPushButton(QString::fromUtf8("直接连接"), panel);
    manualBtn->setStyleSheet(btnStyle(false));
    connect(manualBtn, &QPushButton::clicked, this, [this] {
        const QString addr = m_manual->text().trimmed();
        if (!addr.isEmpty()) emit joinRequested(addr);
    });
    manualRow->addWidget(m_manual, 1);
    manualRow->addWidget(manualBtn);
    panelLay->addLayout(manualRow);

    bpOuter->addWidget(panel, 1);
    m_browserPage->hide();

    /* ---------------- 等待页 ---------------- */
    m_wait = new QWidget(this);
    m_wait->setObjectName("waitOverlay");
    m_wait->setStyleSheet("QWidget#waitOverlay{background:rgba(3,9,13,228);}"
                          "QLabel{background:transparent;}");
    auto *wl = new QVBoxLayout(m_wait);
    wl->setContentsMargins(0, 0, 0, 0);
    auto *wcard = new QFrame(m_wait);
    wcard->setObjectName("browserPanel");
    wcard->setFixedWidth(560);
    auto *wv = new QVBoxLayout(wcard);
    wv->setContentsMargins(34, 30, 34, 30);
    wv->setSpacing(12);
    auto *wIndex = new QLabel(QStringLiteral("03 / WAITING ROOM"), wcard);
    wIndex->setStyleSheet("color:#5fb8c8;background:transparent;font:600 11px 'Rajdhani';"
                          "letter-spacing:2px;");
    m_waitTitle = new QLabel(QString::fromUtf8("房间已创建"), wcard);
    m_waitTitle->setStyleSheet("color:#f0d29a;background:transparent;font:400 32px 'ZCOOL QingKe HuangYou';");
    m_waitAddr = new QLabel(wcard);
    m_waitAddr->setStyleSheet("color:#9fc4d0;background:transparent;font:14px 'Consolas';");
    m_waitStatus = new QLabel(QString::fromUtf8("等待对手加入…"), wcard);
    m_waitStatus->setStyleSheet("color:#78d8b0;background:transparent;font:14px 'Microsoft YaHei';");
    m_waitPlayers = new QLabel(QString::fromUtf8("红方：1 / 2    蓝方：等待中"), wcard);
    m_waitPlayers->setStyleSheet("color:#8fa8b3;background:transparent;font:12px 'Microsoft YaHei';");
    auto *wCancel = new QPushButton(QString::fromUtf8("取消房间"), wcard);
    wCancel->setStyleSheet(btnStyle(false));
    connect(wCancel, &QPushButton::clicked, this, &NetLobby::cancelRequested);
    auto *wExit = new QPushButton(QString::fromUtf8("退出联机"), wcard);
    wExit->setStyleSheet(btnStyle(false));
    connect(wExit, &QPushButton::clicked, this, &NetLobby::exitRequested);
    auto *wHint = new QLabel(QString::fromUtf8("按 Esc 直接退出联机并返回封面；取消房间会留在本页"), wcard);
    wHint->setStyleSheet("color:#6f8a96;background:transparent;font:11px 'Microsoft YaHei';");
    auto *wBtnRow = new QHBoxLayout;
    wBtnRow->setSpacing(10);
    wBtnRow->addWidget(wCancel);
    wBtnRow->addWidget(wExit);
    wBtnRow->addStretch();
    wv->addWidget(wIndex);
    wv->addWidget(m_waitTitle);
    wv->addWidget(m_waitAddr);
    wv->addSpacing(8);
    wv->addWidget(m_waitStatus);
    wv->addWidget(m_waitPlayers);
    wv->addSpacing(8);
    wv->addLayout(wBtnRow);
    wv->addWidget(wHint);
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

    // Esc：等待页/主菜单直接退出联机回封面；房间浏览页先返回大厅。
    auto *esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    esc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(esc, &QShortcut::activated, this, [this] { handleEscape(); });

    resizeEvent(nullptr);
    QTimer::singleShot(120, this, &NetLobby::beginScan);
}

void NetLobby::handleEscape()
{
    if (m_wait && m_wait->isVisible()) {
        emit exitRequested();
        return;
    }
    if (m_browserPage && m_browserPage->isVisible()) {
        hideBrowser();
        return;
    }
    emit exitRequested();
}

void NetLobby::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_menuPage) m_menuPage->setGeometry(rect());
    if (m_browserPage) m_browserPage->setGeometry(rect());
    if (m_wait) m_wait->setGeometry(rect());
}

void NetLobby::showBrowser()
{
    beginScan();
    m_menuPage->hide();
    m_browserPage->setGeometry(rect());
    m_browserPage->show();
    m_browserPage->raise();
    auto *eff = new QGraphicsOpacityEffect(m_browserPage);
    eff->setOpacity(0.0);
    m_browserPage->setGraphicsEffect(eff);
    auto *anim = new QPropertyAnimation(eff, "opacity", m_browserPage);
    anim->setDuration(220);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    connect(anim, &QPropertyAnimation::finished, m_browserPage, [this] {
        m_browserPage->setGraphicsEffect(nullptr);
    });
    anim->start(QPropertyAnimation::DeleteWhenStopped);
}

void NetLobby::hideBrowser()
{
    m_browserPage->hide();
    m_menuPage->show();
    m_menuPage->raise();
    setFocus();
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
    auto *item = new QListWidgetItem(QString("%1\n%2").arg(name, addr), m_rooms);
    item->setData(Qt::UserRole, addr);
    item->setSizeHint(QSize(0, 54));
    ++m_roomCount;
}

void NetLobby::joinSelected()
{
    if (m_rooms->currentItem() == nullptr) return;
    emit joinRequested(m_rooms->currentItem()->data(Qt::UserRole).toString());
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
    setFocus();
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
    setFocus();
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
    setFocus();
}

void NetLobby::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (!m_bgFrame.isNull()) {
        const QPixmap scaled = m_bgFrame.scaled(size(), Qt::KeepAspectRatioByExpanding,
                                                Qt::SmoothTransformation);
        const int sx = (scaled.width() - width()) / 2;
        const int sy = (scaled.height() - height()) / 2;
        p.drawPixmap(0, 0, scaled, sx, sy, width(), height());
    }
    p.fillRect(rect(), QColor(3, 8, 12, 105));
    QLinearGradient dark(0, 0, width(), 0);
    dark.setColorAt(0.0, QColor(3, 8, 12, 235));
    dark.setColorAt(0.48, QColor(3, 8, 12, 150));
    dark.setColorAt(1.0, QColor(3, 8, 12, 100));
    p.fillRect(rect(), dark);
    QLinearGradient bottom(0, height() * 0.55, 0, height());
    bottom.setColorAt(0.0, QColor(3, 8, 12, 0));
    bottom.setColorAt(1.0, QColor(3, 8, 12, 235));
    p.fillRect(rect(), bottom);

    p.setPen(QPen(QColor(76, 138, 154, 24), 1.0));
    for (int x = 0; x < width(); x += 56) p.drawLine(x, 0, x, height());
    for (int y = 0; y < height(); y += 56) p.drawLine(0, y, width(), y);

    // 左侧大雷达，营造战术大厅氛围
    const QPointF radar(width() * 0.28, height() * 0.63);
    const qreal R = 196.0;
    p.setBrush(Qt::NoBrush);
    for (int i = 1; i <= 5; ++i) {
        p.setPen(QPen(QColor(88, 184, 202, 22), 1.0));
        p.drawEllipse(radar, R * i / 5.0, R * i / 5.0);
    }
    p.setPen(QPen(QColor(88, 184, 202, 36), 1.0));
    p.drawLine(QPointF(radar.x() - R, radar.y()), QPointF(radar.x() + R, radar.y()));
    p.drawLine(QPointF(radar.x(), radar.y() - R), QPointF(radar.x(), radar.y() + R));
    QConicalGradient sweep(radar, -m_phase * 64.0);
    sweep.setColorAt(0.0, QColor(120, 226, 236, 0));
    sweep.setColorAt(0.14, QColor(120, 226, 236, 40));
    sweep.setColorAt(0.23, QColor(120, 226, 236, 0));
    sweep.setColorAt(1.0, QColor(120, 226, 236, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(sweep);
    p.drawPie(QRectF(radar.x() - R, radar.y() - R, R * 2, R * 2), 0, 360 * 16);
    p.setBrush(QColor(226, 188, 118, 170));
    const QPointF blips[4] = {radar + QPointF(72, -48), radar + QPointF(-96, 56),
                              radar + QPointF(24, 104), radar + QPointF(-42, -114)};
    for (const QPointF &b : blips) p.drawEllipse(b, 2.2, 2.2);

    // 贯穿画面的金色弹道线，呼应封面
    QPainterPath route;
    const QPointF a(width() * 0.10, height() * 0.83);
    const QPointF c(width() * 0.31, height() * 0.36);
    const QPointF b(width() * 0.55, height() * 0.60);
    route.moveTo(a);
    route.quadTo(c, b);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(226, 188, 118, 55), 1.2, Qt::DashLine));
    p.drawPath(route);
    const qreal t = 0.5 + 0.5 * std::sin(m_phase * 1.4);
    const QPointF pos = route.pointAtPercent(t);
    p.setPen(QPen(QColor(255, 226, 160, 80), 1.0));
    p.drawEllipse(pos, 7.0, 7.0);
    p.setBrush(QColor(255, 226, 160, 200));
    p.setPen(Qt::NoPen);
    p.drawEllipse(pos, 2.2, 2.2);

    // 扫描线与暗角
    const qreal scanY = std::fmod(m_phase * 62.0, qreal(height() + 200)) - 100.0;
    QLinearGradient scan(0, scanY - 70, 0, scanY + 70);
    scan.setColorAt(0.0, QColor(120, 226, 236, 0));
    scan.setColorAt(0.5, QColor(120, 226, 236, 18));
    scan.setColorAt(1.0, QColor(120, 226, 236, 0));
    p.fillRect(QRectF(0, scanY - 70, width(), 140), scan);
    p.setPen(QPen(QColor(120, 226, 236, 36), 1.0));
    p.drawLine(QPointF(0, scanY), QPointF(width(), scanY));

    p.setPen(QPen(QColor(216, 178, 106, 100), 1.0));
    const int m = 36;
    p.drawLine(m, m + 24, m, m); p.drawLine(m, m, m + 24, m);
    p.drawLine(width() - m - 24, m, width() - m, m); p.drawLine(width() - m, m, width() - m, m + 24);
    p.drawLine(m, height() - m - 24, m, height() - m); p.drawLine(m, height() - m, m + 24, height() - m);
    p.drawLine(width() - m - 24, height() - m, width() - m, height() - m);
    p.drawLine(width() - m, height() - m, width() - m, height() - m - 24);

    QRadialGradient v(rect().center(), qMax(width(), height()) * 0.72);
    v.setColorAt(0.5, QColor(0, 0, 0, 0));
    v.setColorAt(1.0, QColor(0, 0, 0, 190));
    p.fillRect(rect(), v);
}
