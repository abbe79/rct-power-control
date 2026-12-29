#include "Pages.h"
#include "../rct/RctRegistryData.h"
#include "../rct/RctProtocol.h"

#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QSplitter>
#include <QTextStream>
#include <QTimeZone>
#include <QVBoxLayout>
#include <cmath>
#include <cstring>

namespace rct {

static QFrame* makeKpiCard(const QString& title, QLabel** valOut, QLabel** subOut, QWidget* parent) {
    auto* frame = new QFrame(parent);
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setFrameShadow(QFrame::Raised);
    auto* lay = new QVBoxLayout(frame);
    lay->setContentsMargins(12, 10, 12, 10);
    lay->setSpacing(3);

    auto* t = new QLabel(title, frame);
    QFont tf = t->font();
    tf.setPointSizeF(9.0);
    t->setFont(tf);
    t->setEnabled(false); // muted secondary text in native KDE palette

    auto* v = new QLabel(QStringLiteral("—"), frame);
    QFont vf = v->font();
    vf.setPointSizeF(16.0);
    vf.setBold(true);
    v->setFont(vf);

    auto* s = new QLabel(QStringLiteral(" "), frame);
    QFont sf = s->font();
    sf.setPointSizeF(8.5);
    s->setFont(sf);

    lay->addWidget(t);
    lay->addWidget(v);
    lay->addWidget(s);
    *valOut = v;
    *subOut = s;
    return frame;
}

// ============================================================================
// 1. OverviewPage
// ============================================================================

OverviewPage::OverviewPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // Top KPI cards
    auto* kpiRow = new QHBoxLayout();
    kpiRow->setSpacing(10);
    kpiRow->addWidget(makeKpiCard(QStringLiteral("PV Erzeugung (DC)"), &m_pvVal, &m_pvSub, this));
    kpiRow->addWidget(makeKpiCard(QStringLiteral("Hausverbrauch"), &m_loadVal, &m_loadSub, this));
    kpiRow->addWidget(makeKpiCard(QStringLiteral("Batteriespeicher"), &m_batVal, &m_batSub, this));
    kpiRow->addWidget(makeKpiCard(QStringLiteral("Stromnetz"), &m_gridVal, &m_gridSub, this));
    root->addLayout(kpiRow);

    // Middle splitter: EnergyFlow + Live Power Chart
    auto* splitter = new QSplitter(Qt::Horizontal, this);
    auto* flowBox = new QGroupBox(QStringLiteral("Live-Energiefluss"), splitter);
    auto* flowLay = new QVBoxLayout(flowBox);
    m_flow = new EnergyFlowWidget(flowBox);
    flowLay->addWidget(m_flow);

    auto* chartBox = new QGroupBox(QStringLiteral("Live-Leistungsverlauf (Hover für Details)"), splitter);
    auto* chartLay = new QVBoxLayout(chartBox);
    m_chart = new LivePowerChart(chartBox);
    chartLay->addWidget(m_chart);

    splitter->addWidget(flowBox);
    splitter->addWidget(chartBox);
    splitter->setStretchFactor(0, 11);
    splitter->setStretchFactor(1, 10);
    root->addWidget(splitter, 1);

    // Bottom PV Strings & Quick System Health
    auto* bottomBox = new QGroupBox(QStringLiteral("PV-Strings & Anlagenstatus"), this);
    auto* bottomGrid = new QGridLayout(bottomBox);
    bottomGrid->setSpacing(8);

    m_strALbl = new QLabel(QStringLiteral("String A: —"), bottomBox);
    m_strABar = new QProgressBar(bottomBox);
    m_strABar->setRange(0, 4000);
    m_strABar->setTextVisible(false);
    m_strABar->setMaximumHeight(12);

    m_strBLbl = new QLabel(QStringLiteral("String B: —"), bottomBox);
    m_strBBar = new QProgressBar(bottomBox);
    m_strBBar->setRange(0, 4000);
    m_strBBar->setTextVisible(false);
    m_strBBar->setMaximumHeight(12);

    m_sysStatusLbl = new QLabel(QStringLiteral("Warte auf Verbindung zum Wechselrichter…"), bottomBox);

    bottomGrid->addWidget(m_strALbl, 0, 0);
    bottomGrid->addWidget(m_strABar, 0, 1);
    bottomGrid->addWidget(m_strBLbl, 0, 2);
    bottomGrid->addWidget(m_strBBar, 0, 3);
    bottomGrid->addWidget(m_sysStatusLbl, 1, 0, 1, 4);
    bottomGrid->setColumnStretch(1, 1);
    bottomGrid->setColumnStretch(3, 1);
    root->addWidget(bottomBox);
}

void OverviewPage::clearChart() {
    m_chart->clear();
}

