QT += core network sql testlib
QT -= gui

CONFIG += c++20 console
TARGET = rct-protocol-tests
TEMPLATE = app

INCLUDEPATH += src

HEADERS += \
    src/rct/RctTypes.h \
    src/rct/RctRegistryData.h \
    src/rct/RctProtocol.h \
    src/rct/RctProxyServer.h \
    src/rct/ConfigBackupManager.h \
    src/features/TariffManager.h \
    src/features/LocalArchive.h \
    src/features/HealthReportGenerator.h \
    src/features/SnapshotManager.h \
    src/server/AuthManager.h \
    src/server/JsonSerializer.h \
    src/server/HttpServer.h

SOURCES += \
    src/rct/RctProtocol.cpp \
    src/rct/RctProxyServer.cpp \
    src/rct/ConfigBackupManager.cpp \
    src/features/TariffManager.cpp \
    src/features/LocalArchive.cpp \
    src/features/HealthReportGenerator.cpp \
    src/features/SnapshotManager.cpp \
    src/server/AuthManager.cpp \
    src/server/JsonSerializer.cpp \
    src/server/HttpServer.cpp \
    tests/test_rct_protocol.cpp

win32 {
    DEFINES += NOMINMAX
    win32-msvc* {
        QMAKE_CXXFLAGS += /utf-8
    }
}
