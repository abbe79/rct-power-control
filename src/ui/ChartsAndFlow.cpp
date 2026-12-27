#include "ChartsAndFlow.h"

#include <QDateTime>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimeZone>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace rct {

namespace {
// Semantic energy colors that remain legible on both KDE Breeze Dark & Breeze Light palettes
const QColor kSolarColor(235, 152, 14);    // Solar Amber
const QColor kBatteryColor(16, 185, 129);  // Eco Emerald
const QColor kLoadColor(45, 156, 219);     // Breeze Blue
const QColor kGridImportColor(225, 68, 88);
const QColor kGridExportColor(20, 184, 166);
} // namespace

QString formatPowerW(float watts, bool signedVal) {
    const float a = std::abs(watts);
    const QString sign = (signedVal && watts > 5.0f) ? QStringLiteral("+")
                       : (signedVal && watts < -5.0f) ? QStringLiteral("-")
                       : QString();
    if (a >= 1000.0f) {
        return QStringLiteral("%1%2 kW").arg(sign).arg(a / 1000.0f, 0, 'f', 2);
    }
    return QStringLiteral("%1%2 W").arg(sign).arg(a, 0, 'f', 0);
}

QString formatEnergyKwh(float kwh) {
    if (std::abs(kwh) >= 1000.0f) {
        return QStringLiteral("%1 MWh").arg(kwh / 1000.0f, 0, 'f', 2);
    }
    return QStringLiteral("%1 kWh").arg(kwh, 0, 'f', 2);
}

// ============================================================================
// EnergyFlowWidget
// ============================================================================

EnergyFlowWidget::EnergyFlowWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(420, 290);
    m_animTimer.setInterval(45);
    connect(&m_animTimer, &QTimer::timeout, this, [this] {
        m_phase = std::fmod(m_phase + 0.018, 1.0);
        update();
    });
    m_animTimer.start();
}

void EnergyFlowWidget::setSnapshot(const TelemetrySnapshot& snapshot) {
    m_snap = snapshot;
    update();
}

void EnergyFlowWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    const QColor cardBg = pal.color(QPalette::Base);
    const QColor borderCol = pal.color(QPalette::Mid);
    const QColor textPrimary = pal.color(QPalette::WindowText);
    const QColor textMuted = pal.color(QPalette::PlaceholderText).isValid()
        ? pal.color(QPalette::PlaceholderText)
        : pal.color(QPalette::Mid);

    const qreal w = width();
    const qreal h = height();
    const QPointF center(w * 0.5, h * 0.5);

    const qreal nodeW = qBound(125.0, w * 0.28, 165.0);
    const qreal nodeH = 66.0;
    const qreal coreR = 38.0;

    const QRectF pvRect(center.x() - nodeW * 0.54, 10.0, nodeW * 1.08, nodeH);
    const QRectF gridRect(center.x() - nodeW * 0.54, h - nodeH - 10.0, nodeW * 1.08, nodeH);
    const QRectF batRect(10.0, center.y() - nodeH * 0.5, nodeW, nodeH);
    const QRectF loadRect(w - nodeW - 10.0, center.y() - nodeH * 0.5, nodeW, nodeH);

    auto drawFlowLine = [&](const QPointF& from, const QPointF& to, float watts, const QColor& col, bool reverse) {
        const bool active = std::abs(watts) > 12.0f;
        QPen pen(active ? col : borderCol, active ? 3.0 : 1.5, Qt::SolidLine, Qt::RoundCap);
        if (active) {
            QColor faint = col;
            faint.setAlpha(65);
            p.setPen(QPen(faint, 8.0, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(from, to);
        }
        p.setPen(pen);
        p.drawLine(from, to);

        if (active) {
            const QPointF a = reverse ? to : from;
            const QPointF b = reverse ? from : to;
            const int dots = std::abs(watts) > 1000.0f ? 4 : 3;
            p.setPen(Qt::NoPen);
            for (int i = 0; i < dots; ++i) {
                const qreal t = std::fmod(m_phase + static_cast<qreal>(i) / dots, 1.0);
                const QPointF pt = a + (b - a) * t;
                p.setBrush(col);
                p.drawEllipse(pt, 4.2, 4.2);
            }
        }
    };

    const float pvW = m_snap.pvTotalPower();
    const bool batDischarging = m_snap.batteryPower > 15.0f;
    const bool gridImporting = m_snap.gridPowerSum > 15.0f;
    const QColor gridCol = gridImporting ? kGridImportColor : (m_snap.gridPowerSum < -15.0f ? kGridExportColor : kBatteryColor);

    drawFlowLine(QPointF(pvRect.center().x(), pvRect.bottom()), QPointF(center.x(), center.y() - coreR), pvW, kSolarColor, false);
    drawFlowLine(QPointF(center.x() - coreR, center.y()), QPointF(batRect.right(), batRect.center().y()), m_snap.batteryPower, kBatteryColor, batDischarging);
    drawFlowLine(QPointF(center.x() + coreR, center.y()), QPointF(loadRect.left(), loadRect.center().y()), m_snap.loadPowerSum, kLoadColor, false);
    drawFlowLine(QPointF(center.x(), center.y() + coreR), QPointF(gridRect.center().x(), gridRect.top()), m_snap.gridPowerSum, gridCol, gridImporting);

    // Central Inverter Hub
    p.setBrush(cardBg);
    p.setPen(QPen(pal.color(QPalette::Highlight), 2.2));
    p.drawEllipse(center, coreR, coreR);

    QFont fSmall = font();
    fSmall.setPointSizeF(8.0);
    fSmall.setBold(true);
    QFont fVal = font();
    fVal.setPointSizeF(11.5);
    fVal.setBold(true);
    QFont fSub = font();
    fSub.setPointSizeF(8.0);

    p.setFont(fSmall);
    p.setPen(pal.color(QPalette::Highlight));
    p.drawText(QRectF(center.x() - coreR, center.y() - 24, coreR * 2, 14), Qt::AlignCenter, QStringLiteral("RCT AC"));
    p.setFont(fVal);
    p.setPen(textPrimary);
    p.drawText(QRectF(center.x() - coreR, center.y() - 9, coreR * 2, 18), Qt::AlignCenter, formatPowerW(m_snap.acPowerSum));
    p.setFont(fSub);
    p.setPen(textMuted);
    p.drawText(QRectF(center.x() - coreR, center.y() + 10, coreR * 2, 14), Qt::AlignCenter, QStringLiteral("%1 °C").arg(m_snap.tempCoreC, 0, 'f', 0));

    auto drawNode = [&](const QRectF& r, const QString& title, const QString& val, const QString& sub, const QColor& accent) {
        p.setBrush(cardBg);
        p.setPen(QPen(borderCol, 1.0));
        p.drawRoundedRect(r, 8.0, 8.0);

        // Clean top accent stripe (native KDE card style)
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawRoundedRect(QRectF(r.left() + 1, r.top() + 1, 4.0, r.height() - 2), 2.0, 2.0);

        const QRectF inner = r.adjusted(10, 5, -6, -5);
        p.setFont(fSmall);
        p.setPen(accent);
        p.drawText(QRectF(inner.left(), inner.top(), inner.width(), 15), Qt::AlignLeft | Qt::AlignVCenter, title);

        p.setFont(fVal);
        p.setPen(textPrimary);
        p.drawText(QRectF(inner.left(), inner.top() + 16, inner.width(), 22), Qt::AlignLeft | Qt::AlignVCenter, val);

        p.setFont(fSub);
        p.setPen(textMuted);
        p.drawText(QRectF(inner.left(), inner.bottom() - 15, inner.width(), 15), Qt::AlignLeft | Qt::AlignVCenter, sub);
    };

    const QString batLabel = m_snap.batteryPower < -15.0f ? QStringLiteral("Lädt · %1 %").arg(m_snap.batterySocPct, 0, 'f', 1)
                           : m_snap.batteryPower > 15.0f ? QStringLiteral("Entlädt · %1 %").arg(m_snap.batterySocPct, 0, 'f', 1)
                           : QStringLiteral("Bereit · %1 %").arg(m_snap.batterySocPct, 0, 'f', 1);
    const QString gridTitle = gridImporting ? QStringLiteral("Netzbezug")
                            : (m_snap.gridPowerSum < -15.0f ? QStringLiteral("Netzeinspeisung") : QStringLiteral("Stromnetz"));

    drawNode(pvRect, QStringLiteral("PV Erzeugung"), formatPowerW(pvW),
             QStringLiteral("A %1 · B %2").arg(formatPowerW(m_snap.pvAPower), formatPowerW(m_snap.pvBPower)), kSolarColor);
    drawNode(batRect, QStringLiteral("Batterie"), formatPowerW(std::abs(m_snap.batteryPower)), batLabel, kBatteryColor);
    drawNode(loadRect, QStringLiteral("Hausverbrauch"), formatPowerW(m_snap.loadPowerSum),
             QStringLiteral("Autarkie %1 %").arg(m_snap.autarkyTotalPct(), 0, 'f', 0), kLoadColor);
    drawNode(gridRect, gridTitle, formatPowerW(std::abs(m_snap.gridPowerSum)),
             QStringLiteral("%1 Hz · %2 V").arg(m_snap.gridFreqHz, 0, 'f', 2).arg(m_snap.gridVoltageL1, 0, 'f', 0), gridCol);
}

// ============================================================================
// LivePowerChart
// ============================================================================

LivePowerChart::LivePowerChart(QWidget* parent) : QWidget(parent) {
    setMinimumSize(360, 220);
    setMouseTracking(true);
}

void LivePowerChart::addSample(const PowerPoint& pt) {
    m_samples.append(pt);
    if (m_samples.size() > 120) {
        m_samples.removeFirst();
    }
    update();
}

void LivePowerChart::clear() {
    m_samples.clear();
    m_hoverIdx = -1;
    update();
}

void LivePowerChart::mouseMoveEvent(QMouseEvent* event) {
    if (m_samples.isEmpty()) return;
    const QRectF plot = rect().adjusted(52, 26, -14, -26);
    if (!plot.contains(event->position())) {
        m_hoverIdx = -1;
        update();
        return;
    }
    const qreal frac = (event->position().x() - plot.left()) / qMax(1.0, plot.width());
    m_hoverIdx = qBound(0, static_cast<int>(std::round(frac * (m_samples.size() - 1))), m_samples.size() - 1);
    const auto& s = m_samples[m_hoverIdx];
    const QString tip = QStringLiteral("%1\nPV: %2\nVerbrauch: %3\nBatterie: %4\nNetz: %5")
        .arg(QDateTime::fromMSecsSinceEpoch(s.timestampMs).toString(QStringLiteral("HH:mm:ss")),
             formatPowerW(s.pvWatts),
             formatPowerW(s.loadWatts),
             formatPowerW(s.batteryWatts, true),
             formatPowerW(s.gridWatts, true));
    QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    update();
}

void LivePowerChart::leaveEvent(QEvent*) {
    m_hoverIdx = -1;
    update();
}

void LivePowerChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPalette pal = palette();
    const QRectF r = rect().adjusted(1, 1, -1, -1);

    p.setBrush(pal.color(QPalette::Base));
    p.setPen(QPen(pal.color(QPalette::Mid), 1.0));
    p.drawRoundedRect(r, 6.0, 6.0);

    // Legend top
    QFont lf = font();
    lf.setPointSizeF(8.5);
    p.setFont(lf);
    auto drawLeg = [&](int x, const QString& lbl, const QColor& c) {
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(x, 9, 12, 4, 2, 2);
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(x + 16, 15, lbl);
    };
    drawLeg(14, QStringLiteral("PV"), kSolarColor);
    drawLeg(60, QStringLiteral("Verbrauch"), kLoadColor);
    drawLeg(145, QStringLiteral("Batterie |W|"), kBatteryColor);
    drawLeg(240, QStringLiteral("Netz |W|"), kGridImportColor);

    const QRectF plot = rect().adjusted(52, 26, -14, -24);
    if (m_samples.isEmpty()) {
        p.setPen(pal.color(QPalette::Mid));
        p.drawText(plot, Qt::AlignCenter, QStringLiteral("Warte auf Live-Messwerte…"));
        return;
    }

    float maxW = 1000.0f;
    for (const auto& s : m_samples) {
        maxW = std::max({maxW, s.pvWatts, s.loadWatts, std::abs(s.batteryWatts), std::abs(s.gridWatts)});
    }
    maxW *= 1.15f;

    // Horizontal gridlines & Y labels
    QColor gridCol = pal.color(QPalette::Mid);
    gridCol.setAlpha(70);
    for (int i = 0; i <= 4; ++i) {
        const qreal y = plot.bottom() - (plot.height() * i / 4.0);
        p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(pal.color(QPalette::WindowText));
        const float wVal = maxW * i / 4.0f;
        p.drawText(QRectF(4, y - 8, 44, 16), Qt::AlignRight | Qt::AlignVCenter,
                   wVal >= 1000.0f ? QStringLiteral("%1k").arg(wVal / 1000.0f, 0, 'f', 1) : QString::number(static_cast<int>(wVal)));
    }

    const int n = m_samples.size();
    auto drawSeries = [&](auto getter, const QColor& col, bool fill) {
        QPainterPath path;
        QPainterPath area;
        for (int i = 0; i < n; ++i) {
            const qreal x = (n == 1) ? plot.right() : plot.left() + plot.width() * i / (n - 1);
            const qreal y = plot.bottom() - (qBound(0.0f, getter(m_samples[i]), maxW) / maxW) * plot.height();
            if (i == 0) {
                path.moveTo(x, y);
                area.moveTo(x, plot.bottom());
                area.lineTo(x, y);
            } else {
                path.lineTo(x, y);
                area.lineTo(x, y);
            }
        }
        if (n == 1) {
            const qreal y = plot.bottom() - (qBound(0.0f, getter(m_samples[0]), maxW) / maxW) * plot.height();
            p.setBrush(col);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(plot.right(), y), 3.5, 3.5);
            return;
        }
        if (fill) {
            area.lineTo(plot.right(), plot.bottom());
            area.closeSubpath();
            QColor fCol = col;
            fCol.setAlpha(38);
            p.fillPath(area, fCol);
        }
        p.setPen(QPen(col, 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    };

    drawSeries([](const PowerPoint& s) { return s.pvWatts; }, kSolarColor, true);
    drawSeries([](const PowerPoint& s) { return s.loadWatts; }, kLoadColor, true);
    drawSeries([](const PowerPoint& s) { return std::abs(s.batteryWatts); }, kBatteryColor, false);
    drawSeries([](const PowerPoint& s) { return std::abs(s.gridWatts); }, kGridImportColor, false);

    // Hover vertical guide
    if (m_hoverIdx >= 0 && m_hoverIdx < n && n > 1) {
        const qreal x = plot.left() + plot.width() * m_hoverIdx / (n - 1);
        p.setPen(QPen(pal.color(QPalette::Highlight), 1.0, Qt::DashLine));
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }

    // Time labels bottom
    p.setPen(pal.color(QPalette::WindowText));
    p.drawText(QRectF(plot.left(), plot.bottom() + 4, 80, 16), Qt::AlignLeft,
               QDateTime::fromMSecsSinceEpoch(m_samples.first().timestampMs).toString(QStringLiteral("HH:mm:ss")));
    p.drawText(QRectF(plot.right() - 80, plot.bottom() + 4, 80, 16), Qt::AlignRight,
               QDateTime::fromMSecsSinceEpoch(m_samples.last().timestampMs).toString(QStringLiteral("HH:mm:ss")));
}

// ============================================================================
// CellBarChart (24 individual LFP cells per module!)
// ============================================================================

CellBarChart::CellBarChart(QWidget* parent) : QWidget(parent) {
    setMinimumSize(460, 190);
    setMouseTracking(true);
}

void CellBarChart::setCells(const QVector<CellLiveSample>& cells) {
    m_cells = cells;
    m_hoverIdx = -1;
    update();
}

void CellBarChart::mouseMoveEvent(QMouseEvent* event) {
    if (m_cells.isEmpty()) return;
    const QRectF plot = rect().adjusted(50, 24, -14, -26);
    if (!plot.contains(event->position())) {
        m_hoverIdx = -1;
        update();
        return;
    }
    const int idx = static_cast<int>((event->position().x() - plot.left()) / plot.width() * m_cells.size());
    m_hoverIdx = qBound(0, idx, m_cells.size() - 1);
    const auto& c = m_cells[m_hoverIdx];
    const QString tip = QStringLiteral("Zelle #%1\nSpannung: %2 mV (%3 V)\nTemperatur: %4 °C\nInnenwiderstand: %5 mΩ\nStatus-Byte: 0x%6")
        .arg(c.cellIndex + 1)
        .arg(c.voltageMv)
        .arg(c.voltageMv / 1000.0, 0, 'f', 3)
        .arg(c.tempC)
        .arg(c.resistanceMOhm, 0, 'f', 2)
        .arg(c.status, 2, 16, QLatin1Char('0')).toUpper();
    QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    update();
}

void CellBarChart::leaveEvent(QEvent*) {
    m_hoverIdx = -1;
    update();
}

void CellBarChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPalette pal = palette();

    p.setBrush(pal.color(QPalette::Base));
    p.setPen(QPen(pal.color(QPalette::Mid), 1.0));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6.0, 6.0);

    const QRectF plot = rect().adjusted(50, 26, -14, -26);
    if (m_cells.isEmpty()) {
        p.setPen(pal.color(QPalette::Mid));
        p.drawText(plot, Qt::AlignCenter, QStringLiteral("Klicke auf „Live-Zellen lesen“, um alle 24 Einzelzellen + Innenwiderstände zu laden."));
        return;
    }

    int minMv = 99999, maxMv = 0;
    for (const auto& c : m_cells) {
        if (c.voltageMv > 0) {
            minMv = std::min(minMv, c.voltageMv);
            maxMv = std::max(maxMv, c.voltageMv);
        }
    }
    if (minMv > maxMv) { minMv = 3000; maxMv = 3400; }
    const int yLo = std::max(2700, ((minMv - 40) / 20) * 20);
    const int yHi = std::min(3700, ((maxMv + 40) / 20) * 20 + 20);
    const int ySpan = std::max(40, yHi - yLo);

    QFont f = font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    p.setPen(pal.color(QPalette::WindowText));
    p.drawText(QRectF(12, 4, width() - 24, 18), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Live-Zellspannungen: Min %1 mV · Max %2 mV · Spread Δ %3 mV")
                   .arg(minMv).arg(maxMv).arg(maxMv - minMv));

    QColor gridCol = pal.color(QPalette::Mid);
    gridCol.setAlpha(65);
    for (int i = 0; i <= 4; ++i) {
        const qreal y = plot.bottom() - plot.height() * i / 4.0;
        p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        const int mv = yLo + ySpan * i / 4;
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(QRectF(4, y - 8, 42, 16), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1").arg(mv / 1000.0, 0, 'f', 2));
    }

    const qreal slotW = plot.width() / m_cells.size();
    const qreal barW = qMax(4.0, slotW * 0.68);
    for (int i = 0; i < m_cells.size(); ++i) {
        const auto& c = m_cells[i];
        const qreal frac = qBound(0.0, static_cast<qreal>(c.voltageMv - yLo) / ySpan, 1.0);
        const qreal bh = qMax(3.0, plot.height() * frac);
        const qreal x = plot.left() + i * slotW + (slotW - barW) * 0.5;
        const QRectF bar(x, plot.bottom() - bh, barW, bh);

        QColor col = kBatteryColor;
        if (c.voltageMv == minMv) col = kLoadColor;
        else if (c.voltageMv == maxMv) col = kSolarColor;
        if (i == m_hoverIdx) col = pal.color(QPalette::Highlight);

        p.setPen(Qt::NoPen);
        p.setBrush(col);
        p.drawRoundedRect(bar, 2.5, 2.5);

        if ((i % 2) == 0 || m_cells.size() <= 12) {
            p.setPen(pal.color(QPalette::WindowText));
            p.drawText(QRectF(plot.left() + i * slotW, plot.bottom() + 4, slotW, 16),
                       Qt::AlignCenter, QString::number(i + 1));
        }
    }
}

