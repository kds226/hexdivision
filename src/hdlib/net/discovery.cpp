#include "net/discovery.h"

#include <QUdpSocket>
#include <QTimer>
#include <QHostAddress>
#include <QNetworkDatagram>

namespace {
constexpr quint16 kDiscoveryPort = 45455;
constexpr const char *kMagic = "HDD3D-ROOM";
}

LobbyBeacon::LobbyBeacon(QObject *parent) : QObject(parent) {}

LobbyBeacon::~LobbyBeacon()
{
    stopAdvertising();
    stopScan();
}

void LobbyBeacon::startAdvertising(quint16 gamePort, const QString &roomName)
{
    stopScan();
    stopAdvertising();
    m_advertising = true;
    m_socket = new QUdpSocket(this);
    m_socket->bind(QHostAddress(QHostAddress::AnyIPv4), 0);
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    const QString name = roomName.isEmpty() ? QStringLiteral("HD 房间") : roomName;
    connect(m_timer, &QTimer::timeout, this, [this, gamePort, name] {
        if (!m_socket) return;
        const QByteArray payload = QByteArray(kMagic) + "|" + QByteArray::number(gamePort)
                                 + "|" + name.toUtf8();
        m_socket->writeDatagram(payload, QHostAddress::Broadcast, kDiscoveryPort);
    });
    m_timer->start();
}

void LobbyBeacon::stopAdvertising()
{
    m_advertising = false;
    if (m_timer) { m_timer->stop(); m_timer->deleteLater(); m_timer = nullptr; }
    if (m_socket) { m_socket->close(); m_socket->deleteLater(); m_socket = nullptr; }
}

void LobbyBeacon::scan(int timeoutMs)
{
    stopAdvertising();
    stopScan();
    m_seen.clear();
    m_socket = new QUdpSocket(this);
    const bool ok = m_socket->bind(QHostAddress(QHostAddress::AnyIPv4), kDiscoveryPort,
                                   QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    if (!ok) {
        m_socket->close();
        m_socket->deleteLater();
        m_socket = nullptr;
        QTimer::singleShot(timeoutMs, this, [this] { emit scanFinished(); });
        return;
    }
    connect(m_socket, &QUdpSocket::readyRead, this, [this] {
        while (m_socket && m_socket->hasPendingDatagrams()) {
            const QNetworkDatagram dg = m_socket->receiveDatagram();
            const QString text = QString::fromUtf8(dg.data());
            const QStringList parts = text.split(QLatin1Char('|'));
            if (parts.size() < 3 || parts.first() != QString::fromLatin1(kMagic)) continue;
            const quint16 port = quint16(parts[1].toUShort());
            const QString key = dg.senderAddress().toString() + ":" + QString::number(port);
            if (port == 0 || m_seen.contains(key)) continue;
            m_seen.insert(key);
            emit roomFound(dg.senderAddress().toString(), port, parts[2]);
        }
    });
    QTimer::singleShot(timeoutMs, this, [this] {
        if (!m_socket) return;
        m_socket->close();
        m_socket->deleteLater();
        m_socket = nullptr;
        emit scanFinished();
    });
}

void LobbyBeacon::stopScan()
{
    if (!m_advertising && m_socket) {
        m_socket->close();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
}
