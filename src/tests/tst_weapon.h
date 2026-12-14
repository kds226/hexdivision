#pragma once

#include <QObject>

class TestWeapon : public QObject {
    Q_OBJECT

private slots:
    void catalogShape();
    void specMatchesKeys();
    void unknownModel();
    void lineOfSightRules();
    void domainRules();
    void obstacleRules();
    void typicalDeploymentCost();
    void deployPresetCosts();
    void tierProgressionRules();
    void fightDirectNeedsLineOfSight();
    void fightIndirectIgnoresLineOfSight();
    void fightAirforceIgnoresLineOfSight();
    void fightRejectsRangeAndAmmo();
    void fightRespectsDomainAndCombatant();
};
