#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QMap>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QtGlobal>

namespace rct {

enum class AccessRole : int {
    User = 0,
    Installer = 1,
    Heiphoss = 2,
};

inline QString accessRoleName(AccessRole role) {
    switch (role) {
    case AccessRole::User: return QStringLiteral("Benutzer");
    case AccessRole::Installer: return QStringLiteral("Installateur");
    case AccessRole::Heiphoss: return QStringLiteral("Heiphoss (Experte)");
    }
    return QStringLiteral("Benutzer");
}

enum class RctDataType : int {
    Unknown = 0,
    Bool,
    UInt8,
    Int8,
    UInt16,
    Int16,
    UInt32,
    Int32,
    Enum,
    Float,
    String,
    Timeseries,
    EventTable,
    BatteryModuleStatus,
    BatteryModuleStatistics,
    BatteryModuleResistance,
};

inline QString dataTypeName(RctDataType dt) {
    switch (dt) {
    case RctDataType::Bool: return QStringLiteral("BOOL");
    case RctDataType::UInt8: return QStringLiteral("UINT8");
    case RctDataType::Int8: return QStringLiteral("INT8");
    case RctDataType::UInt16: return QStringLiteral("UINT16");
    case RctDataType::Int16: return QStringLiteral("INT16");
    case RctDataType::UInt32: return QStringLiteral("UINT32");
    case RctDataType::Int32: return QStringLiteral("INT32");
    case RctDataType::Enum: return QStringLiteral("ENUM");
    case RctDataType::Float: return QStringLiteral("FLOAT");
    case RctDataType::String: return QStringLiteral("STRING");
    case RctDataType::Timeseries: return QStringLiteral("TIMESERIES");
    case RctDataType::EventTable: return QStringLiteral("EVENT_TABLE");
    case RctDataType::BatteryModuleStatus: return QStringLiteral("CELL_STATUS");
    case RctDataType::BatteryModuleStatistics: return QStringLiteral("CELL_STATS");
    case RctDataType::BatteryModuleResistance: return QStringLiteral("CELL_RESIST");
    default: return QStringLiteral("UNKNOWN");
    }
}

struct RctOidInfo {
    quint32 id = 0;
    QString name;
    QString group;
    RctDataType requestType = RctDataType::Unknown;
    RctDataType responseType = RctDataType::Unknown;
    QString unit;
    QString description;
    QMap<int, QString> enumMap;
};

struct CellLiveSample {
    int cellIndex = 0;
    int voltageMv = 0;
    int tempC = 0;
    int status = 0;
    double resistanceMOhm = 0.0;
};

struct BatteryModuleInfo {
    int index = 0;
    QString serialNumber;
    int cycles = 0;
    int swVersion = 0;
    float histUMin = 0.0f;
    int histUMinCell = 0;
    float histUMax = 0.0f;
    int histUMaxCell = 0;
    float histTMin = 0.0f;
    float histTMax = 0.0f;
    QVector<CellLiveSample> liveCells;
};

struct PowerPoint {
    qint64 timestampMs = 0;
    float pvWatts = 0.0f;
    float loadWatts = 0.0f;
    float batteryWatts = 0.0f; // negative = charging, positive = discharging
    float gridWatts = 0.0f;    // positive = import, negative = export
};

struct TimeseriesPoint {
    qint64 epochSec = 0;
    float value = 0.0f;
};

struct EventLogEntry {
    static constexpr quint32 kParameterChanged = 115;

    quint32 entryType = 0; // fault number, see faultDescriptions()
    qint64 timestampSec = 0;
    quint32 elem2 = 0; // parameter change: OID, fault: 0 for the start entry or the end time
    quint32 elem3 = 0;
    quint32 elem4 = 0;

