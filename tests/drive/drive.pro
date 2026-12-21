# The fake BookOrbit server for drive scripts such as editions.sh. Built with the tests,
# but not one of them.
TARGET = fakeserver
SOURCES += main.cpp ../support/fakeserver.cpp
HEADERS += ../support/fakeserver.h
INCLUDEPATH += ../support
include(../common.pri)
CONFIG -= testcase
