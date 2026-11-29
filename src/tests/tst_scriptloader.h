#pragma once

#include <QObject>

// sim/scriptloader 的单元测试。
class TestScriptLoader : public QObject {
    Q_OBJECT

private slots:
    void validScript();
    void defaultsAreApplied();
    void brokenJson();
    void missingBudget();
    void missingUnits();
    void emptyUnits();
    void missingCoordinate();
    void unknownModel();
    void outOfOwnHalf();
    void outOfBattlefield();
    void overBudget();
};