    bool operator==(const EventLogEntry&) const = default;
};

struct FaultItem {
    int bit = 0;
    QString description;
};

struct RelayConfig {
    int mode = 0;             // io_board.alarm_home_relay_mode (0=Off, 1=Alarm, 2=Load)
    int evalValue = 0;        // io_board.alarm_home_value (0=Pgrid, 1=Pgrid+Pbat charge)
    float onThresholdW = 0.0f;
    float offThresholdW = 0.0f;
    float onDelayS = 0.0f;
    float offDelayS = 0.0f;
};

struct NetworkPrivacyInfo {
    bool useEthernet = false;
    bool useWifi = false;
    QString ssid;
    QString ip;
    QString mask;
    QString gateway;
    QString dns;
    int connectToServer = 0;
    int connectToService = 0;
    QString serverIp;
    QString serviceIp;
    int servicePort = 0;
    int wifiState = 0;
    int netDevices = 0;
    int netSlaves = 0;
};

struct BatchWriteItem {
    quint32 oid = 0;
    QVariant value;
    QString currentDisplay;
};

struct TariffPriceSlot {
    qint64 startEpochSec = 0;
    qint64 endEpochSec = 0;
    double grossCtKwh = 0.0;
    double marketEurMwh = 0.0;
};

struct EconomicsConfig {
    double gridPriceCtKwh = 32.0;
    double feedInCtKwh = 8.2;
    double systemCostEur = 0.0;
    QString commissionDateIso;
};

struct ConfigSnapshotEntry {
    quint32 oid = 0;
    QString name;
    QVariant value;
    QString displayText;
};

struct ConfigSnapshot {
    QString filePath;
    QString label;
    QString timestampIso;
    QString host;
    QString deviceName;
    QString serialNumber;
    QString firmwareVersion;
    QVector<ConfigSnapshotEntry> entries;
};

struct ConfigDiffRow {
    quint32 oid = 0;
    QString name;
    QVariant valueA;
    QString displayA;
    QVariant valueB;
    QString displayB;
    bool changed = false;
};

enum class ScheduleMode : quint8 {
    Charge = 0,     // Laden (paramValue = W)
    Discharge = 1,  // Entladen (paramValue = W)
    SocTarget = 2,  // SOC Ziel (paramValue = 0.0..1.0)
    Internal = 3,   // Intern (paramValue = 0.0)
};

struct ScheduleSlot {
    int index = 0;                            // 0..9
    bool valid = false;                       // Bit 12 (0x1000): slot exists/valid
    bool enabled = false;                     // Bit 0  (0x0001): active switch
    ScheduleMode mode = ScheduleMode::Charge; // Bits 1..3
    bool useWeekdays = true;                  // Bit 4  (0x0010): "Wochentage auswählen"
    quint8 weekdayMask = 0x7F;                // Bit 0=Mo .. Bit 6=So (wire Bits 5..11)
    quint32 timeOfDaySec = 0;                 // Bytes 4..7 (0..86399, seconds since midnight)
    float paramValue = 0.0f;                  // Bytes 8..11 (W or 0.0..1.0 or 0.0)
    QByteArray rawBytes;                      // 24 raw bytes
};

struct TelemetrySnapshot {
    bool valid = false;
    qint64 updatedAtMs = 0;

    // Device
    QString deviceName;
    QString serialNumber;
    QString firmwareVersion;
    QString factoryFirmware;
    qint64 lastUpdateEpoch = 0;
    qint64 deviceClockEpoch = 0;

    // State & Faults
    int inverterStateCode = 0;
    QString inverterStateLabel;
    int socStrategyCode = 4;
    QString socStrategyLabel;
    bool useGridPowerEnable = false;
    bool isGrid = true;
    float batteryPowerExternW = 0.0f;
    float socTargetSetPct = 0.0f;
    int batteryCalibDaysInAdvance = 0;
    RelayConfig relay;
    NetworkPrivacyInfo netPrivacy;
    QVector<ScheduleSlot> scheduleSlots;
    QVector<FaultItem> activeFaults;

    // PV DC
    bool pvAEnabled = true;
    float pvAVoltage = 0.0f;
    float pvAPower = 0.0f;
    bool pvBEnabled = true;
    float pvBVoltage = 0.0f;
    float pvBPower = 0.0f;
    float maxSolarWp = 0.0f;
    float maxGridFeedW = 0.0f;
    float powerReductionRatio = 1.0f;

    // Live AC / Load / Grid / Battery
    float acPowerSum = 0.0f;
    float acPowerL1 = 0.0f;
    float acPowerL2 = 0.0f;
    float acPowerL3 = 0.0f;
    float loadPowerSum = 0.0f;
    float loadPowerL1 = 0.0f;
    float loadPowerL2 = 0.0f;
    float loadPowerL3 = 0.0f;
    float gridPowerSum = 0.0f;
    float gridPowerL1 = 0.0f;
    float gridPowerL2 = 0.0f;
    float gridPowerL3 = 0.0f;
    float batteryPower = 0.0f; // <0 charging, >0 discharging
    float externalS0Power = 0.0f;

    // Grid & Thermal & Safety
    float gridFreqHz = 50.0f;
    float gridFreqL1 = 50.0f;
    float gridFreqL2 = 50.0f;
    float gridFreqL3 = 50.0f;
    float gridVoltageL1 = 230.0f;
    float gridVoltageL2 = 230.0f;
    float gridVoltageL3 = 230.0f;
    float tempCoreC = 0.0f;
    float tempSink1C = 0.0f;
    float tempSink2C = 0.0f;
    float sinkDeratingC = 77.0f;
    float batDeratingC = 73.0f;
    float isoRisoMOhm = 0.0f;
    float isoRminMOhm = 0.4f;
    float isoRpMOhm = 0.0f;
    float isoRnMOhm = 0.0f;

