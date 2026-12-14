# 领域层、推演层与基础层。QT 只留 core，不含 widgets：
# 一旦本库中的代码 include 界面头文件，编译即失败，以此强制领域层不依赖界面。

QT += core network sql
QT -= gui widgets

CONFIG += c++17 staticlib
CONFIG -= app_bundle

TEMPLATE = lib
TARGET = hdlib

QMAKE_CXXFLAGS += -Wall -Wextra

INCLUDEPATH += $$PWD

HEADERS += \
    core/log.h \
    domain/battlefield.h \
    infra/recordstore.h \
    domain/combat.h \
    domain/command.h \
    domain/geometry.h \
    domain/snapshot.h \
    domain/targeting.h \
    domain/types.h \
    domain/unit.h \
    domain/weapon.h \
    net/client.h \
    net/discovery.h \
    nav/navgrid.h \
    net/protocol.h \
    net/server.h \
    sim/crowdprobe.h \
    sim/scriptloader.h \
    sim/steprunner.h \
    sim/stepworker.h

SOURCES += \
    core/log.cpp \
    domain/battlefield.cpp \
    infra/recordstore.cpp \
    domain/combat.cpp \
    domain/geometry.cpp \
    domain/targeting.cpp \
    domain/unit.cpp \
    domain/weapon.cpp \
    sim/crowdprobe.cpp \
    sim/scriptloader.cpp \
    sim/steprunner.cpp \
    sim/stepworker.cpp \
    net/client.cpp \
    net/discovery.cpp \
    nav/navgrid.cpp \
    net/protocol.cpp \
    net/server.cpp
