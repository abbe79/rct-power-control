#pragma once

#include "../features/LocalArchive.h"
#include "../features/TariffManager.h"
#include "../rct/RctClient.h"
#include "../rct/RctProxyServer.h"
#include "../rct/RctTypes.h"
#include "AuthManager.h"
#include "HttpServer.h"
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

namespace rct {

struct ServerConfig {
    QString upstreamHost;
    int upstreamPort = 8899;
    QString httpHost = QStringLiteral("0.0.0.0");
    int httpPort = 8080;
    bool proxyEnabled = true;
    int proxyPort = 8899;
    bool proxyReadOnly = false;
    QStringList proxyWriteAllowIps;
    int liveCacheMs = 2500;
    int slowCacheMs = 30000;
    int pollIntervalMs = 3000;
    QString dataDir;
    QString webDir;
    EconomicsConfig economics;
    TariffAutomationConfig tariff;
};

struct ServerLogLine {
    qint64 tsMs = 0;
    QString level;
    QString message;
};

/**
 * Headless 24/7 RCT Power server orchestrating:
 *  - Optional embedded RctProxyServer (single upstream TCP connection)
 *  - RctController telemetry & write worker
 *  - LocalArchive SQLite database
 *  - TariffManager (aWATTar / Tibber)
 *  - AuthManager (PBKDF2 password + HttpOnly sessions)
 *  - HttpServer (REST API + SSE live stream + embedded M3 web UI)
 */
class ServerApp : public QObject {
    Q_OBJECT
public:
    explicit ServerApp(QObject* parent = nullptr);
    ~ServerApp() override;

    bool start(const ServerConfig& cliOverrides,
               const QString& envAdminPassword,
               bool authDisabled,
               int envRequireAuthRead,
               QString* errOut = nullptr);
    void stop();

    const ServerConfig& config() const { return m_cfg; }
    quint16 httpPort() const { return m_http.serverPort(); }
    quint16 proxyPort() const { return m_proxy.boundPort(); }

private:
    void loadConfigFile();
    bool saveConfigFile(QString* errOut = nullptr) const;
    void applyEnvAndCli(const ServerConfig& cli);
    void startProxyAndController();
    void wireSignals();
    void registerRoutes();

    void appendLog(const QString& level, const QString& message);
    QString sessionToken(const HttpRequest& req) const;
    QPair<QByteArray, QByteArray> makeSessionCookieHeader(const QString& token, int maxAgeSec) const;
    HttpResponse requireRead(const HttpRequest& req) const;
    HttpResponse requireWrite(const HttpRequest& req) const;
    AccessRole currentRole(const HttpRequest& req) const;

    QJsonObject buildStateJson(const HttpRequest& req) const;
    QJsonObject buildAuthStatusJson(const HttpRequest& req) const;
    QJsonObject buildServerConfigJson() const;
    void savePreWriteBackupIfKnown(quint32 oid, const QVariant& newVal, AccessRole role);
    QString formatVariantDisplay(quint32 oid, const QVariant& v) const;
    void maybeRunTariffAutomation();

    ServerConfig m_cfg;
    bool m_overrideNoProxy = false;
    bool m_overrideHttpPort = false;
    bool m_overrideProxyPort = false;
    bool m_overrideUpstream = false;

    AuthManager m_auth;
    HttpServer m_http;
    RctProxyServer m_proxy;
    RctController m_controller;
    LocalArchive m_archive;
    TariffManager m_tariff;
    QTimer m_tariffTimer;
    QTimer m_postWritePollTimer;

    TelemetrySnapshot m_lastSnap;
    ProxyStats m_lastProxyStats;
    QString m_lastError;
    QVector<PowerPoint> m_powerHistory;
    QVector<ServerLogLine> m_logs;
    QVector<EventLogEntry> m_lastEventLog;
    quint32 m_lastTsOid = 0;
    QVector<TimeseriesPoint> m_lastTimeseries;
    QVector<OidReadResult> m_lastOidResults;
    QVector<DiscoveredInverter> m_lastDiscovered;
    QVector<TariffPriceSlot> m_lastTariffSlots;
    QString m_lastTariffError;
    QString m_lastTariffDecision;
    qint64 m_lastTariffActEpoch = 0;
};

} // namespace rct
