#include "JsonSerializer.h"
#include "../rct/RctProtocol.h"
#include "../rct/RctRegistryData.h"

#include <QMetaType>
#include <cmath>

namespace rct {

namespace {
double finiteOrZero(double v) {
    return std::isfinite(v) ? v : 0.0;
}
} // namespace

QString JsonSerializer::oidHex(quint32 oid) {
    return QStringLiteral("0x%1").arg(oid, 8, 16, QLatin1Char('0')).toUpper();
}

QJsonValue JsonSerializer::variantToJson(const QVariant& v) {
    if (!v.isValid() || v.isNull()) return QJsonValue::Null;
    if (v.metaType().id() == QMetaType::QByteArray) {
        return QStringLiteral("hex:") + QString::fromLatin1(v.toByteArray().toHex());
    }
    if (v.metaType().id() == QMetaType::Float || v.metaType().id() == QMetaType::Double) {
        return finiteOrZero(v.toDouble());
    }
    return QJsonValue::fromVariant(v);
}

QVariant JsonSerializer::jsonToOidValue(quint32 oid, const QJsonValue& v, QString* errOut) {
    const auto info = findOidById(oid);
    const RctDataType dt = info ? info->requestType : RctDataType::Unknown;

    if (v.isString()) {
        const QString s = v.toString();
        if (s.startsWith(QStringLiteral("hex:"), Qt::CaseInsensitive)) {
            return QByteArray::fromHex(s.mid(4).toLatin1());
        }
        if (dt == RctDataType::Bool) {
            const QString low = s.trimmed().toLower();
            return (low == QStringLiteral("true") || low == QStringLiteral("1") || low == QStringLiteral("yes") || low == QStringLiteral("on"));
        }
        if (dt == RctDataType::Float) {
            bool ok = false;
            const float f = s.trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toFloat(&ok);
            if (!ok) {
                if (errOut) *errOut = QStringLiteral("Ungültige Fließkommazahl: %1").arg(s);
                return {};
            }
            return f;
        }
        if (dt == RctDataType::UInt8 || dt == RctDataType::UInt16 || dt == RctDataType::UInt32 ||
            dt == RctDataType::Int8 || dt == RctDataType::Int16 || dt == RctDataType::Int32 || dt == RctDataType::Enum) {
            bool ok = false;
            const qint64 n = s.trimmed().toLongLong(&ok);
            if (!ok) {
                if (errOut) *errOut = QStringLiteral("Ungültige Ganzzahl: %1").arg(s);
                return {};
            }
            return n;
        }
        return s;
    }

    if (v.isBool()) {
        if (dt == RctDataType::Bool || dt == RctDataType::Unknown) return v.toBool();
        return v.toBool() ? 1 : 0;
    }
    if (v.isDouble()) {
        if (dt == RctDataType::Float) return static_cast<float>(v.toDouble());
        if (dt == RctDataType::Bool) return v.toDouble() != 0.0;
        if (dt == RctDataType::UInt8 || dt == RctDataType::UInt16 || dt == RctDataType::UInt32 ||
            dt == RctDataType::Int8 || dt == RctDataType::Int16 || dt == RctDataType::Int32 || dt == RctDataType::Enum) {
            return static_cast<qint64>(std::llround(v.toDouble()));
        }
        return v.toDouble();
    }
    if (errOut) *errOut = QStringLiteral("Nicht unterstützter JSON-Werttyp.");
    return {};
}

QJsonObject JsonSerializer::scheduleSlotToJson(const ScheduleSlot& slot) {
    QJsonObject o;
    o[QStringLiteral("index")] = slot.index;
    o[QStringLiteral("oid")] = oidHex(RctProtocol::scheduleOidForSlot(slot.index));
    o[QStringLiteral("valid")] = slot.valid;
    o[QStringLiteral("enabled")] = slot.enabled;
    o[QStringLiteral("mode")] = static_cast<int>(slot.mode);
    o[QStringLiteral("modeLabel")] = RctProtocol::scheduleModeLabel(slot.mode);
    o[QStringLiteral("useWeekdays")] = slot.useWeekdays;
    o[QStringLiteral("weekdayMask")] = slot.weekdayMask;
    o[QStringLiteral("timeOfDaySec")] = static_cast<qint64>(slot.timeOfDaySec);
    o[QStringLiteral("paramValue")] = finiteOrZero(slot.paramValue);
    o[QStringLiteral("summary")] = RctProtocol::formatScheduleSlot(slot);
    return o;
}

QJsonObject JsonSerializer::telemetryToJson(const TelemetrySnapshot& s) {
    QJsonObject o;
    o[QStringLiteral("valid")] = s.valid;
    o[QStringLiteral("updatedAtMs")] = s.updatedAtMs;

    // Device
    o[QStringLiteral("deviceName")] = s.deviceName;
    o[QStringLiteral("serialNumber")] = s.serialNumber;
    o[QStringLiteral("firmwareVersion")] = s.firmwareVersion;
    o[QStringLiteral("factoryFirmware")] = s.factoryFirmware;
    o[QStringLiteral("lastUpdateEpoch")] = s.lastUpdateEpoch;
    o[QStringLiteral("deviceClockEpoch")] = s.deviceClockEpoch;

    // State
    o[QStringLiteral("inverterStateCode")] = s.inverterStateCode;
    o[QStringLiteral("inverterStateLabel")] = s.inverterStateLabel;
    o[QStringLiteral("socStrategyCode")] = s.socStrategyCode;
    o[QStringLiteral("socStrategyLabel")] = s.socStrategyLabel;
    o[QStringLiteral("useGridPowerEnable")] = s.useGridPowerEnable;
    o[QStringLiteral("isGrid")] = s.isGrid;
    o[QStringLiteral("batteryPowerExternW")] = finiteOrZero(s.batteryPowerExternW);
    o[QStringLiteral("socTargetSetPct")] = finiteOrZero(s.socTargetSetPct);
    o[QStringLiteral("batteryCalibDaysInAdvance")] = s.batteryCalibDaysInAdvance;

    // Relay
    QJsonObject relay;
    relay[QStringLiteral("mode")] = s.relay.mode;
    relay[QStringLiteral("evalValue")] = s.relay.evalValue;
    relay[QStringLiteral("onThresholdW")] = finiteOrZero(s.relay.onThresholdW);
    relay[QStringLiteral("offThresholdW")] = finiteOrZero(s.relay.offThresholdW);
    relay[QStringLiteral("onDelayS")] = finiteOrZero(s.relay.onDelayS);
    relay[QStringLiteral("offDelayS")] = finiteOrZero(s.relay.offDelayS);
    o[QStringLiteral("relay")] = relay;

    // Network & privacy
    QJsonObject np;
    np[QStringLiteral("useEthernet")] = s.netPrivacy.useEthernet;
    np[QStringLiteral("useWifi")] = s.netPrivacy.useWifi;
    np[QStringLiteral("ssid")] = s.netPrivacy.ssid;
    np[QStringLiteral("ip")] = s.netPrivacy.ip;
    np[QStringLiteral("mask")] = s.netPrivacy.mask;
    np[QStringLiteral("gateway")] = s.netPrivacy.gateway;
    np[QStringLiteral("dns")] = s.netPrivacy.dns;
    np[QStringLiteral("connectToServer")] = s.netPrivacy.connectToServer;
    np[QStringLiteral("connectToService")] = s.netPrivacy.connectToService;
    np[QStringLiteral("serverIp")] = s.netPrivacy.serverIp;
    np[QStringLiteral("serviceIp")] = s.netPrivacy.serviceIp;
    np[QStringLiteral("servicePort")] = s.netPrivacy.servicePort;
    np[QStringLiteral("wifiState")] = s.netPrivacy.wifiState;
    np[QStringLiteral("netDevices")] = s.netPrivacy.netDevices;
    np[QStringLiteral("netSlaves")] = s.netPrivacy.netSlaves;
    o[QStringLiteral("netPrivacy")] = np;

    // Schedules & Faults
    QJsonArray schedArr;
    for (const auto& slot : s.scheduleSlots) {
        schedArr.append(scheduleSlotToJson(slot));
    }
    o[QStringLiteral("scheduleSlots")] = schedArr;

    QJsonArray faultArr;
    for (const auto& f : s.activeFaults) {
        QJsonObject fo;
        fo[QStringLiteral("bit")] = f.bit;
        fo[QStringLiteral("description")] = f.description;
        faultArr.append(fo);
    }
    o[QStringLiteral("activeFaults")] = faultArr;

    // PV DC
    o[QStringLiteral("pvAEnabled")] = s.pvAEnabled;
    o[QStringLiteral("pvAVoltage")] = finiteOrZero(s.pvAVoltage);
    o[QStringLiteral("pvAPower")] = finiteOrZero(s.pvAPower);
    o[QStringLiteral("pvBEnabled")] = s.pvBEnabled;
    o[QStringLiteral("pvBVoltage")] = finiteOrZero(s.pvBVoltage);
    o[QStringLiteral("pvBPower")] = finiteOrZero(s.pvBPower);
    o[QStringLiteral("pvTotalPower")] = finiteOrZero(s.pvTotalPower());
    o[QStringLiteral("maxSolarWp")] = finiteOrZero(s.maxSolarWp);
    o[QStringLiteral("maxGridFeedW")] = finiteOrZero(s.maxGridFeedW);
    o[QStringLiteral("powerReductionRatio")] = finiteOrZero(s.powerReductionRatio);

    // AC / Load / Grid / Battery
    o[QStringLiteral("acPowerSum")] = finiteOrZero(s.acPowerSum);
    o[QStringLiteral("acPowerL1")] = finiteOrZero(s.acPowerL1);
    o[QStringLiteral("acPowerL2")] = finiteOrZero(s.acPowerL2);
    o[QStringLiteral("acPowerL3")] = finiteOrZero(s.acPowerL3);
    o[QStringLiteral("loadPowerSum")] = finiteOrZero(s.loadPowerSum);
    o[QStringLiteral("loadPowerL1")] = finiteOrZero(s.loadPowerL1);
    o[QStringLiteral("loadPowerL2")] = finiteOrZero(s.loadPowerL2);
    o[QStringLiteral("loadPowerL3")] = finiteOrZero(s.loadPowerL3);
    o[QStringLiteral("gridPowerSum")] = finiteOrZero(s.gridPowerSum);
    o[QStringLiteral("gridPowerL1")] = finiteOrZero(s.gridPowerL1);
    o[QStringLiteral("gridPowerL2")] = finiteOrZero(s.gridPowerL2);
    o[QStringLiteral("gridPowerL3")] = finiteOrZero(s.gridPowerL3);
    o[QStringLiteral("batteryPower")] = finiteOrZero(s.batteryPower);
    o[QStringLiteral("externalS0Power")] = finiteOrZero(s.externalS0Power);

    // Grid / Thermal / Safety
    o[QStringLiteral("gridFreqHz")] = finiteOrZero(s.gridFreqHz);
    o[QStringLiteral("gridFreqL1")] = finiteOrZero(s.gridFreqL1);
    o[QStringLiteral("gridFreqL2")] = finiteOrZero(s.gridFreqL2);
    o[QStringLiteral("gridFreqL3")] = finiteOrZero(s.gridFreqL3);
    o[QStringLiteral("gridVoltageL1")] = finiteOrZero(s.gridVoltageL1);
    o[QStringLiteral("gridVoltageL2")] = finiteOrZero(s.gridVoltageL2);
    o[QStringLiteral("gridVoltageL3")] = finiteOrZero(s.gridVoltageL3);
    o[QStringLiteral("tempCoreC")] = finiteOrZero(s.tempCoreC);
    o[QStringLiteral("tempSink1C")] = finiteOrZero(s.tempSink1C);
    o[QStringLiteral("tempSink2C")] = finiteOrZero(s.tempSink2C);
    o[QStringLiteral("sinkDeratingC")] = finiteOrZero(s.sinkDeratingC);
    o[QStringLiteral("batDeratingC")] = finiteOrZero(s.batDeratingC);
    o[QStringLiteral("isoRisoMOhm")] = finiteOrZero(s.isoRisoMOhm);
    o[QStringLiteral("isoRminMOhm")] = finiteOrZero(s.isoRminMOhm);
    o[QStringLiteral("isoRpMOhm")] = finiteOrZero(s.isoRpMOhm);
    o[QStringLiteral("isoRnMOhm")] = finiteOrZero(s.isoRnMOhm);

    // Battery & BMS
    o[QStringLiteral("batterySocPct")] = finiteOrZero(s.batterySocPct);
    o[QStringLiteral("batterySohPct")] = finiteOrZero(s.batterySohPct);
    o[QStringLiteral("batteryCycles")] = s.batteryCycles;
    o[QStringLiteral("batteryStatusCode")] = s.batteryStatusCode;
    o[QStringLiteral("batteryStatusLabel")] = s.batteryStatusLabel;
    o[QStringLiteral("batteryVoltage")] = finiteOrZero(s.batteryVoltage);
    o[QStringLiteral("batteryCurrent")] = finiteOrZero(s.batteryCurrent);
    o[QStringLiteral("batteryTempC")] = finiteOrZero(s.batteryTempC);
    o[QStringLiteral("batteryEfficiencyPct")] = finiteOrZero(s.batteryEfficiencyPct);
    o[QStringLiteral("batteryAhCapacity")] = finiteOrZero(s.batteryAhCapacity);
    o[QStringLiteral("batteryStoredKwh")] = finiteOrZero(s.batteryStoredKwh);
    o[QStringLiteral("batteryUsedKwh")] = finiteOrZero(s.batteryUsedKwh);
    o[QStringLiteral("batteryMaxChargeV")] = finiteOrZero(s.batteryMaxChargeV);
    o[QStringLiteral("batteryMinDischargeV")] = finiteOrZero(s.batteryMinDischargeV);
    o[QStringLiteral("batterySocMinPct")] = finiteOrZero(s.batterySocMinPct);
    o[QStringLiteral("batterySocMaxPct")] = finiteOrZero(s.batterySocMaxPct);
    o[QStringLiteral("batterySocMinIslandPct")] = finiteOrZero(s.batterySocMinIslandPct);
    o[QStringLiteral("batterySocTargetPct")] = finiteOrZero(s.batterySocTargetPct);
    o[QStringLiteral("batteryNextCalibEpoch")] = s.batteryNextCalibEpoch;
    o[QStringLiteral("daysUntilCalibration")] = s.daysUntilCalibration();
    o[QStringLiteral("batteryCalibIntervalDays")] = s.batteryCalibIntervalDays;
    o[QStringLiteral("batteryCalibChargeW")] = finiteOrZero(s.batteryCalibChargeW);
    o[QStringLiteral("batteryCalibDischargeW")] = finiteOrZero(s.batteryCalibDischargeW);
    o[QStringLiteral("bmsSerial")] = s.bmsSerial;
    o[QStringLiteral("bmsSwVersion")] = s.bmsSwVersion;
    o[QStringLiteral("maxCellSpreadMv")] = s.maxCellSpreadMv();

    QJsonArray modArr;
    for (const auto& m : s.modules) {
        QJsonObject mo;
        mo[QStringLiteral("index")] = m.index;
        mo[QStringLiteral("serialNumber")] = m.serialNumber;
        mo[QStringLiteral("cycles")] = m.cycles;
        mo[QStringLiteral("swVersion")] = m.swVersion;
        mo[QStringLiteral("histUMin")] = finiteOrZero(m.histUMin);
        mo[QStringLiteral("histUMinCell")] = m.histUMinCell;
        mo[QStringLiteral("histUMax")] = finiteOrZero(m.histUMax);
        mo[QStringLiteral("histUMaxCell")] = m.histUMaxCell;
        mo[QStringLiteral("histTMin")] = finiteOrZero(m.histTMin);
        mo[QStringLiteral("histTMax")] = finiteOrZero(m.histTMax);
        QJsonArray cellArr;
        for (const auto& c : m.liveCells) {
            QJsonObject co;
            co[QStringLiteral("cellIndex")] = c.cellIndex;
            co[QStringLiteral("voltageMv")] = c.voltageMv;
            co[QStringLiteral("tempC")] = c.tempC;
            co[QStringLiteral("status")] = c.status;
            co[QStringLiteral("resistanceMOhm")] = finiteOrZero(c.resistanceMOhm);
            cellArr.append(co);
        }
        mo[QStringLiteral("liveCells")] = cellArr;
        modArr.append(mo);
    }
    o[QStringLiteral("modules")] = modArr;

    // Flash & Display
    o[QStringLiteral("flashWriteCycles")] = static_cast<qint64>(s.flashWriteCycles);
    o[QStringLiteral("flashEraseCycles")] = static_cast<qint64>(s.flashEraseCycles);
    o[QStringLiteral("displayBrightness")] = s.displayBrightness;
    o[QStringLiteral("displayContrast")] = s.displayContrast;
    o[QStringLiteral("displayRotated")] = s.displayRotated;

    // Energy Counters
    o[QStringLiteral("ePvDayA")] = finiteOrZero(s.ePvDayA);
    o[QStringLiteral("ePvDayB")] = finiteOrZero(s.ePvDayB);
    o[QStringLiteral("pvDayTotalKwh")] = finiteOrZero(s.pvDayTotalKwh());
    o[QStringLiteral("ePvMonth")] = finiteOrZero(s.ePvMonth);
    o[QStringLiteral("ePvYear")] = finiteOrZero(s.ePvYear);
    o[QStringLiteral("ePvTotal")] = finiteOrZero(s.ePvTotal);
    o[QStringLiteral("eAcDay")] = finiteOrZero(s.eAcDay);
    o[QStringLiteral("eAcMonth")] = finiteOrZero(s.eAcMonth);
    o[QStringLiteral("eAcYear")] = finiteOrZero(s.eAcYear);
    o[QStringLiteral("eAcTotal")] = finiteOrZero(s.eAcTotal);
    o[QStringLiteral("eLoadDay")] = finiteOrZero(s.eLoadDay);
    o[QStringLiteral("eLoadMonth")] = finiteOrZero(s.eLoadMonth);
    o[QStringLiteral("eLoadYear")] = finiteOrZero(s.eLoadYear);
    o[QStringLiteral("eLoadTotal")] = finiteOrZero(s.eLoadTotal);
    o[QStringLiteral("eGridLoadDay")] = finiteOrZero(s.eGridLoadDay);
    o[QStringLiteral("eGridLoadMonth")] = finiteOrZero(s.eGridLoadMonth);
    o[QStringLiteral("eGridLoadYear")] = finiteOrZero(s.eGridLoadYear);
    o[QStringLiteral("eGridLoadTotal")] = finiteOrZero(s.eGridLoadTotal);
    o[QStringLiteral("eGridFeedDay")] = finiteOrZero(s.eGridFeedDay);
    o[QStringLiteral("eGridFeedMonth")] = finiteOrZero(s.eGridFeedMonth);
    o[QStringLiteral("eGridFeedYear")] = finiteOrZero(s.eGridFeedYear);
    o[QStringLiteral("eGridFeedTotal")] = finiteOrZero(s.eGridFeedTotal);
    o[QStringLiteral("autarkyDayPct")] = finiteOrZero(s.autarkyDayPct());
    o[QStringLiteral("autarkyTotalPct")] = finiteOrZero(s.autarkyTotalPct());
    return o;
}

QJsonArray JsonSerializer::powerHistoryToJson(const QVector<PowerPoint>& pts) {
    QJsonArray arr;
    for (const auto& p : pts) {
        QJsonObject o;
        o[QStringLiteral("t")] = p.timestampMs;
        o[QStringLiteral("pv")] = finiteOrZero(p.pvWatts);
        o[QStringLiteral("load")] = finiteOrZero(p.loadWatts);
        o[QStringLiteral("bat")] = finiteOrZero(p.batteryWatts);
        o[QStringLiteral("grid")] = finiteOrZero(p.gridWatts);
        arr.append(o);
    }
    return arr;
}

QJsonObject JsonSerializer::proxyStatsToJson(const ProxyStats& st) {
    QJsonObject o;
    o[QStringLiteral("running")] = st.running;
    o[QStringLiteral("upstreamConnected")] = st.upstreamConnected;
    o[QStringLiteral("boundPort")] = st.boundPort;
    o[QStringLiteral("totalRequests")] = static_cast<double>(st.totalRequests);
    o[QStringLiteral("cacheHits")] = static_cast<double>(st.cacheHits);
    o[QStringLiteral("upstreamRequests")] = static_cast<double>(st.upstreamRequests);
    o[QStringLiteral("blockedWrites")] = static_cast<double>(st.blockedWrites);
    o[QStringLiteral("avgLatencyMs")] = finiteOrZero(st.avgLatencyMs);
    o[QStringLiteral("queueDepth")] = st.queueDepth;
    QJsonArray clients;
    for (const auto& c : st.clients) {
        QJsonObject co;
        co[QStringLiteral("id")] = c.id;
        co[QStringLiteral("peerIp")] = c.peerIp;
        co[QStringLiteral("peerPort")] = c.peerPort;
        co[QStringLiteral("connectedAtMs")] = c.connectedAtMs;
        co[QStringLiteral("requests")] = static_cast<double>(c.requests);
        co[QStringLiteral("cacheHits")] = static_cast<double>(c.cacheHits);
        co[QStringLiteral("blockedWrites")] = static_cast<double>(c.blockedWrites);
        clients.append(co);
    }
    o[QStringLiteral("clients")] = clients;
    return o;
}

QJsonArray JsonSerializer::archiveDailyToJson(const QVector<ArchiveDailyRecord>& rows) {
    QJsonArray arr;
    for (const auto& r : rows) {
        QJsonObject o;
        o[QStringLiteral("day")] = r.day;
        o[QStringLiteral("pvKwh")] = finiteOrZero(r.pvKwh);
        o[QStringLiteral("acKwh")] = finiteOrZero(r.acKwh);
        o[QStringLiteral("loadKwh")] = finiteOrZero(r.loadKwh);
        o[QStringLiteral("gridLoadKwh")] = finiteOrZero(r.gridLoadKwh);
        o[QStringLiteral("gridFeedKwh")] = finiteOrZero(r.gridFeedKwh);
        o[QStringLiteral("maxSpreadMv")] = r.maxSpreadMv;
        o[QStringLiteral("minSoc")] = finiteOrZero(r.minSoc);
        o[QStringLiteral("maxSoc")] = finiteOrZero(r.maxSoc);
        o[QStringLiteral("savingsEur")] = finiteOrZero(r.savingsEur);
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::archiveMonthlyToJson(const QVector<ArchiveMonthlyRecord>& rows) {
    QJsonArray arr;
    for (const auto& r : rows) {
        QJsonObject o;
        o[QStringLiteral("yearMonth")] = r.yearMonth;
        o[QStringLiteral("days")] = r.days;
        o[QStringLiteral("pvKwh")] = finiteOrZero(r.pvKwh);
        o[QStringLiteral("loadKwh")] = finiteOrZero(r.loadKwh);
        o[QStringLiteral("gridLoadKwh")] = finiteOrZero(r.gridLoadKwh);
        o[QStringLiteral("gridFeedKwh")] = finiteOrZero(r.gridFeedKwh);
        o[QStringLiteral("savingsEur")] = finiteOrZero(r.savingsEur);
        o[QStringLiteral("maxSpreadMv")] = r.maxSpreadMv;
        arr.append(o);
    }
    return arr;
}

QJsonObject JsonSerializer::economicsToJson(const EconomicsConfig& cfg, const EconomicsSummary& total, const EconomicsSummary& year) {
    auto sumObj = [](const EconomicsSummary& s) {
        QJsonObject o;
        o[QStringLiteral("selfUseKwh")] = finiteOrZero(s.selfUseKwh);
        o[QStringLiteral("selfUseSavingsEur")] = finiteOrZero(s.selfUseSavingsEur);
        o[QStringLiteral("feedInEur")] = finiteOrZero(s.feedInEur);
        o[QStringLiteral("gridCostEur")] = finiteOrZero(s.gridCostEur);
        o[QStringLiteral("totalBenefitEur")] = finiteOrZero(s.totalBenefitEur);
        o[QStringLiteral("batteryBenefitEur")] = finiteOrZero(s.batteryBenefitEur);
        o[QStringLiteral("autarkyPct")] = finiteOrZero(s.autarkyPct);
        return o;
    };
    QJsonObject o;
    QJsonObject c;
    c[QStringLiteral("gridPriceCtKwh")] = finiteOrZero(cfg.gridPriceCtKwh);
    c[QStringLiteral("feedInCtKwh")] = finiteOrZero(cfg.feedInCtKwh);
    c[QStringLiteral("systemCostEur")] = finiteOrZero(cfg.systemCostEur);
    c[QStringLiteral("commissionDateIso")] = cfg.commissionDateIso;
    o[QStringLiteral("config")] = c;
    o[QStringLiteral("total")] = sumObj(total);
    o[QStringLiteral("year")] = sumObj(year);
    return o;
}

QJsonObject JsonSerializer::tariffConfigToJson(const TariffAutomationConfig& cfg) {
    QJsonObject o;
    o[QStringLiteral("enabled")] = cfg.enabled;
    o[QStringLiteral("provider")] = static_cast<int>(cfg.provider);
    o[QStringLiteral("surchargeCtKwh")] = finiteOrZero(cfg.surchargeCtKwh);
    o[QStringLiteral("vatPct")] = finiteOrZero(cfg.vatPct);
    o[QStringLiteral("hasTibberToken")] = !cfg.tibberToken.isEmpty();
    o[QStringLiteral("chargeMaxCt")] = finiteOrZero(cfg.chargeMaxCt);
    o[QStringLiteral("chargeTargetSoc")] = finiteOrZero(cfg.chargeTargetSoc);
    o[QStringLiteral("chargePowerW")] = cfg.chargePowerW;
    o[QStringLiteral("holdDischargeEnabled")] = cfg.holdDischargeEnabled;
    o[QStringLiteral("holdMaxCt")] = finiteOrZero(cfg.holdMaxCt);
    return o;
}

QJsonArray JsonSerializer::tariffSlotsToJson(const QVector<TariffPriceSlot>& priceSlots) {
    QJsonArray arr;
    for (const auto& s : priceSlots) {
        QJsonObject o;
        o[QStringLiteral("startEpochSec")] = s.startEpochSec;
        o[QStringLiteral("endEpochSec")] = s.endEpochSec;
        o[QStringLiteral("grossCtKwh")] = finiteOrZero(s.grossCtKwh);
        o[QStringLiteral("marketEurMwh")] = finiteOrZero(s.marketEurMwh);
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::backupsToJson(const QVector<BackupRecord>& rows) {
    QJsonArray arr;
    for (const auto& r : rows) {
        QJsonObject o;
        o[QStringLiteral("filePath")] = r.filePath;
        o[QStringLiteral("timestampIso")] = r.timestampIso;
        o[QStringLiteral("host")] = r.host;
        o[QStringLiteral("role")] = r.role;
        o[QStringLiteral("oid")] = oidHex(r.oid);
        o[QStringLiteral("oidName")] = r.oidName;
        o[QStringLiteral("dataType")] = r.dataType;
        o[QStringLiteral("oldValue")] = variantToJson(r.oldValue);
        o[QStringLiteral("newValue")] = variantToJson(r.newValue);
        o[QStringLiteral("oldDisplay")] = r.oldDisplay;
        o[QStringLiteral("newDisplay")] = r.newDisplay;
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::snapshotsToJson(const QVector<ConfigSnapshot>& snaps) {
    QJsonArray arr;
    for (const auto& s : snaps) {
        QJsonObject o;
        o[QStringLiteral("filePath")] = s.filePath;
        o[QStringLiteral("label")] = s.label;
        o[QStringLiteral("timestampIso")] = s.timestampIso;
        o[QStringLiteral("host")] = s.host;
        o[QStringLiteral("deviceName")] = s.deviceName;
        o[QStringLiteral("serialNumber")] = s.serialNumber;
        o[QStringLiteral("firmwareVersion")] = s.firmwareVersion;
        o[QStringLiteral("entryCount")] = s.entries.size();
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::snapshotDiffToJson(const QVector<ConfigDiffRow>& rows) {
    QJsonArray arr;
    for (const auto& r : rows) {
        QJsonObject o;
        o[QStringLiteral("oid")] = oidHex(r.oid);
        o[QStringLiteral("name")] = r.name;
        o[QStringLiteral("displayA")] = r.displayA;
        o[QStringLiteral("displayB")] = r.displayB;
        o[QStringLiteral("changed")] = r.changed;
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::eventLogToJson(const QVector<EventLogEntry>& entries) {
    QJsonArray arr;
    for (const auto& e : entries) {
        QJsonObject o;
        o[QStringLiteral("entryType")] = static_cast<qint64>(e.entryType);
        o[QStringLiteral("typeLabel")] = RctProtocol::eventTypeLabel(e.entryType);
        o[QStringLiteral("timestampSec")] = e.timestampSec;
        o[QStringLiteral("elem2")] = static_cast<qint64>(e.elem2);
        o[QStringLiteral("elem2Label")] = RctProtocol::eventElement2Label(e);
        o[QStringLiteral("elem3")] = static_cast<qint64>(e.elem3);
        o[QStringLiteral("elem4")] = static_cast<qint64>(e.elem4);
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::timeseriesToJson(const QVector<TimeseriesPoint>& pts) {
    QJsonArray arr;
    for (const auto& p : pts) {
        QJsonObject o;
        o[QStringLiteral("t")] = p.epochSec;
        o[QStringLiteral("v")] = finiteOrZero(p.value);
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::discoveredToJson(const QVector<DiscoveredInverter>& devices) {
    QJsonArray arr;
    for (const auto& d : devices) {
        QJsonObject o;
        o[QStringLiteral("ip")] = d.ip;
        o[QStringLiteral("port")] = d.port;
        o[QStringLiteral("serialNumber")] = d.serialNumber;
        o[QStringLiteral("deviceName")] = d.deviceName;
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::oidResultsToJson(const QVector<OidReadResult>& results) {
    QJsonArray arr;
    for (const auto& r : results) {
        QJsonObject o;
        o[QStringLiteral("id")] = oidHex(r.id);
        o[QStringLiteral("name")] = r.name;
        o[QStringLiteral("ok")] = r.ok;
        o[QStringLiteral("value")] = variantToJson(r.value);
        o[QStringLiteral("displayText")] = r.displayText;
        o[QStringLiteral("error")] = r.error;
        arr.append(o);
    }
    return arr;
}

QJsonArray JsonSerializer::registryToJson() {
    QJsonArray arr;
    const auto& reg = allOids();
    for (const auto& info : reg) {
        QJsonObject o;
        o[QStringLiteral("id")] = oidHex(info.id);
        o[QStringLiteral("name")] = info.name;
        o[QStringLiteral("group")] = info.group;
        o[QStringLiteral("reqType")] = dataTypeName(info.requestType);
        o[QStringLiteral("resType")] = dataTypeName(info.responseType);
        o[QStringLiteral("unit")] = info.unit;
        o[QStringLiteral("desc")] = info.description;
        if (!info.enumMap.isEmpty()) {
            QJsonObject em;
            for (auto it = info.enumMap.constBegin(); it != info.enumMap.constEnd(); ++it) {
                em[QString::number(it.key())] = it.value();
            }
            o[QStringLiteral("enumMap")] = em;
        }
        arr.append(o);
    }
    return arr;
}

} // namespace rct
