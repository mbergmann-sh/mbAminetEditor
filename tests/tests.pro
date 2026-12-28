# Tests der Programmlogik. Bauen und starten: qmake6 && make && ./tst_core
QT      += core network testlib
QT      -= gui
CONFIG  += c++17 console testcase
CONFIG  -= app_bundle debug_and_release
TARGET   = tst_core
DEFINES += QT_NO_CAST_FROM_BYTEARRAY

include(../src/core.pri)
SOURCES += tst_core.cpp
