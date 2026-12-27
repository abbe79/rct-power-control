#include "AdvancedPages.h"
#include "../features/HealthReportGenerator.h"

#include <QDateTime>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTimeZone>
#include <QVBoxLayout>
#include <algorithm>

namespace rct {

namespace {
constexpr quint32 kOidSocMin = 0xCE266F0Fu;
constexpr quint32 kOidSocMax = 0x97997C93u;
constexpr quint32 kOidSocStrategy = 0xF168B748u;
constexpr quint32 kOidUseGridPower = 0x36A9E9A6u;
constexpr quint32 kOidBatPowerExtern = 0xBD008E29u;
} // namespace

// ============================================================================
// EnergyMgmtPage (1-Click Presets + Dynamic Tariffs)
// ============================================================================

EnergyMgmtPage::EnergyMgmtPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // Section 1: 1-Click Battery Presets
    auto* presetBox = new QGroupBox(QStringLiteral("1-Klick-Batterie-Szenarien (Presets mit Backup & Diff-Bestätigung)"), this);
    auto* pGrid = new QGridLayout(presetBox);
    pGrid->setSpacing(8);

    auto addPresetCard = [&](int col, const QString& icon, const QString& title, const QString& desc, const QString& id) {
        auto* btn = new QPushButton(QIcon::fromTheme(icon), title, presetBox);
        btn->setMinimumHeight(38);
        btn->setToolTip(desc);
        auto* lbl = new QLabel(desc, presetBox);
        lbl->setWordWrap(true);
        QFont sf = lbl->font();
        sf.setPointSizeF(qMax(7.5, sf.pointSizeF() - 1.0));
        lbl->setFont(sf);
        connect(btn, &QPushButton::clicked, this, [this, id] { triggerPresetById(id); });
        pGrid->addWidget(btn, 0, col);
        pGrid->addWidget(lbl, 1, col, Qt::AlignTop);
    };

    addPresetCard(0, QStringLiteral("weather-clear"),
                  QStringLiteral("Sommer-Standard"),
                  QStringLiteral("SOC 7–97 %, Prognoseladen (Internal)"),
                  QStringLiteral("summer"));
    addPresetCard(1, QStringLiteral("weather-snow"),
                  QStringLiteral("Winter-Schonung"),
                  QStringLiteral("SOC 15–97 %, schont Zellen bei wenig Sonne"),
                  QStringLiteral("winter"));
    addPresetCard(2, QStringLiteral("battery-charging"),
                  QStringLiteral("Wallbox / E-Auto"),
                  QStringLiteral("Entladesperre (External 0 W) beim Autoladen"),
                  QStringLiteral("wallbox_hold"));
    addPresetCard(3, QStringLiteral("security-high"),
                  QStringLiteral("Notstrom-Reserve"),
                  QStringLiteral("SOC min 80 %, Reserve vor Unwetter halten"),
                  QStringLiteral("backup_80"));
    addPresetCard(4, QStringLiteral("flash"),
                  QStringLiteral("Netz-Zwangsladung"),
                  QStringLiteral("External -2500 W (Akku aus Netz laden)"),
                  QStringLiteral("force_charge"));
    root->addWidget(presetBox);

    // Section 2: Dynamic Electricity Tariffs (aWATTar DE/AT & Tibber)
    auto* tariffBox = new QGroupBox(QStringLiteral("Dynamische Stromtarife (aWATTar DE/AT & Tibber)"), this);
    auto* tLay = new QVBoxLayout(tariffBox);
    tLay->setSpacing(8);

    auto* ctrlRow = new QHBoxLayout();
    ctrlRow->addWidget(new QLabel(QStringLiteral("Anbieter:"), tariffBox));
    m_providerCombo = new QComboBox(tariffBox);
    m_providerCombo->addItem(QStringLiteral("aWATTar Deutschland (EPEX)"), static_cast<int>(TariffProvider::AwattarDE));
    m_providerCombo->addItem(QStringLiteral("aWATTar Österreich (EPEX)"), static_cast<int>(TariffProvider::AwattarAT));
    m_providerCombo->addItem(QStringLiteral("Tibber (API-Token)"), static_cast<int>(TariffProvider::Tibber));
    ctrlRow->addWidget(m_providerCombo);

    ctrlRow->addWidget(new QLabel(QStringLiteral("Aufschlag:"), tariffBox));
    m_surchargeSpin = new QDoubleSpinBox(tariffBox);
    m_surchargeSpin->setRange(0.0, 50.0);
    m_surchargeSpin->setDecimals(1);
    m_surchargeSpin->setValue(14.5);
    m_surchargeSpin->setSuffix(QStringLiteral(" ct"));
    ctrlRow->addWidget(m_surchargeSpin);

