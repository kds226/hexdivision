# 3D 战场视图。链接 hdlib，按 view / ui / core / app 分层。

QT += core gui widgets opengl svg network sql

CONFIG += c++17
CONFIG -= app_bundle

TEMPLATE = app
TARGET = hddivision3d

QMAKE_CXXFLAGS += -Wall -Wextra

INCLUDEPATH += $$PWD $$PWD/../hdlib

CONFIG(debug, debug|release) {
    LIBS += -L$$OUT_PWD/../hdlib/debug -lhdlib
} else {
    LIBS += -L$$OUT_PWD/../hdlib/release -lhdlib
}

HEADERS += \
    core/assets.h \
    view/scene.h \
    ui/widgets.h \
    ui/mainwindow.h

SOURCES += \
    app/main.cpp \
    view/scene.cpp \
    core/assets.cpp \
    ui/widgets.cpp \
    ui/mainwindow.cpp

HEADERS += view/terrain.h
SOURCES += view/terrain.cpp
