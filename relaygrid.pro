QT += quick quickcontrols2 concurrent network
VERSION = $$system(sed -n 's/^pkgver=//p' $$shell_quote($$PWD/pkgbuild/PKGBUILD))
isEmpty(VERSION): error(Could not read RelayGrid version from PKGBUILD)
DEFINES += RELAYGRID_VERSION=\\\"$$VERSION\\\"
CONFIG += c++17 link_pkgconfig
PKGCONFIG += vterm
INCLUDEPATH += $$OUT_PWD
TARGET = relaygrid
SOURCES += src/main.cpp src/backend.cpp src/terminal.cpp src/threads.cpp src/windowmatch.cpp src/private-session.cpp
HEADERS += src/backend.h src/terminal.h src/threads.h src/windowmatch.h src/private-session.h src/process-info.h
RESOURCES += src/resources.qrc

linux {
    LIBS += -lutil
    PKGCONFIG += wayland-client
    SOURCES += src/process-linux.cpp src/toplevels.cpp $$OUT_PWD/ext-foreign-toplevel-list-v1-protocol.c
}

macx {
    CONFIG += app_bundle
    QT += svg
    TARGET = RelayGrid
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 14.4
    QMAKE_INFO_PLIST = "$$PWD/src/RelayGrid-Info.plist"
    ICON = "$$PWD/pkgbuild/relaygrid.icns"
    SOURCES += src/process-mac.cpp src/desktop-mac.mm
    HEADERS += src/desktop-mac.h
    QMAKE_OBJECTIVE_CFLAGS += -fobjc-arc
    LIBS += -lproc -framework AppKit -framework CoreGraphics -framework ScreenCaptureKit
}