    ctrlRow->addWidget(new QLabel(QStringLiteral("MwSt:"), tariffBox));
    m_vatSpin = new QDoubleSpinBox(tariffBox);
    m_vatSpin->setRange(0.0, 30.0);
    m_vatSpin->setDecimals(0);
    m_vatSpin->setValue(19.0);
    m_vatSpin->setSuffix(QStringLiteral(" %"));
    ctrlRow->addWidget(m_vatSpin);

    m_tibberTokenEdit = new QLineEdit(tariffBox);
    m_tibberTokenEdit->setPlaceholderText(QStringLiteral("Tibber Bearer Token (optional)"));
    m_tibberTokenEdit->setEchoMode(QLineEdit::Password);
    m_tibberTokenEdit->setMaximumWidth(210);
    ctrlRow->addWidget(m_tibberTokenEdit);

    auto* fetchBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("download")), QStringLiteral("Preise abrufen"), tariffBox);
    connect(fetchBtn, &QPushButton::clicked, this, [this] {
        emitConfigChanged();
        emit requestFetchPrices(tariffConfig());
    });
    ctrlRow->addWidget(fetchBtn);
    tLay->addLayout(ctrlRow);

    m_priceSummaryLbl = new QLabel(QStringLiteral("Noch keine Preisdaten geladen. Hinweis: Nur beim Klick auf „Preise abrufen“ wird eine HTTPS-Abfrage gestartet."), tariffBox);
    m_priceSummaryLbl->setWordWrap(true);
    tLay->addWidget(m_priceSummaryLbl);

    m_priceChart = new PriceBarChart(tariffBox);
    tLay->addWidget(m_priceChart, 1);

    // Optional Automation Rules
    auto* autoBox = new QGroupBox(QStringLiteral("Optionale Tarif-Automatik (Standard: AUS)"), tariffBox);
    auto* aLay = new QHBoxLayout(autoBox);

    m_autoEnableCheck = new QCheckBox(QStringLiteral("Automatik aktiv"), autoBox);
    m_autoEnableCheck->setChecked(false);
    aLay->addWidget(m_autoEnableCheck);

    aLay->addWidget(new QLabel(QStringLiteral("Laden ≤"), autoBox));
    m_chargeMaxCtSpin = new QDoubleSpinBox(autoBox);
    m_chargeMaxCtSpin->setRange(-20.0, 100.0);
    m_chargeMaxCtSpin->setDecimals(1);
    m_chargeMaxCtSpin->setValue(20.0);
    m_chargeMaxCtSpin->setSuffix(QStringLiteral(" ct"));
    aLay->addWidget(m_chargeMaxCtSpin);

    aLay->addWidget(new QLabel(QStringLiteral("bis SOC"), autoBox));
    m_chargeTargetSocSpin = new QDoubleSpinBox(autoBox);
    m_chargeTargetSocSpin->setRange(20.0, 100.0);
    m_chargeTargetSocSpin->setDecimals(0);
    m_chargeTargetSocSpin->setValue(85.0);
    m_chargeTargetSocSpin->setSuffix(QStringLiteral(" %"));
    aLay->addWidget(m_chargeTargetSocSpin);

    aLay->addWidget(new QLabel(QStringLiteral("mit"), autoBox));
    m_chargePowerSpin = new QSpinBox(autoBox);
    m_chargePowerSpin->setRange(200, 6000);
    m_chargePowerSpin->setSingleStep(100);
    m_chargePowerSpin->setValue(2500);
    m_chargePowerSpin->setSuffix(QStringLiteral(" W"));
    aLay->addWidget(m_chargePowerSpin);

    m_holdEnableCheck = new QCheckBox(QStringLiteral("Entladung sperren ≤"), autoBox);
    m_holdEnableCheck->setChecked(true);
    aLay->addWidget(m_holdEnableCheck);

    m_holdMaxCtSpin = new QDoubleSpinBox(autoBox);
    m_holdMaxCtSpin->setRange(-20.0, 100.0);
    m_holdMaxCtSpin->setDecimals(1);
    m_holdMaxCtSpin->setValue(25.0);
    m_holdMaxCtSpin->setSuffix(QStringLiteral(" ct"));
    aLay->addWidget(m_holdMaxCtSpin);

    aLay->addStretch();
    tLay->addWidget(autoBox);

    m_autoStatusLbl = new QLabel(QStringLiteral("Automatik-Status: Deaktiviert (keine automatischen Schreibvorgänge)."), tariffBox);
    tLay->addWidget(m_autoStatusLbl);

    root->addWidget(tariffBox, 1);

    // Wire config changes & explicit warning when enabling automation
    auto syncChartAndCfg = [this] {
        m_priceChart->setPrices(m_prices, m_chargeMaxCtSpin->value(), m_holdMaxCtSpin->value());
        emitConfigChanged();
    };
    connect(m_providerCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        const bool isTibber = (idx == static_cast<int>(TariffProvider::Tibber));
        m_tibberTokenEdit->setEnabled(isTibber);
        m_surchargeSpin->setEnabled(!isTibber);
        m_vatSpin->setEnabled(!isTibber);
        emitConfigChanged();
    });
    connect(m_surchargeSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { emitConfigChanged(); });
    connect(m_vatSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { emitConfigChanged(); });
    connect(m_tibberTokenEdit, &QLineEdit::editingFinished, this, [this] { emitConfigChanged(); });
    connect(m_chargeMaxCtSpin, &QDoubleSpinBox::valueChanged, this, [syncChartAndCfg](double) { syncChartAndCfg(); });
    connect(m_holdMaxCtSpin, &QDoubleSpinBox::valueChanged, this, [syncChartAndCfg](double) { syncChartAndCfg(); });
    connect(m_chargeTargetSocSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { emitConfigChanged(); });
    connect(m_chargePowerSpin, &QSpinBox::valueChanged, this, [this](int) { emitConfigChanged(); });
    connect(m_holdEnableCheck, &QCheckBox::toggled, this, [this](bool) { emitConfigChanged(); });
    connect(m_autoEnableCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_loadingCfg) return;
        if (checked) {
            const auto res = QMessageBox::warning(
                this,
                QStringLiteral("Tarif-Automatik aktivieren?"),
                QStringLiteral("<b>Hinweis zur automatischen Steuerung</b><br><br>"
                               "Wenn aktiviert, schreibt die App automatisch <code>power_mng.soc_strategy</code> "
                               "und <code>power_mng.battery_power_extern</code> an den Wechselrichter, sobald "
                               "sich der Strompreis-Bereich ändert (mit automatischem Vorher-Backup).<br><br>"
                               "Erfordert eine aktive Internet-Abfrage der Preise. Wirklich aktivieren?"),
                QMessageBox::Yes | QMessageBox::Cancel,
                QMessageBox::Cancel);
            if (res != QMessageBox::Yes) {
                const bool prev = m_autoEnableCheck->blockSignals(true);
                m_autoEnableCheck->setChecked(false);
                m_autoEnableCheck->blockSignals(prev);
                return;
            }
        }
        emitConfigChanged();
    });

    m_tibberTokenEdit->setEnabled(false);
}

