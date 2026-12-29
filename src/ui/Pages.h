#pragma once

#include "../rct/ConfigBackupManager.h"
#include "../rct/RctTypes.h"
#include "ChartsAndFlow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimeEdit>
#include <QWidget>

namespace rct {

// 1. Live Overview Page
class OverviewPage : public QWidget {
    Q_OBJECT
public:
    explicit OverviewPage(QWidget* parent = nullptr);
    void updateSnapshot(const TelemetrySnapshot& s);
    void clearChart();

private:
    QLabel* m_pvVal = nullptr;
    QLabel* m_pvSub = nullptr;
    QLabel* m_loadVal = nullptr;
    QLabel* m_loadSub = nullptr;
    QLabel* m_batVal = nullptr;
    QLabel* m_batSub = nullptr;
    QLabel* m_gridVal = nullptr;
    QLabel* m_gridSub = nullptr;

    EnergyFlowWidget* m_flow = nullptr;
    LivePowerChart* m_chart = nullptr;

    QProgressBar* m_strABar = nullptr;
    QLabel* m_strALbl = nullptr;
    QProgressBar* m_strBBar = nullptr;
    QLabel* m_strBLbl = nullptr;
    QLabel* m_sysStatusLbl = nullptr;
};

// 2. Battery & Live 96-Cell Diagnostics Page
class BatteryCellsPage : public QWidget {
    Q_OBJECT
public:
    explicit BatteryCellsPage(QWidget* parent = nullptr);
    void updateSnapshot(const TelemetrySnapshot& s);

signals:
    void requestReadLiveCells();
    void requestExportHealthReport();

private:
    QProgressBar* m_socBar = nullptr;
    QLabel* m_bmsSummary = nullptr;
    QTableWidget* m_bmsTable = nullptr;
    QTabWidget* m_moduleTabs = nullptr;
    CellHeatmapWidget* m_heatmap = nullptr;
    QComboBox* m_heatmapMetricCombo = nullptr;
    QLabel* m_heatmapSummary = nullptr;
    QVector<CellBarChart*> m_cellCharts;
    QVector<QTableWidget*> m_cellTables;
    QVector<QLabel*> m_moduleHeaders;
};

// 3. Onboard Logger History & Event Log Page
class HistoryPage : public QWidget {
    Q_OBJECT
public:
    explicit HistoryPage(QWidget* parent = nullptr);
    void onTimeseriesLoaded(quint32 loggerOid, const QVector<TimeseriesPoint>& pts, const QString& err);
    void onEventLogLoaded(const QVector<EventLogEntry>& entries, const QString& err);

signals:
    void requestFetchTimeseries(quint32 loggerOid, qint64 endEpochSec);
    void requestFetchEventLog(qint64 endEpochSec);

private:
    void exportCsv();
    void exportJson();

    QComboBox* m_channelCombo = nullptr;
    QDateEdit* m_endDate = nullptr;
    QLabel* m_tsStatus = nullptr;
    TimeseriesChart* m_tsChart = nullptr;
    QTableWidget* m_tsTable = nullptr;
    QVector<TimeseriesPoint> m_lastPts;
    QString m_lastTitle;
    QString m_lastUnit;

    void setEventLogLoading(bool loading);

    QTableWidget* m_eventTable = nullptr;
    QLabel* m_eventStatus = nullptr;
    QPushButton* m_loadEventsBtn = nullptr;
    QPushButton* m_olderEventsBtn = nullptr;
    QVector<EventLogEntry> m_events;
    bool m_loadingOlderEvents = false;
};

// 4. Grid, 3-Phase, Thermal, Insulation & 128-Bit Faults Page
class GridInverterPage : public QWidget {
    Q_OBJECT
public:
    explicit GridInverterPage(QWidget* parent = nullptr);
    void updateSnapshot(const TelemetrySnapshot& s);

private:
    QTableWidget* m_phaseTable = nullptr;
    QTableWidget* m_energyTable = nullptr;
    QProgressBar* m_coreTempBar = nullptr;
    QProgressBar* m_sink1Bar = nullptr;
    QProgressBar* m_sink2Bar = nullptr;
    QLabel* m_isoLabel = nullptr;
    QLabel* m_netPrivacyBadge = nullptr;
    QLabel* m_netPrivacyDetails = nullptr;
    QLabel* m_faultBanner = nullptr;
    QTableWidget* m_faultTable = nullptr;
};

// 5. Structured Role-Gated Device Settings (User / Installer / Heiphoss)
class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget* parent = nullptr);
    void updateSnapshot(const TelemetrySnapshot& s);
    void setActiveRole(AccessRole role);
    void clearDirtyForOid(quint32 oid);
    void clearAllDirty();

signals:
    void requestWrite(quint32 oid, const QVariant& newValue, const QString& currentDisplay, AccessRole requiredRole);
    void requestWriteBatch(const QString& title, const QVector<BatchWriteItem>& items, AccessRole requiredRole);
    void requestSaveFlash();
    void requestElevateRole(AccessRole targetRole);
    void requestRefreshSchedules();

