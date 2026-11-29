#pragma once

#include <QObject>

// domain/combat 的单元测试。
class TestCombat : public QObject {
    Q_OBJECT

private slots:
    void equalStrength();
    void attackerAdvantage();
    void defenderAdvantage();
    void clampsToRemainingHp();
    void counterBonusApplies();
    void fortificationHelpsDefender();
    void attritionWeakensAttacker();
    void flankHelpsAttacker();
    void randomFactorScalesDamage();
    void consumesAmmo();
    void noAmmoNoDamage();
    void breakdownIsComplete();
};
