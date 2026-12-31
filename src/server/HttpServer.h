#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <functional>

namespace rct {

struct HttpRequest {
    QString method;
    QString path;
    QHash<QString, QString> query;
    QHash<QString, QString> headers; // lowercased keys
    QHash<QString, QString> cookies;
    QByteArray body;
    QString peerIp;

    QString header(const QString& key) const { return headers.value(key.toLower()); }
    QString cookie(const QString& name) const { return cookies.value(name); }
    QJsonObject jsonBody(bool* ok = nullptr) const;
};

struct HttpResponse {
    int status = 200;
    QString contentType = QStringLiteral("application/json; charset=utf-8");
    QByteArray body;
    QList<QPair<QByteArray, QByteArray>> extraHeaders;

    static HttpResponse json(int status, const QJsonDocument& doc);
    static HttpResponse jsonObj(int status, const QJsonObject& obj);
    static HttpResponse error(int status, const QString& message);
    static HttpResponse text(int status, const QString& body, const QString& contentType = QStringLiteral("text/plain; charset=utf-8"));
    static HttpResponse bytes(int status, const QByteArray& data, const QString& contentType);
};

/**
 * Lightweight embedded HTTP/1.1 + Server-Sent Events (SSE) server using only QtCore & QtNetwork.
 */
class HttpServer : public QObject {
    Q_OBJECT
public:
    using Handler = std::function<HttpResponse(const HttpRequest&)>;
    using SseAuthCheck = std::function<bool(const HttpRequest&)>;

    static constexpr int kMaxRequestBytes = 2 * 1024 * 1024; // 2 MB

    explicit HttpServer(QObject* parent = nullptr);
    ~HttpServer() override;

    void route(const QString& method, const QString& path, Handler handler);
    void setSseEndpoint(const QString& path, SseAuthCheck authCheck);
    void setStaticRoot(const QString& fsDir, const QString& qrcPrefix = QStringLiteral(":/web"));

    bool listen(const QString& host, quint16 port, QString* errOut = nullptr);
    void close();
    bool isListening() const { return m_server.isListening(); }
    quint16 serverPort() const { return m_server.serverPort(); }

    void broadcastEvent(const QString& eventName, const QByteArray& jsonPayload);
    int sseClientCount() const { return m_sseClients.size(); }

    static QByteArray mimeTypeForPath(const QString& path);
    static bool isSafeStaticPath(const QString& path);
    static QHash<QString, QString> parseCookies(const QString& cookieHeader);

private:
    struct ConnState {
        QByteArray buffer;
        bool headersParsed = false;
        int headerEnd = -1;
        int contentLength = 0;
        bool handled = false;
    };

    void onNewConnection();
    void onClientData(QTcpSocket* sock);
    void onClientDisconnected(QTcpSocket* sock);
    void handleRawRequest(QTcpSocket* sock, const QByteArray& headerBlock, const QByteArray& body);
    void writeResponse(QTcpSocket* sock, const HttpResponse& res);
    void openSseStream(QTcpSocket* sock);
    HttpResponse serveStaticFile(const QString& requestPath) const;
    void sendSsePing();

    static QByteArray statusReason(int status);

    QTcpServer m_server;
    QHash<QString, Handler> m_routes; // key: "METHOD /path"
    QString m_ssePath;
    SseAuthCheck m_sseAuthCheck;
    QString m_staticFsDir;
    QString m_staticQrcPrefix = QStringLiteral(":/web");

    QHash<QTcpSocket*, ConnState> m_conns;
    QList<QTcpSocket*> m_sseClients;
    QTimer m_pingTimer;
};

} // namespace rct
