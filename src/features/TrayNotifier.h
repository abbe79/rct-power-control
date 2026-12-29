#pragma once

#include "../rct/RctTypes.h"
#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QObject>
#include <QSet>
#include <QSystemTrayIcon>

namespace rct {

struct AlertSettings {
    bool minimizeToTray = false;
    bool showSocBadge = true;
    bool notifyFaults = true;
    bool notifyGridLoss = true;
    bool notifyDerating = true;
    bool notifyCellSpread = true;
    int cellSpreadThresholdMv = 35;
    bool notifyPvSurplus = false;
    int pvSurplusThresholdW = 2500;
};

class TrayNotifier : public QObject {
    Q_OBJECT
public:
    explicit TrayNotifier(QObject* parent = nullptr);
    ~TrayNotifier() override;

    bool isAvailable() const { return m_available; }
    void hide();
    void setAlertSettings(const AlertSettings& settings);
    void setPausedState(bool paused);
    void onTelemetry(const TelemetrySnapshot& s);

signals:
    void toggleWindowRequested();
    void pausePollingToggled(bool paused);
    void presetRequested(const QString& presetId);
    void quitRequested();

private:
    QIcon makeBadgeIcon(int socPct, bool hasWarning) const;
    void notify(const QString& title, const QString& body, QSystemTrayIcon::MessageIcon icon);

    QSystemTrayIcon* m_tray = nullptr;
    QMenu* m_menu = nullptr;
    QAction* m_statusAction = nullptr;
    QAction* m_pauseAction = nullptr;
    QIcon m_baseIcon;
    AlertSettings m_settings;
    bool m_available = false;

    bool m_hasPrevState = false;
    bool m_prevIsGrid = true;
    QSet<int> m_prevFaultBits;
    qint64 m_lastDeratingAlertSec = 0;
    qint64 m_lastSpreadAlertSec = 0;
    qint64 m_lastSurplusAlertSec = 0;
    int m_lastBadgeSoc = -1;
    bool m_lastBadgeWarn = false;
};

} // namespace rct
