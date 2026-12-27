#include "features/HealthReportGenerator.h"
#include "features/LocalArchive.h"
#include "features/SnapshotManager.h"
#include "features/TariffManager.h"
#include "rct/RctProtocol.h"
#include "rct/RctRegistryData.h"

#include <QDateTime>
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
        QCOMPARE(dec.writes.size(), 2);
        QCOMPARE(dec.writes[0].value.toInt(), 2);
        QVERIFY(qAbs(dec.writes[1].value.toDouble() + 2500.0) < 0.1);

        // Tibber parsing
        const QByteArray tibberJson = R"({"data":{"viewer":{"homes":[{"currentSubscription":{"priceInfo":{"today":[{"total":0.285,"energy":0.11,"startsAt":"2026-12-26T12:00:00.000+01:00"}],"tomorrow":[{"total":0.195,"energy":0.05,"startsAt":"2026-12-27T02:00:00.000+01:00"}]}}}]}}})";
        auto tSlots = TariffManager::parseTibberJson(tibberJson, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(tSlots.size(), 2);
        QVERIFY(qAbs(tSlots[0].grossCtKwh - 28.5) < 0.01);
        QVERIFY(qAbs(tSlots[1].grossCtKwh - 19.5) < 0.01);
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
};

QTEST_MAIN(TestRctProtocol)
#include "test_rct_protocol.moc"
