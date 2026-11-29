#pragma once

#include <QObject>

// domain/battlefield 的单元测试。
class TestBattlefield : public QObject {
    Q_OBJECT

private slots:
    void halfAssignment();
    void bounds();
    void blockedPoint();
    void blockedSegment();
    void integrallyActsAsTerrainProbe();
    void viewTransform();
};
