#include "rct/RctTypes.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("RCT Power Control"));
    app.setApplicationVersion(QStringLiteral("1.4.0"));
    app.setOrganizationName(QStringLiteral("RCTPowerDesktop"));
    app.setDesktopFileName(QStringLiteral("rct-power-control"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/rct-power-control.svg")));

    qRegisterMetaType<rct::TelemetrySnapshot>();
    qRegisterMetaType<rct::OidReadResult>();
    qRegisterMetaType<QVector<rct::OidReadResult>>();
    qRegisterMetaType<QVector<rct::TimeseriesPoint>>();
    qRegisterMetaType<QVector<rct::EventLogEntry>>();
    qRegisterMetaType<QVector<rct::DiscoveredInverter>>();
    qRegisterMetaType<rct::BatchWriteItem>();
    qRegisterMetaType<QVector<rct::BatchWriteItem>>();
    qRegisterMetaType<rct::ConfigSnapshot>();
    qRegisterMetaType<rct::ProxyStats>();

    rct::MainWindow w;
    w.show();
    return app.exec();
}
