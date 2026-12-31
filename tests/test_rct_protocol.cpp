#include "features/HealthReportGenerator.h"
#include "features/LocalArchive.h"
#include "features/SnapshotManager.h"
#include "features/TariffManager.h"
#include "rct/RctProtocol.h"
#include "rct/RctProxyServer.h"
#include "rct/RctRegistryData.h"
#include "server/AuthManager.h"
#include "server/HttpServer.h"
#include "server/JsonSerializer.h"

#include <QDateTime>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest/QtTest>
#include <cstring>

using namespace rct;

class TestRctProtocol : public QObject {
    Q_OBJECT
private slots:
    void testRegistryLoaded() {
        QVERIFY(allOids().size() >= 890);
        QVERIFY(findOidByName(QStringLiteral("battery.soc")) != nullptr);
        QCOMPARE(findOidByName(QStringLiteral("battery.soc"))->id, 0x959930BFu);
        QVERIFY(findOidByName(QStringLiteral("com_service")) != nullptr);
        QCOMPARE(findOidByName(QStringLiteral("com_service"))->id, 0x8FC89B10u);
        const RctOidInfo* calibDis = findOidById(0xB53DA92Du);
        QVERIFY(calibDis != nullptr);
        QCOMPARE(calibDis->name, QStringLiteral("power_mng.calib_discharge_power"));
        QCOMPARE(calibDis->responseType, RctDataType::Float);
        const RctOidInfo* loadDis = findOidById(0x9AF45866u);
        QVERIFY(loadDis != nullptr);
        QCOMPARE(loadDis->responseType, RctDataType::Float);
        QCOMPARE(loadDis->unit, QStringLiteral("W"));
        QVERIFY(faultDescriptions().size() >= 127);
    }

    void testMakeReadFrameMatchesRctclient() {
        QCOMPARE(RctProtocol::makeReadFrame(0x7924ABD9u).toHex(), QByteArray("2b01047924abd9b262"));
        QCOMPARE(RctProtocol::makeReadFrame(0x959930BFu).toHex(), QByteArray("2b0104959930bf0d65"));
        QCOMPARE(RctProtocol::makeReadFrame(0x5F33284Eu).toHex(), QByteArray("2b01045f33284ed9d3"));
        QCOMPARE(RctProtocol::makeReadFrame(0x4E49AEC5u).toHex(), QByteArray("2b01044e49aec53ad4"));
    }

    void testWriteFrameAndParserRoundtripWithEscapeBytes() {
        // Float 0.50f to OID containing 0x2B and 0x2D escape characters
        auto payload = RctProtocol::encodeValue(RctDataType::Float, 0.5);
        QVERIFY(payload.has_value());
        QCOMPARE(payload->size(), 4);

        const quint32 testOid = 0x2B2D1234u;
        const QByteArray tx = RctProtocol::makeWriteFrame(testOid, *payload);

        FrameParser parser;
        // Feed with leading 0x00 noise byte and chunked splitting
        QByteArray stream;
        stream.append('\0');
        stream.append(tx);
        QVector<DecodedFrame> frames;
        for (int i = 0; i < stream.size(); i += 3) {
            frames.append(parser.feed(stream.mid(i, 3)));
        }
        QCOMPARE(frames.size(), 1);
        QVERIFY(frames[0].crcOk);
        QCOMPARE(frames[0].command, static_cast<quint8>(Command::Write));
        QCOMPARE(frames[0].oid, testOid);

        bool ok = false;
        const QVariant decoded = RctProtocol::decodeScalar(RctDataType::Float, frames[0].payload, &ok);
        QVERIFY(ok);
        QVERIFY(qAbs(decoded.toDouble() - 0.5) < 0.0001);
    }

    void testBatteryCellAndResistanceDecoders() {
        QByteArray cellPayload(24 * 4, '\0');
        cellPayload[0] = 17;               // 17 C
        cellPayload[1] = static_cast<char>(3324 & 0xFF);
        cellPayload[2] = static_cast<char>((3324 >> 8) & 0xFF);
        cellPayload[3] = 0x00;

        auto cells = RctProtocol::decodeBatteryModuleStatus(cellPayload);
        QCOMPARE(cells.size(), 24);
        QCOMPARE(cells[0].tempC, 17);
        QCOMPARE(cells[0].voltageMv, 3324);

        QByteArray resPayload(24 * 4, '\0');
        quint16 rawRes = qToBigEndian<quint16>(static_cast<quint16>(512)); // 512 / 256 = 2.0 mOhm
        std::memcpy(resPayload.data(), &rawRes, 2);
        auto res = RctProtocol::decodeBatteryModuleResistance(resPayload);
        QCOMPARE(res.size(), 24);
        QCOMPARE(res[0], 2.0);
    }

