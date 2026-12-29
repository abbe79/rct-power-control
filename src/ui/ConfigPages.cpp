#include "Pages.h"
#include "PlatformUi.h"
#include "../features/SnapshotManager.h"
#include "../rct/RctProtocol.h"
#include "../rct/RctRegistryData.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QScrollArea>
#include <QSplitter>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>
#include <functional>

namespace rct {

// ============================================================================
// 5. SettingsPage (User / Installer / Heiphoss role-gated tabs)
// ============================================================================

SettingsPage::SettingsPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    m_tabs = new QTabWidget(this);

    // ------------------------------------------------------------------------
    // TAB 1: BENUTZER (USER)
    // ------------------------------------------------------------------------
    auto* userTab = new QWidget(m_tabs);
    auto* userLay = new QVBoxLayout(userTab);
    userLay->setSpacing(12);

    auto* batGroup = new QGroupBox(QStringLiteral("Batterie-Ladefenster & Strategie (Benutzer)"), userTab);
    auto* batForm = new QFormLayout(batGroup);

    auto makeApplyRow = [&](QWidget* editor, const QString& btnText, std::function<void()> onClick) {
        auto* row = new QHBoxLayout();
        row->addWidget(editor, 1);
        auto* btn = new QPushButton(btnText, batGroup);
        connect(btn, &QPushButton::clicked, this, onClick);
        row->addWidget(btn);
        return row;
    };

