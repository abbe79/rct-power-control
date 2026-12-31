#include "RctProxyServer.h"

#include <QDateTime>
#include <QHostAddress>

namespace rct {

RctProxyServer::RctProxyServer(QObject* parent) : QObject(parent) {
    m_reqTimer.setSingleShot(true);
    connect(&m_reqTimer, &QTimer::timeout, this, &RctProxyServer::onUpstreamTimeout);

    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &RctProxyServer::ensureUpstreamConnected);

    m_statsTimer.setInterval(1000);
    connect(&m_statsTimer, &QTimer::timeout, this, &RctProxyServer::emitStats);

    connect(&m_server, &QTcpServer::newConnection, this, &RctProxyServer::onNewClient);

    connect(&m_upstream, &QTcpSocket::connected, this, &RctProxyServer::onUpstreamConnected);
    connect(&m_upstream, &QTcpSocket::disconnected, this, &RctProxyServer::onUpstreamDisconnected);
    connect(&m_upstream, &QTcpSocket::readyRead, this, &RctProxyServer::onUpstreamData);
    connect(&m_upstream, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (!m_running) return;
        m_upstreamConnecting = false;
        emit logMessage(QStringLiteral("WARN"),
                        QStringLiteral("Proxy Upstream-Fehler (%1:%2): %3")
                            .arg(m_cfg.upstreamHost).arg(m_cfg.upstreamPort).arg(m_upstream.errorString()));
        if (retryInFlightWriteIfPossible()) {
            return;
        }
        if (m_hasInFlight) {
            finishInFlight(false, {}, false);
        }
        if (!m_reconnectTimer.isActive()) {
            m_reconnectTimer.start(2500);
        }
    });
}

RctProxyServer::~RctProxyServer() {
    stop();
}

QString RctProxyServer::normalizeIp(const QHostAddress& addr) {
    bool ok = false;
    const quint32 v4 = addr.toIPv4Address(&ok);
    if (ok) {
        return QHostAddress(v4).toString();
    }
    const QString s = addr.toString();
    if (s.startsWith(QStringLiteral("::ffff:"), Qt::CaseInsensitive)) {
        return s.mid(7);
    }
    return s;
}

bool RctProxyServer::start(const ProxyConfig& cfg, QString* errOut) {
    stop();
    m_cfg = cfg;
    m_cfg.writeAllowIps.removeAll(QString());
    for (QString& ip : m_cfg.writeAllowIps) {
        ip = ip.trimmed();
    }

    QHostAddress bindAddr = QHostAddress::Any;
    if (!m_cfg.listenAddress.isEmpty() && m_cfg.listenAddress != QStringLiteral("0.0.0.0")) {
        if (!bindAddr.setAddress(m_cfg.listenAddress)) {
            bindAddr = QHostAddress::Any;
        }
    }

    if (!m_server.listen(bindAddr, static_cast<quint16>(m_cfg.listenPort))) {
        const QString err = QStringLiteral("Proxy konnte Port %1 nicht öffnen: %2")
            .arg(m_cfg.listenPort).arg(m_server.errorString());
        if (errOut) *errOut = err;
        emit logMessage(QStringLiteral("ERROR"), err);
        return false;
    }

    m_running = true;
    m_totalRequests = 0;
    m_cacheHits = 0;
    m_upstreamRequests = 0;
    m_blockedWrites = 0;
    m_avgLatencyMs = 0.0;
    m_cache.clear();
    m_highQueue.clear();
    m_normalQueue.clear();
    m_readWaiters.clear();
    m_hasInFlight = false;

    m_statsTimer.start();
    ensureUpstreamConnected();
    emit logMessage(QStringLiteral("INFO"),
                    QStringLiteral("RCT-Proxy gestartet auf %1:%2 → WR %3:%4 (Read-Only: %5, Live-Cache: %6 ms)")
                        .arg(m_cfg.listenAddress).arg(m_server.serverPort())
                        .arg(m_cfg.upstreamHost).arg(m_cfg.upstreamPort)
                        .arg(m_cfg.readOnly ? QStringLiteral("AN") : QStringLiteral("AUS"))
                        .arg(m_cfg.liveCacheMs));
    emit runningChanged(true);
    emitStats();
    return true;
}

