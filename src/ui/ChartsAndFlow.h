#pragma once

#include "../rct/RctTypes.h"
#include <QTimer>
#include <QWidget>

namespace rct {

QString formatPowerW(float watts, bool signedVal = false);
QString formatEnergyKwh(float kwh);

/**
 * Clean native Qt6 energy flow widget that respects system QPalette (KDE Breeze light or dark).
 */
class EnergyFlowWidget : public QWidget {
    Q_OBJECT
public:
    explicit EnergyFlowWidget(QWidget* parent = nullptr);
    void setSnapshot(const TelemetrySnapshot& snapshot);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    TelemetrySnapshot m_snap;
    qreal m_phase = 0.0;
    QTimer m_animTimer;
};

/**
 * Native Qt6 live power curve (PV, Load, Battery, Grid) with hover crosshair & tooltip.
 */
class LivePowerChart : public QWidget {
    Q_OBJECT
public:
    explicit LivePowerChart(QWidget* parent = nullptr);
    void addSample(const PowerPoint& pt);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QVector<PowerPoint> m_samples;
    int m_hoverIdx = -1;
};

/**
 * Interactive 24-cell live voltage + temperature + resistance bar chart for a battery module.
 */
class CellBarChart : public QWidget {
    Q_OBJECT
public:
    explicit CellBarChart(QWidget* parent = nullptr);
    void setCells(const QVector<CellLiveSample>& cells);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QVector<CellLiveSample> m_cells;
    int m_hoverIdx = -1;
};

/**
 * Native Qt6 historical timeseries viewer (bar or line) for RCT onboard logger.* data.
 */
class TimeseriesChart : public QWidget {
    Q_OBJECT
public:
    explicit TimeseriesChart(QWidget* parent = nullptr);
    void setSeries(const QString& title, const QString& unit, const QVector<TimeseriesPoint>& points, bool barMode);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QString m_title;
    QString m_unit;
    QVector<TimeseriesPoint> m_points;
    bool m_barMode = false;
    int m_hoverIdx = -1;
};

/**
 * 96-cell (N modules x 24 cells) color-coded matrix heatmap for voltage, temperature, or internal resistance.
 */
class CellHeatmapWidget : public QWidget {
    Q_OBJECT
public:
    enum class Metric : int {
        VoltageMv = 0,
        TempC = 1,
        ResistanceMOhm = 2,
    };

    explicit CellHeatmapWidget(QWidget* parent = nullptr);
    void setModules(const QVector<BatteryModuleInfo>& modules);
    void setMetric(Metric m);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QVector<BatteryModuleInfo> m_modules;
    Metric m_metric = Metric::VoltageMv;
    int m_hoverRow = -1;
    int m_hoverCol = -1;
};

/**
 * Hourly dynamic tariff bar chart (aWATTar / Tibber) with charge & hold threshold lines.
 */
class PriceBarChart : public QWidget {
    Q_OBJECT
public:
    explicit PriceBarChart(QWidget* parent = nullptr);
    void setPrices(const QVector<TariffPriceSlot>& priceSlots, double chargeMaxCt, double holdMaxCt);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QVector<TariffPriceSlot> m_slots;
    double m_chargeMaxCt = 20.0;
    double m_holdMaxCt = 25.0;
    int m_hoverIdx = -1;
};

/**
 * Interactive 7-day x 24h visual timeline for RCT internal schedule slots (power_mng.schedule[0..9]).
 * Clicking a marker or span selects the slot; dragging a start marker shifts the trigger time.
 */
class ScheduleTimelineWidget : public QWidget {
    Q_OBJECT
public:
    explicit ScheduleTimelineWidget(QWidget* parent = nullptr);
    void setSlots(const QVector<ScheduleSlot>& slotsList);
    void setSelectedSlot(int slotIndex);

signals:
    void slotSelected(int slotIndex);
    void slotTimeDragged(int slotIndex, quint32 newTimeOfDaySec);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct HitMarker {
        int slotIdx = -1;
        int day = 0;
        QRectF rect;
    };
    struct HitSpan {
        int slotIdx = -1;
        int day = 0;
        QRectF rect;
    };

    QRectF plotRect() const;
    quint32 secFromX(qreal x, bool fineSnap) const;

    QVector<ScheduleSlot> m_slots;
    int m_selectedSlot = -1;
    int m_hoverSlot = -1;
    int m_dragSlot = -1;
    QVector<HitMarker> m_markers;
    QVector<HitSpan> m_spans;
};

} // namespace rct
