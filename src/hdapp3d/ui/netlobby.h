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

// 联机大厅：创建房间 / 扫描局域网 / 选择房间加入。
class NetLobby : public QWidget {
    Q_OBJECT
public:
    explicit NetLobby(QWidget *parent = nullptr);

signals:
    void hostRequested();
    void joinRequested(const QString &address);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void beginScan();
    void addRoom(const QString &address, quint16 port, const QString &name);
    void joinSelected();

    QMovie *m_bgMovie = nullptr;
    QPixmap m_bgFrame;
    LobbyBeacon *m_beacon = nullptr;
    QListWidget *m_rooms = nullptr;
    QLineEdit *m_manual = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_join = nullptr;
    int m_roomCount = 0;
};