void EnergyMgmtPage::updateSnapshot(const TelemetrySnapshot& s) {
    m_snap = s;
}

void EnergyMgmtPage::setTariffPrices(const QVector<TariffPriceSlot>& priceSlots, const QString& error) {
    if (!error.isEmpty()) {
        m_priceSummaryLbl->setText(QStringLiteral("Fehler: %1").arg(error));
        return;
    }
    m_prices = priceSlots;
    updatePriceSummary();
    m_priceChart->setPrices(m_prices, m_chargeMaxCtSpin->value(), m_holdMaxCtSpin->value());
}

void EnergyMgmtPage::updatePriceSummary() {
    if (m_prices.isEmpty()) return;
    double minP = m_prices[0].grossCtKwh, maxP = m_prices[0].grossCtKwh, sumP = 0.0;
    for (const auto& s : m_prices) {
        minP = qMin(minP, s.grossCtKwh);
        maxP = qMax(maxP, s.grossCtKwh);
        sumP += s.grossCtKwh;
    }
    const double avgP = sumP / m_prices.size();
    const auto cur = TariffManager::currentSlot(m_prices, QDateTime::currentSecsSinceEpoch());
    const QString curStr = cur ? QStringLiteral("%1 ct/kWh").arg(cur->grossCtKwh, 0, 'f', 2) : QStringLiteral("—");
    m_priceSummaryLbl->setText(
        QStringLiteral("Aktuell: <b>%1</b>  ·  Min: %2 ct/kWh  ·  Ø: %3 ct/kWh  ·  Max: %4 ct/kWh  (%5 Stunden-Slots)")
            .arg(curStr)
            .arg(minP, 0, 'f', 1)
            .arg(avgP, 0, 'f', 1)
            .arg(maxP, 0, 'f', 1)
            .arg(m_prices.size()));
}