void OverviewPage::updateSnapshot(const TelemetrySnapshot& s) {
    const float pvW = s.pvTotalPower();
    m_pvVal->setText(formatPowerW(pvW));
    m_pvSub->setText(QStringLiteral("Heute %1 · Gesamt %2").arg(formatEnergyKwh(s.pvDayTotalKwh()), formatEnergyKwh(s.ePvTotal)));

    m_loadVal->setText(formatPowerW(s.loadPowerSum));
    m_loadSub->setText(QStringLiteral("Heute %1 · Autarkie %2 %").arg(formatEnergyKwh(s.eLoadDay)).arg(s.autarkyTotalPct(), 0, 'f', 1));

    const QString batMode = s.batteryPower < -15.0f ? QStringLiteral("Lädt")
                          : (s.batteryPower > 15.0f ? QStringLiteral("Entlädt") : QStringLiteral("Bereit"));
    m_batVal->setText(QStringLiteral("%1 % (%2)").arg(s.batterySocPct, 0, 'f', 1).arg(formatPowerW(std::abs(s.batteryPower))));
    m_batSub->setText(QStringLiteral("%1 · %2 V · %3 °C · SOH %4 %")
        .arg(batMode).arg(s.batteryVoltage, 0, 'f', 1).arg(s.batteryTempC, 0, 'f', 1).arg(s.batterySohPct, 0, 'f', 0));

    const QString gridDir = s.gridPowerSum > 15.0f ? QStringLiteral("Bezug")
                          : (s.gridPowerSum < -15.0f ? QStringLiteral("Einspeisung") : QStringLiteral("Ausgeglichen"));
    m_gridVal->setText(formatPowerW(s.gridPowerSum, true));
    m_gridSub->setText(QStringLiteral("%1 · %2 Hz · Bezug heute %3")
        .arg(gridDir).arg(s.gridFreqHz, 0, 'f', 2).arg(formatEnergyKwh(s.eGridLoadDay)));

    m_flow->setSnapshot(s);
    m_chart->addSample(PowerPoint{s.updatedAtMs, pvW, s.loadPowerSum, s.batteryPower, s.gridPowerSum});

    const int maxStr = qMax(1000, static_cast<int>(s.maxSolarWp * 0.55f));
    m_strABar->setRange(0, maxStr);
    m_strABar->setValue(qBound(0, static_cast<int>(s.pvAPower), maxStr));
    m_strALbl->setText(QStringLiteral("String A: %1 (%2 V)").arg(formatPowerW(s.pvAPower)).arg(s.pvAVoltage, 0, 'f', 0));

    m_strBBar->setRange(0, maxStr);
    m_strBBar->setValue(qBound(0, static_cast<int>(s.pvBPower), maxStr));
    m_strBLbl->setText(QStringLiteral("String B: %1 (%2 V)").arg(formatPowerW(s.pvBPower)).arg(s.pvBVoltage, 0, 'f', 0));

    const QString faultTxt = s.activeFaults.isEmpty()
        ? QStringLiteral("0 aktive Störungen")
        : QStringLiteral("%1 aktive Störung(en)!").arg(s.activeFaults.size());
    m_sysStatusLbl->setText(
        QStringLiteral("Status: %1  |  WR Kern: %2 °C  |  Isolation Riso: %3 MΩ (Min %4 MΩ)  |  Limit: %5 % (%6)  |  %7")
            .arg(s.inverterStateLabel)
            .arg(s.tempCoreC, 0, 'f', 1)
            .arg(s.isoRisoMOhm, 0, 'f', 2)
            .arg(s.isoRminMOhm, 0, 'f', 2)
            .arg(s.powerReductionRatio * 100.0f, 0, 'f', 0)
            .arg(formatPowerW(s.maxGridFeedW), faultTxt));
}

// ============================================================================
// 2. BatteryCellsPage (BMS + Live 24-cell voltage/temp/resistance per module!)
// ============================================================================

BatteryCellsPage::BatteryCellsPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // Top BMS Summary
    auto* bmsBox = new QGroupBox(QStringLiteral("Batteriespeicher & BMS"), this);
    auto* bmsLay = new QVBoxLayout(bmsBox);

    auto* topBar = new QHBoxLayout();
    m_socBar = new QProgressBar(bmsBox);
    m_socBar->setRange(0, 1000);
    m_socBar->setFormat(QStringLiteral("SOC: —"));
    m_socBar->setMinimumHeight(24);
    auto* readCellsBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                         QStringLiteral("Live-Zellen lesen"), bmsBox);
    connect(readCellsBtn, &QPushButton::clicked, this, &BatteryCellsPage::requestReadLiveCells);
    auto* reportBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("application-pdf")),
                                      QStringLiteral("Gesundheitsbericht (PDF/HTML)…"), bmsBox);
    connect(reportBtn, &QPushButton::clicked, this, &BatteryCellsPage::requestExportHealthReport);
    topBar->addWidget(m_socBar, 1);
    topBar->addWidget(readCellsBtn);
    topBar->addWidget(reportBtn);
    bmsLay->addLayout(topBar);

    m_bmsSummary = new QLabel(QStringLiteral("—"), bmsBox);
    bmsLay->addWidget(m_bmsSummary);

    m_bmsTable = new QTableWidget(2, 6, bmsBox);
    m_bmsTable->setHorizontalHeaderLabels({
        QStringLiteral("Spannung / Strom"), QStringLiteral("Temperatur"), QStringLiteral("SOH / Zyklen"),
        QStringLiteral("Wirkungsgrad / Kapazität"), QStringLiteral("SOC Min / Max / Insel"), QStringLiteral("Nächste Kalibrierung")
    });
    m_bmsTable->verticalHeader()->setVisible(false);
    m_bmsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_bmsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_bmsTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_bmsTable->setFixedHeight(102);
    bmsLay->addWidget(m_bmsTable);
    root->addWidget(bmsBox);

    // Tab container: Index 0 = 96-cell Heatmap overview, then Modul #1..#N tabs
    m_moduleTabs = new QTabWidget(this);
    auto* hmTab = new QWidget(m_moduleTabs);
    auto* hmLay = new QVBoxLayout(hmTab);
    auto* hmBar = new QHBoxLayout();
    hmBar->addWidget(new QLabel(QStringLiteral("Messgröße:"), hmTab));
    m_heatmapMetricCombo = new QComboBox(hmTab);
    m_heatmapMetricCombo->addItem(QStringLiteral("Zellspannung (mV)"), static_cast<int>(CellHeatmapWidget::Metric::VoltageMv));
    m_heatmapMetricCombo->addItem(QStringLiteral("Temperatur (°C)"), static_cast<int>(CellHeatmapWidget::Metric::TempC));
    m_heatmapMetricCombo->addItem(QStringLiteral("Innenwiderstand (mΩ)"), static_cast<int>(CellHeatmapWidget::Metric::ResistanceMOhm));
    hmBar->addWidget(m_heatmapMetricCombo);
    m_heatmapSummary = new QLabel(QStringLiteral("Alle Module im Überblick — Ausreißer werden weiß/schwarz umrandet."), hmTab);
    hmBar->addSpacing(12);
    hmBar->addWidget(m_heatmapSummary, 1);
    hmLay->addLayout(hmBar);
    m_heatmap = new CellHeatmapWidget(hmTab);
    hmLay->addWidget(m_heatmap, 1);
    connect(m_heatmapMetricCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        m_heatmap->setMetric(static_cast<CellHeatmapWidget::Metric>(m_heatmapMetricCombo->itemData(idx).toInt()));
    });
    m_moduleTabs->addTab(hmTab, QIcon::fromTheme(QStringLiteral("view-grid")), QStringLiteral("96-Zellen-Heatmap (Alle)"));
    root->addWidget(m_moduleTabs, 1);
}

