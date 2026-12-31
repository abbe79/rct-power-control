#include "HttpServer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QUrl>
#include <QUrlQuery>

namespace rct {

QJsonObject HttpRequest::jsonBody(bool* ok) const {
    if (body.trimmed().isEmpty()) {
        if (ok) *ok = true;
        return {};
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (ok) *ok = false;
        return {};
    }
    if (ok) *ok = true;
    return doc.object();
}

HttpResponse HttpResponse::json(int status, const QJsonDocument& doc) {
    HttpResponse r;
    r.status = status;
    r.contentType = QStringLiteral("application/json; charset=utf-8");
    r.body = doc.toJson(QJsonDocument::Compact);
    return r;
}

HttpResponse HttpResponse::jsonObj(int status, const QJsonObject& obj) {
    return json(status, QJsonDocument(obj));
}

HttpResponse HttpResponse::error(int status, const QString& message) {
    QJsonObject o;
    o[QStringLiteral("ok")] = false;
    o[QStringLiteral("error")] = message;
    return jsonObj(status, o);
}

HttpResponse HttpResponse::text(int status, const QString& body, const QString& contentType) {
    HttpResponse r;
    r.status = status;
    r.contentType = contentType;
    r.body = body.toUtf8();
    return r;
}

HttpResponse HttpResponse::bytes(int status, const QByteArray& data, const QString& contentType) {
    HttpResponse r;
    r.status = status;
    r.contentType = contentType;
    r.body = data;
    return r;
}

HttpServer::HttpServer(QObject* parent) : QObject(parent) {
    connect(&m_server, &QTcpServer::newConnection, this, &HttpServer::onNewConnection);
    m_pingTimer.setInterval(15000);
    connect(&m_pingTimer, &QTimer::timeout, this, &HttpServer::sendSsePing);
}

HttpServer::~HttpServer() {
    close();
}

void HttpServer::route(const QString& method, const QString& path, Handler handler) {
    m_routes.insert(method.toUpper() + QLatin1Char(' ') + path, std::move(handler));
}

void HttpServer::setSseEndpoint(const QString& path, SseAuthCheck authCheck) {
    m_ssePath = path;
    m_sseAuthCheck = std::move(authCheck);
}

void HttpServer::setStaticRoot(const QString& fsDir, const QString& qrcPrefix) {
    m_staticFsDir = fsDir;
    m_staticQrcPrefix = qrcPrefix;
}

bool HttpServer::listen(const QString& host, quint16 port, QString* errOut) {
    close();
    QHostAddress addr = QHostAddress::Any;
    if (!host.isEmpty() && host != QStringLiteral("0.0.0.0") && host != QStringLiteral("*")) {
        if (!addr.setAddress(host)) {
            addr = QHostAddress::Any;
        }
    }
    if (!m_server.listen(addr, port)) {
        if (errOut) *errOut = m_server.errorString();
        return false;
    }
    m_pingTimer.start();
    return true;
}

void HttpServer::close() {
    m_pingTimer.stop();
    if (m_server.isListening()) m_server.close();
    for (QTcpSocket* s : m_sseClients) {
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    m_sseClients.clear();
    for (auto it = m_conns.begin(); it != m_conns.end(); ++it) {
        QTcpSocket* s = it.key();
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    m_conns.clear();
}

QByteArray HttpServer::statusReason(int status) {
    switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 413: return "Payload Too Large";
    case 500: return "Internal Server Error";
    case 503: return "Service Unavailable";
    default: return "OK";
    }
}

QByteArray HttpServer::mimeTypeForPath(const QString& path) {
    const QString low = path.toLower();
    if (low.endsWith(QStringLiteral(".html")) || low.endsWith(QStringLiteral(".htm"))) return "text/html; charset=utf-8";
    if (low.endsWith(QStringLiteral(".css"))) return "text/css; charset=utf-8";
    if (low.endsWith(QStringLiteral(".js")) || low.endsWith(QStringLiteral(".mjs"))) return "application/javascript; charset=utf-8";
    if (low.endsWith(QStringLiteral(".json"))) return "application/json; charset=utf-8";
    if (low.endsWith(QStringLiteral(".svg"))) return "image/svg+xml";
    if (low.endsWith(QStringLiteral(".png"))) return "image/png";
    if (low.endsWith(QStringLiteral(".jpg")) || low.endsWith(QStringLiteral(".jpeg"))) return "image/jpeg";
    if (low.endsWith(QStringLiteral(".ico"))) return "image/x-icon";
    if (low.endsWith(QStringLiteral(".woff2"))) return "font/woff2";
    return "application/octet-stream";
}

bool HttpServer::isSafeStaticPath(const QString& path) {
    if (path.isEmpty() || !path.startsWith(QLatin1Char('/'))) return false;
    if (path.contains(QLatin1Char('\\')) || path.contains(QChar('\0'))) return false;
    if (path.contains(QStringLiteral(".."))) return false;
    return true;
}

QHash<QString, QString> HttpServer::parseCookies(const QString& cookieHeader) {
    QHash<QString, QString> out;
    const QStringList parts = cookieHeader.split(QLatin1Char(';'));
    for (const QString& p : parts) {
        const int eq = p.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString k = p.left(eq).trimmed();
        const QString v = p.mid(eq + 1).trimmed();
        if (!k.isEmpty()) out.insert(k, v);
    }
    return out;
}

void HttpServer::onNewConnection() {
    while (m_server.hasPendingConnections()) {
        QTcpSocket* sock = m_server.nextPendingConnection();
        if (!sock) continue;
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        m_conns.insert(sock, ConnState{});
        connect(sock, &QTcpSocket::readyRead, this, [this, sock] { onClientData(sock); });
        connect(sock, &QTcpSocket::disconnected, this, [this, sock] { onClientDisconnected(sock); });
    }
}

void HttpServer::onClientDisconnected(QTcpSocket* sock) {
    m_conns.remove(sock);
    m_sseClients.removeAll(sock);
    sock->deleteLater();
}

void HttpServer::onClientData(QTcpSocket* sock) {
    auto it = m_conns.find(sock);
    if (it == m_conns.end() || it->handled) return;

    it->buffer.append(sock->readAll());
    if (it->buffer.size() > kMaxRequestBytes) {
        it->handled = true;
        writeResponse(sock, HttpResponse::error(413, QStringLiteral("Request-Body zu groß (max. 2 MB).")));
        return;
    }

    if (!it->headersParsed) {
        const int idx = it->buffer.indexOf("\r\n\r\n");
        if (idx < 0) return;
        it->headersParsed = true;
        it->headerEnd = idx + 4;

        const QByteArray headerBlock = it->buffer.left(idx);
        const QList<QByteArray> lines = headerBlock.split('\n');
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines[i].trimmed();
            const int colon = line.indexOf(':');
            if (colon <= 0) continue;
            const QByteArray key = line.left(colon).trimmed().toLower();
            if (key == "content-length") {
                bool ok = false;
                const int len = line.mid(colon + 1).trimmed().toInt(&ok);
                if (!ok || len < 0 || len > kMaxRequestBytes) {
                    it->handled = true;
                    writeResponse(sock, HttpResponse::error(400, QStringLiteral("Ungültiger Content-Length Header.")));
                    return;
                }
                it->contentLength = len;
            }
        }
    }

    if (it->buffer.size() < it->headerEnd + it->contentLength) {
        return;
    }

    const QByteArray headerBlock = it->buffer.left(it->headerEnd - 4);
    const QByteArray body = it->buffer.mid(it->headerEnd, it->contentLength);
    it->handled = true;
    handleRawRequest(sock, headerBlock, body);
}

void HttpServer::handleRawRequest(QTcpSocket* sock, const QByteArray& headerBlock, const QByteArray& body) {
    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        writeResponse(sock, HttpResponse::error(400, QStringLiteral("Leere Anfrage.")));
        return;
    }

