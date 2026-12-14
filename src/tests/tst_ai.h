#pragma once

#include <QObject>

// 战术 AI 的行为回归：残血脱战、远程拉开、雷达前出。
class TestAi : public QObject {
    Q_OBJECT

private slots:
    void lowHpTankRetreatsToBase();
    void healthyTankStaysInFight();
    void artilleryBacksOffWhenCrowded();
    void radarPushesToMidfield();
};