void BatteryCellsPage::updateSnapshot(const TelemetrySnapshot& s) {
    m_socBar->setValue(static_cast<int>(s.batterySocPct * 10.0f));
    m_socBar->setFormat(QStringLiteral("Ladezustand (SOC): %1 %  |  %2  |  %3")
        .arg(s.batterySocPct, 0, 'f', 1)
        .arg(s.batteryStatusLabel, formatPowerW(s.batteryPower, true)));

    m_bmsSummary->setText(QStringLiteral("BMS Seriennummer: %1  ·  Firmware: %2  ·  Geladen: %3  ·  Entladen: %4  ·  Strategie: %5")
        .arg(s.bmsSerial).arg(s.bmsSwVersion)
        .arg(formatEnergyKwh(s.batteryStoredKwh), formatEnergyKwh(s.batteryUsedKwh), s.socStrategyLabel));

    const int calibDays = s.daysUntilCalibration();
    const QString calibStr = s.batteryNextCalibEpoch > 0
        ? (calibDays >= 0
            ? QStringLiteral("%1 (in %2 d)").arg(QDateTime::fromSecsSinceEpoch(s.batteryNextCalibEpoch).toString(QStringLiteral("dd.MM.yyyy"))).arg(calibDays)
            : QDateTime::fromSecsSinceEpoch(s.batteryNextCalibEpoch).toString(QStringLiteral("dd.MM.yyyy")))
        : QStringLiteral("—");
    const int totalCells = qMax(1, s.modules.size()) * 24;
    const float nomKwh = s.batteryAhCapacity * (totalCells * 3.2f) / 1000.0f;

    auto setCell = [&](int row, int col, const QString& txt) {
        auto* item = m_bmsTable->item(row, col);
        if (!item) { item = new QTableWidgetItem(); m_bmsTable->setItem(row, col, item); }
        item->setText(txt);
    };
    setCell(0, 0, QStringLiteral("%1 V · %2 A").arg(s.batteryVoltage, 0, 'f', 1).arg(s.batteryCurrent, 0, 'f', 2));
    setCell(1, 0, QStringLiteral("Grenzen %1–%2 V").arg(s.batteryMinDischargeV, 0, 'f', 0).arg(s.batteryMaxChargeV, 0, 'f', 0));
    setCell(0, 1, QStringLiteral("%1 °C").arg(s.batteryTempC, 0, 'f', 1));
    setCell(1, 1, QStringLiteral("Steller: %1 °C").arg(s.tempSink2C, 0, 'f', 1));
    setCell(0, 2, QStringLiteral("%1 % · %2 Zyklen").arg(s.batterySohPct, 0, 'f', 0).arg(s.batteryCycles));
    setCell(1, 2, QStringLiteral("%1 Module (%2 Zellen)").arg(s.modules.size()).arg(totalCells));
    setCell(0, 3, QStringLiteral("%1 %").arg(s.batteryEfficiencyPct, 0, 'f', 1));
    setCell(1, 3, QStringLiteral("%1 Ah (~%2 kWh)").arg(s.batteryAhCapacity, 0, 'f', 2).arg(nomKwh, 0, 'f', 2));
    setCell(0, 4, QStringLiteral("%1 % / %2 % / %3 %").arg(s.batterySocMinPct, 0, 'f', 0).arg(s.batterySocMaxPct, 0, 'f', 0).arg(s.batterySocMinIslandPct, 0, 'f', 0));
    setCell(1, 4, QStringLiteral("Ziel-SOC: %1 %").arg(s.batterySocTargetPct, 0, 'f', 0));
    setCell(0, 5, calibStr);
    setCell(1, 5, QStringLiteral("Intervall: %1 Tage").arg(s.batteryCalibIntervalDays));

    // Update heatmap across all installed modules
    m_heatmap->setModules(s.modules);
    const int globalSpread = s.maxCellSpreadMv();
    m_heatmapSummary->setText(QStringLiteral("Aktive Module: %1 (%2 Zellen)  ·  Max. Modul-Spread: Δ %3 mV%4")
        .arg(s.modules.size()).arg(s.modules.size() * 24).arg(globalSpread)
        .arg(globalSpread > 35 ? QStringLiteral("  ⚠ Drift prüfen!") : QStringLiteral("  ✓ Ausgeglichen")));

    // Ensure per-module tabs match installed module count (offset +1 because tab 0 is the 96-cell heatmap)
    while (m_cellCharts.size() < s.modules.size()) {
        const int idx = m_cellCharts.size();
        auto* tab = new QWidget(m_moduleTabs);
        auto* lay = new QVBoxLayout(tab);
        lay->setSpacing(8);

        auto* hdr = new QLabel(tab);
        auto* chart = new CellBarChart(tab);
        auto* tbl = new QTableWidget(24, 5, tab);
        tbl->setHorizontalHeaderLabels({
            QStringLiteral("Zelle"), QStringLiteral("Live-Spannung"), QStringLiteral("Live-Temp."),
            QStringLiteral("Innenwiderstand"), QStringLiteral("Status")
        });
        tbl->verticalHeader()->setVisible(false);
        tbl->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
        tbl->setAlternatingRowColors(true);

        auto* split = new QSplitter(Qt::Vertical, tab);
        split->addWidget(chart);
        split->addWidget(tbl);
        split->setStretchFactor(0, 3);
        split->setStretchFactor(1, 2);

        lay->addWidget(hdr);
        lay->addWidget(split, 1);

        m_moduleHeaders.append(hdr);
        m_cellCharts.append(chart);
        m_cellTables.append(tbl);
        m_moduleTabs->addTab(tab, QStringLiteral("Modul #%1").arg(idx + 1));
    }

    for (int i = 0; i < s.modules.size() && i < m_cellCharts.size(); ++i) {
        const auto& m = s.modules[i];
        m_moduleTabs->setTabText(i + 1, QStringLiteral("Modul #%1 (%2 Zyklen)").arg(m.index + 1).arg(m.cycles));
        m_moduleHeaders[i]->setText(
            QStringLiteral("Seriennummer: %1  ·  Firmware: %2  ·  Hist. Zellspannung: %3 V (Z%4) – %5 V (Z%6)  ·  Hist. Temp.: %7 – %8 °C")
                .arg(m.serialNumber).arg(m.swVersion)
                .arg(m.histUMin, 0, 'f', 3).arg(m.histUMinCell)
                .arg(m.histUMax, 0, 'f', 3).arg(m.histUMaxCell)
                .arg(m.histTMin, 0, 'f', 0).arg(m.histTMax, 0, 'f', 0));

        m_cellCharts[i]->setCells(m.liveCells);
        auto* tbl = m_cellTables[i];
        tbl->setRowCount(m.liveCells.size());
        for (int c = 0; c < m.liveCells.size(); ++c) {
            const auto& cell = m.liveCells[c];
            tbl->setItem(c, 0, new QTableWidgetItem(QStringLiteral("Zelle #%1").arg(cell.cellIndex + 1)));
            tbl->setItem(c, 1, new QTableWidgetItem(QStringLiteral("%1 mV (%2 V)").arg(cell.voltageMv).arg(cell.voltageMv / 1000.0, 0, 'f', 3)));
            tbl->setItem(c, 2, new QTableWidgetItem(QStringLiteral("%1 °C").arg(cell.tempC)));
            tbl->setItem(c, 3, new QTableWidgetItem(QStringLiteral("%1 mΩ").arg(cell.resistanceMOhm, 0, 'f', 2)));
            tbl->setItem(c, 4, new QTableWidgetItem(cell.status == 0 ? QStringLiteral("OK") : QStringLiteral("0x%1").arg(cell.status, 2, 16, QLatin1Char('0')).toUpper()));
        }
    }
}

