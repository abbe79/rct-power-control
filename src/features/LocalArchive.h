#pragma once

#include "../rct/RctTypes.h"
#include <QString>
#include <QVector>

namespace rct {

struct ArchiveDailyRecord {
    QString day;
    double pvKwh = 0.0;
    double acKwh = 0.0;
    double loadKwh = 0.0;
    double gridLoadKwh = 0.0;
    double gridFeedKwh = 0.0;
    int maxSpreadMv = 0;
    double minSoc = 0.0;
    double maxSoc = 0.0;
    double savingsEur = 0.0;
};

struct ArchiveMonthlyRecord {
    QString yearMonth;
    int days = 0;
    double pvKwh = 0.0;
    double loadKwh = 0.0;
    double gridLoadKwh = 0.0;
    double gridFeedKwh = 0.0;
    double savingsEur = 0.0;
    int maxSpreadMv = 0;
};

class LocalArchive {
public:
    LocalArchive();
    ~LocalArchive();

    static QString defaultDbPath();

    bool open(const QString& dbPath = defaultDbPath());
    void close();
    bool isOpen() const { return m_open; }
    QString dbPath() const { return m_dbPath; }
    QString lastError() const { return m_lastError; }

    bool recordSnapshot(const TelemetrySnapshot& s, const EconomicsConfig& econ, int minSampleIntervalSec = 300);

    QVector<ArchiveDailyRecord> queryDaily(const QString& fromDay = QString(), const QString& toDay = QString()) const;
    QVector<ArchiveMonthlyRecord> queryMonthly(int year = 0) const;
    QVector<int> availableYears() const;
    int totalSampleCount() const;
    bool exportDailyCsv(const QString& filePath) const;

private:
    bool ensureSchema();

    QString m_connName;
    QString m_dbPath;
    QString m_lastError;
    bool m_open = false;
    qint64 m_lastSampleEpochSec = 0;
};

} // namespace rct