void RctProxyServer::stop() {
    if (!m_running && !m_server.isListening()) return;
    m_running = false;
    m_reqTimer.stop();
    m_reconnectTimer.stop();
    m_statsTimer.stop();

    if (m_server.isListening()) m_server.close();
    for (auto* c : m_clients) {
        if (c && c->socket) {
            c->socket->disconnect(this);
            c->socket->abort();
            c->socket->deleteLater();
        }
        delete c;
    }
    m_clients.clear();

    m_upstream.abort();
    m_upstreamConnecting = false;
    m_upstreamParser.reset();
    m_highQueue.clear();
    m_normalQueue.clear();
    m_readWaiters.clear();
    m_hasInFlight = false;

    emit logMessage(QStringLiteral("INFO"), QStringLiteral("RCT-Proxy gestoppt."));
    emit runningChanged(false);
    emitStats();
}

void RctProxyServer::updateConfig(const ProxyConfig& cfg) {
    m_cfg.liveCacheMs = cfg.liveCacheMs;
    m_cfg.slowCacheMs = cfg.slowCacheMs;
    m_cfg.readOnly = cfg.readOnly;
    m_cfg.upstreamTimeoutMs = cfg.upstreamTimeoutMs;
    m_cfg.writeAllowIps.clear();
    for (const QString& ip : cfg.writeAllowIps) {
        const QString t = ip.trimmed();
        if (!t.isEmpty()) m_cfg.writeAllowIps.append(t);
    }
}

ProxyStats RctProxyServer::stats() const {
    ProxyStats st;
    st.running = m_running;
    st.upstreamConnected = (m_upstream.state() == QAbstractSocket::ConnectedState);
    st.boundPort = m_server.serverPort();
    st.totalRequests = m_totalRequests;
    st.cacheHits = m_cacheHits;
    st.upstreamRequests = m_upstreamRequests;
    st.blockedWrites = m_blockedWrites;
    st.avgLatencyMs = m_avgLatencyMs;
    st.queueDepth = m_highQueue.size() + m_normalQueue.size() + (m_hasInFlight ? 1 : 0);
    st.clients.reserve(m_clients.size());
    for (const auto* c : m_clients) {
        if (c) st.clients.append(c->info);
    }
    return st;
}

void RctProxyServer::emitStats() {
    emit statsUpdated(stats());
}

void RctProxyServer::onNewClient() {
    while (m_server.hasPendingConnections()) {
        QTcpSocket* sock = m_server.nextPendingConnection();
        if (!sock) continue;
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        auto* c = new ClientConn();
        c->id = m_nextClientId++;
        c->socket = sock;
        c->info.id = c->id;
        c->info.peerIp = normalizeIp(sock->peerAddress());
        c->info.peerPort = sock->peerPort();
        c->info.connectedAtMs = QDateTime::currentMSecsSinceEpoch();
        m_clients.insert(c->id, c);

        const int id = c->id;
        connect(sock, &QTcpSocket::readyRead, this, [this, id] { onClientData(id); });
        connect(sock, &QTcpSocket::disconnected, this, [this, id] { onClientDisconnected(id); });

        emit logMessage(QStringLiteral("INFO"),
                        QStringLiteral("Proxy-Client verbunden: %1:%2").arg(c->info.peerIp).arg(c->info.peerPort));
        emitStats();
    }
}

void RctProxyServer::onClientData(int clientId) {
    ClientConn* c = m_clients.value(clientId, nullptr);
    if (!c || !c->socket) return;
    const QByteArray chunk = c->socket->readAll();
    if (chunk.isEmpty()) return;

    const auto frames = c->parser.feed(chunk);
    for (const auto& f : frames) {
        if (!f.crcOk) continue;
        handleClientFrame(*c, f);
    }
}

void RctProxyServer::onClientDisconnected(int clientId) {
    ClientConn* c = m_clients.take(clientId);
    if (!c) return;
    emit logMessage(QStringLiteral("INFO"),
                    QStringLiteral("Proxy-Client getrennt: %1:%2").arg(c->info.peerIp).arg(c->info.peerPort));
    if (c->socket) c->socket->deleteLater();
    delete c;
    emitStats();
}

