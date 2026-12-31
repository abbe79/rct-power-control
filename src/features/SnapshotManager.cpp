#include "SnapshotManager.h"
#include "../rct/RctProtocol.h"
#include "../rct/RctRegistryData.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

namespace rct {

QVector<quint32> SnapshotManager::curatedConfigOids() {
    static const QVector<quint32> kOids = {
        // SOC & Strategy
        0xCE266F0Fu, // power_mng.soc_min
        0x97997C93u, // power_mng.soc_max
        0x8EBF9574u, // power_mng.soc_min_island
        0xF168B748u, // power_mng.soc_strategy
        0xD1DFC969u, // power_mng.soc_target_set
        0x36A9E9A6u, // power_mng.use_grid_power_enable
        0xBD008E29u, // power_mng.battery_power_extern
        // Plant & Grid Feed Limits
        0x4BC0F974u, // p_rec_lim[0] / maxSolarWp
        0xF473BC5Eu, // p_rec_lim[1] / maxGridFeedW
        0xFE1AA500u, // p_rec_lim[2] / power reduction ratio
        // Battery Calibration
        0x93C0C2E2u, // power_mng.bat_calib_reqularity
        0xF393B7B0u, // power_mng.calib_charge_power
        0xB53DA92Du, // power_mng.calib_discharge_power
        0x672552DCu, // power_mng.bat_calib_days_in_advance
        // Display
        0x29BDA75Fu, // display_struct.brightness
        0xF247BB16u, // display_struct.contrast
        0x67BF3003u, // display_struct.display_dir
        // IO Board Multifunctional Relay
        0x5EE03C45u, // io_board.alarm_home_relay_mode
        0xF42D4DD0u, // io_board.alarm_home_value
        0xBCC6F92Fu, // io_board.home_relay_threshold
        0xE52B89FAu, // io_board.home_relay_off_threshold
        0x7689BE6Au, // io_board.home_relay_sw_on_delay
        0x2E0C6220u, // io_board.home_relay_sw_off_delay
        // Schedule slots 0..9
        0x011F41DBu, 0xE24B00BDu, 0x15AB1A61u, 0x6599E3D3u, 0x592B13DFu,
        0x9A33F9B7u, 0x40B07CA4u, 0xF52C0B50u, 0x47A1DACAu, 0x7AF0AD03u,
        // Network & Privacy
        0xB7C85C51u, // wifi.use_ethernet
        0xD5790CE1u, // wifi.use_wifi
        0x392D1BEEu, // wifi.connect_to_server
        0x53886C09u, // wifi.connect_to_service
        0x06E03755u, // wifi.ip
        0x7B1F7FBEu, // wifi.gateway
        0x1D0623D6u, // wifi.dns_address
    };
    return kOids;
}

QString SnapshotManager::snapshotDir() {
    const QString envDir = qEnvironmentVariable("RCT_DATA_DIR").trimmed();
    const QString base = envDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        : envDir;
    return base + QStringLiteral("/snapshots");
}

bool SnapshotManager::saveSnapshot(const ConfigSnapshot& snap, QString* savedPathOut) {
    QString path = snap.filePath;
    if (path.isEmpty()) {
        const QString dir = snapshotDir();
        QDir().mkpath(dir);
        QString safeLabel = snap.label;
        safeLabel.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9_-]+")), QStringLiteral("_"));
        if (safeLabel.isEmpty()) safeLabel = QStringLiteral("snapshot");
        const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        path = QStringLiteral("%1/%2_%3.json").arg(dir, ts, safeLabel);
    } else {
        QDir().mkpath(QFileInfo(path).absolutePath());
    }

    QJsonArray arr;
    for (const auto& e : snap.entries) {
        QJsonObject eo;
        eo[QStringLiteral("oid")] = QStringLiteral("0x%1").arg(e.oid, 8, 16, QLatin1Char('0')).toUpper();
        eo[QStringLiteral("name")] = e.name;
        if (e.value.metaType().id() == QMetaType::QByteArray) {
            eo[QStringLiteral("value")] = QStringLiteral("hex:") + QString::fromLatin1(e.value.toByteArray().toHex());
        } else {
            eo[QStringLiteral("value")] = QJsonValue::fromVariant(e.value);
        }
        eo[QStringLiteral("display")] = e.displayText;
        arr.append(eo);
    }