    m_socMinSpin = new QDoubleSpinBox(batGroup);
    m_socMinSpin->setRange(5.0, 95.0);
    m_socMinSpin->setSuffix(QStringLiteral(" %"));
    m_socMinSpin->setDecimals(0);
    batForm->addRow(QStringLiteral("Minimaler SOC (Normalbetrieb):"), makeApplyRow(m_socMinSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0xCE266F0Fu, m_socMinSpin->value() / 100.0,
                          QStringLiteral("%1 %").arg(m_snap.batterySocMinPct, 0, 'f', 0), AccessRole::User);
    }));

    m_socMaxSpin = new QDoubleSpinBox(batGroup);
    m_socMaxSpin->setRange(50.0, 100.0);
    m_socMaxSpin->setSuffix(QStringLiteral(" %"));
    m_socMaxSpin->setDecimals(0);
    batForm->addRow(QStringLiteral("Maximaler SOC (Ladelimit):"), makeApplyRow(m_socMaxSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x97997C93u, m_socMaxSpin->value() / 100.0,
                          QStringLiteral("%1 %").arg(m_snap.batterySocMaxPct, 0, 'f', 0), AccessRole::User);
    }));

    m_socMinIslandSpin = new QDoubleSpinBox(batGroup);
    m_socMinIslandSpin->setRange(5.0, 50.0);
    m_socMinIslandSpin->setSuffix(QStringLiteral(" %"));
    m_socMinIslandSpin->setDecimals(0);
    batForm->addRow(QStringLiteral("Minimaler SOC (Insel / Notstrom):"), makeApplyRow(m_socMinIslandSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x8EBF9574u, m_socMinIslandSpin->value() / 100.0,
                          QStringLiteral("%1 %").arg(m_snap.batterySocMinIslandPct, 0, 'f', 0), AccessRole::User);
    }));

    m_socStrategyCombo = new QComboBox(batGroup);
    m_socStrategyCombo->addItem(QStringLiteral("SOC = Ziel (0)"), 0);
    m_socStrategyCombo->addItem(QStringLiteral("Konstant (1)"), 1);
    m_socStrategyCombo->addItem(QStringLiteral("Extern (2)"), 2);
    m_socStrategyCombo->addItem(QStringLiteral("Mittl. Batteriespannung (3)"), 3);
    m_socStrategyCombo->addItem(QStringLiteral("Intern / Prognose (4)"), 4);
    m_socStrategyCombo->addItem(QStringLiteral("Zeitplan (5)"), 5);
    batForm->addRow(QStringLiteral("SOC-Ziel-Strategie:"), makeApplyRow(m_socStrategyCombo, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0xF168B748u, m_socStrategyCombo->currentData().toInt(),
                          m_snap.socStrategyLabel, AccessRole::User);
    }));
    userLay->addWidget(batGroup);

    auto* dispGroup = new QGroupBox(QStringLiteral("Geräte-Display am Wechselrichter (Benutzer)"), userTab);
    auto* dispForm = new QFormLayout(dispGroup);

    auto* brightWrap = new QWidget(dispGroup);
    auto* brightLay = new QHBoxLayout(brightWrap);
    brightLay->setContentsMargins(0, 0, 0, 0);
    m_dispBrightSlider = new QSlider(Qt::Horizontal, brightWrap);
    m_dispBrightSlider->setRange(0, 255);
    m_dispBrightLbl = new QLabel(QStringLiteral("128"), brightWrap);
    connect(m_dispBrightSlider, &QSlider::valueChanged, this, [this](int v) { m_dispBrightLbl->setText(QString::number(v)); });
    brightLay->addWidget(m_dispBrightSlider, 1);
    brightLay->addWidget(m_dispBrightLbl);
    dispForm->addRow(QStringLiteral("Display-Helligkeit (0–255):"), makeApplyRow(brightWrap, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x29BDA75Fu, m_dispBrightSlider->value(),
                          QString::number(m_snap.displayBrightness), AccessRole::User);
    }));

    m_dispContrastSpin = new QSpinBox(dispGroup);
    m_dispContrastSpin->setRange(0, 255);
    dispForm->addRow(QStringLiteral("Display-Kontrast (0–255):"), makeApplyRow(m_dispContrastSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0xF247BB16u, m_dispContrastSpin->value(),
                          QString::number(m_snap.displayContrast), AccessRole::User);
    }));

    m_dispRotateCheck = new QCheckBox(QStringLiteral("Display um 180° drehen"), dispGroup);
    dispForm->addRow(QStringLiteral("Ausrichtung:"), makeApplyRow(m_dispRotateCheck, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x67BF3003u, m_dispRotateCheck->isChecked(),
                          m_snap.displayRotated ? QStringLiteral("true") : QStringLiteral("false"), AccessRole::User);
    }));
    userLay->addWidget(dispGroup);

    auto* noteLbl = new QLabel(
        QStringLiteral("Hinweis: Geschriebene Werte gelten sofort im Arbeitsspeicher (RAM) des Wechselrichters. "
                       "Damit sie einen Neustart überstehen, können sie im Bereich „Heiphoss / Flash“ oder über den Button unten dauerhaft im Flash gesichert werden."),
        userTab);
    noteLbl->setWordWrap(true);
    userLay->addWidget(noteLbl);
    userLay->addStretch();
    m_tabs->addTab(userTab, themeIcon(QStringLiteral("user-identity")), QStringLiteral("Benutzer"));

    // ------------------------------------------------------------------------
    // TAB 2: INSTALLATEUR (INSTALLER)
    // ------------------------------------------------------------------------
    auto* instTab = new QWidget(m_tabs);
    auto* instRoot = new QVBoxLayout(instTab);

    m_installerLockBanner = new QFrame(instTab);
    m_installerLockBanner->setFrameShape(QFrame::StyledPanel);
    auto* ilLay = new QHBoxLayout(m_installerLockBanner);
    auto* ilTxt = new QLabel(QStringLiteral("Installateur-Rechte erforderlich. Diese Parameter betreffen Einspeisebegrenzung (EEG), Anlagenleistung und Kalibrierung."), m_installerLockBanner);
    ilTxt->setWordWrap(true);
    auto* ilUnlockBtn = new QPushButton(themeIcon(QStringLiteral("object-unlocked")), QStringLiteral("Installateur-Modus aktivieren…"), m_installerLockBanner);
    connect(ilUnlockBtn, &QPushButton::clicked, this, [this] { emit requestElevateRole(AccessRole::Installer); });
    ilLay->addWidget(ilTxt, 1);
    ilLay->addWidget(ilUnlockBtn);
    instRoot->addWidget(m_installerLockBanner);

    m_installerContainer = new QWidget(instTab);
    auto* instLay = new QVBoxLayout(m_installerContainer);
    instLay->setContentsMargins(0, 0, 0, 0);
    instLay->setSpacing(12);

    auto* plantGroup = new QGroupBox(QStringLiteral("Anlagenleistung & Einspeisemanagement (Installateur)"), m_installerContainer);
    auto* plantForm = new QFormLayout(plantGroup);

    m_maxSolarSpin = new QDoubleSpinBox(plantGroup);
    m_maxSolarSpin->setRange(1000.0, 30000.0);
    m_maxSolarSpin->setSuffix(QStringLiteral(" Wp"));
    m_maxSolarSpin->setDecimals(0);
    plantForm->addRow(QStringLiteral("Installierte PV-Peakleistung:"), makeApplyRow(m_maxSolarSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x4BC0F974u, m_maxSolarSpin->value(),
                          QStringLiteral("%1 Wp").arg(m_snap.maxSolarWp, 0, 'f', 0), AccessRole::Installer);
    }));

    m_powerRedPctSpin = new QDoubleSpinBox(plantGroup);
    m_powerRedPctSpin->setRange(0.0, 100.0);
    m_powerRedPctSpin->setSuffix(QStringLiteral(" %"));
    m_powerRedPctSpin->setDecimals(1);
    plantForm->addRow(QStringLiteral("Einspeisebegrenzung (Faktor 0–100 %):"), makeApplyRow(m_powerRedPctSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0xFE1AA500u, m_powerRedPctSpin->value() / 100.0,
                          QStringLiteral("%1 %").arg(m_snap.powerReductionRatio * 100.0f, 0, 'f', 1), AccessRole::Installer);
    }));

    m_useExtPowerCheck = new QCheckBox(QStringLiteral("Überschuss externer Erzeuger (z. B. Balkonkraftwerk / Zweit-WR) zum Laden nutzen"), plantGroup);
    plantForm->addRow(QStringLiteral("Externe Erzeuger:"), makeApplyRow(m_useExtPowerCheck, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x36A9E9A6u, m_useExtPowerCheck->isChecked(),
                          m_snap.useGridPowerEnable ? QStringLiteral("true") : QStringLiteral("false"), AccessRole::Installer);
    }));
    instLay->addWidget(plantGroup);

    auto* calibGroup = new QGroupBox(QStringLiteral("Batterie-Kalibrierung & Wartung (Installateur)"), m_installerContainer);
    auto* calibForm = new QFormLayout(calibGroup);

    m_calibIntervalSpin = new QSpinBox(calibGroup);
    m_calibIntervalSpin->setRange(7, 365);
    m_calibIntervalSpin->setSuffix(QStringLiteral(" Tage"));
    calibForm->addRow(QStringLiteral("Kalibrierungs-Intervall:"), makeApplyRow(m_calibIntervalSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x93C0C2E2u, static_cast<quint32>(m_calibIntervalSpin->value()),
                          QStringLiteral("%1 Tage").arg(m_snap.batteryCalibIntervalDays), AccessRole::Installer);
    }));

    m_calibDaysAdvanceSpin = new QSpinBox(calibGroup);
    m_calibDaysAdvanceSpin->setRange(0, 30);
    m_calibDaysAdvanceSpin->setSuffix(QStringLiteral(" Tage"));
    calibForm->addRow(QStringLiteral("Kalibrier-Vorlaufzeit:"), makeApplyRow(m_calibDaysAdvanceSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0x672552DCu, m_calibDaysAdvanceSpin->value(),
                          QStringLiteral("%1 Tage").arg(m_snap.batteryCalibDaysInAdvance), AccessRole::Installer);
    }));

    m_calibPowerSpin = new QDoubleSpinBox(calibGroup);
    m_calibPowerSpin->setRange(100.0, 6000.0);
    m_calibPowerSpin->setSuffix(QStringLiteral(" W"));
    m_calibPowerSpin->setDecimals(0);
    calibForm->addRow(QStringLiteral("Kalibrier-Ladeleistung:"), makeApplyRow(m_calibPowerSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0xF393B7B0u, m_calibPowerSpin->value(),
                          QStringLiteral("%1 W").arg(m_snap.batteryCalibChargeW, 0, 'f', 0), AccessRole::Installer);
    }));

    m_calibDischargePowerSpin = new QDoubleSpinBox(calibGroup);
    m_calibDischargePowerSpin->setRange(0.0, 10000.0);
    m_calibDischargePowerSpin->setSingleStep(100.0);
    m_calibDischargePowerSpin->setSuffix(QStringLiteral(" W"));
    m_calibDischargePowerSpin->setDecimals(0);
    calibForm->addRow(QStringLiteral("Kalibrier-Entladeleistung:"), makeApplyRow(m_calibDischargePowerSpin, QStringLiteral("Schreiben"), [this] {
        emit requestWrite(0xB53DA92Du, m_calibDischargePowerSpin->value(),
                          QStringLiteral("%1 W").arg(m_snap.batteryCalibDischargeW, 0, 'f', 0), AccessRole::Installer);
    }));

    m_nextCalibDateEdit = new QDateTimeEdit(calibGroup);
    m_nextCalibDateEdit->setCalendarPopup(true);
    m_nextCalibDateEdit->setDisplayFormat(QStringLiteral("dd.MM.yyyy HH:mm"));
    calibForm->addRow(QStringLiteral("Nächste Kalibrierung (Ortszeit):"), makeApplyRow(m_nextCalibDateEdit, QStringLiteral("Schreiben"), [this] {
        // Real UTC, unlike the timestamps of the event log
        const quint32 epoch = static_cast<quint32>(m_nextCalibDateEdit->dateTime().toSecsSinceEpoch());
        const QString curDisp = m_snap.batteryNextCalibEpoch > 0
            ? QDateTime::fromSecsSinceEpoch(m_snap.batteryNextCalibEpoch).toString(QStringLiteral("dd.MM.yyyy HH:mm"))
            : QStringLiteral("—");
        emit requestWrite(0xB6623608u, epoch, curDisp, AccessRole::Installer);
    }));

    auto* stackBtnRow = new QHBoxLayout();
    auto* startCalibBtn = new QPushButton(QStringLiteral("Stack-Kalibrierung starten (com_service = 15)"), calibGroup);
    auto* stopCalibBtn = new QPushButton(QStringLiteral("Stack-Kalibrierung stoppen (com_service = 16)"), calibGroup);
    connect(startCalibBtn, &QPushButton::clicked, this, [this] {
        emit requestWrite(0x8FC89B10u, 15, QStringLiteral("Off (0)"), AccessRole::Installer);
    });
    connect(stopCalibBtn, &QPushButton::clicked, this, [this] {
        emit requestWrite(0x8FC89B10u, 16, QStringLiteral("Aktiv"), AccessRole::Installer);
    });
    stackBtnRow->addWidget(startCalibBtn);
    stackBtnRow->addWidget(stopCalibBtn);
    calibForm->addRow(QStringLiteral("Manuelle Aktion:"), stackBtnRow);
    instLay->addWidget(calibGroup);

    auto* flashBtnInst = new QPushButton(themeIcon(QStringLiteral("document-save")),
                                         QStringLiteral("Änderungen dauerhaft im WR-Flash sichern (com_service = 5)"), m_installerContainer);
    connect(flashBtnInst, &QPushButton::clicked, this, &SettingsPage::requestSaveFlash);
    instLay->addWidget(flashBtnInst);
    instLay->addStretch();

    instRoot->addWidget(m_installerContainer, 1);
    m_tabs->addTab(instTab, themeIcon(QStringLiteral("configure")), QStringLiteral("Installateur"));

    // ------------------------------------------------------------------------
    // TAB 3: HEIPHOSS / EXPERTE (SERVICE & DEEP CONTROLS)
    // ------------------------------------------------------------------------
    auto* heiTab = new QWidget(m_tabs);
    auto* heiRoot = new QVBoxLayout(heiTab);

    m_heiphossLockBanner = new QFrame(heiTab);
    m_heiphossLockBanner->setFrameShape(QFrame::StyledPanel);
    auto* hlLay = new QHBoxLayout(m_heiphossLockBanner);
    auto* hlTxt = new QLabel(
        QStringLiteral("ACHTUNG: Der Heiphoss- / Experten-Modus schaltet tiefe Service-Befehle, Flash-Speicheraktionen und "
                       "Schreibzugriffe im gesamten 895-OID-Parameter-Explorer frei. Falsche Werte können Netzschutz-Normen "
                       "(VDE-AR-N 4105), Batterie-Sicherheit oder Garantie beeinträchtigen."),
        m_heiphossLockBanner);
    hlTxt->setWordWrap(true);
    auto* hlUnlockBtn = new QPushButton(themeIcon(QStringLiteral("security-medium")), QStringLiteral("Heiphoss-Modus mit Warnung aktivieren…"), m_heiphossLockBanner);
    connect(hlUnlockBtn, &QPushButton::clicked, this, [this] { emit requestElevateRole(AccessRole::Heiphoss); });
    hlLay->addWidget(hlTxt, 1);
    hlLay->addWidget(hlUnlockBtn);
    heiRoot->addWidget(m_heiphossLockBanner);

    m_heiphossContainer = new QWidget(heiTab);
    auto* heiLay = new QVBoxLayout(m_heiphossContainer);
    heiLay->setContentsMargins(0, 0, 0, 0);
    heiLay->setSpacing(12);

    auto* flashBox = new QGroupBox(QStringLiteral("Flash-Speicher & Service-Befehle (Heiphoss / Experte)"), m_heiphossContainer);
    auto* flLay = new QVBoxLayout(flashBox);
    m_flashCyclesLbl = new QLabel(QStringLiteral("Flash Schreibzyklen: — · Löschzyklen: —"), flashBox);
    flLay->addWidget(m_flashCyclesLbl);

    auto* flashBtn = new QPushButton(themeIcon(QStringLiteral("document-save")),
                                     QStringLiteral("RAM-Parameter dauerhaft im Flash sichern (com_service = 5)"), flashBox);
    connect(flashBtn, &QPushButton::clicked, this, &SettingsPage::requestSaveFlash);
    flLay->addWidget(flashBtn);

    auto* wifiRestartBtn = new QPushButton(QStringLiteral("WLAN-/Kommunikationsmodul neu starten (com_service = 8)"), flashBox);
    connect(wifiRestartBtn, &QPushButton::clicked, this, [this] {
        emit requestWrite(0x8FC89B10u, 8, QStringLiteral("Running"), AccessRole::Heiphoss);
    });
    flLay->addWidget(wifiRestartBtn);
    heiLay->addWidget(flashBox);

    auto* expInfo = new QGroupBox(QStringLiteral("Vollzugriff über Parameter-Explorer (895 OIDs)"), m_heiphossContainer);
    auto* expLay = new QVBoxLayout(expInfo);
    auto* expTxt = new QLabel(
        QStringLiteral("Im aktiven Heiphoss-Modus ist im Tab „OID-Explorer (895)“ die Schaltfläche „Wert schreiben…“ "
                       "für alle beschreibbaren Register (inkl. grid_mon.*, frt.*, switch_on_cond.*, bat_mng_struct.*, io_board.*, nsm.*) freigeschaltet.\n\n"
                       "Jeder Schreibvorgang:\n"
                       "• liest zuvor automatisch den aktuellen Live-Wert aus,\n"
                       "• legt ein JSON-Backup im Tab „Backups & Protokoll“ ab,\n"
                       "• verlangt eine explizite Alt → Neu Bestätigung und liest zur Verifikation zurück."),
        expInfo);
    expTxt->setWordWrap(true);
    expLay->addWidget(expTxt);
    heiLay->addWidget(expInfo);
    heiLay->addStretch();

    heiRoot->addWidget(m_heiphossContainer, 1);
    m_tabs->addTab(heiTab, themeIcon(QStringLiteral("dialog-warning")), QStringLiteral("Heiphoss (Experte)"));

    // ------------------------------------------------------------------------
    // TAB 4: ÜBERSCHUSS-RELAIS-ASSISTENT (io_board.*)
    // ------------------------------------------------------------------------
    auto* relTab = new QWidget(m_tabs);
    auto* relRoot = new QVBoxLayout(relTab);
    m_relayContainer = new QWidget(relTab);
    auto* relLay = new QVBoxLayout(m_relayContainer);
    relLay->setContentsMargins(0, 0, 0, 0);
    relLay->setSpacing(10);

    auto* relInfo = new QLabel(
        QStringLiteral("Konfiguriert das Multifunktionsrelais am Wechselrichter (<code>io_board.*</code>) für "
                       "Wärmepumpe (SG-Ready), Heizstab oder Überschuss-Verbraucher. Änderungen erfordern den Installateur-Modus."),
        m_relayContainer);
    relInfo->setWordWrap(true);
    relLay->addWidget(relInfo);

    auto* tplRow = new QHBoxLayout();
    auto* sgBtn = new QPushButton(themeIcon(QStringLiteral("temperature-warm")),
                                  QStringLiteral("Vorlage: SG-Ready Wärmepumpe (1500/300 W · 180 s)"), m_relayContainer);
    auto* hsBtn = new QPushButton(themeIcon(QStringLiteral("utilities-energy-monitor")),
                                  QStringLiteral("Vorlage: Heizstab 2 kW (2200/500 W · 120 s)"), m_relayContainer);
    connect(sgBtn, &QPushButton::clicked, this, [this] {
        m_relayModeCombo->setCurrentIndex(2);
        m_relayEvalCombo->setCurrentIndex(1);
        m_relayOnWSpin->setValue(1500.0);
        m_relayOffWSpin->setValue(300.0);
        m_relayOnDelaySpin->setValue(180.0);
        m_relayOffDelaySpin->setValue(180.0);
    });
    connect(hsBtn, &QPushButton::clicked, this, [this] {
        m_relayModeCombo->setCurrentIndex(2);
        m_relayEvalCombo->setCurrentIndex(0);
        m_relayOnWSpin->setValue(2200.0);
        m_relayOffWSpin->setValue(500.0);
        m_relayOnDelaySpin->setValue(120.0);
        m_relayOffDelaySpin->setValue(120.0);
    });
    tplRow->addWidget(sgBtn);
    tplRow->addWidget(hsBtn);
    tplRow->addStretch();
    relLay->addLayout(tplRow);

    auto* relBox = new QGroupBox(QStringLiteral("Relais-Parameter (io_board.*)"), m_relayContainer);
    auto* rForm = new QFormLayout(relBox);

    m_relayModeCombo = new QComboBox(relBox);
    m_relayModeCombo->addItem(QStringLiteral("Nicht verwendet (0)"), 0);
    m_relayModeCombo->addItem(QStringLiteral("Alarm (1)"), 1);
    m_relayModeCombo->addItem(QStringLiteral("Verbraucher-Überschuss (2)"), 2);
    rForm->addRow(QStringLiteral("Relais-Modus:"), m_relayModeCombo);

    m_relayEvalCombo = new QComboBox(relBox);
    m_relayEvalCombo->addItem(QStringLiteral("Netzleistung (Pgrid)"), 0);
    m_relayEvalCombo->addItem(QStringLiteral("Netz + Batterieladung (Pgrid + Pbat)"), 1);
    rForm->addRow(QStringLiteral("Messgröße:"), m_relayEvalCombo);

    m_relayOnWSpin = new QDoubleSpinBox(relBox);
    m_relayOnWSpin->setRange(0.0, 20000.0);
    m_relayOnWSpin->setSuffix(QStringLiteral(" W"));
    m_relayOnWSpin->setDecimals(0);
    rForm->addRow(QStringLiteral("Einschaltschwelle:"), m_relayOnWSpin);

    m_relayOffWSpin = new QDoubleSpinBox(relBox);
    m_relayOffWSpin->setRange(0.0, 20000.0);
    m_relayOffWSpin->setSuffix(QStringLiteral(" W"));
    m_relayOffWSpin->setDecimals(0);
    rForm->addRow(QStringLiteral("Ausschaltschwelle:"), m_relayOffWSpin);

    m_relayOnDelaySpin = new QDoubleSpinBox(relBox);
    m_relayOnDelaySpin->setRange(0.0, 3600.0);
    m_relayOnDelaySpin->setSuffix(QStringLiteral(" s"));
    m_relayOnDelaySpin->setDecimals(0);
    rForm->addRow(QStringLiteral("Einschaltverzögerung:"), m_relayOnDelaySpin);

    m_relayOffDelaySpin = new QDoubleSpinBox(relBox);
    m_relayOffDelaySpin->setRange(0.0, 3600.0);
    m_relayOffDelaySpin->setSuffix(QStringLiteral(" s"));
    m_relayOffDelaySpin->setDecimals(0);
    rForm->addRow(QStringLiteral("Ausschaltverzögerung:"), m_relayOffDelaySpin);

    relLay->addWidget(relBox);

    auto* applyRelayBtn = new QPushButton(themeIcon(QStringLiteral("document-save")),
                                          QStringLiteral("Alle Relais-Parameter mit Diff-Bestätigung schreiben…"), m_relayContainer);
    connect(applyRelayBtn, &QPushButton::clicked, this, [this] {
        QVector<BatchWriteItem> items;
        items.append({0x5EE03C45u, m_relayModeCombo->currentData().toInt(), QString::number(m_snap.relay.mode)});
        items.append({0xF42D4DD0u, m_relayEvalCombo->currentData().toInt(), QString::number(m_snap.relay.evalValue)});
        items.append({0xBCC6F92Fu, m_relayOnWSpin->value(), QStringLiteral("%1 W").arg(m_snap.relay.onThresholdW, 0, 'f', 0)});
        items.append({0xE52B89FAu, m_relayOffWSpin->value(), QStringLiteral("%1 W").arg(m_snap.relay.offThresholdW, 0, 'f', 0)});
        items.append({0x7689BE6Au, m_relayOnDelaySpin->value(), QStringLiteral("%1 s").arg(m_snap.relay.onDelayS, 0, 'f', 0)});
        items.append({0x2E0C6220u, m_relayOffDelaySpin->value(), QStringLiteral("%1 s").arg(m_snap.relay.offDelayS, 0, 'f', 0)});
        emit requestWriteBatch(QStringLiteral("Überschuss-Relais (io_board.*)"), items, AccessRole::Installer);
    });
    relLay->addWidget(applyRelayBtn);
    relLay->addStretch();
    relRoot->addWidget(m_relayContainer, 1);
    m_tabs->addTab(relTab, themeIcon(QStringLiteral("switches")), QStringLiteral("Überschuss-Relais"));

    // ------------------------------------------------------------------------
    // TAB 5: ZEITPLÄNE (power_mng.schedule[0..9] – 24-Byte Binärformat)
    // ------------------------------------------------------------------------
    m_schedSlots.resize(10);
    for (int i = 0; i < 10; ++i) {
        m_schedSlots[i].index = i;
    }

    auto* schedTab = new QWidget(m_tabs);
    auto* schedLay = new QVBoxLayout(schedTab);
    schedLay->setSpacing(8);

    // Strategy & action bar
    auto* schedBar = new QHBoxLayout();
    m_schedStrategyLbl = new QLabel(QStringLiteral("SOC-Strategie: —"), schedTab);
    m_schedStrategyLbl->setWordWrap(false);
    m_schedStrategyToggleBtn = new QPushButton(themeIcon(QStringLiteral("view-calendar-list")),
                                               QStringLiteral("Zeitplan aktivieren"), schedTab);
    connect(m_schedStrategyToggleBtn, &QPushButton::clicked, this, [this] {
        const bool isSched = (m_snap.socStrategyCode == 5);
        const int targetCode = isSched ? 4 : 5;
        emit requestWrite(0xF168B748u, targetCode, m_snap.socStrategyLabel, AccessRole::User);
    });

    auto* readSchedBtn = new QPushButton(themeIcon(QStringLiteral("view-refresh")), QStringLiteral("Aus WR neu lesen"), schedTab);
    connect(readSchedBtn, &QPushButton::clicked, this, [this] {
        m_schedEditorDirty = false;
        emit requestRefreshSchedules();
    });

    auto* pickFreeBtn = new QPushButton(themeIcon(QStringLiteral("list-add")), QStringLiteral("Freien Slot wählen"), schedTab);
    connect(pickFreeBtn, &QPushButton::clicked, this, [this] {
        int freeIdx = -1;
        for (int i = 0; i < m_schedSlots.size(); ++i) {
            if (!m_schedSlots[i].valid) {
                freeIdx = i;
                break;
            }
        }
        if (freeIdx < 0) {
            QMessageBox::information(this, QStringLiteral("Zeitpläne"),
                                     QStringLiteral("Alle 10 Slots (0–9) sind bereits belegt. Bitte einen bestehenden Slot bearbeiten oder löschen."));
            return;
        }
        m_schedEditorDirty = false;
        loadSlotIntoEditor(freeIdx);
        // Pre-fill a sensible active draft for a brand-new slot
        m_schedEditorLoading = true;
        m_schedEnabledCheck->setChecked(true);
        m_schedTimeEdit->setTime(QTime(6, 0));
        m_schedModeCombo->setCurrentIndex(0);
        updateScheduleParamControls(ScheduleMode::Charge, false);
        m_schedParamSpin->setValue(1000.0);
        m_schedUseWeekdaysCheck->setChecked(true);
        for (int d = 0; d < 7; ++d) {
            m_schedDayBtns[d]->setChecked(true);
            m_schedDayBtns[d]->setEnabled(true);
        }
        m_schedEditorLoading = false;
        syncDraftFromEditor();
        m_schedEditorDirty = true;
        refreshSchedulePreview();
        refreshTimelineWithDraft();
    });

    auto* flashSchedBtn = new QPushButton(themeIcon(QStringLiteral("document-save")), QStringLiteral("Im WR-Flash sichern"), schedTab);
    connect(flashSchedBtn, &QPushButton::clicked, this, &SettingsPage::requestSaveFlash);

    schedBar->addWidget(m_schedStrategyLbl);
    schedBar->addWidget(m_schedStrategyToggleBtn);
    schedBar->addStretch();
    schedBar->addWidget(readSchedBtn);
    schedBar->addWidget(pickFreeBtn);
    schedBar->addWidget(flashSchedBtn);
    schedLay->addLayout(schedBar);

    // Visual 7-day x 24h timeline
    m_schedTimeline = new ScheduleTimelineWidget(schedTab);
    m_schedTimeline->setSelectedSlot(0);
    schedLay->addWidget(m_schedTimeline);

    auto* legendRow = new QHBoxLayout();
    legendRow->setSpacing(14);
    auto addLegendDot = [&](const QString& colorHex, const QString& label) {
        auto* dot = new QLabel(schedTab);
        dot->setFixedSize(12, 12);
        dot->setStyleSheet(QStringLiteral("background:%1; border-radius:3px;").arg(colorHex));
        legendRow->addWidget(dot);
        legendRow->addWidget(new QLabel(label, schedTab));
    };
    addLegendDot(QStringLiteral("#10b981"), QStringLiteral("Laden"));
    addLegendDot(QStringLiteral("#f59e0b"), QStringLiteral("Entladen"));
    addLegendDot(QStringLiteral("#3daee9"), QStringLiteral("SOC Ziel"));
    addLegendDot(QStringLiteral("#8b5cf6"), QStringLiteral("Intern"));
    auto* hintLbl = new QLabel(QStringLiteral("Startmarkierung ziehen = Uhrzeit ändern (Shift = 1-Min-Schritte) · Rote Linie = Jetzt"), schedTab);
    setMutedLabel(hintLbl);
    legendRow->addStretch();
    legendRow->addWidget(hintLbl);
    schedLay->addLayout(legendRow);

    // Bottom splitter: 10-slot table (left) + editor panel (right)
    auto* schedSplitter = new QSplitter(Qt::Horizontal, schedTab);

    m_scheduleTable = new QTableWidget(10, 5, schedSplitter);
    m_scheduleTable->setHorizontalHeaderLabels({
        QStringLiteral("Slot"), QStringLiteral("Zeit"), QStringLiteral("Modus"),
        QStringLiteral("Wert"), QStringLiteral("Wochentage")
    });
    m_scheduleTable->verticalHeader()->setVisible(false);
    m_scheduleTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_scheduleTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_scheduleTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_scheduleTable->setAlternatingRowColors(true);
    m_scheduleTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_scheduleTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_scheduleTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_scheduleTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_scheduleTable->horizontalHeader()->setStretchLastSection(true);
    schedSplitter->addWidget(m_scheduleTable);

    auto* editorBox = new QGroupBox(QStringLiteral("Slot-Editor"), schedSplitter);
    editorBox->setMinimumWidth(330);
    auto* edLay = new QVBoxLayout(editorBox);
    edLay->setSpacing(8);

    m_schedEditorTitle = new QLabel(QStringLiteral("<b>Slot #0</b>"), editorBox);
    edLay->addWidget(m_schedEditorTitle);

    auto* edForm = new QFormLayout();
    m_schedEnabledCheck = new QCheckBox(QStringLiteral("Slot aktiv"), editorBox);
    edForm->addRow(QStringLiteral("Status:"), m_schedEnabledCheck);

    m_schedTimeEdit = new QTimeEdit(QTime(0, 0), editorBox);
    m_schedTimeEdit->setDisplayFormat(QStringLiteral("HH:mm"));
    edForm->addRow(QStringLiteral("Startzeit:"), m_schedTimeEdit);

    m_schedModeCombo = new QComboBox(editorBox);
    m_schedModeCombo->addItem(QStringLiteral("Laden"), static_cast<int>(ScheduleMode::Charge));
    m_schedModeCombo->addItem(QStringLiteral("Entladen"), static_cast<int>(ScheduleMode::Discharge));
    m_schedModeCombo->addItem(QStringLiteral("SOC Ziel"), static_cast<int>(ScheduleMode::SocTarget));
    m_schedModeCombo->addItem(QStringLiteral("Intern"), static_cast<int>(ScheduleMode::Internal));
    edForm->addRow(QStringLiteral("Arbeitsmodus:"), m_schedModeCombo);

    m_schedParamLabel = new QLabel(QStringLiteral("Ladeleistung:"), editorBox);
    m_schedParamSpin = new QDoubleSpinBox(editorBox);
    m_schedParamSpin->setRange(0.0, 10000.0);
    m_schedParamSpin->setSingleStep(50.0);
    m_schedParamSpin->setDecimals(1);
    m_schedParamSpin->setSuffix(QStringLiteral(" W"));
    edForm->addRow(m_schedParamLabel, m_schedParamSpin);
    edLay->addLayout(edForm);

    m_schedUseWeekdaysCheck = new QCheckBox(QStringLiteral("Wochentage auswählen"), editorBox);
    m_schedUseWeekdaysCheck->setChecked(true);
    edLay->addWidget(m_schedUseWeekdaysCheck);

    auto* daysRow = new QHBoxLayout();
    daysRow->setSpacing(4);
    static const char* kDayShort[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
    for (int d = 0; d < 7; ++d) {
        auto* btn = new QPushButton(QLatin1String(kDayShort[d]), editorBox);
        btn->setCheckable(true);
        btn->setChecked(true);
        btn->setMinimumWidth(34);
        m_schedDayBtns[d] = btn;
        daysRow->addWidget(btn);
    }
    edLay->addLayout(daysRow);

    auto* quickDaysRow = new QHBoxLayout();
    auto* allDaysBtn = new QPushButton(QStringLiteral("Alle"), editorBox);
    auto* workDaysBtn = new QPushButton(QStringLiteral("Mo–Fr"), editorBox);
    auto* wkndDaysBtn = new QPushButton(QStringLiteral("Sa–So"), editorBox);
    quickDaysRow->addWidget(allDaysBtn);
    quickDaysRow->addWidget(workDaysBtn);
    quickDaysRow->addWidget(wkndDaysBtn);
    quickDaysRow->addStretch();
    edLay->addLayout(quickDaysRow);

    m_schedPreviewLbl = new QLabel(editorBox);
    m_schedPreviewLbl->setWordWrap(true);
    setMutedLabel(m_schedPreviewLbl);
    QFont pf = m_schedPreviewLbl->font();
    pf.setPointSizeF(8.5);
    m_schedPreviewLbl->setFont(pf);
    edLay->addWidget(m_schedPreviewLbl);

    edLay->addStretch();

    auto* edBtnRow = new QHBoxLayout();
    m_schedWriteBtn = new QPushButton(themeIcon(QStringLiteral("document-save")), QStringLiteral("In WR schreiben"), editorBox);
    m_schedDeleteBtn = new QPushButton(themeIcon(QStringLiteral("edit-delete")), QStringLiteral("Slot löschen"), editorBox);
    edBtnRow->addWidget(m_schedWriteBtn, 1);
    edBtnRow->addWidget(m_schedDeleteBtn);
    edLay->addLayout(edBtnRow);

    schedSplitter->addWidget(editorBox);
    schedSplitter->setStretchFactor(0, 3);
    schedSplitter->setStretchFactor(1, 2);
    schedLay->addWidget(schedSplitter, 1);

    // Wire interactive editor signals
    auto markSchedDirty = [this] {
        if (m_schedEditorLoading) return;
        syncDraftFromEditor();
        m_schedEditorDirty = true;
        refreshSchedulePreview();
        refreshTimelineWithDraft();
    };

    connect(m_schedEnabledCheck, &QCheckBox::toggled, this, [markSchedDirty](bool) { markSchedDirty(); });
    connect(m_schedTimeEdit, &QTimeEdit::timeChanged, this, [markSchedDirty](const QTime&) { markSchedDirty(); });
    connect(m_schedModeCombo, &QComboBox::currentIndexChanged, this, [this, markSchedDirty](int) {
        if (m_schedEditorLoading) return;
        const auto mode = static_cast<ScheduleMode>(m_schedModeCombo->currentData().toInt());
        m_schedEditorLoading = true;
        updateScheduleParamControls(mode, false);
        m_schedEditorLoading = false;
        markSchedDirty();
    });
    connect(m_schedParamSpin, &QDoubleSpinBox::valueChanged, this, [markSchedDirty](double) { markSchedDirty(); });
    connect(m_schedUseWeekdaysCheck, &QCheckBox::toggled, this, [this, markSchedDirty](bool checked) {
        for (int d = 0; d < 7; ++d) m_schedDayBtns[d]->setEnabled(checked);
        markSchedDirty();
    });
    for (int d = 0; d < 7; ++d) {
        connect(m_schedDayBtns[d], &QPushButton::toggled, this, [markSchedDirty](bool) { markSchedDirty(); });
    }
    auto applyDayMask = [this, markSchedDirty](quint8 mask) {
        m_schedEditorLoading = true;
        m_schedUseWeekdaysCheck->setChecked(true);
        for (int d = 0; d < 7; ++d) {
            m_schedDayBtns[d]->setEnabled(true);
            m_schedDayBtns[d]->setChecked((mask & (1u << d)) != 0);
        }
        m_schedEditorLoading = false;
        markSchedDirty();
    };
    connect(allDaysBtn, &QPushButton::clicked, this, [applyDayMask] { applyDayMask(0x7Fu); });
    connect(workDaysBtn, &QPushButton::clicked, this, [applyDayMask] { applyDayMask(0x1Fu); });
    connect(wkndDaysBtn, &QPushButton::clicked, this, [applyDayMask] { applyDayMask(0x60u); });

    connect(m_scheduleTable, &QTableWidget::currentCellChanged, this, [this](int row, int, int prevRow, int) {
        if (row < 0 || row >= 10 || row == prevRow) return;
        if (!m_schedEditorLoading) {
            m_schedEditorDirty = false;
            loadSlotIntoEditor(row);
        }
    });

    connect(m_schedTimeline, &ScheduleTimelineWidget::slotSelected, this, [this](int idx) {
        if (idx < 0 || idx >= 10) return;
        if (idx != m_selectedSchedSlot) {
            m_schedEditorDirty = false;
            loadSlotIntoEditor(idx);
        }
    });

    connect(m_schedTimeline, &ScheduleTimelineWidget::slotTimeDragged, this, [this](int idx, quint32 newSec) {
        if (idx < 0 || idx >= 10) return;
        if (idx != m_selectedSchedSlot) {
            loadSlotIntoEditor(idx);
        }
        m_schedEditorLoading = true;
        const int hh = static_cast<int>((newSec / 3600u) % 24u);
        const int mm = static_cast<int>((newSec % 3600u) / 60u);
        m_schedTimeEdit->setTime(QTime(hh, mm));
        m_schedEditorLoading = false;
        syncDraftFromEditor();
        m_schedEditorDirty = true;
        refreshSchedulePreview();
        refreshTimelineWithDraft();
    });

    connect(m_schedWriteBtn, &QPushButton::clicked, this, [this] {
        syncDraftFromEditor();
        m_schedDraft.valid = true;
        const quint32 targetOid = RctProtocol::scheduleOidForSlot(m_selectedSchedSlot);
        const QString oldDisp = (m_selectedSchedSlot < m_schedSlots.size())
            ? RctProtocol::formatScheduleSlot(m_schedSlots[m_selectedSchedSlot])
            : QStringLiteral("Leer / Gelöscht");
        const QByteArray payload = RctProtocol::encodeScheduleSlot(m_schedDraft);
        emit requestWrite(targetOid, QVariant(payload), oldDisp, AccessRole::User);
    });

    connect(m_schedDeleteBtn, &QPushButton::clicked, this, [this] {
        const quint32 targetOid = RctProtocol::scheduleOidForSlot(m_selectedSchedSlot);
        const QString oldDisp = (m_selectedSchedSlot < m_schedSlots.size())
            ? RctProtocol::formatScheduleSlot(m_schedSlots[m_selectedSchedSlot])
            : QStringLiteral("Leer / Gelöscht");
        emit requestWrite(targetOid, QVariant(QByteArray(24, '\0')), oldDisp, AccessRole::User);
    });

    refreshScheduleTable();
    loadSlotIntoEditor(0);
    m_tabs->addTab(schedTab, themeIcon(QStringLiteral("view-calendar-list")), QStringLiteral("Zeitpläne (10 Slots)"));

    // ------------------------------------------------------------------------
    // Dirty-state tracking for User / Installer / Relay controls (prevents snap-back)
    // ------------------------------------------------------------------------
    auto trackWidget = [&](quint32 oid, QWidget* w) {
        m_oidToWidget.insert(oid, w);
    };
    trackWidget(0xCE266F0Fu, m_socMinSpin);
    trackWidget(0x97997C93u, m_socMaxSpin);
    trackWidget(0x8EBF9574u, m_socMinIslandSpin);
    trackWidget(0xF168B748u, m_socStrategyCombo);
    trackWidget(0x29BDA75Fu, m_dispBrightSlider);
    trackWidget(0xF247BB16u, m_dispContrastSpin);
    trackWidget(0x67BF3003u, m_dispRotateCheck);
    trackWidget(0x4BC0F974u, m_maxSolarSpin);
    trackWidget(0xFE1AA500u, m_powerRedPctSpin);
    trackWidget(0x36A9E9A6u, m_useExtPowerCheck);
    trackWidget(0x93C0C2E2u, m_calibIntervalSpin);
    trackWidget(0x672552DCu, m_calibDaysAdvanceSpin);
    trackWidget(0xF393B7B0u, m_calibPowerSpin);
    trackWidget(0xB53DA92Du, m_calibDischargePowerSpin);
    trackWidget(0xB6623608u, m_nextCalibDateEdit);
    trackWidget(0x5EE03C45u, m_relayModeCombo);
    trackWidget(0xF42D4DD0u, m_relayEvalCombo);
    trackWidget(0xBCC6F92Fu, m_relayOnWSpin);
    trackWidget(0xE52B89FAu, m_relayOffWSpin);
    trackWidget(0x7689BE6Au, m_relayOnDelaySpin);
    trackWidget(0x2E0C6220u, m_relayOffDelaySpin);

    auto markDirty = [this](QWidget* w) {
        if (!m_populating && w) m_dirtyWidgets.insert(w);
    };
    connect(m_socMinSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_socMinSpin); });
    connect(m_socMaxSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_socMaxSpin); });
    connect(m_socMinIslandSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_socMinIslandSpin); });
    connect(m_socStrategyCombo, &QComboBox::currentIndexChanged, this, [this, markDirty](int) { markDirty(m_socStrategyCombo); });
    connect(m_dispBrightSlider, &QSlider::valueChanged, this, [this, markDirty](int) { markDirty(m_dispBrightSlider); });
    connect(m_dispContrastSpin, &QSpinBox::valueChanged, this, [this, markDirty](int) { markDirty(m_dispContrastSpin); });
    connect(m_dispRotateCheck, &QCheckBox::toggled, this, [this, markDirty](bool) { markDirty(m_dispRotateCheck); });
    connect(m_maxSolarSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_maxSolarSpin); });
    connect(m_powerRedPctSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_powerRedPctSpin); });
    connect(m_useExtPowerCheck, &QCheckBox::toggled, this, [this, markDirty](bool) { markDirty(m_useExtPowerCheck); });
    connect(m_calibIntervalSpin, &QSpinBox::valueChanged, this, [this, markDirty](int) { markDirty(m_calibIntervalSpin); });
    connect(m_calibDaysAdvanceSpin, &QSpinBox::valueChanged, this, [this, markDirty](int) { markDirty(m_calibDaysAdvanceSpin); });
    connect(m_calibPowerSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_calibPowerSpin); });
    connect(m_calibDischargePowerSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_calibDischargePowerSpin); });
    connect(m_nextCalibDateEdit, &QDateTimeEdit::dateTimeChanged, this, [this, markDirty](const QDateTime&) { markDirty(m_nextCalibDateEdit); });
    connect(m_relayModeCombo, &QComboBox::currentIndexChanged, this, [this, markDirty](int) { markDirty(m_relayModeCombo); });
    connect(m_relayEvalCombo, &QComboBox::currentIndexChanged, this, [this, markDirty](int) { markDirty(m_relayEvalCombo); });
    connect(m_relayOnWSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_relayOnWSpin); });
    connect(m_relayOffWSpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_relayOffWSpin); });
    connect(m_relayOnDelaySpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_relayOnDelaySpin); });
    connect(m_relayOffDelaySpin, &QDoubleSpinBox::valueChanged, this, [this, markDirty](double) { markDirty(m_relayOffDelaySpin); });

    root->addWidget(m_tabs);
    setActiveRole(AccessRole::User);
}