// ============================================================================
// 3. HistoryPage (WR Onboard Logger Timeseries + Event Log + CSV/JSON Export)
// ============================================================================

struct LoggerChannelDef {
    QString label;
    QString oidName;
    QString unit;
    bool barMode;
};

static const QVector<LoggerChannelDef>& loggerChannels() {
    static const QVector<LoggerChannelDef> kCh = {
        {QStringLiteral("Minuten – PV String A (Wh)"), QStringLiteral("logger.minutes_ea_log_ts"), QStringLiteral("Wh"), false},
        {QStringLiteral("Minuten – PV String B (Wh)"), QStringLiteral("logger.minutes_eb_log_ts"), QStringLiteral("Wh"), false},
        {QStringLiteral("Minuten – WR AC Erzeugung (Wh)"), QStringLiteral("logger.minutes_eac_log_ts"), QStringLiteral("Wh"), false},
        {QStringLiteral("Minuten – Hausverbrauch (Wh)"), QStringLiteral("logger.minutes_eload_log_ts"), QStringLiteral("Wh"), false},
        {QStringLiteral("Minuten – Netzbezug (Wh)"), QStringLiteral("logger.minutes_egrid_load_log_ts"), QStringLiteral("Wh"), false},
        {QStringLiteral("Minuten – Netzeinspeisung (Wh)"), QStringLiteral("logger.minutes_egrid_feed_log_ts"), QStringLiteral("Wh"), false},
        {QStringLiteral("Minuten – Batterie SOC (%)"), QStringLiteral("logger.minutes_soc_log_ts"), QStringLiteral("%"), false},
        {QStringLiteral("Minuten – Batterietemperatur (°C)"), QStringLiteral("logger.minutes_temp_bat_log_ts"), QStringLiteral("°C"), false},
        {QStringLiteral("Minuten – Netzspannung L1 (V)"), QStringLiteral("logger.minutes_ul1_log_ts"), QStringLiteral("V"), false},
        {QStringLiteral("Tage – PV String A (Wh)"), QStringLiteral("logger.day_ea_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Tage – PV String B (Wh)"), QStringLiteral("logger.day_eb_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Tage – WR AC Erzeugung (Wh)"), QStringLiteral("logger.day_eac_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Tage – Hausverbrauch (Wh)"), QStringLiteral("logger.day_eload_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Tage – Netzbezug (Wh)"), QStringLiteral("logger.day_egrid_load_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Tage – Netzeinspeisung (Wh)"), QStringLiteral("logger.day_egrid_feed_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Monate – WR AC Erzeugung (Wh)"), QStringLiteral("logger.month_eac_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Monate – Hausverbrauch (Wh)"), QStringLiteral("logger.month_eload_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Monate – Netzbezug (Wh)"), QStringLiteral("logger.month_egrid_load_log_ts"), QStringLiteral("Wh"), true},
        {QStringLiteral("Jahre – WR AC Erzeugung (Wh)"), QStringLiteral("logger.year_eac_log_ts"), QStringLiteral("Wh"), true},
    };
    return kCh;
}

