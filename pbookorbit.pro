TARGET = pbookorbit.app
QT += quick network
CONFIG += c++17 qtquickcompiler

INCLUDEPATH += src

SOURCES += src/main.cpp
contains(PLATFORM, arm) {
    SOURCES += src/core/readerservice.cpp src/ui/readerdialog.cpp
    HEADERS += src/core/readerservice.h src/ui/readerdialog.h
}
include(src/sources.pri)
RESOURCES += src/qml.qrc
include(src/translations.pri)

include($$(PB_KIT)/qmake/pocketbook.pri)
LIBS += -lsqlite3