private:
    QTabWidget* m_tabs = nullptr;
    TelemetrySnapshot m_snap;
    AccessRole m_role = AccessRole::User;
    bool m_populating = false;

    // User widgets
    QDoubleSpinBox* m_socMinSpin = nullptr;
    QDoubleSpinBox* m_socMaxSpin = nullptr;
    QDoubleSpinBox* m_socMinIslandSpin = nullptr;
    QComboBox* m_socStrategyCombo = nullptr;
    QSlider* m_dispBrightSlider = nullptr;
    QLabel* m_dispBrightLbl = nullptr;
    QSpinBox* m_dispContrastSpin = nullptr;
    QCheckBox* m_dispRotateCheck = nullptr;

    // Installer widgets
    QWidget* m_installerContainer = nullptr;
    QFrame* m_installerLockBanner = nullptr;
    QDoubleSpinBox* m_maxSolarSpin = nullptr;
    QDoubleSpinBox* m_powerRedPctSpin = nullptr;
    QCheckBox* m_useExtPowerCheck = nullptr;
    QSpinBox* m_calibIntervalSpin = nullptr;
    QSpinBox* m_calibDaysAdvanceSpin = nullptr;
    QDoubleSpinBox* m_calibPowerSpin = nullptr;
    QDoubleSpinBox* m_calibDischargePowerSpin = nullptr;
    QDateTimeEdit* m_nextCalibDateEdit = nullptr;

    // Relay assistant widgets (io_board.*)
    QWidget* m_relayContainer = nullptr;
    QComboBox* m_relayModeCombo = nullptr;
    QComboBox* m_relayEvalCombo = nullptr;
    QDoubleSpinBox* m_relayOnWSpin = nullptr;
    QDoubleSpinBox* m_relayOffWSpin = nullptr;
    QDoubleSpinBox* m_relayOnDelaySpin = nullptr;
    QDoubleSpinBox* m_relayOffDelaySpin = nullptr;

    // Schedule editor widgets (power_mng.schedule[0..9])
    void loadSlotIntoEditor(int slotIdx);
    void syncDraftFromEditor();
    void refreshScheduleTable();
    void refreshSchedulePreview();
    void refreshTimelineWithDraft();
    void updateScheduleParamControls(ScheduleMode mode, bool preserveValue);

    QLabel* m_schedStrategyLbl = nullptr;
    QPushButton* m_schedStrategyToggleBtn = nullptr;
    ScheduleTimelineWidget* m_schedTimeline = nullptr;
    QTableWidget* m_scheduleTable = nullptr;
    QLabel* m_schedEditorTitle = nullptr;
    QCheckBox* m_schedEnabledCheck = nullptr;
    QTimeEdit* m_schedTimeEdit = nullptr;
    QComboBox* m_schedModeCombo = nullptr;
    QLabel* m_schedParamLabel = nullptr;
    QDoubleSpinBox* m_schedParamSpin = nullptr;
    QCheckBox* m_schedUseWeekdaysCheck = nullptr;
    QPushButton* m_schedDayBtns[7]{};
    QLabel* m_schedPreviewLbl = nullptr;
    QPushButton* m_schedWriteBtn = nullptr;
    QPushButton* m_schedDeleteBtn = nullptr;

    QVector<ScheduleSlot> m_schedSlots;
    ScheduleSlot m_schedDraft;
    int m_selectedSchedSlot = 0;
    bool m_schedEditorDirty = false;
    bool m_schedEditorLoading = false;

    QSet<QWidget*> m_dirtyWidgets;
    QHash<quint32, QWidget*> m_oidToWidget;

    // Heiphoss widgets
    QWidget* m_heiphossContainer = nullptr;
    QFrame* m_heiphossLockBanner = nullptr;
    QLabel* m_flashCyclesLbl = nullptr;
};

// 6. Full 895-OID Parameter Explorer & Expert Editor
class OidExplorerPage : public QWidget {
    Q_OBJECT
public:
    explicit OidExplorerPage(QWidget* parent = nullptr);
    void setActiveRole(AccessRole role);
    void onOidsRead(const QVector<OidReadResult>& results);

signals:
    void requestReadOids(const QVector<quint32>& oids);
    void requestWrite(quint32 oid, const QVariant& newValue, const QString& currentDisplay, AccessRole requiredRole);

private:
    void rebuildTable();
    void editSelectedOid();

    AccessRole m_role = AccessRole::User;
    QLineEdit* m_searchEdit = nullptr;
    QComboBox* m_groupCombo = nullptr;
    QTableWidget* m_table = nullptr;
    QPushButton* m_editBtn = nullptr;
    QLabel* m_countLbl = nullptr;
    QHash<quint32, OidReadResult> m_cache;
};

// 7. Automatic Pre-Write Backups, Full Config Snapshots & Live Communication Log
class BackupLogPage : public QWidget {
    Q_OBJECT
public:
    explicit BackupLogPage(QWidget* parent = nullptr);
    void refreshBackups();
    void refreshSnapshots();
    void setLiveSnapshot(const TelemetrySnapshot& s);
    void appendLog(const QString& level, const QString& message);

signals:
    void requestRestoreBackup(quint32 oid, const QVariant& oldValue, const QString& oldDisplay);
    void requestCaptureSnapshot(const QString& label);

private:
    void runSnapshotDiff();

    QTableWidget* m_backupTable = nullptr;
    QVector<BackupRecord> m_backups;
    QPlainTextEdit* m_logView = nullptr;

    // Full Config Snapshots & Diff
    QLineEdit* m_snapLabelEdit = nullptr;
    QComboBox* m_snapACombo = nullptr;
    QComboBox* m_snapBCombo = nullptr;
    QCheckBox* m_onlyDiffCheck = nullptr;
    QTableWidget* m_diffTable = nullptr;
    QVector<ConfigSnapshot> m_snapshots;
    QVector<ConfigDiffRow> m_lastDiffRows;
    TelemetrySnapshot m_liveSnap;
};

} // namespace rct
