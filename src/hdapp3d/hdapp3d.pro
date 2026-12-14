# 3D 战场视图。链接 hdlib，按 view / ui / core / app 分层。

QT += core gui widgets opengl svg network sql

# Qt 6 把 QOpenGLWidget 拆到独立模块 openglwidgets；该模块名在 Qt 5 下不存在。
greaterThan(QT_MAJOR_VERSION, 5): QT += openglwidgets

CONFIG += c++17
CONFIG -= app_bundle

TEMPLATE = app
TARGET = hddivision3d

QMAKE_CXXFLAGS += -Wall -Wextra

INCLUDEPATH += $$PWD $$PWD/../hdlib

# 用相对路径链接 hdlib：影子构建下源码路径可能含非 ASCII 字符（如中文目录名），
# qmake 生成的绝对路径在链接阶段会被按 ANSI 解释而找不到库。
CONFIG(debug, debug|release) {
    LIBS += -L../hdlib/debug -lhdlib
    PRE_TARGETDEPS += ../hdlib/debug/libhdlib.a
} else {
    LIBS += -L../hdlib/release -lhdlib
    PRE_TARGETDEPS += ../hdlib/release/libhdlib.a
}

HEADERS += \
    core/assets.h \
    view/scene.h \
    ui/widgets.h \
    ui/mainwindow.h \
    ui/netlobby.h \
    ui/sideselect.h \
    ui/resultpanel.h \
    ui/cover.h

SOURCES += \
    app/main.cpp \
    view/scene.cpp \
    core/assets.cpp \
    ui/widgets.cpp \
    ui/mainwindow.cpp \
    ui/netlobby.cpp \
    ui/sideselect.cpp \
    ui/resultpanel.cpp \
    ui/cover.cpp

HEADERS += view/terrain.h
SOURCES += view/terrain.cpp