    const QList<QByteArray> reqParts = lines[0].trimmed().split(' ');
    if (reqParts.size() < 2) {
        writeResponse(sock, HttpResponse::error(400, QStringLiteral("Ungültige HTTP-Startzeile.")));
        return;
    }

    HttpRequest req;
    req.method = QString::fromLatin1(reqParts[0]).toUpper();
    const QString rawTarget = QString::fromUtf8(reqParts[1]);
    const QUrl url(rawTarget);
    req.path = url.path();
    if (req.path.isEmpty()) req.path = QStringLiteral("/");

    const QUrlQuery uq(url.query());
    for (const auto& pair : uq.queryItems(QUrl::FullyDecoded)) {
        req.query.insert(pair.first, pair.second);
    }

    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines[i].trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) continue;
        const QString key = QString::fromLatin1(line.left(colon)).trimmed().toLower();
        const QString val = QString::fromUtf8(line.mid(colon + 1)).trimmed();
        req.headers.insert(key, val);
    }
    req.cookies = parseCookies(req.header(QStringLiteral("cookie")));
    req.body = body;
    QHostAddress peer = sock->peerAddress();
    bool v4ok = false;
    const quint32 v4 = peer.toIPv4Address(&v4ok);
    req.peerIp = v4ok ? QHostAddress(v4).toString() : peer.toString();

    // SSE endpoint
    if (!m_ssePath.isEmpty() && req.method == QStringLiteral("GET") && req.path == m_ssePath) {
        if (m_sseAuthCheck && !m_sseAuthCheck(req)) {
            writeResponse(sock, HttpResponse::error(401, QStringLiteral("Anmeldung erforderlich.")));
            return;
        }
        openSseStream(sock);
        return;
    }

    // Registered API routes
    const QString routeKey = req.method + QLatin1Char(' ') + req.path;
    auto it = m_routes.constFind(routeKey);
    if (it != m_routes.constEnd()) {
        writeResponse(sock, (*it)(req));
        return;
    }

    // HEAD mapped to GET for static files
    if (req.method == QStringLiteral("GET") || req.method == QStringLiteral("HEAD")) {
        if (!req.path.startsWith(QStringLiteral("/api/"))) {
            HttpResponse res = serveStaticFile(req.path);
            if (req.method == QStringLiteral("HEAD")) res.body.clear();
            writeResponse(sock, res);
            return;
        }
    }

    writeResponse(sock, HttpResponse::error(404, QStringLiteral("Endpunkt nicht gefunden: %1 %2").arg(req.method, req.path)));
}

