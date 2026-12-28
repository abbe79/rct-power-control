QT += core gui widgets network concurrent svg sql printsupport

CONFIG += c++20 release
TARGET = rct-power-control
TEMPLATE = app

INCLUDEPATH += src

HEADERS += \
    src/rct/RctTypes.h \
    src/rct/RctRegistryData.h \
    src/rct/RctProtocol.h \
    src/rct/ConfigBackupManager.h \
    src/rct/RctClient.h \
    src/rct/RctProxyServer.h \
    src/features/TariffManager.h \
    src/features/LocalArchive.h \
    src/features/HealthReportGenerator.h \
    src/features/SnapshotManager.h \
    src/features/TrayNotifier.h \
    src/ui/ChartsAndFlow.h \
    src/ui/Pages.h \
    src/ui/AdvancedPages.h \
    src/ui/MainWindow.h

SOURCES += \
    src/main.cpp \
    src/rct/RctProtocol.cpp \
    src/rct/ConfigBackupManager.cpp \
    src/rct/RctClient.cpp \
    src/rct/RctProxyServer.cpp \
    src/features/TariffManager.cpp \
    src/features/LocalArchive.cpp \
    src/features/HealthReportGenerator.cpp \
    src/features/SnapshotManager.cpp \
    src/features/TrayNotifier.cpp \
    src/ui/ChartsAndFlow.cpp \
    src/ui/MonitoringPages.cpp \
    src/ui/ConfigPages.cpp \
    src/ui/AdvancedPages.cpp \
    src/ui/MainWindow.cpp

RESOURCES += resources/resources.qrc
