#pragma once
#include <QWidget>
#include <QStringList>
#include <QPixmap>

class LobbyBeacon;
class QListWidget;
class QLineEdit;
class QLabel;
class QPushButton;
class QMovie;
class QTimer;

// 联机大厅：封面式主菜单（创建/加入），加入时进入局域网房间浏览器。
class NetLobby : public QWidget {
    Q_OBJECT
public:
    explicit NetLobby(QWidget *parent = nullptr);

signals:
    void hostRequested();
    void joinRequested(const QString &address);
    void cancelRequested();
    void exitRequested();   // Esc / 返回封面：未开战前退出联机，回到封面

public:
    void showWaitingRoom(const QString &address);
    void showJoining(const QString &address);
    void markPeerConnected();
    void markClientConnected();
    void hideWaiting();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void beginScan();
    void addRoom(const QString &address, quint16 port, const QString &name);
    void joinSelected();
    void showBrowser();
    void hideBrowser();
    void handleEscape();

    QMovie *m_bgMovie = nullptr;
    QPixmap m_bgFrame;
    QTimer *m_anim = nullptr;
    qreal m_phase = 0.0;
    bool m_scanning = false;
    LobbyBeacon *m_beacon = nullptr;

    QWidget *m_menuPage = nullptr;
    QWidget *m_browserPage = nullptr;
    QListWidget *m_rooms = nullptr;
    QLineEdit *m_manual = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_join = nullptr;

    QWidget *m_wait = nullptr;
    QLabel *m_waitTitle = nullptr;
    QLabel *m_waitAddr = nullptr;
    QLabel *m_waitStatus = nullptr;
    QLabel *m_waitPlayers = nullptr;
    int m_roomCount = 0;
};