void SettingsPage::clearDirtyForOid(quint32 oid) {
    if (QWidget* w = m_oidToWidget.value(oid, nullptr)) {
        m_dirtyWidgets.remove(w);
    }
    if (RctProtocol::isScheduleOid(oid) && RctProtocol::scheduleSlotIndex(oid) == m_selectedSchedSlot) {
        m_schedEditorDirty = false;
        refreshSchedulePreview();
    }
}

void SettingsPage::clearAllDirty() {
    m_dirtyWidgets.clear();
    m_schedEditorDirty = false;
    refreshSchedulePreview();
}

void SettingsPage::updateScheduleParamControls(ScheduleMode mode, bool preserveValue) {
    if (!m_schedParamSpin || !m_schedParamLabel) return;
    switch (mode) {
    case ScheduleMode::Charge:
        m_schedParamLabel->setText(QStringLiteral("Ladeleistung:"));
        m_schedParamSpin->setEnabled(true);
        m_schedParamSpin->setRange(0.0, 10000.0);
        m_schedParamSpin->setSingleStep(50.0);
        m_schedParamSpin->setDecimals(1);
        m_schedParamSpin->setSuffix(QStringLiteral(" W"));
        if (!preserveValue && m_schedParamSpin->value() <= 1.0) m_schedParamSpin->setValue(1000.0);
        break;
    case ScheduleMode::Discharge:
        m_schedParamLabel->setText(QStringLiteral("Entladeleistung:"));
        m_schedParamSpin->setEnabled(true);
        m_schedParamSpin->setRange(0.0, 10000.0);
        m_schedParamSpin->setSingleStep(50.0);
        m_schedParamSpin->setDecimals(1);
        m_schedParamSpin->setSuffix(QStringLiteral(" W"));
        if (!preserveValue && m_schedParamSpin->value() <= 1.0) m_schedParamSpin->setValue(1000.0);
        break;
    case ScheduleMode::SocTarget:
        m_schedParamLabel->setText(QStringLiteral("Ziel-SOC:"));
        m_schedParamSpin->setEnabled(true);
        m_schedParamSpin->setRange(5.0, 100.0);
        m_schedParamSpin->setSingleStep(5.0);
        m_schedParamSpin->setDecimals(0);
        m_schedParamSpin->setSuffix(QStringLiteral(" %"));
        if (!preserveValue) m_schedParamSpin->setValue(80.0);
        break;
    case ScheduleMode::Internal:
        m_schedParamLabel->setText(QStringLiteral("Parameter:"));
        m_schedParamSpin->setEnabled(false);
        m_schedParamSpin->setRange(0.0, 0.0);
        m_schedParamSpin->setDecimals(0);
        m_schedParamSpin->setSuffix(QStringLiteral("  (WR regelt intern)"));
        m_schedParamSpin->setValue(0.0);
        break;
    }
}

