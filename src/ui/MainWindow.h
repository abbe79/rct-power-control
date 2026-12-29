#pragma once

#include "../features/LocalArchive.h"
#include "../features/TariffManager.h"
#include "../features/TrayNotifier.h"
#include "../rct/RctClient.h"
#include "../rct/RctProxyServer.h"
#include "AdvancedPages.h"
#include "Pages.h"
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>

class QCloseEvent;

namespace rct {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildMenuBar();
    void buildToolbar();
    void buildCentralUi();
    void wireSignals();
    bool trySetRole(AccessRole newRole);
    void confirmAndWrite(quint32 oid, const QVariant& newValue, const QString& currentDisplay, AccessRole requiredRole);
    void confirmAndWriteBatch(const QString& title, const QVector<BatchWriteItem>& items, AccessRole requiredRole);
    void confirmAndSaveFlash();
    void exportHealthReportDialog();
    void openAlertSettingsDialog();
    void loadSettings();
    void saveSettings();
    void quitApplication();

    RctController* m_controller = nullptr;
    RctProxyServer* m_proxyServer = nullptr;
    TariffManager* m_tariffManager = nullptr;
    TrayNotifier* m_tray = nullptr;
    QTimer* m_postWritePollTimer = nullptr;
    LocalArchive m_archive;
    TelemetrySnapshot m_lastSnapshot;
    AlertSettings m_alertSettings;
    bool m_archiveRecording = true;
    bool m_quitting = false;
    bool m_routedThroughOwnProxy = false;
    QString m_savedDirectHost;
    int m_savedDirectPort = 8899;
    qint64 m_lastTariffAutoWriteSec = 0;
    TariffAction m_lastTariffAction = TariffAction::None;

    AccessRole m_role = AccessRole::User;
    bool m_updatingRoleCombo = false;

    // Toolbar controls
    QLineEdit* m_hostEdit = nullptr;
    QSpinBox* m_portSpin = nullptr;
    QComboBox* m_intervalCombo = nullptr;
    QPushButton* m_pauseBtn = nullptr;
    QComboBox* m_roleCombo = nullptr;

    // Role elevation warning strip (visible only in Installer / Heiphoss mode)
    QFrame* m_roleBanner = nullptr;
    QLabel* m_roleBannerLbl = nullptr;

    // Navigation & Pages (10 items)
    QListWidget* m_sidebar = nullptr;
    QStackedWidget* m_stack = nullptr;
    OverviewPage* m_overviewPage = nullptr;
    BatteryCellsPage* m_batteryPage = nullptr;
    EnergyMgmtPage* m_energyPage = nullptr;
    HistoryPage* m_historyPage = nullptr;
    AnalyticsPage* m_analyticsPage = nullptr;
    GridInverterPage* m_gridPage = nullptr;
    SettingsPage* m_settingsPage = nullptr;
    OidExplorerPage* m_explorerPage = nullptr;
    ProxyPage* m_proxyPage = nullptr;
    BackupLogPage* m_backupPage = nullptr;

    // Status bar
    QLabel* m_statusConnLbl = nullptr;
    QLabel* m_statusDevLbl = nullptr;
};

} // namespace rct
