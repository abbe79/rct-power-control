#pragma once

#include "../rct/RctTypes.h"
#include <QString>

namespace rct {

struct EconomicsSummary {
    double selfUseKwh = 0.0;
    double selfUseSavingsEur = 0.0;
    double feedInEur = 0.0;
    double gridCostEur = 0.0;
    double totalBenefitEur = 0.0;
    double batteryBenefitEur = 0.0;
    double autarkyPct = 0.0;
};

class HealthReportGenerator {
public:
    static EconomicsSummary computeEconomics(double acKwh, double loadKwh, double gridLoadKwh,
                                             double gridFeedKwh, double batUsedKwh, double batEffPct,
                                             const EconomicsConfig& cfg);

    static QString buildHtmlReport(const TelemetrySnapshot& s, const EconomicsConfig& econ);
    static bool exportToHtml(const QString& filePath, const TelemetrySnapshot& s, const EconomicsConfig& econ);
    static bool exportToPdf(const QString& filePath, const TelemetrySnapshot& s, const EconomicsConfig& econ, QString* errOut = nullptr);
};

} // namespace rct