void SettingsPage::loadSlotIntoEditor(int slotIdx) {
    if (slotIdx < 0 || slotIdx >= 10) return;
    m_selectedSchedSlot = slotIdx;
    while (m_schedSlots.size() < 10) {
        ScheduleSlot empty;
        empty.index = m_schedSlots.size();
        m_schedSlots.append(empty);
    }

    const ScheduleSlot s = m_schedSlots[slotIdx];
    m_schedDraft = s;
    m_schedDraft.index = slotIdx;

    m_schedEditorLoading = true;
    m_scheduleTable->blockSignals(true);
    m_scheduleTable->selectRow(slotIdx);
    m_scheduleTable->blockSignals(false);
    m_schedTimeline->setSelectedSlot(slotIdx);

    if (!s.valid) {
        m_schedEnabledCheck->setChecked(true);
        m_schedTimeEdit->setTime(QTime(0, 0));
        m_schedModeCombo->setCurrentIndex(0);
        updateScheduleParamControls(ScheduleMode::Charge, false);
        m_schedParamSpin->setValue(1000.0);
        m_schedUseWeekdaysCheck->setChecked(true);
        for (int d = 0; d < 7; ++d) {
            m_schedDayBtns[d]->setChecked(true);
            m_schedDayBtns[d]->setEnabled(true);
        }
    } else {
        m_schedEnabledCheck->setChecked(s.enabled);
        const int hh = static_cast<int>((s.timeOfDaySec / 3600u) % 24u);
        const int mm = static_cast<int>((s.timeOfDaySec % 3600u) / 60u);
        m_schedTimeEdit->setTime(QTime(hh, mm));
        const int mIdx = m_schedModeCombo->findData(static_cast<int>(s.mode));
        if (mIdx >= 0) m_schedModeCombo->setCurrentIndex(mIdx);
        updateScheduleParamControls(s.mode, true);
        if (s.mode == ScheduleMode::SocTarget) {
            m_schedParamSpin->setValue(std::round(s.paramValue * 100.0f));
        } else if (s.mode == ScheduleMode::Internal) {
            m_schedParamSpin->setValue(0.0);
        } else {
            m_schedParamSpin->setValue(s.paramValue);
        }
        m_schedUseWeekdaysCheck->setChecked(s.useWeekdays);
        for (int d = 0; d < 7; ++d) {
            m_schedDayBtns[d]->setEnabled(s.useWeekdays);
            m_schedDayBtns[d]->setChecked((s.weekdayMask & (1u << d)) != 0);
        }
    }
    m_schedEditorLoading = false;
    refreshSchedulePreview();
    refreshTimelineWithDraft();
}