    void testTimeseriesDecoder() {
        QByteArray tsPayload;
        quint32 reqTs = qToBigEndian<quint32>(1700000100u);
        tsPayload.append(reinterpret_cast<const char*>(&reqTs), 4);
        quint32 t1 = qToBigEndian<quint32>(1700000000u);
        float v1 = 1234.5f;
        quint32 b1 = 0;
        std::memcpy(&b1, &v1, 4);
        b1 = qToBigEndian<quint32>(b1);
        tsPayload.append(reinterpret_cast<const char*>(&t1), 4);
        tsPayload.append(reinterpret_cast<const char*>(&b1), 4);

        auto pts = RctProtocol::decodeTimeseries(tsPayload);
        QCOMPARE(pts.size(), 1);
        QCOMPARE(pts[0].epochSec, 1700000000LL);
        QVERIFY(qAbs(pts[0].value - 1234.5f) < 0.01f);
    }

    void testFaultDecoding() {
        QVERIFY(RctProtocol::decodeFaults(0, 0, 0, 0).isEmpty());
        auto faults = RctProtocol::decodeFaults(1u << 16, 0, 0, 1u << 4);
        QCOMPARE(faults.size(), 2);
        QCOMPARE(faults[0].bit, 16);
        QCOMPARE(faults[1].bit, 100);
    }

    void testScheduleBinaryCodec() {
        // Real hardware-verified 24-byte vectors (Little-Endian)
        const QByteArray chargeAll = QByteArray::fromHex("f11f0000ddc2000000004842000000000000000000000000");
        ScheduleSlot s0 = RctProtocol::decodeScheduleSlot(0, chargeAll);
        QVERIFY(s0.valid);
        QVERIFY(s0.enabled);
        QCOMPARE(s0.mode, ScheduleMode::Charge);
        QVERIFY(s0.useWeekdays);
        QCOMPARE(s0.weekdayMask, quint8(0x7F));
        QCOMPARE(s0.timeOfDaySec, 49885u);
        QVERIFY(qAbs(s0.paramValue - 50.0f) < 0.01f);
        QCOMPARE(RctProtocol::encodeScheduleSlot(s0), chargeAll);
        QVERIFY(RctProtocol::formatScheduleSlot(s0).contains(QStringLiteral("13:51")));
        QVERIFY(RctProtocol::formatScheduleSlot(s0).contains(QStringLiteral("Laden (50 W)")));
        QVERIFY(RctProtocol::formatScheduleSlot(s0).contains(QStringLiteral("Mo–So")));

        const QByteArray dischargeAll = QByteArray::fromHex("f31f0000de8a000000004842000000000000000000000000");
        ScheduleSlot s1 = RctProtocol::decodeScheduleSlot(1, dischargeAll);
        QVERIFY(s1.valid);
        QVERIFY(s1.enabled);
        QCOMPARE(s1.mode, ScheduleMode::Discharge);
        QCOMPARE(s1.timeOfDaySec, 35550u);
        QCOMPARE(RctProtocol::encodeScheduleSlot(s1), dischargeAll);

        const QByteArray socTargetMoDi = QByteArray::fromHex("7510000000000000cdcc4c3f000000000000000000000000");
        ScheduleSlot s2 = RctProtocol::decodeScheduleSlot(0, socTargetMoDi);
        QVERIFY(s2.valid);
        QVERIFY(s2.enabled);
        QCOMPARE(s2.mode, ScheduleMode::SocTarget);
        QCOMPARE(s2.weekdayMask, quint8(0x03)); // Mo + Di
        QVERIFY(qAbs(s2.paramValue - 0.8f) < 0.001f);
        QCOMPARE(RctProtocol::encodeScheduleSlot(s2), socTargetMoDi);
        QVERIFY(RctProtocol::formatScheduleSlot(s2).contains(QStringLiteral("SOC Ziel (80 %)")));
        QVERIFY(RctProtocol::formatScheduleSlot(s2).contains(QStringLiteral("Mo, Di")));

        const QByteArray internMoDi = QByteArray::fromHex("771000000000000000000000000000000000000000000000");
        ScheduleSlot s3 = RctProtocol::decodeScheduleSlot(0, internMoDi);
        QVERIFY(s3.valid);
        QVERIFY(s3.enabled);
        QCOMPARE(s3.mode, ScheduleMode::Internal);
        QCOMPARE(s3.weekdayMask, quint8(0x03));
        QCOMPARE(RctProtocol::encodeScheduleSlot(s3), internMoDi);

        // Deleted/invalid slot (bit 12 = 0) encodes to 24 zero bytes
        const QByteArray deletedSlot = QByteArray::fromHex("f10f0000de8a000000004842000000000000000000000000");
        ScheduleSlot s4 = RctProtocol::decodeScheduleSlot(1, deletedSlot);
        QVERIFY(!s4.valid);
        QCOMPARE(RctProtocol::encodeScheduleSlot(s4), QByteArray(24, '\0'));

        const QByteArray emptySlot(24, '\0');
        QVERIFY(!RctProtocol::decodeScheduleSlot(2, emptySlot).valid);
        QCOMPARE(RctProtocol::formatScheduleSlot(RctProtocol::decodeScheduleSlot(2, emptySlot)),
                 QStringLiteral("Leer / Gelöscht"));

        // encodeValue passes raw QByteArray and "hex:..." through untouched
        auto encRaw = RctProtocol::encodeValue(RctDataType::String, QVariant(chargeAll));
        QVERIFY(encRaw.has_value());
        QCOMPARE(*encRaw, chargeAll);

        auto encHex = RctProtocol::encodeValue(RctDataType::String, QStringLiteral("hex:") + QString::fromLatin1(socTargetMoDi.toHex()));
        QVERIFY(encHex.has_value());
        QCOMPARE(*encHex, socTargetMoDi);

        // OID helpers
        QVERIFY(RctProtocol::isScheduleOid(0x011F41DBu));
        QCOMPARE(RctProtocol::scheduleSlotIndex(0x011F41DBu), 0);
        QCOMPARE(RctProtocol::scheduleSlotIndex(0xE24B00BDu), 1);
        QCOMPARE(RctProtocol::scheduleOidForSlot(9), 0x7AF0AD03u);
        QVERIFY(!RctProtocol::isScheduleOid(0xF168B748u));
    }

