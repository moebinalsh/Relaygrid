QT += gui quick quickcontrols2 testlib concurrent network
CONFIG += c++17 testcase link_pkgconfig
PKGCONFIG += vterm
TARGET = relaygrid-tests
SOURCES += backend_test.cpp ../src/backend.cpp ../src/terminal.cpp ../src/threads.cpp ../src/windowmatch.cpp ../src/private-session.cpp
HEADERS += ../src/backend.h ../src/terminal.h ../src/threads.h ../src/windowmatch.h ../src/private-session.h
INCLUDEPATH += ../src
RESOURCES += ../src/resources.qrc
HEADERS += ../src/process-info.h

linux {
    LIBS += -lutil
    SOURCES += ../src/process-linux.cpp
}
macx {
    CONFIG -= app_bundle
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 14.4
    SOURCES += ../src/process-mac.cpp ../src/desktop-mac.mm
    QMAKE_OBJECTIVE_CFLAGS += -fobjc-arc
    LIBS += -lproc -framework AppKit -framework CoreGraphics -framework ScreenCaptureKit
}