HistoryPage::HistoryPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);

    auto* tabs = new QTabWidget(this);

    // Tab A: Timeseries Logger
    auto* tsTab = new QWidget(tabs);
    auto* tsLay = new QVBoxLayout(tsTab);
    auto* ctrl = new QHBoxLayout();
    m_channelCombo = new QComboBox(tsTab);
    for (const auto& c : loggerChannels()) {
        m_channelCombo->addItem(c.label);
    }
    m_endDate = new QDateEdit(QDate::currentDate(), tsTab);
    m_endDate->setCalendarPopup(true);
    m_endDate->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));

    auto* loadBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("download")), QStringLiteral("Aus Wechselrichter laden"), tsTab);
    auto* csvBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("document-export")), QStringLiteral("CSV Export"), tsTab);
    auto* jsonBtn = new QPushButton(QStringLiteral("JSON Export"), tsTab);

    connect(loadBtn, &QPushButton::clicked, this, [this] {
        const auto& def = loggerChannels().at(m_channelCombo->currentIndex());
        const RctOidInfo* info = findOidByName(def.oidName);
        if (!info) return;
        m_lastTitle = def.label;
        m_lastUnit = def.unit;
        m_tsStatus->setText(QStringLiteral("Lade %1 vom Wechselrichter…").arg(def.label));
        const qint64 endEpoch = QDateTime(m_endDate->date(), QTime(23, 59, 59), QTimeZone(0)).toSecsSinceEpoch();
        emit requestFetchTimeseries(info->id, endEpoch);
    });
    connect(csvBtn, &QPushButton::clicked, this, &HistoryPage::exportCsv);
    connect(jsonBtn, &QPushButton::clicked, this, &HistoryPage::exportJson);

    ctrl->addWidget(new QLabel(QStringLiteral("Kanal:"), tsTab));
    ctrl->addWidget(m_channelCombo, 1);
    ctrl->addWidget(new QLabel(QStringLiteral("Bis Datum:"), tsTab));
    ctrl->addWidget(m_endDate);
    ctrl->addWidget(loadBtn);
    ctrl->addWidget(csvBtn);
    ctrl->addWidget(jsonBtn);
    tsLay->addLayout(ctrl);

    m_tsStatus = new QLabel(QStringLiteral("Bereit. Daten werden direkt aus dem internen Ringspeicher des Wechselrichters gelesen."), tsTab);
    tsLay->addWidget(m_tsStatus);

    auto* split = new QSplitter(Qt::Vertical, tsTab);
    m_tsChart = new TimeseriesChart(split);
    m_tsTable = new QTableWidget(0, 2, split);
    m_tsTable->setHorizontalHeaderLabels({QStringLiteral("Zeitstempel (WR)"), QStringLiteral("Wert")});
    m_tsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_tsTable->verticalHeader()->setVisible(false);
    m_tsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tsTable->setAlternatingRowColors(true);
    split->addWidget(m_tsChart);
    split->addWidget(m_tsTable);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    tsLay->addWidget(split, 1);
    tabs->addTab(tsTab, QStringLiteral("Zeitreihen & Verläufe"));

    // Tab B: Event / Error History
    auto* evTab = new QWidget(tabs);
    auto* evLay = new QVBoxLayout(evTab);
    auto* evCtrl = new QHBoxLayout();
    auto* loadEvBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                      QStringLiteral("Ereignis- & Fehlerhistorie laden"), evTab);
    m_eventStatus = new QLabel(QStringLiteral("Liest logger.error_log_time_stamp direkt aus dem Wechselrichter."), evTab);
    m_loadEventsBtn = loadEvBtn;
    m_olderEventsBtn = new QPushButton(QStringLiteral("Ältere laden"), evTab);
    m_olderEventsBtn->setEnabled(false);
    connect(m_loadEventsBtn, &QPushButton::clicked, this, [this] {
        m_loadingOlderEvents = false;
        setEventLogLoading(true);
        m_eventStatus->setText(QStringLiteral("Lade Ereignis-Log…"));
        const QDateTime nowLocal = QDateTime::currentDateTime();
        emit requestFetchEventLog(nowLocal.toSecsSinceEpoch() + nowLocal.offsetFromUtc() + 3600);
    });
    connect(m_olderEventsBtn, &QPushButton::clicked, this, [this] {
        if (m_events.isEmpty()) return;
        m_loadingOlderEvents = true;
        setEventLogLoading(true);
        m_eventStatus->setText(QStringLiteral("Lade ältere Einträge…"));
        // Not minus 1: that would skip further entries of the same second. mergeEventLog() drops the duplicates.
        emit requestFetchEventLog(m_events.last().timestampSec);
    });
    evCtrl->addWidget(m_loadEventsBtn);
    evCtrl->addWidget(m_olderEventsBtn);
    evCtrl->addWidget(m_eventStatus, 1);
    evLay->addLayout(evCtrl);

    m_eventTable = new QTableWidget(0, 5, evTab);
    m_eventTable->setHorizontalHeaderLabels({
        QStringLiteral("Zeitpunkt"), QStringLiteral("Typ"), QStringLiteral("OID / Beginn / Ende"),
        QStringLiteral("Element 3"), QStringLiteral("Element 4")
    });
    m_eventTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_eventTable->verticalHeader()->setVisible(false);
    m_eventTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_eventTable->setAlternatingRowColors(true);
    evLay->addWidget(m_eventTable, 1);
    tabs->addTab(evTab, QStringLiteral("Ereignis- & Fehlerhistorie"));

    root->addWidget(tabs);
}

void HistoryPage::onTimeseriesLoaded(quint32, const QVector<TimeseriesPoint>& pts, const QString& err) {
    if (!err.isEmpty()) {
        m_tsStatus->setText(QStringLiteral("Fehler: %1").arg(err));
        return;
    }
    const auto& def = loggerChannels().at(m_channelCombo->currentIndex());
    m_lastPts = pts;
    m_tsStatus->setText(QStringLiteral("Geladen: %1 Datenpunkte für „%2“.").arg(pts.size()).arg(m_lastTitle));
    m_tsChart->setSeries(m_lastTitle, m_lastUnit, pts, def.barMode);

    m_tsTable->setRowCount(pts.size());
    for (int i = 0; i < pts.size(); ++i) {
        const auto& pt = pts[pts.size() - 1 - i]; // newest first
        m_tsTable->setItem(i, 0, new QTableWidgetItem(QDateTime::fromSecsSinceEpoch(pt.epochSec, QTimeZone(0)).toString(QStringLiteral("dd.MM.yyyy HH:mm"))));
        m_tsTable->setItem(i, 1, new QTableWidgetItem(QStringLiteral("%1 %2").arg(pt.value, 0, 'f', 2).arg(m_lastUnit)));
    }
}