// ============================================================================
// TimeseriesChart (Onboard WR Logger)
// ============================================================================

TimeseriesChart::TimeseriesChart(QWidget* parent) : QWidget(parent) {
    setMinimumSize(460, 240);
    setMouseTracking(true);
}

void TimeseriesChart::setSeries(const QString& title, const QString& unit, const QVector<TimeseriesPoint>& points, bool barMode) {
    m_title = title;
    m_unit = unit;
    m_points = points;
    m_barMode = barMode;
    m_hoverIdx = -1;
    update();
}

void TimeseriesChart::mouseMoveEvent(QMouseEvent* event) {
    if (m_points.isEmpty()) return;
    const QRectF plot = rect().adjusted(58, 28, -16, -28);
    if (!plot.contains(event->position())) {
        m_hoverIdx = -1;
        update();
        return;
    }
    const qreal frac = (event->position().x() - plot.left()) / qMax(1.0, plot.width());
    m_hoverIdx = qBound(0, static_cast<int>(std::round(frac * (m_points.size() - 1))), m_points.size() - 1);
    const auto& pt = m_points[m_hoverIdx];
    const QString dt = QDateTime::fromSecsSinceEpoch(pt.epochSec, QTimeZone(0)).toString(QStringLiteral("dd.MM.yyyy HH:mm"));
    QToolTip::showText(event->globalPosition().toPoint(),
                       QStringLiteral("%1\n%2: %3 %4").arg(dt, m_title).arg(pt.value, 0, 'f', 2).arg(m_unit), this);
    update();
}

