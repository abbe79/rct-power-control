#pragma once

#include "../rct/RctTypes.h"
#include <QString>
#include <QVector>
#include <optional>

namespace rct {

class SnapshotManager {
public:
    static QVector<quint32> curatedConfigOids();
    static QString snapshotDir();
    static bool saveSnapshot(const ConfigSnapshot& snap, QString* savedPathOut = nullptr);
    static QVector<ConfigSnapshot> listSnapshots(const QString& dirOverride = QString());
    static std::optional<ConfigSnapshot> loadSnapshot(const QString& filePath);
    static QVector<ConfigDiffRow> diffSnapshots(const ConfigSnapshot& a, const ConfigSnapshot& b, bool onlyChanged = false);
    static ConfigSnapshot fromTelemetrySnapshot(const TelemetrySnapshot& s, const QString& label);
};

} // namespace rct
