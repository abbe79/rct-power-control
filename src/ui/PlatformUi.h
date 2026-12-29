#pragma once

#include <QIcon>
#include <QLabel>
#include <QString>

#ifdef Q_OS_MACOS
#include <QHash>
#elif defined(Q_OS_WIN)
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QSvgRenderer>
#endif

namespace rct {

/**
 * QIcon::fromTheme() with platform fallbacks.
 *
 * - macOS: Qt (6.7+) maps common freedesktop names to SF Symbols, so KDE-specific
 *   names are translated to matching SF Symbol names.
 * - Windows: No freedesktop icon theme exists, so bundled KDE Breeze SVG fallbacks
 *   (LGPL-3.0-or-later) are rendered from :/icons/ui/ and tinted to match the
 *   active Light/Dark palette.
 * - Linux / other: plain QIcon::fromTheme().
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
#elif defined(Q_OS_WIN)
    const QString path = QStringLiteral(":/icons/ui/%1.svg").arg(name);
    if (!QFile::exists(path)) {
        return QIcon::fromTheme(name);
    }
    const QString fg = QGuiApplication::instance()
        ? QGuiApplication::palette().color(QPalette::WindowText).name()
        : QStringLiteral("#232629");
    const QString key = name + QLatin1Char('|') + fg;
    static QHash<QString, QIcon> cache;
    if (cache.contains(key)) {
        return cache.value(key);
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return QIcon(path);
    }
    QByteArray svg = f.readAll();
    if (QGuiApplication::instance()) {
        svg.replace("#232629", fg.toLatin1());
        svg.replace("#eff0f1", fg.toLatin1());
    }
    QSvgRenderer renderer(svg);
    if (!renderer.isValid()) {
        return QIcon(path);
    }
    renderer.setAspectRatioMode(Qt::KeepAspectRatio);
    QIcon icon;
    for (int sz : {16, 24, 32, 48}) {
        QPixmap pm(sz, sz);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&p, QRectF(0, 0, sz, sz));
        icon.addPixmap(pm);
    }
    cache.insert(key, icon);
    return icon;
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
