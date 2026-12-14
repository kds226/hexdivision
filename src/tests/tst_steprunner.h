#pragma once

#include <QObject>

// sim/steprunner 的单元测试。
class TestStepRunner : public QObject {
    Q_OBJECT

private slots:
    void buildsUnitsFromScript();
    void aiSpreadsAndHoldsArtillery();
    void spawnsAtScriptedStep();
    void unitsAdvanceEachStep();
    void engagesAndDamages();
    void delayedRocketDamageOnImpact();
    void manualSideStaysPutButFires();
    void aircraftBombsAlongRoute();
    void airstrikeDebugFree();
    void stopsFiringWithoutAmmo();
    void finishesWhenOneSideEliminated();
    void resetRestoresInitialState();
    void isDeterministicWithSameSeed();
    void rejectsInvalidScript();
};