    void testIslandFlag() {
        QVERIFY(!RctProtocol::isIslandOperation(0));
        QVERIFY(!RctProtocol::isIslandOperation(2)); // seen while connected to the grid
        QVERIFY(RctProtocol::isIslandOperation(1));
        QVERIFY(RctProtocol::isIslandOperation(3));
    }

    void testEventLogDecodingAndLabels() {
        // Response: requested time, then 5 big-endian words per entry
        const QVector<quint32> words = {
            0x6A60F400u,
            100u, 0x6A60F377u, 0x6A60F38Du, 0x441F4D40u, 0u, // fault, end entry
            100u, 0x6A60F377u, 0u, 0x441F4D40u, 0u,          // same fault, start entry
            115u, 0x6B286227u, 0xCE266F0Fu, 0x3D8F5C29u, 0x3F7851ECu,
        };
        QByteArray payload;
        for (quint32 w : words) {
            const quint32 be = qToBigEndian(w);
            payload.append(reinterpret_cast<const char*>(&be), 4);
        }
        const auto entries = RctProtocol::decodeEventTable(payload);
        QCOMPARE(entries.size(), 3);

        QCOMPARE(RctProtocol::eventTypeLabel(entries[0].entryType), QStringLiteral("#115 Parameter changed"));
        QCOMPARE(RctProtocol::eventElement2Label(entries[0]), QStringLiteral("power_mng.soc_min (0xce266f0f)"));
        QCOMPARE(RctProtocol::eventTypeLabel(entries[1].entryType), QStringLiteral("#100 Battery overvoltage"));
        QCOMPARE(RctProtocol::eventElement2Label(entries[1]), QStringLiteral("Ende: 22.07.2026 16:45:01"));
        QCOMPARE(RctProtocol::eventElement2Label(entries[2]), QStringLiteral("Beginn"));
        QCOMPARE(RctProtocol::eventTypeLabel(9999u), QStringLiteral("#9999"));
    }

