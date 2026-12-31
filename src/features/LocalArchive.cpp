#include "LocalArchive.h"
#include "HealthReportGenerator.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTextStream>
#include <atomic>

namespace rct {

namespace {
std::atomic<int> g_connSeq{1};
} // namespace

LocalArchive::LocalArchive()
    : m_connName(QStringLiteral("rct_archive_%1").arg(g_connSeq.fetch_add(1))) {}

LocalArchive::~LocalArchive() {
    close();
}

QString LocalArchive::defaultDbPath() {
    const QString envDir = qEnvironmentVariable("RCT_DATA_DIR").trimmed();
    const QString dir = envDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        : envDir;
    return dir + QStringLiteral("/archive.db");
}

bool LocalArchive::open(const QString& dbPath) {
    close();
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        m_lastError = QStringLiteral("Qt SQLite-Treiber (QSQLITE) ist auf diesem System nicht verfügbar.");
        return false;
    }

    if (dbPath != QStringLiteral(":memory:")) {
        QDir().mkpath(QFileInfo(dbPath).absolutePath());
    }

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connName);
    db.setDatabaseName(dbPath);
    if (!db.open()) {
        m_lastError = db.lastError().text();
        QSqlDatabase::removeDatabase(m_connName);
        return false;
    }

    m_dbPath = dbPath;
    m_open = true;
    m_lastSampleEpochSec = 0;

    if (!ensureSchema()) {
        close();
        return false;
    }

    // Seed last sample timestamp so restarts don't immediately double-log
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT MAX(ts_sec) FROM samples")) && q.next() && !q.value(0).isNull()) {
        m_lastSampleEpochSec = q.value(0).toLongLong();
    }
    return true;
}

void LocalArchive::close() {
    if (m_open) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connName, false);
            if (db.isOpen()) db.close();
        }
        QSqlDatabase::removeDatabase(m_connName);
        m_open = false;
    }
}

bool LocalArchive::ensureSchema() {
    QSqlDatabase db = QSqlDatabase::database(m_connName, false);
    QSqlQuery q(db);
    const QString sqlSamples = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS samples ("
        "ts_sec INTEGER PRIMARY KEY, "
        "pv_w REAL, load_w REAL, bat_w REAL, grid_w REAL, "
        "soc_pct REAL, spread_mv INTEGER, temp_core REAL, temp_bat REAL)");
    if (!q.exec(sqlSamples)) {
        m_lastError = q.lastError().text();
        return false;
    }

    const QString sqlDaily = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS daily_summary ("
        "day TEXT PRIMARY KEY, "
        "pv_kwh REAL, ac_kwh REAL, load_kwh REAL, "
        "grid_load_kwh REAL, grid_feed_kwh REAL, "
        "max_spread_mv INTEGER, min_soc REAL, max_soc REAL, savings_eur REAL)");
    if (!q.exec(sqlDaily)) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

bool LocalArchive::recordSnapshot(const TelemetrySnapshot& s, const EconomicsConfig& econ, int minSampleIntervalSec) {
    if (!m_open || !s.valid) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connName, false);
    if (!db.isOpen()) return false;

    const qint64 nowSec = (s.updatedAtMs > 0) ? (s.updatedAtMs / 1000) : QDateTime::currentSecsSinceEpoch();
    const int spreadMv = s.maxCellSpreadMv();

    // 1. Insert sample if interval elapsed
    if (minSampleIntervalSec <= 0 || m_lastSampleEpochSec == 0 || (nowSec - m_lastSampleEpochSec) >= minSampleIntervalSec) {
        QSqlQuery qs(db);
        qs.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO samples(ts_sec, pv_w, load_w, bat_w, grid_w, soc_pct, spread_mv, temp_core, temp_bat) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?)"));
        qs.addBindValue(nowSec);
        qs.addBindValue(s.pvTotalPower());
        qs.addBindValue(s.loadPowerSum);
        qs.addBindValue(s.batteryPower);
        qs.addBindValue(s.gridPowerSum);
        qs.addBindValue(s.batterySocPct);
        qs.addBindValue(spreadMv);
        qs.addBindValue(s.tempCoreC);
        qs.addBindValue(s.batteryTempC);
        if (!qs.exec()) {
            m_lastError = qs.lastError().text();
            return false;
        }
        m_lastSampleEpochSec = nowSec;
    }

    // 2. Upsert today's daily summary
    const QString dayStr = QDateTime::fromSecsSinceEpoch(nowSec).date().toString(QStringLiteral("yyyy-MM-dd"));
    const EconomicsSummary sum = HealthReportGenerator::computeEconomics(
        s.eAcDay, s.eLoadDay, s.eGridLoadDay, s.eGridFeedDay, 0.0, s.batteryEfficiencyPct, econ);

    QSqlQuery qd(db);
    qd.prepare(QStringLiteral(
        "INSERT INTO daily_summary(day, pv_kwh, ac_kwh, load_kwh, grid_load_kwh, grid_feed_kwh, max_spread_mv, min_soc, max_soc, savings_eur) "
        "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(day) DO UPDATE SET "
        "pv_kwh = excluded.pv_kwh, "
        "ac_kwh = excluded.ac_kwh, "
        "load_kwh = excluded.load_kwh, "
        "grid_load_kwh = excluded.grid_load_kwh, "
        "grid_feed_kwh = excluded.grid_feed_kwh, "
        "max_spread_mv = MAX(daily_summary.max_spread_mv, excluded.max_spread_mv), "
        "min_soc = MIN(daily_summary.min_soc, excluded.min_soc), "
        "max_soc = MAX(daily_summary.max_soc, excluded.max_soc), "
        "savings_eur = excluded.savings_eur"));
    qd.addBindValue(dayStr);
    qd.addBindValue(s.pvDayTotalKwh());
    qd.addBindValue(s.eAcDay);
    qd.addBindValue(s.eLoadDay);
    qd.addBindValue(s.eGridLoadDay);
    qd.addBindValue(s.eGridFeedDay);
    qd.addBindValue(spreadMv);
    qd.addBindValue(s.batterySocPct);
    qd.addBindValue(s.batterySocPct);
    qd.addBindValue(sum.totalBenefitEur);
    if (!qd.exec()) {
        m_lastError = qd.lastError().text();
        return false;
    }
    return true;
}

