#pragma once

#include <QObject>

// 手动指令的单元测试：校验、生效时机、覆盖索敌与回退。
class TestCommand : public QObject {
    Q_OBJECT

private slots:
    void rejectsUnknownUnit();
    void rejectsEnemyUnit();
    void rejectsDeadUnit();
    void setHeadingTakesEffectNextStep();
    void holdStopsMovement();
    void setTargetOverridesAutoTargeting();
    void overrideFallsBackWhenTargetDies();
    void clearOverrideRestoresAutoTargeting();
    void receiptCarriesAppliedStep();
};