    void testEventLogMerge() {
        const EventLogEntry newest{118, 3000, 0, 0, 0};
        const EventLogEntry end{100, 2000, 2010, 7, 0};
        const EventLogEntry start{100, 2000, 0, 7, 0};
        const EventLogEntry oldest{119, 1000, 0, 0, 0};
        // The next page starts at the oldest known timestamp and repeats the entry already present
        const auto merged = RctProtocol::mergeEventLog({newest, end}, {end, start, oldest});
        QCOMPARE(merged, (QVector<EventLogEntry>{newest, end, start, oldest}));
        QCOMPARE(RctProtocol::mergeEventLog(merged, {oldest}), merged);
    }

    void testAwattarAndTibberParsingAndAutomation() {
        const qint64 nowSec = 1766754000LL;
        const QByteArray awattarJson = QStringLiteral(
            R"({"data":[{"start_timestamp":%1,"end_timestamp":%2,"marketprice":50.0},{"start_timestamp":%2,"end_timestamp":%3,"marketprice":200.0}]})")
            .arg(nowSec * 1000LL).arg((nowSec + 3600) * 1000LL).arg((nowSec + 7200) * 1000LL).toUtf8();
        QString err;
        auto priceSlots = TariffManager::parseAwattarJson(awattarJson, 10.0, 19.0, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(priceSlots.size(), 2);
        // (50/10 + 10) * 1.19 = 17.85 ct/kWh
        QVERIFY(qAbs(priceSlots[0].grossCtKwh - 17.85) < 0.01);

        TariffAutomationConfig cfg;
        cfg.enabled = true;
        cfg.chargeMaxCt = 20.0;
        cfg.chargeTargetSoc = 85.0;
        cfg.chargePowerW = 2500;
        TelemetrySnapshot snap;
        snap.batterySocPct = 40.0f;
        snap.socStrategyCode = 4;
        auto dec = TariffManager::evaluateAutomation(cfg, priceSlots, snap, nowSec + 120);
        QCOMPARE(dec.action, TariffAction::ForceCharge);
        QCOMPARE(dec.writes.size(), 3);
        QCOMPARE(dec.writes[0].oid, 0x36A9E9A6u);
        QCOMPARE(dec.writes[0].value.toBool(), true);
        QCOMPARE(dec.writes[1].oid, 0xF168B748u);
        QCOMPARE(dec.writes[1].value.toInt(), 2);
        QCOMPARE(dec.writes[2].oid, 0xBD008E29u);
        QVERIFY(qAbs(dec.writes[2].value.toDouble() + 2500.0) < 0.1);

        // Tibber parsing (hourly)
        const QByteArray tibberJson = R"({"data":{"viewer":{"homes":[{"currentSubscription":{"priceInfo":{"today":[{"total":0.285,"energy":0.11,"startsAt":"2026-12-26T12:00:00.000+01:00"}],"tomorrow":[{"total":0.195,"energy":0.05,"startsAt":"2026-12-27T02:00:00.000+01:00"}]}}}]}}})";
        auto tSlots = TariffManager::parseTibberJson(tibberJson, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(tSlots.size(), 2);
        QVERIFY(qAbs(tSlots[0].grossCtKwh - 28.5) < 0.01);
        QVERIFY(qAbs(tSlots[1].grossCtKwh - 19.5) < 0.01);
        QCOMPARE(tSlots[0].endEpochSec - tSlots[0].startEpochSec, 3600LL);

        // Tibber parsing (15-minute quarter-hourly slots)
        const QByteArray tibber15Json = R"({"data":{"viewer":{"homes":[{"currentSubscription":{"priceInfo":{"today":[{"total":0.240,"energy":0.08,"startsAt":"2026-12-26T00:00:00.000+01:00"},{"total":0.255,"energy":0.09,"startsAt":"2026-12-26T00:15:00.000+01:00"}],"tomorrow":[]}}}]}}})";
        auto t15Slots = TariffManager::parseTibberJson(tibber15Json, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(t15Slots.size(), 2);
        QCOMPARE(t15Slots[0].endEpochSec - t15Slots[0].startEpochSec, 900LL);
        QCOMPARE(t15Slots[1].endEpochSec - t15Slots[1].startEpochSec, 900LL);
    }

    void testLocalArchiveSqliteMemory() {
        LocalArchive arch;
        QVERIFY2(arch.open(QStringLiteral(":memory:")), qPrintable(arch.lastError()));

        TelemetrySnapshot s;
        s.valid = true;
        s.updatedAtMs = 1766754000LL * 1000LL;
        s.pvAPower = 3000.0f;
        s.loadPowerSum = 1200.0f;
        s.batterySocPct = 55.0f;
        s.eAcDay = 12.0f;
        s.eLoadDay = 8.0f;
        s.eGridLoadDay = 1.0f;
        s.eGridFeedDay = 4.0f;
        BatteryModuleInfo m;
        m.liveCells = {{0, 3310, 22, 0, 1.2}, {1, 3338, 23, 0, 1.3}};
        s.modules.append(m);

        EconomicsConfig econ;
        QVERIFY(arch.recordSnapshot(s, econ, 0));
        QCOMPARE(arch.totalSampleCount(), 1);
        auto daily = arch.queryDaily();
        QCOMPARE(daily.size(), 1);
        QCOMPARE(daily[0].maxSpreadMv, 28);
        auto monthly = arch.queryMonthly();
        QCOMPARE(monthly.size(), 1);
        QVERIFY(monthly[0].savingsEur > 2.0);
    }

    void testSnapshotSaveLoadAndDiff() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString fileA = tmp.filePath(QStringLiteral("snapA.json"));

        ConfigSnapshot a;
        a.filePath = fileA;
        a.label = QStringLiteral("Before");
        a.entries.append({0xCE266F0Fu, QStringLiteral("power_mng.soc_min"), 0.07, QStringLiteral("7 %")});
        a.entries.append({0x97997C93u, QStringLiteral("power_mng.soc_max"), 0.97, QStringLiteral("97 %")});
        QVERIFY(SnapshotManager::saveSnapshot(a));

        auto loaded = SnapshotManager::loadSnapshot(fileA);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->entries.size(), 2);

        ConfigSnapshot b = *loaded;
        b.entries[0].value = 0.15;
        b.entries[0].displayText = QStringLiteral("15 %");
        auto allDiff = SnapshotManager::diffSnapshots(*loaded, b, false);
        QCOMPARE(allDiff.size(), 2);
        auto onlyChanged = SnapshotManager::diffSnapshots(*loaded, b, true);
        QCOMPARE(onlyChanged.size(), 1);
        QCOMPARE(onlyChanged[0].oid, 0xCE266F0Fu);
    }

    void testEconomicsAndHealthReportHtml() {
        EconomicsConfig cfg;
        cfg.gridPriceCtKwh = 30.0;
        cfg.feedInCtKwh = 8.0;
        auto sum = HealthReportGenerator::computeEconomics(1000.0, 800.0, 200.0, 400.0, 300.0, 90.0, cfg);
        QCOMPARE(sum.selfUseKwh, 600.0);
        QVERIFY(qAbs(sum.selfUseSavingsEur - 180.0) < 0.01);
        QVERIFY(qAbs(sum.feedInEur - 32.0) < 0.01);
        QVERIFY(qAbs(sum.totalBenefitEur - 212.0) < 0.01);
        QVERIFY(qAbs(sum.autarkyPct - 75.0) < 0.01);
        QVERIFY(sum.batteryBenefitEur > 50.0);

        TelemetrySnapshot s;
        s.valid = true;
        s.deviceName = QStringLiteral("PS 6.0");
        s.serialNumber = QStringLiteral("TEST123");
        s.isoRisoMOhm = 15.0f;
        s.isoRminMOhm = 0.4f;
        const QString html = HealthReportGenerator::buildHtmlReport(s, cfg);
        QVERIFY(html.contains(QStringLiteral("TEST123")));
        QVERIFY(html.contains(QStringLiteral("Wartungs-")));
    }

    void testTelemetryHelpersSpreadAndCalibration() {
        TelemetrySnapshot s;
        s.batteryNextCalibEpoch = QDateTime::currentSecsSinceEpoch() + 10 * 86400 + 3600;
        QCOMPARE(s.daysUntilCalibration(), 10);
        BatteryModuleInfo m;
        m.liveCells = {{0, 3305, 22, 0, 1.1}, {1, 3342, 23, 0, 1.3}};
        s.modules.append(m);
        QCOMPARE(s.maxCellSpreadMv(), 37);
    }

    void testProxyServerMultiplexingCacheAndReadOnly() {
        // Spin up mock RCT inverter on localhost ephemeral port
        QTcpServer mockInverter;
        QVERIFY(mockInverter.listen(QHostAddress::LocalHost, 0));
        int upstreamReads = 0;
        int upstreamWrites = 0;
        quint32 lastWriteOid = 0;
        QByteArray socPayload = *RctProtocol::encodeValue(RctDataType::Float, 0.72);
        FrameParser mockParser;
        connect(&mockInverter, &QTcpServer::newConnection, this, [&] {
            QTcpSocket* s = mockInverter.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [s, &mockParser, &upstreamReads, &upstreamWrites, &lastWriteOid, &socPayload] {
                const auto frames = mockParser.feed(s->readAll());
                for (const auto& f : frames) {
                    if (!f.crcOk) continue;
                    if (f.command == static_cast<quint8>(Command::Read)) {
                        ++upstreamReads;
                        s->write(RctProtocol::makeResponseFrame(f.oid, socPayload));
                    } else if (f.command == static_cast<quint8>(Command::Write)) {
                        ++upstreamWrites;
                        lastWriteOid = f.oid;
                        if (RctProtocol::isReadOnlyAllowedWriteOid(f.oid)) {
                            s->write(RctProtocol::makeResponseFrame(f.oid, QByteArray(12, '\0')));
                        }
                    }
                }
            });
        });

        // Start proxy in Read-Only mode with no whitelist first
        RctProxyServer proxy;
        ProxyConfig cfg;
        cfg.upstreamHost = QStringLiteral("127.0.0.1");
        cfg.upstreamPort = mockInverter.serverPort();
        cfg.listenAddress = QStringLiteral("127.0.0.1");
        cfg.listenPort = 0;
        cfg.liveCacheMs = 2000;
        cfg.readOnly = true;
        QVERIFY(proxy.start(cfg));
        const quint16 proxyPort = proxy.boundPort();
        QVERIFY(proxyPort > 0);

        // Two clients request battery.soc concurrently -> coalescing/cache must keep upstreamReads == 1
        QTcpSocket c1, c2;
        c1.connectToHost(QHostAddress::LocalHost, proxyPort);
        c2.connectToHost(QHostAddress::LocalHost, proxyPort);
        QTRY_COMPARE(c1.state(), QAbstractSocket::ConnectedState);
        QTRY_COMPARE(c2.state(), QAbstractSocket::ConnectedState);

        const quint32 kSocOid = 0x959930BFu;
        const quint32 kLoggerOid = 0x669D02FEu; // logger.minutes_eac_log_ts
        const quint32 kConfigOid = 0xCE266F0Fu; // power_mng.soc_min

        c1.write(RctProtocol::makeReadFrame(kSocOid));
        c2.write(RctProtocol::makeReadFrame(kSocOid));

        FrameParser p1, p2;
        QVector<DecodedFrame> r1, r2;
        QTRY_VERIFY([&] {
            if (c1.bytesAvailable() > 0) r1.append(p1.feed(c1.readAll()));
            if (c2.bytesAvailable() > 0) r2.append(p2.feed(c2.readAll()));
            return !r1.isEmpty() && !r2.isEmpty();
        }());
        QCOMPARE(upstreamReads, 1);
        QVERIFY(r1[0].crcOk && r1[0].oid == kSocOid);
        QVERIFY(r2[0].crcOk && r2[0].oid == kSocOid);

        // Config WRITE must be blocked when readOnly=true and IP not whitelisted
        c1.write(RctProtocol::makeWriteFrame(kConfigOid, *RctProtocol::encodeValue(RctDataType::Float, 0.2)));
        QTRY_COMPARE(proxy.stats().blockedWrites, static_cast<quint64>(1));
        QCOMPARE(upstreamWrites, 0);

        // logger.* WRITE query MUST pass through even in readOnly mode
        QByteArray tsPayload = *RctProtocol::encodeValue(RctDataType::Int32, 1700000000);
        c1.write(RctProtocol::makeWriteFrame(kLoggerOid, tsPayload));
        QTRY_COMPARE(upstreamWrites, 1);
        QCOMPARE(lastWriteOid, kLoggerOid);

        // Whitelist 127.0.0.1 -> config WRITE passes through and invalidates cache
        cfg.writeAllowIps = {QStringLiteral("127.0.0.1")};
        proxy.updateConfig(cfg);
        c1.write(RctProtocol::makeWriteFrame(kSocOid, *RctProtocol::encodeValue(RctDataType::Float, 0.8)));
        QTRY_COMPARE(upstreamWrites, 2);
        QCOMPARE(lastWriteOid, kSocOid);

        // Reading SOC again now misses cache and hits upstream a second time
        c1.write(RctProtocol::makeReadFrame(kSocOid));
        QTRY_COMPARE(upstreamReads, 2);

        proxy.stop();
        QVERIFY(!proxy.isRunning());
    }

