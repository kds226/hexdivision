# 界面层。链接 hdlib，本工程内只放 Qt Widgets 相关代码。

QT += core gui widgets network sql

CONFIG += c++17
CONFIG -= app_bundle

TEMPLATE = app
TARGET = hddivision

QMAKE_CXXFLAGS += -Wall -Wextra

INCLUDEPATH += $$PWD $$PWD/../hdlib

CONFIG(debug, debug|release) {
    LIBS += -L$$OUT_PWD/../hdlib/debug -lhdlib
} else {
    LIBS += -L$$OUT_PWD/../hdlib/release -lhdlib
}

HEADERS += \
    version.h \
    ui/battleview.h \
    ui/mainwindow.h \
    ui/panels.h \
    ui/theme.h

SOURCES += \
    main.cpp \
    ui/battleview.cpp \
    ui/mainwindow.cpp \
    ui/panels.cpp

RESOURCES += \
    resources.qrc
