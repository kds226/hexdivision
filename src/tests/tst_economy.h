#pragma once

#include <QObject>

// 经济系统的单元测试：采矿车参数、矿场收入结算、增援投送的校验与扣款。
class TestEconomy : public QObject {
    Q_OBJECT

private slots:
    void minerSpec();
    void incomeAccruesInMine();
    void noIncomeOutsideMine();
    void nonMinerGivesNoIncome();
    void contestedMineGivesNoIncome();
    void oneSidedMineIsOwned();
    void minerWalksToMine();
    void minerWavesRespawnPerLane();
    void reinforcementCostsCash();
    void reinforcementRejectsForeignHalf();
    void reinforcementAddsUnitToBattlefield();
    void reinforcementRejectedWhenFinished();
    void economyDisabledStopsIncome();
    void economyDisabledRejectsReinforcement();
    void economyToggleTakesEffectMidRun();
};
