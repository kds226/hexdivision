# 单元测试。用 Qt Test，链接 hdlib，不依赖界面。

QT += testlib network sql
QT -= gui

CONFIG += c++17 console
CONFIG -= app_bundle

TEMPLATE = app
TARGET = tests

QMAKE_CXXFLAGS += -Wall -Wextra

INCLUDEPATH += $$PWD/../hdlib

CONFIG(debug, debug|release) {
    LIBS += -L$$OUT_PWD/../hdlib/debug -lhdlib
} else {
    LIBS += -L$$OUT_PWD/../hdlib/release -lhdlib
}

HEADERS += \
    tst_battlefield.h \
    tst_combat.h \
    tst_command.h \
    tst_geometry.h \
    tst_log.h \
    tst_protocol.h \
    tst_recordstore.h \
    tst_scriptloader.h \
    tst_steprunner.h \
    tst_stepworker.h \
    tst_targeting.h \
    tst_unit.h \
    tst_weapon.h

SOURCES += \
    main_tests.cpp \
    tst_battlefield.cpp \
    tst_combat.cpp \
    tst_command.cpp \
    tst_geometry.cpp \
    tst_log.cpp \
    tst_protocol.cpp \
    tst_recordstore.cpp \
    tst_scriptloader.cpp \
    tst_steprunner.cpp \
    tst_stepworker.cpp \
    tst_targeting.cpp \
    tst_unit.cpp \
    tst_weapon.cpp