    QJsonObject root;
    root[QStringLiteral("label")] = snap.label;
    root[QStringLiteral("timestamp")] = snap.timestampIso.isEmpty()
        ? QDateTime::currentDateTime().toString(Qt::ISODate)
        : snap.timestampIso;
    root[QStringLiteral("host")] = snap.host;
    root[QStringLiteral("device_name")] = snap.deviceName;
    root[QStringLiteral("serial_number")] = snap.serialNumber;
    root[QStringLiteral("firmware_version")] = snap.firmwareVersion;
    root[QStringLiteral("entries")] = arr;

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (savedPathOut) *savedPathOut = path;
    return true;
}

std::optional<ConfigSnapshot> SnapshotManager::loadSnapshot(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return std::nullopt;

    const QJsonObject root = doc.object();
    ConfigSnapshot s;
    s.filePath = filePath;
    s.label = root.value(QStringLiteral("label")).toString();
    s.timestampIso = root.value(QStringLiteral("timestamp")).toString();
    s.host = root.value(QStringLiteral("host")).toString();
    s.deviceName = root.value(QStringLiteral("device_name")).toString();
    s.serialNumber = root.value(QStringLiteral("serial_number")).toString();
    s.firmwareVersion = root.value(QStringLiteral("firmware_version")).toString();

    const QJsonArray arr = root.value(QStringLiteral("entries")).toArray();
    s.entries.reserve(arr.size());
    for (const auto& v : arr) {
        if (!v.isObject()) continue;
        const QJsonObject eo = v.toObject();
        ConfigSnapshotEntry e;
        bool ok = false;
        e.oid = eo.value(QStringLiteral("oid")).toString().toUInt(&ok, 16);
        if (!ok) continue;
        e.name = eo.value(QStringLiteral("name")).toString();
        const QJsonValue jv = eo.value(QStringLiteral("value"));
        if (jv.isString() && jv.toString().startsWith(QStringLiteral("hex:"))) {
            e.value = QByteArray::fromHex(jv.toString().mid(4).toLatin1());
        } else {
            e.value = jv.toVariant();
        }
        e.displayText = eo.value(QStringLiteral("display")).toString();
        s.entries.append(e);
    }
    return s;
}

QVector<ConfigSnapshot> SnapshotManager::listSnapshots(const QString& dirOverride) {
    const QString dirPath = dirOverride.isEmpty() ? snapshotDir() : dirOverride;
    QDir dir(dirPath);
    if (!dir.exists()) return {};

    QVector<ConfigSnapshot> out;
    const QStringList files = dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name | QDir::Reversed);
    for (const QString& fn : files) {
        if (auto s = loadSnapshot(dir.filePath(fn))) {
            out.append(*s);
        }
    }
    return out;
}

QVector<ConfigDiffRow> SnapshotManager::diffSnapshots(const ConfigSnapshot& a, const ConfigSnapshot& b, bool onlyChanged) {
    QHash<quint32, ConfigSnapshotEntry> mapA;
    QHash<quint32, ConfigSnapshotEntry> mapB;
    QVector<quint32> order;

    for (const auto& e : a.entries) {
        mapA.insert(e.oid, e);
        if (!order.contains(e.oid)) order.append(e.oid);
    }
    for (const auto& e : b.entries) {
        mapB.insert(e.oid, e);
        if (!order.contains(e.oid)) order.append(e.oid);
    }

    QVector<ConfigDiffRow> rows;
    rows.reserve(order.size());
    for (quint32 oid : order) {
        const bool hasA = mapA.contains(oid);
        const bool hasB = mapB.contains(oid);
        const ConfigSnapshotEntry ea = mapA.value(oid);
        const ConfigSnapshotEntry eb = mapB.value(oid);

        ConfigDiffRow r;
        r.oid = oid;
        r.name = hasA ? ea.name : eb.name;
        r.valueA = ea.value;
        r.displayA = hasA ? ea.displayText : QStringLiteral("(nicht enthalten)");
        r.valueB = eb.value;
        r.displayB = hasB ? eb.displayText : QStringLiteral("(nicht enthalten)");
        r.changed = (hasA != hasB) || (ea.displayText != eb.displayText);

        if (onlyChanged && !r.changed) continue;
        rows.append(r);
    }
    return rows;
}