void HistoryPage::setEventLogLoading(bool loading) {
    m_loadEventsBtn->setEnabled(!loading);
    m_olderEventsBtn->setEnabled(!loading && !m_events.isEmpty());
}

void HistoryPage::onEventLogLoaded(const QVector<EventLogEntry>& entries, const QString& err) {
    if (!err.isEmpty()) {
        setEventLogLoading(false);
        m_eventStatus->setText(QStringLiteral("Fehler: %1").arg(err));
        return;
    }
    auto formatEventVal = [](quint32 raw, const RctOidInfo* oidInfo, bool isParamChange) -> QString {
        if (isParamChange) {
            float f = 0.0f;
            std::memcpy(&f, &raw, 4);
            if (oidInfo && oidInfo->responseType == RctDataType::Float) {
                return QStringLiteral("%1 (0x%2)").arg(f, 0, 'g', 7).arg(raw, 8, 16, QLatin1Char('0'));
            }
            if (!oidInfo && std::isfinite(f) && (raw == 0 || (std::fabs(f) >= 1e-4f && std::fabs(f) <= 1e7f))) {
                return QStringLiteral("0x%1 (u32=%2 / f=%3)").arg(raw, 8, 16, QLatin1Char('0')).arg(raw).arg(f, 0, 'g', 7);
            }
        }
        return QStringLiteral("0x%1 (%2)").arg(raw, 8, 16, QLatin1Char('0')).arg(raw);
    };

    if (m_loadingOlderEvents && entries.isEmpty()) {
        // A complete answer repeats at least the entry whose timestamp was asked for
        setEventLogLoading(false);
        m_eventStatus->setText(QStringLiteral("Fehler: Unvollständige Antwort, bitte erneut versuchen."));
        return;
    }
    const qsizetype before = m_loadingOlderEvents ? m_events.size() : 0;
    m_events = m_loadingOlderEvents ? RctProtocol::mergeEventLog(m_events, entries) : entries;
    setEventLogLoading(false);
    if (m_loadingOlderEvents && m_events.size() == before) {
        m_olderEventsBtn->setEnabled(false);
        m_eventStatus->setText(QStringLiteral("%1 Ereigniseinträge geladen, keine älteren vorhanden.").arg(m_events.size()));
        return;
    }
    m_eventStatus->setText(QStringLiteral("%1 Ereigniseinträge geladen.").arg(m_events.size()));
    m_eventTable->setRowCount(m_events.size());
    for (int i = 0; i < m_events.size(); ++i) {
        const auto& e = m_events[i];
        const QString ts = QDateTime::fromSecsSinceEpoch(e.timestampSec, QTimeZone(0)).toString(QStringLiteral("dd.MM.yyyy HH:mm:ss"));
        const bool isParamChange = (e.entryType == EventLogEntry::kParameterChanged);
        const RctOidInfo* oid2 = isParamChange ? findOidById(e.elem2) : nullptr;
        m_eventTable->setItem(i, 0, new QTableWidgetItem(ts));
        m_eventTable->setItem(i, 1, new QTableWidgetItem(RctProtocol::eventTypeLabel(e.entryType)));
        m_eventTable->setItem(i, 2, new QTableWidgetItem(RctProtocol::eventElement2Label(e)));
        m_eventTable->setItem(i, 3, new QTableWidgetItem(formatEventVal(e.elem3, oid2, isParamChange)));
        m_eventTable->setItem(i, 4, new QTableWidgetItem(formatEventVal(e.elem4, oid2, isParamChange)));
    }
}

void HistoryPage::exportCsv() {
    if (m_lastPts.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("CSV Export"), QStringLiteral("Bitte zuerst eine Zeitreihe laden."));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Zeitreihe als CSV speichern"),
                                                      QStringLiteral("rct_logger.csv"), QStringLiteral("CSV (*.csv)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return;
    QTextStream out(&f);
    out << "timestamp_utc,epoch_sec,value,unit\n";
    for (const auto& pt : m_lastPts) {
        out << QDateTime::fromSecsSinceEpoch(pt.epochSec, QTimeZone(0)).toString(Qt::ISODate)
            << "," << pt.epochSec << "," << pt.value << "," << m_lastUnit << "\n";
    }
    m_tsStatus->setText(QStringLiteral("Exportiert nach %1").arg(path));
}

void HistoryPage::exportJson() {
    if (m_lastPts.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("JSON Export"), QStringLiteral("Bitte zuerst eine Zeitreihe laden."));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Zeitreihe als JSON speichern"),
                                                      QStringLiteral("rct_logger.json"), QStringLiteral("JSON (*.json)"));
    if (path.isEmpty()) return;
    QJsonArray arr;
    for (const auto& pt : m_lastPts) {
        QJsonObject o;
        o[QStringLiteral("timestamp")] = QDateTime::fromSecsSinceEpoch(pt.epochSec, QTimeZone(0)).toString(Qt::ISODate);
        o[QStringLiteral("epoch_sec")] = pt.epochSec;
        o[QStringLiteral("value")] = pt.value;
        arr.append(o);
    }
    QJsonObject rootObj;
    rootObj[QStringLiteral("channel")] = m_lastTitle;
    rootObj[QStringLiteral("unit")] = m_lastUnit;
    rootObj[QStringLiteral("points")] = arr;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(rootObj).toJson(QJsonDocument::Indented));
        m_tsStatus->setText(QStringLiteral("Exportiert nach %1").arg(path));
    }
}

// ============================================================================
// 4. GridInverterPage
// ============================================================================

