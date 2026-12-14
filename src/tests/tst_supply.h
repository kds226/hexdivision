// 弹药补给的测试套件声明。

#pragma once

#include <QObject>

class TestSupply : public QObject {
    Q_OBJECT

private slots:
    void truckSpec();
    void emptyAmmoReturnsToBase();
    void truckRefillsNeighbour();
    void truckGoesToNeediest();
    void supplyTargetAndCooldown();
};