QVector<ArchiveDailyRecord> LocalArchive::queryDaily(const QString& fromDay, const QString& toDay) const {
    QVector<ArchiveDailyRecord> out;
    if (!m_open) return out;
    QSqlDatabase db = QSqlDatabase::database(m_connName, false);
    QSqlQuery q(db);

    if (!fromDay.isEmpty() && !toDay.isEmpty()) {
        q.prepare(QStringLiteral(
            "SELECT day, pv_kwh, ac_kwh, load_kwh, grid_load_kwh, grid_feed_kwh, max_spread_mv, min_soc, max_soc, savings_eur "
            "FROM daily_summary WHERE day >= ? AND day <= ? ORDER BY day ASC"));
        q.addBindValue(fromDay);
        q.addBindValue(toDay);
    } else {
        q.prepare(QStringLiteral(
            "SELECT day, pv_kwh, ac_kwh, load_kwh, grid_load_kwh, grid_feed_kwh, max_spread_mv, min_soc, max_soc, savings_eur "
            "FROM daily_summary ORDER BY day ASC"));
    }

    if (!q.exec()) return out;
    while (q.next()) {
        ArchiveDailyRecord r;
        r.day = q.value(0).toString();
        r.pvKwh = q.value(1).toDouble();
        r.acKwh = q.value(2).toDouble();
        r.loadKwh = q.value(3).toDouble();
        r.gridLoadKwh = q.value(4).toDouble();
        r.gridFeedKwh = q.value(5).toDouble();
        r.maxSpreadMv = q.value(6).toInt();
        r.minSoc = q.value(7).toDouble();
        r.maxSoc = q.value(8).toDouble();
        r.savingsEur = q.value(9).toDouble();
        out.append(r);
    }
    return out;
}

QVector<ArchiveMonthlyRecord> LocalArchive::queryMonthly(int year) const {
    QVector<ArchiveMonthlyRecord> out;
    if (!m_open) return out;
    QSqlDatabase db = QSqlDatabase::database(m_connName, false);
    QSqlQuery q(db);
    if (year > 0) {
        q.prepare(QStringLiteral(
            "SELECT substr(day, 1, 7) AS ym, COUNT(*), SUM(pv_kwh), SUM(load_kwh), "
            "SUM(grid_load_kwh), SUM(grid_feed_kwh), SUM(savings_eur), MAX(max_spread_mv) "
            "FROM daily_summary WHERE substr(day, 1, 4) = ? GROUP BY ym ORDER BY ym ASC"));
        q.addBindValue(QString::number(year));
    } else {
        q.prepare(QStringLiteral(
            "SELECT substr(day, 1, 7) AS ym, COUNT(*), SUM(pv_kwh), SUM(load_kwh), "
            "SUM(grid_load_kwh), SUM(grid_feed_kwh), SUM(savings_eur), MAX(max_spread_mv) "
            "FROM daily_summary GROUP BY ym ORDER BY ym ASC"));
    }
    if (!q.exec()) return out;
    while (q.next()) {
        ArchiveMonthlyRecord m;
        m.yearMonth = q.value(0).toString();
        m.days = q.value(1).toInt();
        m.pvKwh = q.value(2).toDouble();
        m.loadKwh = q.value(3).toDouble();
        m.gridLoadKwh = q.value(4).toDouble();
        m.gridFeedKwh = q.value(5).toDouble();
        m.savingsEur = q.value(6).toDouble();
        m.maxSpreadMv = q.value(7).toInt();
        out.append(m);
    }
    return out;
}

QVector<int> LocalArchive::availableYears() const {
    QVector<int> out;
    if (!m_open) return out;
    QSqlDatabase db = QSqlDatabase::database(m_connName, false);
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT DISTINCT substr(day, 1, 4) AS y FROM daily_summary ORDER BY y DESC"))) {
        while (q.next()) {
            bool ok = false;
            const int yr = q.value(0).toString().toInt(&ok);
            if (ok && yr > 2000) out.append(yr);
        }
    }
    return out;
}

int LocalArchive::totalSampleCount() const {
    if (!m_open) return 0;
    QSqlDatabase db = QSqlDatabase::database(m_connName, false);
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM samples")) && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

bool LocalArchive::exportDailyCsv(const QString& filePath) const {
    const auto rows = queryDaily();
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    QTextStream out(&f);
    out << "day,pv_kwh,ac_kwh,load_kwh,grid_load_kwh,grid_feed_kwh,max_spread_mv,min_soc,max_soc,savings_eur\n";
    for (const auto& r : rows) {
        out << r.day << ","
            << QString::number(r.pvKwh, 'f', 3) << ","
            << QString::number(r.acKwh, 'f', 3) << ","
            << QString::number(r.loadKwh, 'f', 3) << ","
            << QString::number(r.gridLoadKwh, 'f', 3) << ","
            << QString::number(r.gridFeedKwh, 'f', 3) << ","
            << r.maxSpreadMv << ","
            << QString::number(r.minSoc, 'f', 1) << ","
            << QString::number(r.maxSoc, 'f', 1) << ","
            << QString::number(r.savingsEur, 'f', 2) << "\n";
    }
    return true;
}

} // namespace rct
