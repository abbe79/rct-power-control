#pragma once

#include "RctTypes.h"
#include <QDateTime>
#include <QString>
#include <QVariant>
#include <QVector>

namespace rct {

struct BackupRecord {
    QString filePath;
    QString timestampIso;
    QString host;
    QString role;
    quint32 oid = 0;
    QString oidName;
    QString dataType;
    QVariant oldValue;
    QVariant newValue;
    QString oldDisplay;
    QString newDisplay;
};

class ConfigBackupManager {
public:
    static QString backupDir();
    static bool savePreWriteBackup(const BackupRecord& record, QString* savedPathOut = nullptr);
    static QVector<BackupRecord> listBackups();
};

} // namespace rct
