#pragma once

#include "RctProtocol.h"
#include <QHash>
#include <QMetaType>
#include <QObject>
#include <QQueue>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QVector>

namespace rct {

struct ProxyConfig {
    QString upstreamHost = QStringLiteral("192.168.178.100");
    int upstreamPort = 8899;
    QString listenAddress = QStringLiteral("0.0.0.0");
    int listenPort = 8899;
    int liveCacheMs = 2500;
    int slowCacheMs = 30000;
    bool readOnly = true;
    QStringList writeAllowIps;
    int upstreamTimeoutMs = 2500;
};

struct ProxyClientInfo {
    int id = 0;
    QString peerIp;
    quint16 peerPort = 0;
    qint64 connectedAtMs = 0;
    quint64 requests = 0;
    quint64 cacheHits = 0;
    quint64 blockedWrites = 0;
};

struct ProxyStats {
    bool running = false;
    bool upstreamConnected = false;
    quint16 boundPort = 0;
    quint64 totalRequests = 0;
    quint64 cacheHits = 0;
    quint64 upstreamRequests = 0;
    quint64 blockedWrites = 0;
    double avgLatencyMs = 0.0;
    int queueDepth = 0;
    QVector<ProxyClientInfo> clients;
};

/**
 * Purely event-driven native Qt6 RCT Power TCP Multiplexer / Proxy.
 * Keeps a single upstream TCP connection to the inverter and serves multiple
 * LAN clients simultaneously with TTL caching, request coalescing, priority
 * write queuing, and Read-Only protection (allowing logger.* queries).
 */
class RctProxyServer : public QObject {
    Q_OBJECT
public:
    explicit RctProxyServer(QObject* parent = nullptr);
    ~RctProxyServer() override;

    bool start(const ProxyConfig& cfg, QString* errOut = nullptr);
    void stop();
    bool isRunning() const { return m_running; }
    quint16 boundPort() const { return m_server.serverPort(); }
    ProxyStats stats() const;
    void updateConfig(const ProxyConfig& cfg);

    static QString normalizeIp(const QHostAddress& addr);

signals:
    void statsUpdated(const rct::ProxyStats& stats);
    void logMessage(const QString& level, const QString& message);
    void runningChanged(bool running);

private:
    struct ClientConn {
        int id = 0;
        QTcpSocket* socket = nullptr;
        FrameParser parser;
        ProxyClientInfo info;
    };

    struct CacheEntry {
        QByteArray payload;
        bool isLong = false;
        qint64 storedAtMs = 0;
    };

    struct PendingReq {
        quint8 command = 0;
        quint32 oid = 0;
        QByteArray wireFrame;
        bool isWrite = false;
        bool expectsResponse = true;
        int retriesLeft = 0;
        QVector<int> waiterIds;
    };

    void onNewClient();
    void onClientData(int clientId);
    void onClientDisconnected(int clientId);
    void handleClientFrame(ClientConn& client, const DecodedFrame& frame);

    void ensureUpstreamConnected();
    void onUpstreamConnected();
    void onUpstreamDisconnected();
    void onUpstreamData();
    void onUpstreamTimeout();
    void pumpQueue();
    bool retryInFlightWriteIfPossible();
    void finishInFlight(bool ok, const QByteArray& payload, bool isLong);
    void sendToWaiters(const QVector<int>& waiterIds, const QByteArray& frame);
    bool isWriteAllowed(const QString& peerIp, quint32 oid) const;
    void emitStats();

    ProxyConfig m_cfg;
    bool m_running = false;
    QTcpServer m_server;
    QTcpSocket m_upstream;
    FrameParser m_upstreamParser;
    bool m_upstreamConnecting = false;

    int m_nextClientId = 1;
    QHash<int, ClientConn*> m_clients;
    QHash<quint32, CacheEntry> m_cache;

    QQueue<PendingReq> m_highQueue;
    QQueue<PendingReq> m_normalQueue;
    QHash<quint32, QVector<int>> m_readWaiters;
    bool m_hasInFlight = false;
    PendingReq m_inFlight;
    qint64 m_inFlightSentMs = 0;

    QTimer m_reqTimer;
    QTimer m_reconnectTimer;
    QTimer m_statsTimer;

    quint64 m_totalRequests = 0;
    quint64 m_cacheHits = 0;
    quint64 m_upstreamRequests = 0;
    quint64 m_blockedWrites = 0;
    double m_avgLatencyMs = 0.0;
};

} // namespace rct

Q_DECLARE_METATYPE(rct::ProxyStats)
