#pragma once

#include "../features/HealthReportGenerator.h"
#include "../features/LocalArchive.h"
#include "../features/TariffManager.h"
#include "../rct/ConfigBackupManager.h"
#include "../rct/RctProxyServer.h"
#include "../rct/RctTypes.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QVariant>

namespace rct {

class JsonSerializer {
public:
    static QString oidHex(quint32 oid);
    static QJsonValue variantToJson(const QVariant& v);
    static QVariant jsonToOidValue(quint32 oid, const QJsonValue& v, QString* errOut = nullptr);

    static QJsonObject scheduleSlotToJson(const ScheduleSlot& slot);
    static QJsonObject telemetryToJson(const TelemetrySnapshot& s);
    static QJsonArray powerHistoryToJson(const QVector<PowerPoint>& pts);
    static QJsonObject proxyStatsToJson(const ProxyStats& st);
    static QJsonArray archiveDailyToJson(const QVector<ArchiveDailyRecord>& rows);
    static QJsonArray archiveMonthlyToJson(const QVector<ArchiveMonthlyRecord>& rows);
    static QJsonObject economicsToJson(const EconomicsConfig& cfg, const EconomicsSummary& total, const EconomicsSummary& year);
    static QJsonObject tariffConfigToJson(const TariffAutomationConfig& cfg);
    static QJsonArray tariffSlotsToJson(const QVector<TariffPriceSlot>& priceSlots);
    static QJsonArray backupsToJson(const QVector<BackupRecord>& rows);
    static QJsonArray snapshotsToJson(const QVector<ConfigSnapshot>& snaps);
    static QJsonArray snapshotDiffToJson(const QVector<ConfigDiffRow>& rows);
    static QJsonArray eventLogToJson(const QVector<EventLogEntry>& entries);
    static QJsonArray timeseriesToJson(const QVector<TimeseriesPoint>& pts);
    static QJsonArray discoveredToJson(const QVector<DiscoveredInverter>& devices);
    static QJsonArray oidResultsToJson(const QVector<OidReadResult>& results);
    static QJsonArray registryToJson();
};

} // namespace rct