    // Battery & BMS
    float batterySocPct = 0.0f;
    float batterySohPct = 100.0f;
    int batteryCycles = 0;
    int batteryStatusCode = 0;
    QString batteryStatusLabel;
    float batteryVoltage = 0.0f;
    float batteryCurrent = 0.0f;
    float batteryTempC = 0.0f;
    float batteryEfficiencyPct = 0.0f;
    float batteryAhCapacity = 0.0f;
    float batteryStoredKwh = 0.0f;
    float batteryUsedKwh = 0.0f;
    float batteryMaxChargeV = 0.0f;
    float batteryMinDischargeV = 0.0f;
    float batterySocMinPct = 0.0f;
    float batterySocMaxPct = 97.0f;
    float batterySocMinIslandPct = 7.0f;
    float batterySocTargetPct = 97.0f;
    qint64 batteryNextCalibEpoch = 0;
    int batteryCalibIntervalDays = 90;
    float batteryCalibChargeW = 0.0f;
    float batteryCalibDischargeW = 0.0f;
    QString bmsSerial;
    int bmsSwVersion = 0;
    QVector<BatteryModuleInfo> modules;

    // Flash & Display
    quint32 flashWriteCycles = 0;
    quint32 flashEraseCycles = 0;
    int displayBrightness = 128;
    int displayContrast = 128;
    bool displayRotated = false;

    // Energy Counters (kWh)
    float ePvDayA = 0.0f, ePvDayB = 0.0f;
    float ePvMonth = 0.0f, ePvYear = 0.0f, ePvTotal = 0.0f;
    float eAcDay = 0.0f, eAcMonth = 0.0f, eAcYear = 0.0f, eAcTotal = 0.0f;
    float eLoadDay = 0.0f, eLoadMonth = 0.0f, eLoadYear = 0.0f, eLoadTotal = 0.0f;
    float eGridLoadDay = 0.0f, eGridLoadMonth = 0.0f, eGridLoadYear = 0.0f, eGridLoadTotal = 0.0f;
    float eGridFeedDay = 0.0f, eGridFeedMonth = 0.0f, eGridFeedYear = 0.0f, eGridFeedTotal = 0.0f;

    float pvTotalPower() const { return qMax(0.0f, pvAPower) + qMax(0.0f, pvBPower); }
    float pvDayTotalKwh() const { return ePvDayA + ePvDayB; }
    float autarkyTotalPct() const {
        return eLoadTotal > 0.1f ? qBound(0.0f, (eLoadTotal - eGridLoadTotal) / eLoadTotal * 100.0f, 100.0f) : 0.0f;
    }
    float autarkyDayPct() const {
        return eLoadDay > 0.1f ? qBound(0.0f, (eLoadDay - eGridLoadDay) / eLoadDay * 100.0f, 100.0f) : 0.0f;
    }
    int maxCellSpreadMv() const {
        int maxSpread = 0;
        for (const auto& m : modules) {
            if (m.liveCells.isEmpty()) continue;
            int minV = m.liveCells[0].voltageMv;
            int maxV = m.liveCells[0].voltageMv;
            for (const auto& c : m.liveCells) {
                if (c.voltageMv > 0 && c.voltageMv < minV) minV = c.voltageMv;
                if (c.voltageMv > maxV) maxV = c.voltageMv;
            }
            if (maxV - minV > maxSpread) maxSpread = maxV - minV;
        }
        return maxSpread;
    }
    int daysUntilCalibration() const {
        if (batteryNextCalibEpoch <= 0) return -1;
        const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
        return static_cast<int>((batteryNextCalibEpoch - nowSec) / 86400);
    }
};

struct OidReadResult {
    quint32 id = 0;
    QString name;
    bool ok = false;
    QVariant value;
    QString displayText;
    QString error;
};

struct DiscoveredInverter {
    QString ip;
    int port = 8899;
    QString serialNumber;
    QString deviceName;
};

} // namespace rct

Q_DECLARE_METATYPE(rct::TelemetrySnapshot)
Q_DECLARE_METATYPE(rct::OidReadResult)
Q_DECLARE_METATYPE(QVector<rct::OidReadResult>)
Q_DECLARE_METATYPE(QVector<rct::TimeseriesPoint>)
Q_DECLARE_METATYPE(QVector<rct::EventLogEntry>)
Q_DECLARE_METATYPE(QVector<rct::DiscoveredInverter>)
Q_DECLARE_METATYPE(rct::BatchWriteItem)
Q_DECLARE_METATYPE(QVector<rct::BatchWriteItem>)
Q_DECLARE_METATYPE(rct::ConfigSnapshot)