void EnergyMgmtPage::setAutomationStatusText(const QString& status) {
    m_autoStatusLbl->setText(QStringLiteral("Automatik-Status: %1").arg(status));
}

TariffAutomationConfig EnergyMgmtPage::tariffConfig() const {
    TariffAutomationConfig cfg;
    cfg.enabled = m_autoEnableCheck->isChecked();
    cfg.provider = static_cast<TariffProvider>(m_providerCombo->currentData().toInt());
    cfg.surchargeCtKwh = m_surchargeSpin->value();
    cfg.vatPct = m_vatSpin->value();
    cfg.tibberToken = m_tibberTokenEdit->text().trimmed();
    cfg.chargeMaxCt = m_chargeMaxCtSpin->value();
    cfg.chargeTargetSoc = m_chargeTargetSocSpin->value();
    cfg.chargePowerW = m_chargePowerSpin->value();
    cfg.holdDischargeEnabled = m_holdEnableCheck->isChecked();
    cfg.holdMaxCt = m_holdMaxCtSpin->value();
    return cfg;
}

void EnergyMgmtPage::setTariffConfig(const TariffAutomationConfig& cfg) {
    m_loadingCfg = true;
    int idx = m_providerCombo->findData(static_cast<int>(cfg.provider));
    if (idx >= 0) m_providerCombo->setCurrentIndex(idx);
    m_surchargeSpin->setValue(cfg.surchargeCtKwh);
    m_vatSpin->setValue(cfg.vatPct);
    m_tibberTokenEdit->setText(cfg.tibberToken);
    m_chargeMaxCtSpin->setValue(cfg.chargeMaxCt);
    m_chargeTargetSocSpin->setValue(cfg.chargeTargetSoc);
    m_chargePowerSpin->setValue(cfg.chargePowerW);
    m_holdEnableCheck->setChecked(cfg.holdDischargeEnabled);
    m_holdMaxCtSpin->setValue(cfg.holdMaxCt);
    m_autoEnableCheck->setChecked(cfg.enabled);
    const bool isTibber = (cfg.provider == TariffProvider::Tibber);
    m_tibberTokenEdit->setEnabled(isTibber);
    m_surchargeSpin->setEnabled(!isTibber);
    m_vatSpin->setEnabled(!isTibber);
    m_loadingCfg = false;
}

void EnergyMgmtPage::emitConfigChanged() {
    if (!m_loadingCfg) emit tariffConfigChanged(tariffConfig());
}

void EnergyMgmtPage::triggerPresetById(const QString& presetId) {
    const QString socMinDisp = QStringLiteral("%1 %").arg(m_snap.batterySocMinPct, 0, 'f', 0);
    const QString socMaxDisp = QStringLiteral("%1 %").arg(m_snap.batterySocMaxPct, 0, 'f', 0);
    const QString stratDisp = QStringLiteral("%1 (%2)").arg(m_snap.socStrategyLabel).arg(m_snap.socStrategyCode);
    const QString extDisp = QStringLiteral("%1 W").arg(m_snap.batteryPowerExternW, 0, 'f', 0);
    const QString gridDisp = m_snap.useGridPowerEnable ? QStringLiteral("true") : QStringLiteral("false");

    QVector<BatchWriteItem> items;
    QString title;
    AccessRole role = AccessRole::User;

    if (presetId == QStringLiteral("summer")) {
        title = QStringLiteral("Szenario: Sommer-Standard");
        items.append({kOidSocMin, 0.07, socMinDisp});
        items.append({kOidSocMax, 0.97, socMaxDisp});
        items.append({kOidBatPowerExtern, 0.0, extDisp});
        items.append({kOidSocStrategy, 4, stratDisp});
        items.append({kOidUseGridPower, false, gridDisp});
    } else if (presetId == QStringLiteral("winter")) {
        title = QStringLiteral("Szenario: Winter-Schonung");
        items.append({kOidSocMin, 0.15, socMinDisp});
        items.append({kOidSocMax, 0.97, socMaxDisp});
        items.append({kOidBatPowerExtern, 0.0, extDisp});
        items.append({kOidSocStrategy, 4, stratDisp});
    } else if (presetId == QStringLiteral("wallbox_hold")) {
        title = QStringLiteral("Szenario: Wallbox / E-Auto (Entladesperre)");
        items.append({kOidSocStrategy, 2, stratDisp});
        items.append({kOidBatPowerExtern, 0.0, extDisp});
    } else if (presetId == QStringLiteral("backup_80")) {
        title = QStringLiteral("Szenario: Notstrom-Reserve (SOC min 80 %)");
        items.append({kOidSocMin, 0.80, socMinDisp});
        items.append({kOidSocMax, 0.97, socMaxDisp});
        items.append({kOidSocStrategy, 4, stratDisp});
    } else if (presetId == QStringLiteral("force_charge")) {
        title = QStringLiteral("Szenario: Netz-Zwangsladung (-2500 W)");
        items.append({kOidSocStrategy, 2, stratDisp});
        items.append({kOidBatPowerExtern, -2500.0, extDisp});
        role = AccessRole::Installer;
    } else {
        return;
    }

    emit requestWriteBatch(title, items, role);
}