void TimeseriesChart::leaveEvent(QEvent*) {
    m_hoverIdx = -1;
    update();
}

void TimeseriesChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPalette pal = palette();

    p.setBrush(pal.color(QPalette::Base));
    p.setPen(QPen(pal.color(QPalette::Mid), 1.0));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6.0, 6.0);

    const QRectF plot = rect().adjusted(58, 28, -16, -28);
    if (m_points.isEmpty()) {
        p.setPen(pal.color(QPalette::Mid));
        p.drawText(plot, Qt::AlignCenter, QStringLiteral("Wähle Zeitraum & Kanal und klicke auf „Aus Wechselrichter laden“."));
        return;
    }

    float minV = 0.0f, maxV = 1.0f;
    for (const auto& pt : m_points) {
        minV = std::min(minV, pt.value);
        maxV = std::max(maxV, pt.value);
    }
    if (std::abs(maxV - minV) < 0.001f) maxV = minV + 1.0f;
    maxV *= 1.1f;

    QFont f = font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    p.setPen(pal.color(QPalette::WindowText));
    p.drawText(QRectF(14, 5, width() - 28, 18), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("%1 (%2 Punkte)").arg(m_title).arg(m_points.size()));

    QColor gridCol = pal.color(QPalette::Mid);
    gridCol.setAlpha(65);
    for (int i = 0; i <= 4; ++i) {
        const qreal y = plot.bottom() - plot.height() * i / 4.0;
        p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        const float v = minV + (maxV - minV) * i / 4.0f;
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(QRectF(4, y - 8, 50, 16), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1").arg(v, 0, 'f', 1));
    }

    const QColor accent = pal.color(QPalette::Highlight);
    const int n = m_points.size();
    if (m_barMode) {
        const qreal slotW = plot.width() / n;
        const qreal barW = qMax(2.0, slotW * 0.72);
        for (int i = 0; i < n; ++i) {
            const qreal frac = (m_points[i].value - minV) / (maxV - minV);
            const qreal bh = qMax(2.0, plot.height() * frac);
            const qreal x = plot.left() + i * slotW + (slotW - barW) * 0.5;
            p.setPen(Qt::NoPen);
            p.setBrush(i == m_hoverIdx ? kSolarColor : accent);
            p.drawRoundedRect(QRectF(x, plot.bottom() - bh, barW, bh), 2.0, 2.0);
        }
    } else {
        QPainterPath path, area;
        for (int i = 0; i < n; ++i) {
            const qreal x = (n == 1) ? plot.center().x() : plot.left() + plot.width() * i / (n - 1);
            const qreal y = plot.bottom() - ((m_points[i].value - minV) / (maxV - minV)) * plot.height();
            if (i == 0) {
                path.moveTo(x, y);
                area.moveTo(x, plot.bottom());
                area.lineTo(x, y);
            } else {
                path.lineTo(x, y);
                area.lineTo(x, y);
            }
        }
        area.lineTo(plot.right(), plot.bottom());
        area.closeSubpath();
        QColor fill = accent;
        fill.setAlpha(45);
        p.fillPath(area, fill);
        p.setPen(QPen(accent, 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }

    // X-Axis start/end timestamps
    p.setPen(pal.color(QPalette::WindowText));
    p.drawText(QRectF(plot.left(), plot.bottom() + 5, 140, 16), Qt::AlignLeft,
               QDateTime::fromSecsSinceEpoch(m_points.first().epochSec, QTimeZone(0)).toString(QStringLiteral("dd.MM.yy HH:mm")));
    p.drawText(QRectF(plot.right() - 140, plot.bottom() + 5, 140, 16), Qt::AlignRight,
               QDateTime::fromSecsSinceEpoch(m_points.last().epochSec, QTimeZone(0)).toString(QStringLiteral("dd.MM.yy HH:mm")));
}

// ============================================================================
// CellHeatmapWidget (All Modules x 24 Cells)
// ============================================================================

namespace {
QColor heatColor(double t, bool isDark) {
    // Smooth emerald -> amber -> red scale for normalized t in [0, 1]
    t = qBound(0.0, t, 1.0);
    if (t < 0.5) {
        const double u = t * 2.0;
        const int r = static_cast<int>((isDark ? 16 : 22) + u * ((isDark ? 235 : 217) - (isDark ? 16 : 22)));
        const int g = static_cast<int>((isDark ? 165 : 150) + u * ((isDark ? 170 : 150) - (isDark ? 165 : 150)));
        const int b = static_cast<int>((isDark ? 115 : 100) + u * (24 - (isDark ? 115 : 100)));
        return QColor(r, g, b);
    }
    const double u = (t - 0.5) * 2.0;
    const int r = static_cast<int>((isDark ? 235 : 217) + u * ((isDark ? 220 : 195) - (isDark ? 235 : 217)));
    const int g = static_cast<int>((isDark ? 170 : 150) + u * (58 - (isDark ? 170 : 150)));
    const int b = static_cast<int>(24 + u * (60 - 24));
    return QColor(r, g, b);
}
} // namespace

CellHeatmapWidget::CellHeatmapWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(620, 220);
    setMouseTracking(true);
}

void CellHeatmapWidget::setModules(const QVector<BatteryModuleInfo>& modules) {
    m_modules = modules;
    update();
}

void CellHeatmapWidget::setMetric(Metric m) {
    m_metric = m;
    update();
}

void CellHeatmapWidget::leaveEvent(QEvent*) {
    m_hoverRow = -1;
    m_hoverCol = -1;
    update();
}

void CellHeatmapWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_modules.isEmpty()) return;
    const QRectF grid(86, 30, width() - 102, height() - 56);
    if (!grid.contains(event->position())) {
        m_hoverRow = -1;
        m_hoverCol = -1;
        QToolTip::hideText();
        update();
        return;
    }

    const int rows = m_modules.size();
    const int r = qBound(0, static_cast<int>((event->position().y() - grid.top()) / grid.height() * rows), rows - 1);
    const int c = qBound(0, static_cast<int>((event->position().x() - grid.left()) / grid.width() * 24), 23);
    if (r != m_hoverRow || c != m_hoverCol) {
        m_hoverRow = r;
        m_hoverCol = c;
        update();
    }

    const auto& mod = m_modules[r];
    if (c < mod.liveCells.size()) {
        const auto& cell = mod.liveCells[c];
        const QString tip = QStringLiteral("Modul #%1 · Zelle #%2\nSpannung: %3 mV (%4 V)\nTemperatur: %5 °C\nInnenwiderstand: %6 mΩ\nStatus: %7")
            .arg(mod.index + 1).arg(cell.cellIndex + 1)
            .arg(cell.voltageMv).arg(cell.voltageMv / 1000.0, 0, 'f', 3)
            .arg(cell.tempC)
            .arg(cell.resistanceMOhm, 0, 'f', 2)
            .arg(cell.status == 0 ? QStringLiteral("OK") : QStringLiteral("0x%1").arg(cell.status, 2, 16, QLatin1Char('0')).toUpper());
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    }
}

void CellHeatmapWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    const bool isDark = pal.color(QPalette::Window).lightness() < 128;
    p.setPen(pal.color(QPalette::Mid));
    p.setBrush(pal.color(QPalette::Base));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6, 6);

    if (m_modules.isEmpty()) {
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Noch keine Live-Zelldaten geladen."));
        return;
    }

    auto metricVal = [&](const CellLiveSample& c) -> double {
        switch (m_metric) {
        case Metric::VoltageMv: return c.voltageMv;
        case Metric::TempC: return c.tempC;
        case Metric::ResistanceMOhm: return c.resistanceMOhm;
        }
        return c.voltageMv;
    };

    double minVal = 1e9, maxVal = -1e9;
    int minR = -1, minC = -1, maxR = -1, maxC = -1;
    bool hasAny = false;
    for (int r = 0; r < m_modules.size(); ++r) {
        const auto& cells = m_modules[r].liveCells;
        for (int c = 0; c < cells.size() && c < 24; ++c) {
            const double v = metricVal(cells[c]);
            if (m_metric == Metric::VoltageMv && v <= 0.0) continue;
            if (!hasAny || v < minVal) { minVal = v; minR = r; minC = c; }
            if (!hasAny || v > maxVal) { maxVal = v; maxR = r; maxC = c; }
            hasAny = true;
        }
    }
    if (!hasAny) {
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Klicke auf „Live-Zellen jetzt lesen“, um die 96-Zellen-Heatmap zu füllen."));
        return;
    }
    const double span = qMax(0.01, maxVal - minVal);
    const QRectF grid(86, 30, width() - 102, height() - 56);
    const int rows = m_modules.size();
    const qreal cellW = grid.width() / 24.0;
    const qreal cellH = grid.height() / rows;

    QFont f = font();
    f.setPointSizeF(7.8);
    p.setFont(f);

    // Column headers (1..24)
    p.setPen(pal.color(QPalette::WindowText));
    for (int c = 0; c < 24; ++c) {
        p.drawText(QRectF(grid.left() + c * cellW, 8, cellW, 18), Qt::AlignCenter, QString::number(c + 1));
    }

    // Matrix cells
    for (int r = 0; r < rows; ++r) {
        const auto& mod = m_modules[r];
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(QRectF(8, grid.top() + r * cellH, 72, cellH), Qt::AlignVCenter | Qt::AlignRight,
                   QStringLiteral("Modul #%1").arg(mod.index + 1));

        for (int c = 0; c < 24; ++c) {
            const QRectF box(grid.left() + c * cellW + 1.5, grid.top() + r * cellH + 2.0,
                             qMax(8.0, cellW - 3.0), qMax(14.0, cellH - 4.0));
            if (c >= mod.liveCells.size()) {
                p.setPen(pal.color(QPalette::Mid));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(box, 3, 3);
                continue;
            }
            const double v = metricVal(mod.liveCells[c]);
            double t = (v - minVal) / span;
            if (m_metric == Metric::VoltageMv) {
                // Distance from median/center highlights extremes cleanly
                const double mid = (minVal + maxVal) * 0.5;
                t = qAbs(v - mid) / qMax(1.0, span * 0.5);
            }

            const bool isOutlier = (r == minR && c == minC) || (r == maxR && c == maxC);
            const bool isHover = (r == m_hoverRow && c == m_hoverCol);
            p.setBrush(heatColor(t, isDark));
            if (isHover) {
                p.setPen(QPen(pal.color(QPalette::Highlight), 2.5));
            } else if (isOutlier) {
                p.setPen(QPen(isDark ? Qt::white : Qt::black, 2.0));
            } else {
                p.setPen(Qt::NoPen);
            }
            p.drawRoundedRect(box, 3, 3);

            if (box.width() >= 28 && box.height() >= 20) {
                p.setPen(QColor(17, 24, 39));
                QString txt;
                if (m_metric == Metric::VoltageMv) txt = QString::number(static_cast<int>(v));
                else if (m_metric == Metric::TempC) txt = QStringLiteral("%1°").arg(static_cast<int>(v));
                else txt = QString::number(v, 'f', 2);
                p.drawText(box, Qt::AlignCenter, txt);
            }
        }
    }

    // Legend footer
    QString unit = (m_metric == Metric::VoltageMv) ? QStringLiteral("mV")
                 : (m_metric == Metric::TempC) ? QStringLiteral("°C")
                 : QStringLiteral("mΩ");
    p.setPen(pal.color(QPalette::WindowText));
    const QString leg = QStringLiteral("Min: %1 %2 (M%3 Z%4)  ·  Max: %5 %2 (M%6 Z%7)  ·  Δ: %8 %2  (weiß/schwarz umrandet = Extremwerte)")
        .arg(m_metric == Metric::ResistanceMOhm ? QString::number(minVal, 'f', 2) : QString::number(minVal, 'f', 0))
        .arg(unit)
        .arg(minR + 1).arg(minC + 1)
        .arg(m_metric == Metric::ResistanceMOhm ? QString::number(maxVal, 'f', 2) : QString::number(maxVal, 'f', 0))
        .arg(maxR + 1).arg(maxC + 1)
        .arg(m_metric == Metric::ResistanceMOhm ? QString::number(maxVal - minVal, 'f', 2) : QString::number(maxVal - minVal, 'f', 0));
    p.drawText(QRectF(grid.left(), height() - 22, grid.width(), 18), Qt::AlignLeft | Qt::AlignVCenter, leg);
}