void SettingsPage::syncDraftFromEditor() {
    m_schedDraft.index = m_selectedSchedSlot;
    m_schedDraft.valid = true;
    m_schedDraft.enabled = m_schedEnabledCheck->isChecked();
    const QTime t = m_schedTimeEdit->time();
    m_schedDraft.timeOfDaySec = static_cast<quint32>(t.hour() * 3600 + t.minute() * 60);
    m_schedDraft.mode = static_cast<ScheduleMode>(m_schedModeCombo->currentData().toInt());
    if (m_schedDraft.mode == ScheduleMode::SocTarget) {
        m_schedDraft.paramValue = static_cast<float>(m_schedParamSpin->value() / 100.0);
    } else if (m_schedDraft.mode == ScheduleMode::Internal) {
        m_schedDraft.paramValue = 0.0f;
    } else {
        m_schedDraft.paramValue = static_cast<float>(m_schedParamSpin->value());
    }
    m_schedDraft.useWeekdays = m_schedUseWeekdaysCheck->isChecked();
    quint8 mask = 0;
    for (int d = 0; d < 7; ++d) {
        if (m_schedDayBtns[d]->isChecked()) mask |= static_cast<quint8>(1u << d);
    }
    m_schedDraft.weekdayMask = mask;
}

void SettingsPage::refreshScheduleTable() {
    if (!m_scheduleTable) return;
    while (m_schedSlots.size() < 10) {
        ScheduleSlot empty;
        empty.index = m_schedSlots.size();
        m_schedSlots.append(empty);
    }
    const QColor muted = palette().color(QPalette::PlaceholderText).isValid()
        ? palette().color(QPalette::PlaceholderText)
        : palette().color(QPalette::Mid);

    for (int i = 0; i < 10; ++i) {
        const auto& s = m_schedSlots[i];
        auto setCell = [&](int col, const QString& txt, bool dim = false) {
            auto* item = new QTableWidgetItem(txt);
            if (dim) item->setForeground(muted);
            m_scheduleTable->setItem(i, col, item);
        };
        setCell(0, QStringLiteral("#%1").arg(i), !s.valid);
        if (!s.valid) {
            setCell(1, QStringLiteral("—"), true);
            setCell(2, QStringLiteral("frei"), true);
            setCell(3, QStringLiteral("—"), true);
            setCell(4, QStringLiteral("—"), true);
        } else {
            const quint32 hh = (s.timeOfDaySec / 3600u) % 24u;
            const quint32 mm = (s.timeOfDaySec % 3600u) / 60u;
            QString valStr = QStringLiteral("—");
            if (s.mode == ScheduleMode::Charge || s.mode == ScheduleMode::Discharge) {
                valStr = QStringLiteral("%1 W").arg(s.paramValue, 0, 'f', 0);
            } else if (s.mode == ScheduleMode::SocTarget) {
                valStr = QStringLiteral("%1 %").arg(s.paramValue * 100.0f, 0, 'f', 0);
            }
            const QString modeStr = s.enabled
                ? RctProtocol::scheduleModeLabel(s.mode)
                : QStringLiteral("%1 (aus)").arg(RctProtocol::scheduleModeLabel(s.mode));
            setCell(1, QStringLiteral("%1:%2").arg(hh, 2, 10, QLatin1Char('0')).arg(mm, 2, 10, QLatin1Char('0')), !s.enabled);
            setCell(2, modeStr, !s.enabled);
            setCell(3, valStr, !s.enabled);
            setCell(4, RctProtocol::formatWeekdayMask(s.weekdayMask, s.useWeekdays), !s.enabled);
        }
    }
    m_scheduleTable->blockSignals(true);
    m_scheduleTable->selectRow(m_selectedSchedSlot);
    m_scheduleTable->blockSignals(false);
}