// ============================================================================
// AnalyticsPage (Euro & Amortization + SQLite Local Archive)
// ============================================================================

AnalyticsPage::AnalyticsPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);

    auto* tabs = new QTabWidget(this);

    // --- Tab 1: Euro & Amortization Calculator ---
    auto* econTab = new QWidget(tabs);
    auto* econLay = new QVBoxLayout(econTab);
    econLay->setSpacing(10);

    auto* cfgBox = new QGroupBox(QStringLiteral("Eigene Strompreise & Anlagenkosten (100 % lokal gespeichert)"), econTab);
    auto* cfgRow = new QHBoxLayout(cfgBox);

    cfgRow->addWidget(new QLabel(QStringLiteral("Bezugspreis:"), cfgBox));
    m_gridPriceSpin = new QDoubleSpinBox(cfgBox);
    m_gridPriceSpin->setRange(1.0, 200.0);
    m_gridPriceSpin->setDecimals(1);
    m_gridPriceSpin->setValue(32.0);
    m_gridPriceSpin->setSuffix(QStringLiteral(" ct/kWh"));
    cfgRow->addWidget(m_gridPriceSpin);

    cfgRow->addSpacing(12);
    cfgRow->addWidget(new QLabel(QStringLiteral("Einspeisevergütung:"), cfgBox));
    m_feedInSpin = new QDoubleSpinBox(cfgBox);
    m_feedInSpin->setRange(0.0, 100.0);
    m_feedInSpin->setDecimals(2);
    m_feedInSpin->setValue(8.20);
    m_feedInSpin->setSuffix(QStringLiteral(" ct/kWh"));
    cfgRow->addWidget(m_feedInSpin);

    cfgRow->addSpacing(12);
    cfgRow->addWidget(new QLabel(QStringLiteral("Anlagenkosten (optional):"), cfgBox));
    m_systemCostSpin = new QDoubleSpinBox(cfgBox);
    m_systemCostSpin->setRange(0.0, 250000.0);
    m_systemCostSpin->setSingleStep(500.0);
    m_systemCostSpin->setDecimals(0);
    m_systemCostSpin->setValue(0.0);
    m_systemCostSpin->setSuffix(QStringLiteral(" €"));
    cfgRow->addWidget(m_systemCostSpin);
    cfgRow->addStretch();
    econLay->addWidget(cfgBox);

    // KPI Row
    auto* kpiRow = new QHBoxLayout();
    kpiRow->setSpacing(10);
    auto makeKpi = [&](const QString& title, QLabel** outVal) {
        auto* card = new QGroupBox(title, econTab);
        auto* cl = new QVBoxLayout(card);
        auto* v = new QLabel(QStringLiteral("—"), card);
        QFont vf = v->font();
        vf.setPointSize(16);
        vf.setBold(true);
        v->setFont(vf);
        cl->addWidget(v);
        *outVal = v;
        kpiRow->addWidget(card, 1);
    };
    makeKpi(QStringLiteral("Vorteil Heute"), &m_kpiDayVal);
    makeKpi(QStringLiteral("Vorteil Jahr"), &m_kpiYearVal);
    makeKpi(QStringLiteral("Gesamt-Vorteil"), &m_kpiTotalVal);
    makeKpi(QStringLiteral("Davon Akku-Ersparnis"), &m_kpiBatVal);
    econLay->addLayout(kpiRow);

    m_amortBar = new QProgressBar(econTab);
    m_amortBar->setRange(0, 1000);
    m_amortBar->setMinimumHeight(24);
    m_amortBar->setFormat(QStringLiteral("Amortisation: Bitte Anlagenkosten eintragen"));
    econLay->addWidget(m_amortBar);

    m_econTable = new QTableWidget(4, 7, econTab);
    m_econTable->setHorizontalHeaderLabels({
        QStringLiteral("Zeitraum"), QStringLiteral("Eigenverbrauch"), QStringLiteral("Ersparnis (€)"),
        QStringLiteral("Einspeisung (€)"), QStringLiteral("Netzbezug (€)"), QStringLiteral("Gesamt-Vorteil (€)"),
        QStringLiteral("Autarkie (%)")
    });
    m_econTable->verticalHeader()->setVisible(false);
    m_econTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_econTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_econTable->setAlternatingRowColors(true);
    econLay->addWidget(m_econTable, 1);

    tabs->addTab(econTab, QIcon::fromTheme(QStringLiteral("office-chart-bar")), QStringLiteral("Euro- & Amortisations-Rechner"));

    // --- Tab 2: Local SQLite Long-Term Archive ---
    auto* archTab = new QWidget(tabs);
    auto* archLay = new QVBoxLayout(archTab);
    archLay->setSpacing(8);

    auto* aCtrl = new QHBoxLayout();
    m_recordCheck = new QCheckBox(QStringLiteral("Automatisch aufzeichnen (5-Min-Takt)"), archTab);
    m_recordCheck->setChecked(true);
    aCtrl->addWidget(m_recordCheck);

    aCtrl->addSpacing(12);
    aCtrl->addWidget(new QLabel(QStringLiteral("Jahr:"), archTab));
    m_yearCombo = new QComboBox(archTab);
    m_yearCombo->addItem(QStringLiteral("Alle Jahre"), 0);
    aCtrl->addWidget(m_yearCombo);

    aCtrl->addWidget(new QLabel(QStringLiteral("Diagramm:"), archTab));
    m_metricCombo = new QComboBox(archTab);
    m_metricCombo->addItem(QStringLiteral("PV-Erzeugung (kWh)"), 0);
    m_metricCombo->addItem(QStringLiteral("Wirtschaftl. Vorteil (€)"), 1);
    m_metricCombo->addItem(QStringLiteral("Max. Zell-Spread (mV)"), 2);
    aCtrl->addWidget(m_metricCombo);

    auto* refreshBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), QStringLiteral("Aktualisieren"), archTab);
    auto* csvBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("document-export")), QStringLiteral("CSV exportieren"), archTab);
    aCtrl->addStretch();
    aCtrl->addWidget(refreshBtn);
    aCtrl->addWidget(csvBtn);
    archLay->addLayout(aCtrl);

    m_archiveStatusLbl = new QLabel(QStringLiteral("Archiv wird initialisiert…"), archTab);
    archLay->addWidget(m_archiveStatusLbl);

    auto* split = new QSplitter(Qt::Vertical, archTab);
    m_archiveChart = new TimeseriesChart(split);
    m_monthlyTable = new QTableWidget(0, 8, split);
    m_monthlyTable->setHorizontalHeaderLabels({
        QStringLiteral("Monat"), QStringLiteral("Tage"), QStringLiteral("PV (kWh)"),
        QStringLiteral("Verbrauch (kWh)"), QStringLiteral("Netzbezug (kWh)"),
        QStringLiteral("Einspeisung (kWh)"), QStringLiteral("Vorteil (€)"),
        QStringLiteral("Max. Spread (mV)")
    });
    m_monthlyTable->verticalHeader()->setVisible(false);
    m_monthlyTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_monthlyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_monthlyTable->setAlternatingRowColors(true);
    split->addWidget(m_archiveChart);
    split->addWidget(m_monthlyTable);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    archLay->addWidget(split, 1);

    tabs->addTab(archTab, QIcon::fromTheme(QStringLiteral("server-database")), QStringLiteral("SQLite-Langzeitarchiv"));
    root->addWidget(tabs);

    auto onEconChanged = [this](double) {
        if (m_loadingCfg) return;
        rebuildEconomicsTable();
        emit economicsConfigChanged(economicsConfig());
    };
    connect(m_gridPriceSpin, &QDoubleSpinBox::valueChanged, this, onEconChanged);
    connect(m_feedInSpin, &QDoubleSpinBox::valueChanged, this, onEconChanged);
    connect(m_systemCostSpin, &QDoubleSpinBox::valueChanged, this, onEconChanged);
    connect(m_recordCheck, &QCheckBox::toggled, this, &AnalyticsPage::archiveRecordingToggled);
    connect(m_yearCombo, &QComboBox::currentIndexChanged, this, [this](int) { rebuildMonthlyView(); });
    connect(m_metricCombo, &QComboBox::currentIndexChanged, this, [this](int) { rebuildMonthlyView(); });
    connect(refreshBtn, &QPushButton::clicked, this, &AnalyticsPage::requestRefreshArchive);
    connect(csvBtn, &QPushButton::clicked, this, &AnalyticsPage::requestExportArchiveCsv);
}

