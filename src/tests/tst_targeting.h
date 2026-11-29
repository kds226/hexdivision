#pragma once

#include <QObject>

// domain/targeting 的单元测试。
class TestTargeting : public QObject {
    Q_OBJECT

private slots:
    void emptyCandidateList();
    void ignoresSameSide();
    void ignoresDeadAndWaiting();
    void respectsRange();
    void picksNearest();
    void breaksTieById();
    void antiAirOnlySeesAir();
    void directWeaponNeedsClearLine();
    void indirectWeaponIgnoresLine();
    void noAmmoNoTarget();
    void nonCombatantNeverTargets();
};