void HttpServer::writeResponse(QTcpSocket* sock, const HttpResponse& res) {
    QByteArray out;
    out.reserve(res.body.size() + 256);
    out += "HTTP/1.1 " + QByteArray::number(res.status) + " " + statusReason(res.status) + "\r\n";
    out += "Content-Type: " + res.contentType.toUtf8() + "\r\n";
    out += "Content-Length: " + QByteArray::number(res.body.size()) + "\r\n";
    out += "X-Content-Type-Options: nosniff\r\n";
    out += "Cache-Control: no-store\r\n";
    for (const auto& h : res.extraHeaders) {
        out += h.first + ": " + h.second + "\r\n";
    }
    out += "Connection: close\r\n\r\n";
    out += res.body;

    sock->write(out);
    sock->disconnectFromHost();
}

void HttpServer::openSseStream(QTcpSocket* sock) {
    m_conns.remove(sock);
    m_sseClients.append(sock);

    QByteArray hdr;
    hdr += "HTTP/1.1 200 OK\r\n";
    hdr += "Content-Type: text/event-stream; charset=utf-8\r\n";
    hdr += "Cache-Control: no-cache\r\n";
    hdr += "Connection: keep-alive\r\n";
    hdr += "X-Accel-Buffering: no\r\n\r\n";
    hdr += ": connected\n\n";
    sock->write(hdr);
    sock->flush();
}

void HttpServer::broadcastEvent(const QString& eventName, const QByteArray& jsonPayload) {
    if (m_sseClients.isEmpty()) return;
    QByteArray frame;
    frame.reserve(eventName.size() + jsonPayload.size() + 32);
    frame += "event: " + eventName.toUtf8() + "\n";
    frame += "data: " + jsonPayload + "\n\n";

    for (int i = m_sseClients.size() - 1; i >= 0; --i) {
        QTcpSocket* s = m_sseClients[i];
        if (!s || s->state() != QAbstractSocket::ConnectedState) {
            m_sseClients.removeAt(i);
            continue;
        }
        s->write(frame);
    }
}

void HttpServer::sendSsePing() {
    if (m_sseClients.isEmpty()) return;
    const QByteArray ping(": ping\n\n");
    for (int i = m_sseClients.size() - 1; i >= 0; --i) {
        QTcpSocket* s = m_sseClients[i];
        if (!s || s->state() != QAbstractSocket::ConnectedState) {
            m_sseClients.removeAt(i);
            continue;
        }
        s->write(ping);
    }
}

HttpResponse HttpServer::serveStaticFile(const QString& requestPath) const {
    QString rel = requestPath;
    if (rel == QStringLiteral("/")) rel = QStringLiteral("/index.html");
    const QString decoded = QUrl::fromPercentEncoding(rel.toUtf8());
    if (!isSafeStaticPath(decoded)) {
        return HttpResponse::error(403, QStringLiteral("Ungültiger Pfad."));
    }

    // 1. Optional filesystem override (--web-dir)
    if (!m_staticFsDir.isEmpty()) {
        const QDir rootDir(m_staticFsDir);
        const QString fullPath = rootDir.cleanPath(rootDir.absoluteFilePath(decoded.mid(1)));
        const QString rootAbs = rootDir.absolutePath();
        if (fullPath.startsWith(rootAbs)) {
            QFile f(fullPath);
            if (f.exists() && f.open(QIODevice::ReadOnly)) {
                return HttpResponse::bytes(200, f.readAll(), QString::fromLatin1(mimeTypeForPath(fullPath)));
            }
        }
    }

    // 2. Embedded Qt resource (:/web/...)
    const QString qrcPath = m_staticQrcPrefix + decoded;
    QFile qf(qrcPath);
    if (qf.exists() && qf.open(QIODevice::ReadOnly)) {
        return HttpResponse::bytes(200, qf.readAll(), QString::fromLatin1(mimeTypeForPath(decoded)));
    }

    return HttpResponse::error(404, QStringLiteral("Datei nicht gefunden: %1").arg(decoded));
}

} // namespace rct