void AnalyticsPage::updateSnapshot(const TelemetrySnapshot& s) {
    m_snap = s;
    rebuildEconomicsTable();
}

void AnalyticsPage::setEconomicsConfig(const EconomicsConfig& cfg) {
    m_loadingCfg = true;
    m_gridPriceSpin->setValue(cfg.gridPriceCtKwh);
    m_feedInSpin->setValue(cfg.feedInCtKwh);
    m_systemCostSpin->setValue(cfg.systemCostEur);
    m_loadingCfg = false;
    rebuildEconomicsTable();
}

EconomicsConfig AnalyticsPage::economicsConfig() const {
    EconomicsConfig c;
    c.gridPriceCtKwh = m_gridPriceSpin->value();
    c.feedInCtKwh = m_feedInSpin->value();
    c.systemCostEur = m_systemCostSpin->value();
    return c;
}

void AnalyticsPage::setArchiveRecordingEnabled(bool enabled) {
    m_recordCheck->setChecked(enabled);
}

bool AnalyticsPage::isArchiveRecordingEnabled() const {
    return m_recordCheck->isChecked();
}

void AnalyticsPage::rebuildEconomicsTable() {
    if (!m_snap.valid) return;
    const EconomicsConfig cfg = economicsConfig();
    const EconomicsSummary sDay = HealthReportGenerator::computeEconomics(
        m_snap.eAcDay, m_snap.eLoadDay, m_snap.eGridLoadDay, m_snap.eGridFeedDay, 0.0, m_snap.batteryEfficiencyPct, cfg);
    const EconomicsSummary sMon = HealthReportGenerator::computeEconomics(
        m_snap.eAcMonth, m_snap.eLoadMonth, m_snap.eGridLoadMonth, m_snap.eGridFeedMonth, 0.0, m_snap.batteryEfficiencyPct, cfg);
    const EconomicsSummary sYr = HealthReportGenerator::computeEconomics(
        m_snap.eAcYear, m_snap.eLoadYear, m_snap.eGridLoadYear, m_snap.eGridFeedYear, 0.0, m_snap.batteryEfficiencyPct, cfg);
    const EconomicsSummary sTot = HealthReportGenerator::computeEconomics(
        m_snap.eAcTotal, m_snap.eLoadTotal, m_snap.eGridLoadTotal, m_snap.eGridFeedTotal,
        m_snap.batteryUsedKwh, m_snap.batteryEfficiencyPct, cfg);

    m_kpiDayVal->setText(QStringLiteral("%1 €").arg(sDay.totalBenefitEur, 0, 'f', 2));
    m_kpiYearVal->setText(QStringLiteral("%1 €").arg(sYr.totalBenefitEur, 0, 'f', 2));
    m_kpiTotalVal->setText(QStringLiteral("%1 €").arg(sTot.totalBenefitEur, 0, 'f', 2));
    m_kpiBatVal->setText(QStringLiteral("%1 €").arg(sTot.batteryBenefitEur, 0, 'f', 2));

    if (cfg.systemCostEur > 0.0) {
        const double pct = qBound(0.0, sTot.totalBenefitEur / cfg.systemCostEur * 100.0, 100.0);
        m_amortBar->setValue(static_cast<int>(pct * 10.0));
        m_amortBar->setFormat(QStringLiteral("Amortisation: %1 %  (%2 € von %3 € eingespielt)")
            .arg(pct, 0, 'f', 1).arg(sTot.totalBenefitEur, 0, 'f', 0).arg(cfg.systemCostEur, 0, 'f', 0));
    } else {
        m_amortBar->setValue(0);
        m_amortBar->setFormat(QStringLiteral("Amortisation: Bitte Anlagenkosten oben eintragen"));
    }

    auto setRow = [&](int r, const QString& label, const EconomicsSummary& es) {
        m_econTable->setItem(r, 0, new QTableWidgetItem(label));
        m_econTable->setItem(r, 1, new QTableWidgetItem(QStringLiteral("%1 kWh").arg(es.selfUseKwh, 0, 'f', 1)));
        m_econTable->setItem(r, 2, new QTableWidgetItem(QStringLiteral("%1 €").arg(es.selfUseSavingsEur, 0, 'f', 2)));
        m_econTable->setItem(r, 3, new QTableWidgetItem(QStringLiteral("%1 €").arg(es.feedInEur, 0, 'f', 2)));
        m_econTable->setItem(r, 4, new QTableWidgetItem(QStringLiteral("%1 €").arg(es.gridCostEur, 0, 'f', 2)));
        m_econTable->setItem(r, 5, new QTableWidgetItem(QStringLiteral("%1 €").arg(es.totalBenefitEur, 0, 'f', 2)));
        m_econTable->setItem(r, 6, new QTableWidgetItem(QStringLiteral("%1 %").arg(es.autarkyPct, 0, 'f', 1)));
    };
    setRow(0, QStringLiteral("Heute"), sDay);
    setRow(1, QStringLiteral("Monat"), sMon);
    setRow(2, QStringLiteral("Jahr"), sYr);
    setRow(3, QStringLiteral("Gesamt"), sTot);
}