void SettingsPage::refreshSchedulePreview() {
    if (!m_schedEditorTitle || !m_schedPreviewLbl) return;
    const quint32 slotOid = RctProtocol::scheduleOidForSlot(m_selectedSchedSlot);
    m_schedEditorTitle->setText(QStringLiteral("<b>Slot #%1</b> (<code>0x%2</code>)%3")
        .arg(m_selectedSchedSlot)
        .arg(slotOid, 8, 16, QLatin1Char('0')).toUpper()
        .arg(m_schedEditorDirty ? QStringLiteral(" · <i>ungespeicherte Änderung</i>") : QString()));

    if (!m_schedDraft.valid && !m_schedEditorDirty) {
        m_schedPreviewLbl->setText(QStringLiteral("Slot ist aktuell leer. Bearbeite die Felder oben und klicke auf „In WR schreiben“."));
    } else {
        const QByteArray bytes = RctProtocol::encodeScheduleSlot(m_schedDraft);
        const QString hexShort = QString::fromLatin1(bytes.left(12).toHex(' '));
        m_schedPreviewLbl->setText(QStringLiteral("Vorschau: %1\nWire (Bytes 0–11): %2")
            .arg(RctProtocol::formatScheduleSlot(m_schedDraft), hexShort));
    }
}

void SettingsPage::refreshTimelineWithDraft() {
    if (!m_schedTimeline) return;
    QVector<ScheduleSlot> display = m_schedSlots;
    while (display.size() < 10) {
        ScheduleSlot empty;
        empty.index = display.size();
        display.append(empty);
    }
    if (m_schedEditorDirty && m_selectedSchedSlot >= 0 && m_selectedSchedSlot < display.size()) {
        display[m_selectedSchedSlot] = m_schedDraft;
    }
    m_schedTimeline->setSlots(display);
    m_schedTimeline->setSelectedSlot(m_selectedSchedSlot);
}

void SettingsPage::setActiveRole(AccessRole role) {
    m_role = role;
    const bool hasInst = (role == AccessRole::Installer || role == AccessRole::Heiphoss);
    const bool hasHei = (role == AccessRole::Heiphoss);
    m_installerLockBanner->setVisible(!hasInst);
    m_installerContainer->setEnabled(hasInst);
    if (m_relayContainer) m_relayContainer->setEnabled(hasInst);
    m_heiphossLockBanner->setVisible(!hasHei);
    m_heiphossContainer->setEnabled(hasHei);
}

void SettingsPage::updateSnapshot(const TelemetrySnapshot& s) {
    m_snap = s;
    if (m_populating) return;
    m_populating = true;

    // Only overwrite widgets if they don't currently have focus and aren't locally dirty;
    // if an incoming WR value already matches a dirty widget, clear its dirty flag.
    auto syncDouble = [&](QDoubleSpinBox* w, double val, double tol = 0.05) {
        if (!w) return;
        if (m_dirtyWidgets.contains(w) && std::abs(w->value() - val) <= tol) m_dirtyWidgets.remove(w);
        if (!w->hasFocus() && !m_dirtyWidgets.contains(w)) w->setValue(val);
    };
    auto syncInt = [&](QSpinBox* w, int val) {
        if (!w) return;
        if (m_dirtyWidgets.contains(w) && w->value() == val) m_dirtyWidgets.remove(w);
        if (!w->hasFocus() && !m_dirtyWidgets.contains(w)) w->setValue(val);
    };
    auto syncSlider = [&](QSlider* w, int val) {
        if (!w) return;
        if (m_dirtyWidgets.contains(w) && w->value() == val) m_dirtyWidgets.remove(w);
        if (!w->hasFocus() && !m_dirtyWidgets.contains(w)) w->setValue(val);
    };
    auto syncCheck = [&](QCheckBox* w, bool val) {
        if (!w) return;
        if (m_dirtyWidgets.contains(w) && w->isChecked() == val) m_dirtyWidgets.remove(w);
        if (!w->hasFocus() && !m_dirtyWidgets.contains(w)) w->setChecked(val);
    };
    auto syncCombo = [&](QComboBox* w, int dataVal) {
        if (!w) return;
        if (m_dirtyWidgets.contains(w) && w->currentData().toInt() == dataVal) m_dirtyWidgets.remove(w);
        if (!w->hasFocus() && !m_dirtyWidgets.contains(w)) {
            int idx = w->findData(dataVal);
            if (idx >= 0) w->setCurrentIndex(idx);
        }
    };

    syncDouble(m_socMinSpin, std::round(s.batterySocMinPct));
    syncDouble(m_socMaxSpin, std::round(s.batterySocMaxPct));
    syncDouble(m_socMinIslandSpin, std::round(s.batterySocMinIslandPct));
    syncCombo(m_socStrategyCombo, s.socStrategyCode);
    syncSlider(m_dispBrightSlider, s.displayBrightness);
    syncInt(m_dispContrastSpin, s.displayContrast);
    syncCheck(m_dispRotateCheck, s.displayRotated);

    syncDouble(m_maxSolarSpin, s.maxSolarWp, 1.0);
    syncDouble(m_powerRedPctSpin, s.powerReductionRatio * 100.0, 0.2);
    syncCheck(m_useExtPowerCheck, s.useGridPowerEnable);
    syncInt(m_calibIntervalSpin, s.batteryCalibIntervalDays);
    syncInt(m_calibDaysAdvanceSpin, s.batteryCalibDaysInAdvance);
    syncDouble(m_calibPowerSpin, s.batteryCalibChargeW, 1.0);
    syncDouble(m_calibDischargePowerSpin, s.batteryCalibDischargeW, 1.0);
    if (s.batteryNextCalibEpoch > 0 && m_nextCalibDateEdit) {
        const QDateTime incomingDt = QDateTime::fromSecsSinceEpoch(s.batteryNextCalibEpoch);
        if (m_dirtyWidgets.contains(m_nextCalibDateEdit) &&
            std::abs(m_nextCalibDateEdit->dateTime().toSecsSinceEpoch() - incomingDt.toSecsSinceEpoch()) <= 60) {
            m_dirtyWidgets.remove(m_nextCalibDateEdit);
        }
        if (!m_nextCalibDateEdit->hasFocus() && !m_dirtyWidgets.contains(m_nextCalibDateEdit)) {
            m_nextCalibDateEdit->setDateTime(incomingDt);
        }
    }

    syncCombo(m_relayModeCombo, s.relay.mode);
    syncCombo(m_relayEvalCombo, s.relay.evalValue);
    syncDouble(m_relayOnWSpin, s.relay.onThresholdW, 1.0);
    syncDouble(m_relayOffWSpin, s.relay.offThresholdW, 1.0);
    syncDouble(m_relayOnDelaySpin, s.relay.onDelayS, 1.0);
    syncDouble(m_relayOffDelaySpin, s.relay.offDelayS, 1.0);

    // Schedule strategy banner & slots
    if (m_schedStrategyLbl && m_schedStrategyToggleBtn) {
        const bool isSched = (s.socStrategyCode == 5);
        m_schedStrategyLbl->setText(isSched
            ? QStringLiteral("<b style='color:#10b981'>● SOC-Strategie: Zeitplan (5) aktiv</b>")
            : QStringLiteral("<b style='color:#f59e0b'>● SOC-Strategie: %1</b> (Zeitplan nicht aktiv)").arg(s.socStrategyLabel.toHtmlEscaped()));
        m_schedStrategyToggleBtn->setText(isSched ? QStringLiteral("Auf Intern (4) zurück") : QStringLiteral("Zeitplan aktivieren"));
    }

    if (!s.scheduleSlots.isEmpty()) {
        m_schedSlots = s.scheduleSlots;
        while (m_schedSlots.size() < 10) {
            ScheduleSlot empty;
            empty.index = m_schedSlots.size();
            m_schedSlots.append(empty);
        }
        refreshScheduleTable();
        if (!m_schedEditorDirty) {
            loadSlotIntoEditor(m_selectedSchedSlot);
        } else {
            refreshTimelineWithDraft();
        }
    }

    m_flashCyclesLbl->setText(QStringLiteral("Flash Schreibzyklen: %1  ·  Löschzyklen: %2")
        .arg(s.flashWriteCycles).arg(s.flashEraseCycles));

    m_populating = false;
}

