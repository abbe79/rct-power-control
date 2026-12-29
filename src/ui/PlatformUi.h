#pragma once

#include <QIcon>
#include <QLabel>
#include <QString>

#ifdef Q_OS_MACOS
#include <QHash>
#endif

namespace rct {

/**
 * QIcon::fromTheme() with a macOS fallback.
 *
 * Qt (6.7+) maps the common freedesktop icon names to SF Symbols on macOS, but
 * not the KDE-specific ones used here. Those would yield an empty icon, so they
 * are translated to an SF Symbol name, which Qt also accepts.
 * On all other platforms this is plain QIcon::fromTheme().
 */
inline QIcon themeIcon(const QString& name) {
#ifdef Q_OS_MACOS
    static const QHash<QString, QString> sfSymbols = {
        {QStringLiteral("application-pdf"), QStringLiteral("doc.richtext")},
        {QStringLiteral("battery-charging"), QStringLiteral("bolt.car")},
        {QStringLiteral("configure"), QStringLiteral("gearshape")},
        {QStringLiteral("document-edit"), QStringLiteral("pencil")},
        {QStringLiteral("download"), QStringLiteral("arrow.down.circle")},
        {QStringLiteral("flash"), QStringLiteral("bolt")},
        {QStringLiteral("network-connect"), QStringLiteral("link")},
        {QStringLiteral("object-locked"), QStringLiteral("lock")},
        {QStringLiteral("object-unlocked"), QStringLiteral("lock.open")},
        {QStringLiteral("office-chart-bar"), QStringLiteral("eurosign.circle")},
        {QStringLiteral("preferences-desktop-notification"), QStringLiteral("bell")},
        {QStringLiteral("server-database"), QStringLiteral("cylinder.split.1x2")},
        {QStringLiteral("switches"), QStringLiteral("switch.2")},
        {QStringLiteral("temperature-warm"), QStringLiteral("thermometer.sun")},
        {QStringLiteral("user-identity"), QStringLiteral("person.circle")},
        {QStringLiteral("utilities-energy-monitor"), QStringLiteral("leaf")},
        {QStringLiteral("view-calendar-list"), QStringLiteral("calendar")},
        {QStringLiteral("view-calendar-timeline"), QStringLiteral("clock")},
        {QStringLiteral("view-grid"), QStringLiteral("square.grid.2x2")},
        {QStringLiteral("view-split-left-right"), QStringLiteral("rectangle.split.2x1")},
        {QStringLiteral("view-statistics"), QStringLiteral("chart.bar.xaxis")},
        {QStringLiteral("window-minimize"), QStringLiteral("minus.square")},
        {QStringLiteral("window-restore"), QStringLiteral("macwindow")},
    };
    return QIcon::fromTheme(sfSymbols.value(name, name));
#else
    return QIcon::fromTheme(name);
#endif
}

/** Muted secondary text. The disabled text color is barely readable in the macOS dark palette. */
inline void setMutedLabel(QLabel* label) {
#ifdef Q_OS_MACOS
    Q_UNUSED(label);
#else
    label->setEnabled(false);
#endif
}

} // namespace rct