GridInverterPage::GridInverterPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // 3-Phase Table
    auto* phaseBox = new QGroupBox(QStringLiteral("3-Phasen Live-Messwerte"), this);
    auto* pLay = new QVBoxLayout(phaseBox);
    m_phaseTable = new QTableWidget(4, 6, phaseBox);
    m_phaseTable->setHorizontalHeaderLabels({
        QStringLiteral("Phase"), QStringLiteral("Netzspannung"), QStringLiteral("Netzfrequenz"),
        QStringLiteral("WR AC-Abgabe"), QStringLiteral("Hausverbrauch"), QStringLiteral("Netz (+Bezug / -Einsp.)")
    });
    m_phaseTable->verticalHeader()->setVisible(false);
    m_phaseTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_phaseTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_phaseTable->setAlternatingRowColors(true);
    m_phaseTable->setMaximumHeight(155);
    pLay->addWidget(m_phaseTable);
    root->addWidget(phaseBox);

    auto* midRow = new QHBoxLayout();
    midRow->setSpacing(10);

    // Energy Totals
    auto* energyBox = new QGroupBox(QStringLiteral("Energiebilanzen (kWh / MWh)"), this);
    auto* eLay = new QVBoxLayout(energyBox);
    m_energyTable = new QTableWidget(5, 5, energyBox);
    m_energyTable->setHorizontalHeaderLabels({
        QStringLiteral("Zähler"), QStringLiteral("Heute"), QStringLiteral("Monat"),
        QStringLiteral("Jahr"), QStringLiteral("Gesamt")
    });
    m_energyTable->verticalHeader()->setVisible(false);
    m_energyTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_energyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_energyTable->setAlternatingRowColors(true);
    eLay->addWidget(m_energyTable);
    midRow->addWidget(energyBox, 3);

    // Thermal & Insulation
    auto* thermBox = new QGroupBox(QStringLiteral("Temperaturen & Isolationsprüfung"), this);
    auto* tForm = new QFormLayout(thermBox);
    m_coreTempBar = new QProgressBar(thermBox);
    m_coreTempBar->setRange(0, 85);
    m_sink1Bar = new QProgressBar(thermBox);
    m_sink1Bar->setRange(0, 80);
    m_sink2Bar = new QProgressBar(thermBox);
    m_sink2Bar->setRange(0, 80);
    m_isoLabel = new QLabel(QStringLiteral("—"), thermBox);
    m_isoLabel->setWordWrap(true);
    tForm->addRow(QStringLiteral("WR Kern:"), m_coreTempBar);
    tForm->addRow(QStringLiteral("Kühlkörper:"), m_sink1Bar);
    tForm->addRow(QStringLiteral("Batterie-Steller:"), m_sink2Bar);
    tForm->addRow(QStringLiteral("Isolation:"), m_isoLabel);
    midRow->addWidget(thermBox, 2);

    root->addLayout(midRow, 1);

    // Network & Privacy Check
    auto* netBox = new QGroupBox(QStringLiteral("Netzwerk & Datenschutz (WLAN / LAN / Remote-Service-Tunnel)"), this);
    auto* netLay = new QHBoxLayout(netBox);
    m_netPrivacyBadge = new QLabel(QStringLiteral("—"), netBox);
    QFont nb = m_netPrivacyBadge->font();
    nb.setBold(true);
    m_netPrivacyBadge->setFont(nb);
    m_netPrivacyDetails = new QLabel(QStringLiteral("Warte auf Netzwerkstatus…"), netBox);
    m_netPrivacyDetails->setWordWrap(true);
    netLay->addWidget(m_netPrivacyBadge);
    netLay->addSpacing(16);
    netLay->addWidget(m_netPrivacyDetails, 1);
    root->addWidget(netBox);

    // Active 128-Bit Faults
    auto* faultBox = new QGroupBox(QStringLiteral("Aktive Fehlerdiagnose (128-Bit Register fault[0..3].flt)"), this);
    auto* fLay = new QVBoxLayout(faultBox);
    m_faultBanner = new QLabel(QStringLiteral("Keine aktiven Störungen."), faultBox);
    QFont fb = m_faultBanner->font();
    fb.setBold(true);
    m_faultBanner->setFont(fb);
    m_faultTable = new QTableWidget(0, 2, faultBox);
    m_faultTable->setHorizontalHeaderLabels({QStringLiteral("Fehler-Bit"), QStringLiteral("Beschreibung")});
    m_faultTable->horizontalHeader()->setStretchLastSection(true);
    m_faultTable->verticalHeader()->setVisible(false);
    m_faultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_faultTable->setMaximumHeight(110);
    fLay->addWidget(m_faultBanner);
    fLay->addWidget(m_faultTable);
    root->addWidget(faultBox);
}