bool RctProxyServer::isWriteAllowed(const QString& peerIp, quint32 oid) const {
    if (!m_cfg.readOnly) return true;
    if (RctProtocol::isReadOnlyAllowedWriteOid(oid)) return true;
    return m_cfg.writeAllowIps.contains(peerIp);
}

void RctProxyServer::handleClientFrame(ClientConn& client, const DecodedFrame& frame) {
    ++m_totalRequests;
    ++client.info.requests;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

    if (frame.command == static_cast<quint8>(Command::Read)) {
        // Check TTL cache first
        auto it = m_cache.constFind(frame.oid);
        if (it != m_cache.constEnd()) {
            const int ttl = RctProtocol::isSlowCacheOid(frame.oid) ? m_cfg.slowCacheMs : m_cfg.liveCacheMs;
            if (ttl > 0 && (nowMs - it->storedAtMs) <= ttl) {
                ++m_cacheHits;
                ++client.info.cacheHits;
                if (client.socket && client.socket->state() == QAbstractSocket::ConnectedState) {
                    client.socket->write(RctProtocol::makeResponseFrame(frame.oid, it->payload, it->isLong));
                }
                return;
            }
        }

        // Request coalescing: piggyback if identical READ is already queued or in-flight
        if (m_readWaiters.contains(frame.oid)) {
            auto& waiters = m_readWaiters[frame.oid];
            if (!waiters.contains(client.id)) waiters.append(client.id);
            ++m_cacheHits;
            ++client.info.cacheHits;
            return;
        }

        m_readWaiters.insert(frame.oid, {client.id});
        PendingReq req;
        req.command = frame.command;
        req.oid = frame.oid;
        req.wireFrame = RctProtocol::makeReadFrame(frame.oid);
        req.isWrite = false;
        req.expectsResponse = true;
        req.waiterIds.append(client.id);
        m_normalQueue.enqueue(req);
        pumpQueue();
        return;
    }

    if (frame.command == static_cast<quint8>(Command::Write) ||
        frame.command == static_cast<quint8>(Command::LongWrite)) {
        if (!isWriteAllowed(client.info.peerIp, frame.oid)) {
            ++m_blockedWrites;
            ++client.info.blockedWrites;
            emit logMessage(QStringLiteral("WARN"),
                            QStringLiteral("Proxy blockiert WRITE von %1 auf OID 0x%2 (Read-Only aktiv)")
                                .arg(client.info.peerIp)
                                .arg(frame.oid, 8, 16, QLatin1Char('0')).toUpper());
            return;
        }

        const bool isLong = (frame.command == static_cast<quint8>(Command::LongWrite));
        const bool isLoggerQuery = RctProtocol::isReadOnlyAllowedWriteOid(frame.oid);
        if (!isLoggerQuery) {
            // Invalidate cache entry immediately on config write
            m_cache.remove(frame.oid);
        }

        PendingReq req;
        req.command = frame.command;
        req.oid = frame.oid;
        req.wireFrame = RctProtocol::makeWriteFrame(frame.oid, frame.payload, isLong);
        req.isWrite = true;
        req.expectsResponse = isLoggerQuery;
        req.retriesLeft = 1;
        req.waiterIds.append(client.id);
        m_highQueue.enqueue(req);
        pumpQueue();
    }
}

void RctProxyServer::ensureUpstreamConnected() {
    if (!m_running) return;
    if (m_upstream.state() == QAbstractSocket::ConnectedState || m_upstreamConnecting) return;
    m_upstreamConnecting = true;
    m_upstreamParser.reset();
    m_upstream.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_upstream.connectToHost(m_cfg.upstreamHost, static_cast<quint16>(m_cfg.upstreamPort));
}

void RctProxyServer::onUpstreamConnected() {
    m_upstreamConnecting = false;
    m_reconnectTimer.stop();
    emit logMessage(QStringLiteral("INFO"),
                    QStringLiteral("Proxy mit Wechselrichter verbunden (%1:%2)")
                        .arg(m_cfg.upstreamHost).arg(m_cfg.upstreamPort));
    emitStats();
    pumpQueue();
}