// ============================================================================
// 6. OidExplorerPage (All 895 official RCT Power OIDs!)
// ============================================================================

OidExplorerPage::OidExplorerPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    auto* bar = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(QStringLiteral("Suche nach OID-Name, Hex-ID oder Beschreibung (z. B. battery, grid_mon, schedule, iso)…"));
    m_searchEdit->setClearButtonEnabled(true);

    m_groupCombo = new QComboBox(this);
    m_groupCombo->addItem(QStringLiteral("Alle Gruppen"));
    QStringList groups;
    for (const auto& o : allOids()) {
        if (!groups.contains(o.group)) groups.append(o.group);
    }
    groups.sort();
    m_groupCombo->addItems(groups);

    auto* readSelBtn = new QPushButton(themeIcon(QStringLiteral("view-refresh")), QStringLiteral("Auswahl lesen"), this);
    auto* readVisBtn = new QPushButton(QStringLiteral("Sichtbare lesen (max. 35)"), this);
    m_editBtn = new QPushButton(themeIcon(QStringLiteral("document-edit")), QStringLiteral("Wert schreiben… (Heiphoss)"), this);
    m_editBtn->setEnabled(false);

    bar->addWidget(m_searchEdit, 2);
    bar->addWidget(m_groupCombo, 1);
    bar->addWidget(readSelBtn);
    bar->addWidget(readVisBtn);
    bar->addWidget(m_editBtn);
    root->addLayout(bar);

    m_countLbl = new QLabel(this);
    root->addWidget(m_countLbl);

    m_table = new QTableWidget(0, 7, this);
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("OID (Hex)"), QStringLiteral("Name"), QStringLiteral("Gruppe"),
        QStringLiteral("Typ"), QStringLiteral("Aktueller Wert"), QStringLiteral("Einheit"), QStringLiteral("Beschreibung")
    });
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    m_table->setColumnWidth(1, 270);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Interactive);
    m_table->setColumnWidth(4, 150);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    root->addWidget(m_table, 1);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &OidExplorerPage::rebuildTable);
    connect(m_groupCombo, &QComboBox::currentIndexChanged, this, &OidExplorerPage::rebuildTable);
    connect(readSelBtn, &QPushButton::clicked, this, [this] {
        QVector<quint32> ids;
        for (const auto& idx : m_table->selectionModel()->selectedRows()) {
            ids.append(m_table->item(idx.row(), 0)->data(Qt::UserRole).toUInt());
        }
        if (!ids.isEmpty()) emit requestReadOids(ids);
    });
    connect(readVisBtn, &QPushButton::clicked, this, [this] {
        QVector<quint32> ids;
        const int limit = qMin(35, m_table->rowCount());
        for (int r = 0; r < limit; ++r) {
            ids.append(m_table->item(r, 0)->data(Qt::UserRole).toUInt());
        }
        if (!ids.isEmpty()) emit requestReadOids(ids);
    });
    connect(m_editBtn, &QPushButton::clicked, this, &OidExplorerPage::editSelectedOid);

    rebuildTable();
}

void OidExplorerPage::setActiveRole(AccessRole role) {
    m_role = role;
    m_editBtn->setEnabled(role == AccessRole::Heiphoss);
}

void OidExplorerPage::rebuildTable() {
    const QString filter = m_searchEdit->text().trimmed().toLower();
    const QString grp = m_groupCombo->currentIndex() == 0 ? QString() : m_groupCombo->currentText();

    m_table->setUpdatesEnabled(false);
    m_table->setRowCount(0);

    int shown = 0;
    for (const auto& o : allOids()) {
        if (!grp.isEmpty() && o.group != grp) continue;
        const QString hex = QStringLiteral("0x%1").arg(o.id, 8, 16, QLatin1Char('0')).toUpper();
        if (!filter.isEmpty()) {
            if (!o.name.toLower().contains(filter) &&
                !hex.toLower().contains(filter) &&
                !o.group.toLower().contains(filter) &&
                !o.description.toLower().contains(filter)) {
                continue;
            }
        }
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        auto* hexItem = new QTableWidgetItem(hex);
        hexItem->setData(Qt::UserRole, o.id);
        m_table->setItem(r, 0, hexItem);
        m_table->setItem(r, 1, new QTableWidgetItem(o.name));
        m_table->setItem(r, 2, new QTableWidgetItem(o.group));
        m_table->setItem(r, 3, new QTableWidgetItem(dataTypeName(o.responseType)));
        const QString valText = m_cache.contains(o.id) ? m_cache.value(o.id).displayText : QStringLiteral("—");
        m_table->setItem(r, 4, new QTableWidgetItem(valText));
        m_table->setItem(r, 5, new QTableWidgetItem(o.unit));
        m_table->setItem(r, 6, new QTableWidgetItem(o.description));
        ++shown;
    }
    m_table->setUpdatesEnabled(true);
    m_countLbl->setText(QStringLiteral("%1 von %2 offiziellen RCT-Parametern angezeigt.").arg(shown).arg(allOids().size()));
}

void OidExplorerPage::onOidsRead(const QVector<OidReadResult>& results) {
    for (const auto& res : results) {
        m_cache.insert(res.id, res);
    }
    // Update visible rows in-place
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const quint32 id = m_table->item(r, 0)->data(Qt::UserRole).toUInt();
        if (m_cache.contains(id)) {
            m_table->item(r, 4)->setText(m_cache.value(id).displayText);
        }
    }
}

void OidExplorerPage::editSelectedOid() {
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("OID-Explorer"), QStringLiteral("Bitte eine Parameter-Zeile auswählen."));
        return;
    }
    const int r = rows.first().row();
    const quint32 id = m_table->item(r, 0)->data(Qt::UserRole).toUInt();
    const RctOidInfo* info = findOidById(id);
    if (!info) return;

    if (info->requestType == RctDataType::Unknown || info->requestType == RctDataType::Timeseries ||
        info->requestType == RctDataType::EventTable || info->requestType == RctDataType::BatteryModuleStatus ||
        info->requestType == RctDataType::BatteryModuleStatistics || info->requestType == RctDataType::BatteryModuleResistance) {
        QMessageBox::warning(this, QStringLiteral("Nicht direkt editierbar"),
                             QStringLiteral("Dieser komplexe Datentyp (%1) kann hier nicht als Skalar geschrieben werden.").arg(dataTypeName(info->requestType)));
        return;
    }

    const QString curDisp = m_cache.contains(id) ? m_cache.value(id).displayText : QStringLiteral("(unbekannt)");
    const QString curRaw = m_cache.contains(id) ? m_cache.value(id).value.toString() : QString();
    bool ok = false;
    const QString input = QInputDialog::getText(
        this,
        QStringLiteral("Experten-Parameter schreiben: %1").arg(info->name),
        QStringLiteral("OID: 0x%1 | Typ: %2 | Einheit: %3\nAktueller Wert: %4\n\nNeuen Rohwert eingeben (z. B. 0.50 für 50 %, true/false, Ganzzahl):")
            .arg(info->id, 8, 16, QLatin1Char('0')).toUpper()
            .arg(dataTypeName(info->requestType), info->unit.isEmpty() ? QStringLiteral("—") : info->unit, curDisp),
        QLineEdit::Normal,
        curRaw,
        &ok);
    if (!ok || input.trimmed().isEmpty()) return;

    QVariant parsed;
    const QString t = input.trimmed();
    if (info->requestType == RctDataType::Bool) {
        parsed = (t.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0 || t == QStringLiteral("1"));
    } else if (info->requestType == RctDataType::Float) {
        QString norm = t;
        norm.replace(',', '.');
        bool fok = false;
        double d = norm.toDouble(&fok);
        if (!fok) { QMessageBox::warning(this, QStringLiteral("Ungültiger Wert"), QStringLiteral("Bitte gültige Fließkommazahl eingeben.")); return; }
        parsed = d;
    } else if (info->requestType == RctDataType::String) {
        parsed = t;
    } else {
        bool iok = false;
        qlonglong iv = t.toLongLong(&iok, 0);
        if (!iok) { QMessageBox::warning(this, QStringLiteral("Ungültiger Wert"), QStringLiteral("Bitte gültige Ganzzahl eingeben.")); return; }
        parsed = iv;
    }

    emit requestWrite(id, parsed, curDisp, AccessRole::Heiphoss);
}

// ============================================================================
// 7. BackupLogPage
// ============================================================================