void AnalyticsPage::refreshArchive(LocalArchive* archive) {
    m_archive = archive;
    if (!m_archive || !m_archive->isOpen()) {
        m_archiveStatusLbl->setText(QStringLiteral("SQLite-Archiv nicht verfügbar: %1")
            .arg(m_archive ? m_archive->lastError() : QStringLiteral("nicht initialisiert")));
        return;
    }

    const int curYr = m_yearCombo->currentData().toInt();
    const bool prevBlock = m_yearCombo->blockSignals(true);
    m_yearCombo->clear();
    m_yearCombo->addItem(QStringLiteral("Alle Jahre"), 0);
    for (int yr : m_archive->availableYears()) {
        m_yearCombo->addItem(QString::number(yr), yr);
    }
    const int restoreIdx = m_yearCombo->findData(curYr);
    m_yearCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
    m_yearCombo->blockSignals(prevBlock);

    m_archiveStatusLbl->setText(QStringLiteral("Datenbank: %1  ·  Gespeicherte Messpunkte: %2")
        .arg(m_archive->dbPath()).arg(m_archive->totalSampleCount()));
    rebuildMonthlyView();
}

void AnalyticsPage::rebuildMonthlyView() {
    if (!m_archive || !m_archive->isOpen()) return;
    const int year = m_yearCombo->currentData().toInt();
    const auto rows = m_archive->queryMonthly(year);
    m_monthlyTable->setRowCount(rows.size());

    const int metric = m_metricCombo->currentData().toInt();
    QVector<TimeseriesPoint> pts;
    pts.reserve(rows.size());

    for (int i = 0; i < rows.size(); ++i) {
        const auto& m = rows[i];
        m_monthlyTable->setItem(i, 0, new QTableWidgetItem(m.yearMonth));
        m_monthlyTable->setItem(i, 1, new QTableWidgetItem(QString::number(m.days)));
        m_monthlyTable->setItem(i, 2, new QTableWidgetItem(QStringLiteral("%1").arg(m.pvKwh, 0, 'f', 1)));
        m_monthlyTable->setItem(i, 3, new QTableWidgetItem(QStringLiteral("%1").arg(m.loadKwh, 0, 'f', 1)));
        m_monthlyTable->setItem(i, 4, new QTableWidgetItem(QStringLiteral("%1").arg(m.gridLoadKwh, 0, 'f', 1)));
        m_monthlyTable->setItem(i, 5, new QTableWidgetItem(QStringLiteral("%1").arg(m.gridFeedKwh, 0, 'f', 1)));
        m_monthlyTable->setItem(i, 6, new QTableWidgetItem(QStringLiteral("%1 €").arg(m.savingsEur, 0, 'f', 2)));
        m_monthlyTable->setItem(i, 7, new QTableWidgetItem(QStringLiteral("%1 mV").arg(m.maxSpreadMv)));

        const QDate d = QDate::fromString(m.yearMonth + QStringLiteral("-01"), QStringLiteral("yyyy-MM-dd"));
        TimeseriesPoint pt;
        pt.epochSec = QDateTime(d.isValid() ? d : QDate::currentDate(), QTime(12, 0), QTimeZone(0)).toSecsSinceEpoch();
        pt.value = static_cast<float>(metric == 0 ? m.pvKwh : metric == 1 ? m.savingsEur : m.maxSpreadMv);
        pts.append(pt);
    }

    const QString title = metric == 0 ? QStringLiteral("Monatliche PV-Erzeugung (Archiv)")
                        : metric == 1 ? QStringLiteral("Monatlicher Vorteil (Archiv)")
                        : QStringLiteral("Max. Zell-Spread pro Monat (Archiv)");
    const QString unit = metric == 0 ? QStringLiteral("kWh")
                       : metric == 1 ? QStringLiteral("€")
                       : QStringLiteral("mV");
    m_archiveChart->setSeries(title, unit, pts, true);
}

} // namespace rct
