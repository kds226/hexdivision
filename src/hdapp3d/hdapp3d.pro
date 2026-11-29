# 3D 战场视图。链接 hdlib，渲染与交互代码集中在本工程 main.cpp。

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

SOURCES += main.cpp