    void testAuthManager() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        AuthManager auth;
        auth.init(dir.path());
        QVERIFY(auth.needsSetup());
        QVERIFY(auth.canRead(QString()));
        QVERIFY(!auth.canWrite(QString()));

        QString err;
        QVERIFY(auth.setupInitialPassword(QStringLiteral("short"), &err).isEmpty());
        QVERIFY(!err.isEmpty());

        err.clear();
        const QString tok = auth.setupInitialPassword(QStringLiteral("sicheresPass123"), &err);
        QVERIFY2(!tok.isEmpty(), qPrintable(err));
        QVERIFY(!auth.needsSetup());
        QVERIFY(auth.validateSession(tok));
        QVERIFY(auth.canWrite(tok));
        QCOMPARE(auth.sessionRole(tok), AccessRole::User);

        QVERIFY(auth.setSessionRole(tok, AccessRole::Installer));
        QCOMPARE(auth.sessionRole(tok), AccessRole::Installer);

        QVERIFY(auth.login(QStringLiteral("wrongPassword")).isEmpty());
        const QString tok2 = auth.login(QStringLiteral("sicheresPass123"));
        QVERIFY(!tok2.isEmpty());

        // Require auth for reading
        QVERIFY(auth.setRequireAuthRead(true));
        QVERIFY(!auth.canRead(QString()));
        QVERIFY(auth.canRead(tok2));