// ============================================================================
// PriceBarChart (Dynamic Tariff Hourly Prices)
// ============================================================================

PriceBarChart::PriceBarChart(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(210);
    setMouseTracking(true);
}

void PriceBarChart::setPrices(const QVector<TariffPriceSlot>& priceSlots, double chargeMaxCt, double holdMaxCt) {
    m_slots = priceSlots;
    m_chargeMaxCt = chargeMaxCt;
    m_holdMaxCt = holdMaxCt;
    m_hoverIdx = -1;
    update();
}

void PriceBarChart::leaveEvent(QEvent*) {
    m_hoverIdx = -1;
    update();
}

void PriceBarChart::mouseMoveEvent(QMouseEvent* event) {
    if (m_slots.isEmpty()) return;
    const QRectF plot(52, 24, width() - 68, height() - 52);
    if (!plot.contains(event->position())) {
        m_hoverIdx = -1;
        QToolTip::hideText();
        update();
        return;
    }
    const int n = m_slots.size();
    const int idx = qBound(0, static_cast<int>((event->position().x() - plot.left()) / plot.width() * n), n - 1);
    if (idx != m_hoverIdx) {
        m_hoverIdx = idx;
        update();
    }
    const auto& s = m_slots[idx];
    const QString t1 = QDateTime::fromSecsSinceEpoch(s.startEpochSec).toString(QStringLiteral("dd.MM. HH:mm"));
    const QString t2 = QDateTime::fromSecsSinceEpoch(s.endEpochSec).toString(QStringLiteral("HH:mm"));
    QToolTip::showText(event->globalPosition().toPoint(),
                       QStringLiteral("%1–%2\nBrutto: %3 ct/kWh\nBörse: %4 EUR/MWh")
                           .arg(t1, t2)
                           .arg(s.grossCtKwh, 0, 'f', 2)
                           .arg(s.marketEurMwh, 0, 'f', 1),
                       this);
}

void PriceBarChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = palette();
    p.setPen(pal.color(QPalette::Mid));
    p.setBrush(pal.color(QPalette::Base));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6, 6);

    if (m_slots.isEmpty()) {
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Noch keine Strompreise geladen. Klicke auf „Preise abrufen“."));
        return;
    }

    double minP = 0.0;
    double maxP = qMax(m_chargeMaxCt, m_holdMaxCt) + 5.0;
    for (const auto& s : m_slots) {
        minP = qMin(minP, s.grossCtKwh);
        maxP = qMax(maxP, s.grossCtKwh);
    }
    const double pad = (maxP - minP) * 0.1;
    maxP += pad;
    if (minP < 0.0) minP -= pad * 0.5;
    const double span = qMax(1.0, maxP - minP);

    const QRectF plot(52, 24, width() - 68, height() - 52);
    auto yFor = [&](double val) {
        return plot.bottom() - ((val - minP) / span) * plot.height();
    };

    QFont f = font();
    f.setPointSizeF(8.0);
    p.setFont(f);

    QColor gridCol = pal.color(QPalette::Mid);
    gridCol.setAlpha(60);
    for (int i = 0; i <= 4; ++i) {
        const double v = minP + (maxP - minP) * i / 4.0;
        const qreal y = yFor(v);
        p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(QRectF(4, y - 8, 44, 16), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1").arg(v, 0, 'f', 0));
    }

    const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
    const int n = m_slots.size();
    const qreal slotW = plot.width() / n;
    const qreal barW = qMax(2.5, slotW * 0.76);
    const qreal zeroY = yFor(0.0);

    for (int i = 0; i < n; ++i) {
        const auto& s = m_slots[i];
        const bool isNow = (nowSec >= s.startEpochSec && nowSec < s.endEpochSec);
        QColor barCol = (s.grossCtKwh <= m_chargeMaxCt) ? kBatteryColor
                      : (s.grossCtKwh <= m_holdMaxCt)   ? kSolarColor
                      : kLoadColor;
        if (i == m_hoverIdx) barCol = barCol.lighter(120);

        const qreal x = plot.left() + i * slotW + (slotW - barW) * 0.5;
        const qreal valY = yFor(s.grossCtKwh);
        const qreal topY = qMin(zeroY, valY);
        const qreal bh = qMax(2.0, qAbs(valY - zeroY));
        p.setPen(isNow ? QPen(pal.color(QPalette::WindowText), 1.8) : Qt::NoPen);
        p.setBrush(barCol);
        p.drawRoundedRect(QRectF(x, topY, barW, bh), 2.0, 2.0);
    }

    // Threshold dashed lines
    auto drawThresh = [&](double val, const QColor& col, const QString& lbl) {
        if (val < minP || val > maxP) return;
        const qreal y = yFor(val);
        p.setPen(QPen(col, 1.4, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(col);
        p.drawText(QRectF(plot.right() - 120, y - 16, 118, 14), Qt::AlignRight, lbl);
    };
    drawThresh(m_chargeMaxCt, kBatteryColor, QStringLiteral("Laden ≤ %1 ct").arg(m_chargeMaxCt, 0, 'f', 1));
    drawThresh(m_holdMaxCt, kSolarColor, QStringLiteral("Sperre ≤ %1 ct").arg(m_holdMaxCt, 0, 'f', 1));

    // Legend & X-axis labels
    p.setPen(pal.color(QPalette::WindowText));
    p.drawText(QRectF(plot.left(), 4, 300, 16), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Stundenpreise brutto (ct/kWh) · %1 Slots").arg(n));
    p.drawText(QRectF(plot.left(), plot.bottom() + 6, 140, 16), Qt::AlignLeft,
               QDateTime::fromSecsSinceEpoch(m_slots.first().startEpochSec).toString(QStringLiteral("dd.MM. HH:mm")));
    p.drawText(QRectF(plot.right() - 140, plot.bottom() + 6, 140, 16), Qt::AlignRight,
               QDateTime::fromSecsSinceEpoch(m_slots.last().endEpochSec).toString(QStringLiteral("dd.MM. HH:mm")));
}

} // namespace rct
