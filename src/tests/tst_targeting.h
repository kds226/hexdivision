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

    // 战术打分：命中克制、价值、残血三种加成
    void smartPrefersArmorForAtgm();
    void smartPrefersAircraftForAntiair();
    void smartPrefersWeakTarget();
    void smartStillRespectsRange();
};