BackupLogPage::BackupLogPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);

    auto* tabs = new QTabWidget(this);

    // --- Tab 1: Single Pre-Write Backups & Live Log ---
    auto* t1 = new QWidget(tabs);
    auto* t1Lay = new QVBoxLayout(t1);
    t1Lay->setSpacing(10);

    auto* bBox = new QGroupBox(QStringLiteral("Automatische Vorher-Backups (vor jedem Schreibvorgang)"), t1);
    auto* bLay = new QVBoxLayout(bBox);
    auto* bCtrl = new QHBoxLayout();
    auto* refreshBtn = new QPushButton(themeIcon(QStringLiteral("view-refresh")), QStringLiteral("Aktualisieren"), bBox);
    auto* restoreBtn = new QPushButton(themeIcon(QStringLiteral("edit-undo")), QStringLiteral("Alten Wert wiederherstellen (Rollback)"), bBox);
    auto* openDirBtn = new QPushButton(themeIcon(QStringLiteral("folder-open")), QStringLiteral("Backup-Ordner öffnen"), bBox);
    bCtrl->addWidget(refreshBtn);
    bCtrl->addWidget(restoreBtn);
    bCtrl->addWidget(openDirBtn);
    bCtrl->addStretch();
    bLay->addLayout(bCtrl);

    m_backupTable = new QTableWidget(0, 6, bBox);
    m_backupTable->setHorizontalHeaderLabels({
        QStringLiteral("Zeitpunkt"), QStringLiteral("Parameter"), QStringLiteral("Rolle"),
        QStringLiteral("Alter Wert"), QStringLiteral("Neuer Wert"), QStringLiteral("Host")
    });
    m_backupTable->verticalHeader()->setVisible(false);
    m_backupTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_backupTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_backupTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_backupTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_backupTable->setAlternatingRowColors(true);
    bLay->addWidget(m_backupTable, 1);

    connect(refreshBtn, &QPushButton::clicked, this, &BackupLogPage::refreshBackups);
    connect(openDirBtn, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(ConfigBackupManager::backupDir()));
    });
    connect(restoreBtn, &QPushButton::clicked, this, [this] {
        const auto rows = m_backupTable->selectionModel()->selectedRows();
        if (rows.isEmpty()) return;
        const int idx = rows.first().row();
        if (idx < 0 || idx >= m_backups.size()) return;
        const auto& rec = m_backups[idx];
        if (!rec.oldValue.isValid()) {
            QMessageBox::warning(this, QStringLiteral("Rollback"), QStringLiteral("Dieses Backup enthält keinen gültigen Vorher-Wert."));
            return;
        }
        emit requestRestoreBackup(rec.oid, rec.oldValue, rec.oldDisplay);
    });

    auto* lBox = new QGroupBox(QStringLiteral("Kommunikations- & Diagnoseprotokoll"), t1);
    auto* lLay = new QVBoxLayout(lBox);
    m_logView = new QPlainTextEdit(lBox);
    m_logView->setReadOnly(true);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    m_logView->setFont(mono);
    auto* clearBtn = new QPushButton(QStringLiteral("Protokoll leeren"), lBox);
    connect(clearBtn, &QPushButton::clicked, m_logView, &QPlainTextEdit::clear);
    lLay->addWidget(m_logView, 1);
    lLay->addWidget(clearBtn, 0, Qt::AlignRight);

    auto* split = new QSplitter(Qt::Vertical, t1);
    split->addWidget(bBox);
    split->addWidget(lBox);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    t1Lay->addWidget(split, 1);
    tabs->addTab(t1, themeIcon(QStringLiteral("edit-undo")), QStringLiteral("Einzel-Backups & Live-Protokoll"));

    // --- Tab 2: Full Config Snapshots & Diff ---
    auto* t2 = new QWidget(tabs);
    auto* t2Lay = new QVBoxLayout(t2);
    t2Lay->setSpacing(10);

    auto* capBox = new QGroupBox(QStringLiteral("Neuen Komplett-Snapshot vom Wechselrichter erstellen (~39 Konfigurations-Parameter)"), t2);
    auto* capLay = new QHBoxLayout(capBox);
    m_snapLabelEdit = new QLineEdit(capBox);
    m_snapLabelEdit->setPlaceholderText(QStringLiteral("Bezeichnung (z. B. Vor FW-Update 2.4)"));
    auto* capBtn = new QPushButton(themeIcon(QStringLiteral("document-save-as")), QStringLiteral("Komplett-Snapshot erstellen"), capBox);
    auto* openSnapBtn = new QPushButton(themeIcon(QStringLiteral("folder-open")), QStringLiteral("Ordner öffnen"), capBox);
    connect(capBtn, &QPushButton::clicked, this, [this] {
        const QString lbl = m_snapLabelEdit->text().trimmed().isEmpty()
            ? QStringLiteral("Snapshot_%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd")))
            : m_snapLabelEdit->text().trimmed();
        emit requestCaptureSnapshot(lbl);
    });
    connect(openSnapBtn, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(SnapshotManager::snapshotDir()));
    });
    capLay->addWidget(m_snapLabelEdit, 1);
    capLay->addWidget(capBtn);
    capLay->addWidget(openSnapBtn);
    t2Lay->addWidget(capBox);

    auto* cmpRow = new QHBoxLayout();
    cmpRow->addWidget(new QLabel(QStringLiteral("Snapshot A:"), t2));
    m_snapACombo = new QComboBox(t2);
    cmpRow->addWidget(m_snapACombo, 1);
    cmpRow->addWidget(new QLabel(QStringLiteral("Vergleich B:"), t2));
    m_snapBCombo = new QComboBox(t2);
    cmpRow->addWidget(m_snapBCombo, 1);
    m_onlyDiffCheck = new QCheckBox(QStringLiteral("Nur Unterschiede"), t2);
    cmpRow->addWidget(m_onlyDiffCheck);
    auto* diffBtn = new QPushButton(themeIcon(QStringLiteral("view-split-left-right")), QStringLiteral("Vergleichen"), t2);
    auto* restoreSnapBtn = new QPushButton(themeIcon(QStringLiteral("edit-undo")), QStringLiteral("Wert aus A wiederherstellen"), t2);
    connect(diffBtn, &QPushButton::clicked, this, &BackupLogPage::runSnapshotDiff);
    connect(m_onlyDiffCheck, &QCheckBox::toggled, this, [this](bool) { runSnapshotDiff(); });
    connect(restoreSnapBtn, &QPushButton::clicked, this, [this] {
        const auto rows = m_diffTable->selectionModel()->selectedRows();
        if (rows.isEmpty()) return;
        const int idx = rows.first().row();
        if (idx < 0 || idx >= m_lastDiffRows.size()) return;
        const auto& r = m_lastDiffRows[idx];
        if (!r.valueA.isValid()) return;
        emit requestRestoreBackup(r.oid, r.valueA, QStringLiteral("%1 → %2").arg(r.displayB, r.displayA));
    });
    cmpRow->addWidget(diffBtn);
    cmpRow->addWidget(restoreSnapBtn);
    t2Lay->addLayout(cmpRow);

    m_diffTable = new QTableWidget(0, 5, t2);
    m_diffTable->setHorizontalHeaderLabels({
        QStringLiteral("OID"), QStringLiteral("Parameter"), QStringLiteral("Snapshot A"),
        QStringLiteral("Vergleich B"), QStringLiteral("Status")
    });
    m_diffTable->verticalHeader()->setVisible(false);
    m_diffTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_diffTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_diffTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_diffTable->setAlternatingRowColors(true);
    m_diffTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_diffTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_diffTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_diffTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_diffTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    t2Lay->addWidget(m_diffTable, 1);

    tabs->addTab(t2, themeIcon(QStringLiteral("view-split-left-right")), QStringLiteral("Komplett-Snapshots & Diff"));
    root->addWidget(tabs);

    refreshBackups();
    refreshSnapshots();
}

void BackupLogPage::refreshBackups() {
    m_backups = ConfigBackupManager::listBackups();
    m_backupTable->setRowCount(m_backups.size());
    for (int i = 0; i < m_backups.size(); ++i) {
        const auto& b = m_backups[i];
        m_backupTable->setItem(i, 0, new QTableWidgetItem(b.timestampIso));
        m_backupTable->setItem(i, 1, new QTableWidgetItem(b.oidName));
        m_backupTable->setItem(i, 2, new QTableWidgetItem(b.role));
        m_backupTable->setItem(i, 3, new QTableWidgetItem(b.oldDisplay));
        m_backupTable->setItem(i, 4, new QTableWidgetItem(b.newDisplay));
        m_backupTable->setItem(i, 5, new QTableWidgetItem(b.host));
    }
}

void BackupLogPage::refreshSnapshots() {
    m_snapshots = SnapshotManager::listSnapshots();
    m_snapACombo->clear();
    m_snapBCombo->clear();
    m_snapBCombo->addItem(QStringLiteral("Aktueller Live-WR"), -1);
    for (int i = 0; i < m_snapshots.size(); ++i) {
        const auto& s = m_snapshots[i];
        const QString title = QStringLiteral("%1 (%2 · %3 Params)").arg(s.label, s.timestampIso.left(16)).arg(s.entries.size());
        m_snapACombo->addItem(title, i);
        m_snapBCombo->addItem(title, i);
    }
    if (!m_snapshots.isEmpty()) {
        runSnapshotDiff();
    }
}

void BackupLogPage::setLiveSnapshot(const TelemetrySnapshot& s) {
    m_liveSnap = s;
}

void BackupLogPage::runSnapshotDiff() {
    if (m_snapshots.isEmpty() || m_snapACombo->currentIndex() < 0) {
        m_diffTable->setRowCount(0);
        m_lastDiffRows.clear();
        return;
    }
    const int idxA = m_snapACombo->currentData().toInt();
    const int idxB = m_snapBCombo->currentData().toInt();
    if (idxA < 0 || idxA >= m_snapshots.size()) return;

    const ConfigSnapshot snapB = (idxB >= 0 && idxB < m_snapshots.size())
        ? m_snapshots[idxB]
        : SnapshotManager::fromTelemetrySnapshot(m_liveSnap, QStringLiteral("Live-WR"));

    m_lastDiffRows = SnapshotManager::diffSnapshots(m_snapshots[idxA], snapB, m_onlyDiffCheck->isChecked());
    m_diffTable->setRowCount(m_lastDiffRows.size());
    for (int i = 0; i < m_lastDiffRows.size(); ++i) {
        const auto& r = m_lastDiffRows[i];
        m_diffTable->setItem(i, 0, new QTableWidgetItem(QStringLiteral("0x%1").arg(r.oid, 8, 16, QLatin1Char('0')).toUpper()));
        m_diffTable->setItem(i, 1, new QTableWidgetItem(r.name));
        m_diffTable->setItem(i, 2, new QTableWidgetItem(r.displayA));
        m_diffTable->setItem(i, 3, new QTableWidgetItem(r.displayB));
        auto* statusItem = new QTableWidgetItem(r.changed ? QStringLiteral("Geändert") : QStringLiteral("Identisch"));
        if (r.changed) {
            statusItem->setForeground(QColor(217, 119, 6));
            QFont f = statusItem->font();
            f.setBold(true);
            statusItem->setFont(f);
        }
        m_diffTable->setItem(i, 4, statusItem);
    }
}

void BackupLogPage::appendLog(const QString& level, const QString& message) {
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    m_logView->appendPlainText(QStringLiteral("[%1] [%2] %3").arg(ts, level, message));
}

} // namespace rct