void GridInverterPage::updateSnapshot(const TelemetrySnapshot& s) {
    auto setP = [&](int r, const QString& ph, const QString& u, const QString& f, float ac, float ld, float gr) {
        m_phaseTable->setItem(r, 0, new QTableWidgetItem(ph));
        m_phaseTable->setItem(r, 1, new QTableWidgetItem(u));
        m_phaseTable->setItem(r, 2, new QTableWidgetItem(f));
        m_phaseTable->setItem(r, 3, new QTableWidgetItem(formatPowerW(ac)));
        m_phaseTable->setItem(r, 4, new QTableWidgetItem(formatPowerW(ld, true)));
        m_phaseTable->setItem(r, 5, new QTableWidgetItem(formatPowerW(gr, true)));
    };
    setP(0, QStringLiteral("L1"), QStringLiteral("%1 V").arg(s.gridVoltageL1, 0, 'f', 1), QStringLiteral("%1 Hz").arg(s.gridFreqL1, 0, 'f', 2), s.acPowerL1, s.loadPowerL1, s.gridPowerL1);
    setP(1, QStringLiteral("L2"), QStringLiteral("%1 V").arg(s.gridVoltageL2, 0, 'f', 1), QStringLiteral("%1 Hz").arg(s.gridFreqL2, 0, 'f', 2), s.acPowerL2, s.loadPowerL2, s.gridPowerL2);
    setP(2, QStringLiteral("L3"), QStringLiteral("%1 V").arg(s.gridVoltageL3, 0, 'f', 1), QStringLiteral("%1 Hz").arg(s.gridFreqL3, 0, 'f', 2), s.acPowerL3, s.loadPowerL3, s.gridPowerL3);
    setP(3, QStringLiteral("Summe / Ø"), QStringLiteral("—"), QStringLiteral("%1 Hz").arg(s.gridFreqHz, 0, 'f', 3), s.acPowerSum, s.loadPowerSum, s.gridPowerSum);

    auto setE = [&](int r, const QString& name, float d, float m, float y, float t) {
        m_energyTable->setItem(r, 0, new QTableWidgetItem(name));
        m_energyTable->setItem(r, 1, new QTableWidgetItem(formatEnergyKwh(d)));
        m_energyTable->setItem(r, 2, new QTableWidgetItem(formatEnergyKwh(m)));
        m_energyTable->setItem(r, 3, new QTableWidgetItem(formatEnergyKwh(y)));
        m_energyTable->setItem(r, 4, new QTableWidgetItem(formatEnergyKwh(t)));
    };
    setE(0, QStringLiteral("PV Erzeugung (DC)"), s.pvDayTotalKwh(), s.ePvMonth, s.ePvYear, s.ePvTotal);
    setE(1, QStringLiteral("WR Abgabe (AC)"), s.eAcDay, s.eAcMonth, s.eAcYear, s.eAcTotal);
    setE(2, QStringLiteral("Hausverbrauch"), s.eLoadDay, s.eLoadMonth, s.eLoadYear, s.eLoadTotal);
    setE(3, QStringLiteral("Netzbezug"), s.eGridLoadDay, s.eGridLoadMonth, s.eGridLoadYear, s.eGridLoadTotal);
    setE(4, QStringLiteral("Netzeinspeisung"), s.eGridFeedDay, s.eGridFeedMonth, s.eGridFeedYear, s.eGridFeedTotal);

    m_coreTempBar->setValue(qBound(0, static_cast<int>(s.tempCoreC), 85));
    m_coreTempBar->setFormat(QStringLiteral("%1 °C").arg(s.tempCoreC, 0, 'f', 1));
    m_sink1Bar->setRange(0, qMax(60, static_cast<int>(s.sinkDeratingC)));
    m_sink1Bar->setValue(qBound(0, static_cast<int>(s.tempSink1C), m_sink1Bar->maximum()));
    m_sink1Bar->setFormat(QStringLiteral("%1 °C (Derating %2 °C)").arg(s.tempSink1C, 0, 'f', 1).arg(s.sinkDeratingC, 0, 'f', 0));
    m_sink2Bar->setRange(0, qMax(60, static_cast<int>(s.batDeratingC)));
    m_sink2Bar->setValue(qBound(0, static_cast<int>(s.tempSink2C), m_sink2Bar->maximum()));
    m_sink2Bar->setFormat(QStringLiteral("%1 °C (Derating %2 °C)").arg(s.tempSink2C, 0, 'f', 1).arg(s.batDeratingC, 0, 'f', 0));

    m_isoLabel->setText(QStringLiteral("Riso: %1 MΩ (Min %2 MΩ) — %3\nRp: %4 MΩ  |  Rn: %5 MΩ")
        .arg(s.isoRisoMOhm, 0, 'f', 3)
        .arg(s.isoRminMOhm, 0, 'f', 3)
        .arg(s.isoRisoMOhm >= s.isoRminMOhm ? QStringLiteral("OK") : QStringLiteral("UNTER GRENZWERT!"))
        .arg(s.isoRpMOhm, 0, 'f', 2)
        .arg(s.isoRnMOhm, 0, 'f', 2));

    const auto& np = s.netPrivacy;
    const bool remoteActive = (np.connectToService != 0 || np.connectToServer != 0);
    if (remoteActive) {
        m_netPrivacyBadge->setText(QStringLiteral("⚠ Remote-Tunnel aktiv"));
        m_netPrivacyBadge->setStyleSheet(QStringLiteral("color: #dc2626;"));
    } else {
        m_netPrivacyBadge->setText(QStringLiteral("✓ Lokal-Only (kein Service-Tunnel)"));
        m_netPrivacyBadge->setStyleSheet(QStringLiteral("color: #059669;"));
    }
    const QString ifaceStr = np.useEthernet ? QStringLiteral("Ethernet")
                           : np.useWifi ? QStringLiteral("WLAN (%1)").arg(np.ssid.isEmpty() ? QStringLiteral("—") : np.ssid)
                           : QStringLiteral("Standard / Unbekannt");
    m_netPrivacyDetails->setText(QStringLiteral(
        "Schnittstelle: %1  ·  IP: %2  ·  Maske: %3  ·  Gateway: %4  ·  DNS: %5  ·  Verbund: %6 Gerät(e) / %7 Slave(s)  ·  "
        "Service: %8 (%9:%10)  ·  Server: %11 (%12)")
        .arg(ifaceStr,
             np.ip.isEmpty() ? QStringLiteral("—") : np.ip,
             np.mask.isEmpty() ? QStringLiteral("—") : np.mask,
             np.gateway.isEmpty() ? QStringLiteral("—") : np.gateway,
             np.dns.isEmpty() ? QStringLiteral("—") : np.dns)
        .arg(np.netDevices).arg(np.netSlaves)
        .arg(np.connectToService)
        .arg(np.serviceIp.isEmpty() ? QStringLiteral("—") : np.serviceIp)
        .arg(np.servicePort)
        .arg(np.connectToServer)
        .arg(np.serverIp.isEmpty() ? QStringLiteral("—") : np.serverIp));

    if (s.activeFaults.isEmpty()) {
        m_faultBanner->setText(QStringLiteral("Status OK: Keine aktiven Störungen (0 / 128 Bits gesetzt)."));
        m_faultTable->setRowCount(0);
    } else {
        m_faultBanner->setText(QStringLiteral("WARNUNG: %1 aktive Störung(en) erkannt!").arg(s.activeFaults.size()));
        m_faultTable->setRowCount(s.activeFaults.size());
        for (int i = 0; i < s.activeFaults.size(); ++i) {
            m_faultTable->setItem(i, 0, new QTableWidgetItem(QStringLiteral("Bit #%1").arg(s.activeFaults[i].bit)));
            m_faultTable->setItem(i, 1, new QTableWidgetItem(s.activeFaults[i].description));
        }
    }
}

} // namespace rct
