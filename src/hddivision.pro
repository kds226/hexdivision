# 项目构建配置。模块约定见 CONTRIBUTING.md §4.2：头文件 + 源文件同名同目录。

QT += core gui widgets

CONFIG += c++17
CONFIG -= app_bundle

TEMPLATE = app
TARGET = hddivision

# 严格编译：零新增告警是验收要求之一（NFR-MAINT-04）
QMAKE_CXXFLAGS += -Wall -Wextra

INCLUDEPATH += $$PWD

HEADERS += \
    app/version.h \
    app/mainwindow.h

SOURCES += \
    main.cpp \
    app/mainwindow.cpp
