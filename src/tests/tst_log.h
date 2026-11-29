#pragma once

#include <QObject>

// core/log 的单元测试。
class TestLog : public QObject {
    Q_OBJECT

private slots:
    void filtersBelowLevel();
    void passesAtAndAboveLevel();
    void formatsLine();
    void levelNames();
    void fileOutput();
};