ConfigSnapshot SnapshotManager::fromTelemetrySnapshot(const TelemetrySnapshot& s, const QString& label) {
    ConfigSnapshot snap;
    snap.label = label;
    snap.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
    snap.deviceName = s.deviceName;
    snap.serialNumber = s.serialNumber;
    snap.firmwareVersion = s.firmwareVersion;

    auto add = [&](quint32 oid, const QVariant& val) {
        const RctOidInfo* info = findOidById(oid);
        ConfigSnapshotEntry e;
        e.oid = oid;
        e.name = info ? info->name : QStringLiteral("0x%1").arg(oid, 8, 16, QLatin1Char('0'));
        e.value = val;
        e.displayText = info ? RctProtocol::formatValue(*info, val) : val.toString();
        snap.entries.append(e);
    };

    add(0xCE266F0Fu, s.batterySocMinPct / 100.0);
    add(0x97997C93u, s.batterySocMaxPct / 100.0);
    add(0x8EBF9574u, s.batterySocMinIslandPct / 100.0);
    add(0xF168B748u, s.socStrategyCode);
    add(0xD1DFC969u, s.socTargetSetPct / 100.0);
    add(0x36A9E9A6u, s.useGridPowerEnable);
    add(0xBD008E29u, s.batteryPowerExternW);
    add(0x4BC0F974u, s.maxSolarWp);
    add(0xF473BC5Eu, s.maxGridFeedW);
    add(0xFE1AA500u, s.powerReductionRatio);
    add(0x93C0C2E2u, s.batteryCalibIntervalDays);
    add(0xF393B7B0u, s.batteryCalibChargeW);
    add(0xB53DA92Du, s.batteryCalibDischargeW);
    add(0x672552DCu, s.batteryCalibDaysInAdvance);
    add(0x29BDA75Fu, s.displayBrightness);
    add(0xF247BB16u, s.displayContrast);
    add(0x67BF3003u, s.displayRotated);
    add(0x5EE03C45u, s.relay.mode);
    add(0xF42D4DD0u, s.relay.evalValue);
    add(0xBCC6F92Fu, s.relay.onThresholdW);
    add(0xE52B89FAu, s.relay.offThresholdW);
    add(0x7689BE6Au, s.relay.onDelayS);
    add(0x2E0C6220u, s.relay.offDelayS);

    static const quint32 kSched[10] = {
        0x011F41DBu, 0xE24B00BDu, 0x15AB1A61u, 0x6599E3D3u, 0x592B13DFu,
        0x9A33F9B7u, 0x40B07CA4u, 0xF52C0B50u, 0x47A1DACAu, 0x7AF0AD03u
    };
    for (int i = 0; i < 10 && i < s.scheduleSlots.size(); ++i) {
        add(kSched[i], RctProtocol::encodeScheduleSlot(s.scheduleSlots[i]));
    }
    add(0xB7C85C51u, s.netPrivacy.useEthernet);
    add(0xD5790CE1u, s.netPrivacy.useWifi);
    add(0x392D1BEEu, s.netPrivacy.connectToServer);
    add(0x53886C09u, s.netPrivacy.connectToService);
    add(0x06E03755u, s.netPrivacy.ip);
    add(0x7B1F7FBEu, s.netPrivacy.gateway);
    add(0x1D0623D6u, s.netPrivacy.dns);
    return snap;
}

} // namespace rct
