#pragma once

#include "../rct/RctTypes.h"
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QVector>
#include <optional>

namespace rct {

enum class TariffProvider : int {
    AwattarDE = 0,
    AwattarAT = 1,
    Tibber = 2,
};

struct TariffAutomationConfig {
    bool enabled = false;
    TariffProvider provider = TariffProvider::AwattarDE;
    double surchargeCtKwh = 14.5;
    double vatPct = 19.0;
    QString tibberToken;
    double chargeMaxCt = 20.0;
    double chargeTargetSoc = 85.0;
    int chargePowerW = 2500;
    bool holdDischargeEnabled = true;
    double holdMaxCt = 25.0;
};

enum class TariffAction : int {
    None = 0,
    ForceCharge,
    HoldDischarge,
    ReturnNormal,
};

struct TariffDecision {
    TariffAction action = TariffAction::None;
    QString reason;
    QVector<BatchWriteItem> writes;
};

class TariffManager : public QObject {
    Q_OBJECT
public:
    explicit TariffManager(QObject* parent = nullptr);

    void fetchPrices(const TariffAutomationConfig& cfg);

    static QVector<TariffPriceSlot> parseAwattarJson(const QByteArray& json, double surchargeCt, double vatPct, QString* errOut = nullptr);
    static QVector<TariffPriceSlot> parseTibberJson(const QByteArray& json, QString* errOut = nullptr);
    static std::optional<TariffPriceSlot> currentSlot(const QVector<TariffPriceSlot>& priceSlots, qint64 nowEpochSec);
    static TariffDecision evaluateAutomation(const TariffAutomationConfig& cfg,
                                             const QVector<TariffPriceSlot>& priceSlots,
                                             const TelemetrySnapshot& snap,
                                             qint64 nowEpochSec);

signals:
    void pricesUpdated(const QVector<rct::TariffPriceSlot>& priceSlots, const QString& error);

private:
    QNetworkAccessManager m_nam;
};

} // namespace rct