void RctProxyServer::onUpstreamDisconnected() {
    m_upstreamConnecting = false;
    if (retryInFlightWriteIfPossible()) {
        return;
    }
    if (m_hasInFlight) {
        finishInFlight(false, {}, false);
    }
    if (m_running && !m_reconnectTimer.isActive()) {
        m_reconnectTimer.start(2500);
    }
    emitStats();
}

void RctProxyServer::onUpstreamData() {
    const QByteArray chunk = m_upstream.readAll();
    if (chunk.isEmpty()) return;
    const auto frames = m_upstreamParser.feed(chunk);
    for (const auto& f : frames) {
        if (!f.crcOk) continue;
        if (m_hasInFlight && f.oid == m_inFlight.oid) {
            const bool isLong = (f.command == static_cast<quint8>(Command::LongResponse));
            finishInFlight(true, f.payload, isLong);
        }
    }
}

void RctProxyServer::onUpstreamTimeout() {
    if (!m_hasInFlight) return;
    // Config writes might not echo immediately on all firmware versions; treat timeout as pacing completion.
    finishInFlight(false, {}, false);
}

bool RctProxyServer::retryInFlightWriteIfPossible() {
    if (!m_running || !m_hasInFlight || !m_inFlight.isWrite || m_inFlight.retriesLeft <= 0) {
        return false;
    }
    m_reqTimer.stop();
    PendingReq retry = m_inFlight;
    retry.retriesLeft -= 1;
    m_hasInFlight = false;
    m_highQueue.prepend(retry);
    emit logMessage(QStringLiteral("INFO"),
                    QStringLiteral("Proxy: Upstream-Verbindung unterbrochen, wiederhole Schreibbefehl für OID 0x%1 nach Reconnect.")
                        .arg(retry.oid, 8, 16, QLatin1Char('0')).toUpper());
    m_upstreamConnecting = false;
    m_upstream.abort();
    m_reconnectTimer.start(300);
    return true;
}

void RctProxyServer::pumpQueue() {
    if (!m_running || m_hasInFlight) return;
    if (m_highQueue.isEmpty() && m_normalQueue.isEmpty()) return;

    if (m_upstream.state() != QAbstractSocket::ConnectedState) {
        ensureUpstreamConnected();
        return;
    }

    m_inFlight = !m_highQueue.isEmpty() ? m_highQueue.dequeue() : m_normalQueue.dequeue();
    m_hasInFlight = true;
    m_inFlightSentMs = QDateTime::currentMSecsSinceEpoch();
    ++m_upstreamRequests;

    if (m_upstream.write(m_inFlight.wireFrame) <= 0) {
        if (retryInFlightWriteIfPossible()) {
            return;
        }
        finishInFlight(false, {}, false);
        return;
    }
    const int waitMs = m_inFlight.expectsResponse ? qMax(300, m_cfg.upstreamTimeoutMs) : 120;
    m_reqTimer.start(waitMs);
}

void RctProxyServer::finishInFlight(bool ok, const QByteArray& payload, bool isLong) {
    m_reqTimer.stop();
    const PendingReq req = m_inFlight;
    m_hasInFlight = false;

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    QVector<int> waiters = req.waiterIds;
    if (!req.isWrite) {
        const auto coalesced = m_readWaiters.take(req.oid);
        for (int id : coalesced) {
            if (!waiters.contains(id)) waiters.append(id);
        }
    }

    if (ok) {
        const double lat = static_cast<double>(nowMs - m_inFlightSentMs);
        m_avgLatencyMs = (m_avgLatencyMs <= 0.01) ? lat : (m_avgLatencyMs * 0.8 + lat * 0.2);

        if (!req.isWrite) {
            CacheEntry ce;
            ce.payload = payload;
            ce.isLong = isLong;
            ce.storedAtMs = nowMs;
            m_cache.insert(req.oid, ce);
        }
        sendToWaiters(waiters, RctProtocol::makeResponseFrame(req.oid, payload, isLong));
    }

    pumpQueue();
}

void RctProxyServer::sendToWaiters(const QVector<int>& waiterIds, const QByteArray& frame) {
    for (int id : waiterIds) {
        ClientConn* c = m_clients.value(id, nullptr);
        if (c && c->socket && c->socket->state() == QAbstractSocket::ConnectedState) {
            c->socket->write(frame);
        }
    }
}

} // namespace rct
