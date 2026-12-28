#pragma once

#include "../features/LocalArchive.h"
#include "../features/TariffManager.h"
#include "../rct/RctProxyServer.h"
#include "../rct/RctTypes.h"
#include "ChartsAndFlow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

namespace rct {

// 8. 1-Click Battery Presets + Dynamic Tariff Automation (aWATTar DE/AT & Tibber)
class EnergyMgmtPage : public QWidget {
    Q_OBJECT
public:
    explicit EnergyMgmtPage(QWidget* parent = nullptr);

    void updateSnapshot(const TelemetrySnapshot& s);
    void setTariffPrices(const QVector<TariffPriceSlot>& priceSlots, const QString& error);
    void setAutomationStatusText(const QString& status);
    TariffAutomationConfig tariffConfig() const;
    void setTariffConfig(const TariffAutomationConfig& cfg);
    QVector<TariffPriceSlot> prices() const { return m_prices; }
    void triggerPresetById(const QString& presetId);

signals:
    void requestWriteBatch(const QString& title, const QVector<BatchWriteItem>& items, AccessRole requiredRole);
    void requestFetchPrices(const TariffAutomationConfig& cfg);
    void tariffConfigChanged(const TariffAutomationConfig& cfg);

private:
    void emitConfigChanged();
    void updatePriceSummary();

    TelemetrySnapshot m_snap;
    QVector<TariffPriceSlot> m_prices;
    bool m_loadingCfg = false;

    QComboBox* m_providerCombo = nullptr;
    QDoubleSpinBox* m_surchargeSpin = nullptr;
    QDoubleSpinBox* m_vatSpin = nullptr;
    QLineEdit* m_tibberTokenEdit = nullptr;
    QLabel* m_priceSummaryLbl = nullptr;
    PriceBarChart* m_priceChart = nullptr;

    QCheckBox* m_autoEnableCheck = nullptr;
    QDoubleSpinBox* m_chargeMaxCtSpin = nullptr;
    QDoubleSpinBox* m_chargeTargetSocSpin = nullptr;
    QSpinBox* m_chargePowerSpin = nullptr;
    QCheckBox* m_holdEnableCheck = nullptr;
    QDoubleSpinBox* m_holdMaxCtSpin = nullptr;
    QLabel* m_autoStatusLbl = nullptr;
};

// 9. Euro & Amortization Calculator + Local SQLite Archive & Year Comparison
class AnalyticsPage : public QWidget {
    Q_OBJECT
public:
    explicit AnalyticsPage(QWidget* parent = nullptr);

    void updateSnapshot(const TelemetrySnapshot& s);
    void setEconomicsConfig(const EconomicsConfig& cfg);
    EconomicsConfig economicsConfig() const;
    void refreshArchive(LocalArchive* archive);
    void setArchiveRecordingEnabled(bool enabled);
    bool isArchiveRecordingEnabled() const;

signals:
    void economicsConfigChanged(const EconomicsConfig& cfg);
    void archiveRecordingToggled(bool enabled);
    void requestRefreshArchive();
    void requestExportArchiveCsv();

private:
    void rebuildEconomicsTable();
    void rebuildMonthlyView();

    TelemetrySnapshot m_snap;
    LocalArchive* m_archive = nullptr;
    bool m_loadingCfg = false;

    QDoubleSpinBox* m_gridPriceSpin = nullptr;
    QDoubleSpinBox* m_feedInSpin = nullptr;
    QDoubleSpinBox* m_systemCostSpin = nullptr;
    QLabel* m_kpiDayVal = nullptr;
    QLabel* m_kpiYearVal = nullptr;
    QLabel* m_kpiTotalVal = nullptr;
    QLabel* m_kpiBatVal = nullptr;
    QProgressBar* m_amortBar = nullptr;
    QTableWidget* m_econTable = nullptr;

    QCheckBox* m_recordCheck = nullptr;
    QLabel* m_archiveStatusLbl = nullptr;
    QComboBox* m_yearCombo = nullptr;
    QComboBox* m_metricCombo = nullptr;
    TimeseriesChart* m_archiveChart = nullptr;
    QTableWidget* m_monthlyTable = nullptr;
};

// 10. Built-in RCT TCP Proxy / Multiplexer Control Page
class ProxyPage : public QWidget {
    Q_OBJECT
public:
    explicit ProxyPage(QWidget* parent = nullptr);

    ProxyConfig proxyConfig() const;
    void setProxyConfig(const ProxyConfig& cfg);
    void setUpstreamFields(const QString& host, int port);
    bool connectAppThroughProxy() const;
    void setConnectAppThroughProxy(bool enabled);
    void setRunningState(bool running, quint16 boundPort);
    void updateStats(const ProxyStats& stats);

signals:
    void requestStartProxy(const ProxyConfig& cfg, bool routeAppThroughProxy);
    void requestStopProxy();
    void requestLiveConfigUpdate(const ProxyConfig& cfg);
    void requestCopyUpstreamFromMain();

private:
    QLineEdit* m_upstreamHostEdit = nullptr;
    QSpinBox* m_upstreamPortSpin = nullptr;
    QComboBox* m_listenAddrCombo = nullptr;
    QSpinBox* m_listenPortSpin = nullptr;
    QSpinBox* m_liveCacheSpin = nullptr;
    QSpinBox* m_slowCacheSpin = nullptr;
    QCheckBox* m_readOnlyCheck = nullptr;
    QLineEdit* m_allowIpsEdit = nullptr;
    QCheckBox* m_routeSelfCheck = nullptr;
    QPushButton* m_toggleBtn = nullptr;
    QLabel* m_localEndpointLbl = nullptr;
    QString m_primaryEndpoint;
    quint16 m_boundPort = 0;

    QLabel* m_stateVal = nullptr;
    QLabel* m_upstreamVal = nullptr;
    QLabel* m_clientsVal = nullptr;
    QLabel* m_hitsVal = nullptr;
    QLabel* m_latencyVal = nullptr;
    QLabel* m_blockedVal = nullptr;
    QTableWidget* m_clientTable = nullptr;

    void updateLocalEndpointLabel();

    bool m_running = false;
    bool m_loadingCfg = false;
};

} // namespace rct