        // Reload from auth.json preserves hash & requireAuthRead
        AuthManager reloaded;
        reloaded.init(dir.path());
        QVERIFY(!reloaded.needsSetup());
        QVERIFY(reloaded.requireAuthRead());
        QVERIFY(!reloaded.login(QStringLiteral("sicheresPass123")).isEmpty());

        // Change password invalidates old sessions
        QVERIFY(!auth.changePassword(QStringLiteral("wrong"), QStringLiteral("neuesPass456")));
        QVERIFY(auth.changePassword(QStringLiteral("sicheresPass123"), QStringLiteral("neuesPass456")));
        QVERIFY(!auth.validateSession(tok));
        QVERIFY(!auth.login(QStringLiteral("neuesPass456")).isEmpty());
    }

    void testProxyWriteRetry() {
        constexpr quint32 kConfigOid = 0xCE266F0Fu;
        QTcpServer upstream;
        QVERIFY(upstream.listen(QHostAddress::LocalHost, 0));

        int connCount = 0;
        int writeCount = 0;
        QObject::connect(&upstream, &QTcpServer::newConnection, &upstream, [&] {
            while (auto* sock = upstream.nextPendingConnection()) {
                ++connCount;
                const int idx = connCount;
                auto parser = QSharedPointer<FrameParser>::create();
                QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, parser, idx, &writeCount] {
                    const auto frames = parser->feed(sock->readAll());
                    for (const auto& f : frames) {
                        if (!f.crcOk) continue;
                        if (f.command == static_cast<quint8>(Command::Write)) {
                            if (idx == 1) {
                                // Simulate stale socket dropping first write
                                sock->abort();
                                return;
                            }
                            ++writeCount;
                            sock->write(RctProtocol::makeResponseFrame(f.oid, f.payload));
                        }
                    }
                });
            }
        });

        RctProxyServer proxy;
        ProxyConfig cfg;
        cfg.upstreamHost = QStringLiteral("127.0.0.1");
        cfg.upstreamPort = upstream.serverPort();
        cfg.listenAddress = QStringLiteral("127.0.0.1");
        cfg.listenPort = 0;
        cfg.readOnly = false;
        cfg.upstreamTimeoutMs = 500;
        QVERIFY(proxy.start(cfg));

        QTRY_COMPARE(proxy.stats().upstreamConnected, true);

        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, proxy.boundPort());
        QVERIFY(client.waitForConnected(2000));
        client.write(RctProtocol::makeWriteFrame(kConfigOid, *RctProtocol::encodeValue(RctDataType::Float, 0.15)));
        QVERIFY(client.waitForBytesWritten(1000));

        QTRY_VERIFY_WITH_TIMEOUT(writeCount == 1, 4000);
        QVERIFY(connCount >= 2);
        proxy.stop();
    }

    void testHttpServerRouting() {
        QVERIFY(HttpServer::isSafeStaticPath(QStringLiteral("/index.html")));
        QVERIFY(!HttpServer::isSafeStaticPath(QStringLiteral("/../etc/passwd")));
        QVERIFY(!HttpServer::isSafeStaticPath(QStringLiteral("/foo\\bar")));

        const auto cookies = HttpServer::parseCookies(QStringLiteral("a=1; rct_session=abc123; theme=dark"));
        QCOMPARE(cookies.value(QStringLiteral("rct_session")), QStringLiteral("abc123"));

        HttpServer srv;
        srv.route(QStringLiteral("GET"), QStringLiteral("/api/ping"), [](const HttpRequest& req) {
            QJsonObject o;
            o[QStringLiteral("ok")] = true;
            o[QStringLiteral("cookie")] = req.cookie(QStringLiteral("rct_session"));
            o[QStringLiteral("q")] = req.query.value(QStringLiteral("x"));
            return HttpResponse::jsonObj(200, o);
        });
        srv.setSseEndpoint(QStringLiteral("/api/events"), [](const HttpRequest&) { return true; });
        QVERIFY(srv.listen(QStringLiteral("127.0.0.1"), 0));

        // Test GET /api/ping with cookie & query
        QTcpSocket sock;
        sock.connectToHost(QHostAddress::LocalHost, srv.serverPort());
        QVERIFY(sock.waitForConnected(1500));
        sock.write("GET /api/ping?x=42 HTTP/1.1\r\nHost: localhost\r\nCookie: rct_session=tok99\r\n\r\n");
        sock.waitForBytesWritten(1000);
        QByteArray raw;
        QTRY_VERIFY([&] {
            if (sock.bytesAvailable() > 0) raw.append(sock.readAll());
            return raw.contains("\"tok99\"") && raw.contains("\"42\"");
        }());
        QVERIFY(raw.startsWith("HTTP/1.1 200 OK"));

        // Test path traversal blocked
        QTcpSocket sock2;
        sock2.connectToHost(QHostAddress::LocalHost, srv.serverPort());
        QVERIFY(sock2.waitForConnected(1500));
        sock2.write("GET /../secret HTTP/1.1\r\nHost: localhost\r\n\r\n");
        sock2.waitForBytesWritten(1000);
        QByteArray raw2;
        QTRY_VERIFY([&] {
            if (sock2.bytesAvailable() > 0) raw2.append(sock2.readAll());
            return raw2.contains("403");
        }());

        // Test SSE stream header & broadcast
        QTcpSocket sseSock;
        sseSock.connectToHost(QHostAddress::LocalHost, srv.serverPort());
        QVERIFY(sseSock.waitForConnected(1500));
        sseSock.write("GET /api/events HTTP/1.1\r\nHost: localhost\r\n\r\n");
        sseSock.waitForBytesWritten(1000);
        QByteArray sseRaw;
        QTRY_VERIFY([&] {
            if (sseSock.bytesAvailable() > 0) sseRaw.append(sseSock.readAll());
            return sseRaw.contains("text/event-stream");
        }());
        srv.broadcastEvent(QStringLiteral("telemetry"), QByteArray("{\"pv\":123}"));
        QTRY_VERIFY([&] {
            if (sseSock.bytesAvailable() > 0) sseRaw.append(sseSock.readAll());
            return sseRaw.contains("event: telemetry") && sseRaw.contains("{\"pv\":123}");
        }());
        srv.close();
    }
};

QTEST_MAIN(TestRctProtocol)
#include "test_rct_protocol.moc"
