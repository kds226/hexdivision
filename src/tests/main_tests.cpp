// 测试入口：依次运行全部测试套件，任一失败则返回非零。

#include <QCoreApplication>
#include <QtTest>

#include "tst_ai.h"
#include "tst_battlefield.h"
#include "tst_combat.h"
#include "tst_command.h"
#include "tst_crowd.h"
#include "tst_economy.h"
#include "tst_geometry.h"
#include "tst_log.h"
#include "tst_nav.h"
#include "tst_protocol.h"
#include "tst_recordstore.h"
#include "tst_scriptloader.h"
#include "tst_steprunner.h"
#include "tst_stepworker.h"
#include "tst_supply.h"
#include "tst_targeting.h"
#include "tst_unit.h"
#include "tst_weapon.h"

int main(int argc, char *argv[]) {
    // 网络测试需要事件循环，因此统一创建 QCoreApplication
    QCoreApplication app(argc, argv);

    int status = 0;

    TestAi ai;
    status |= QTest::qExec(&ai, argc, argv);

    TestBattlefield battlefield;
    status |= QTest::qExec(&battlefield, argc, argv);

    TestCombat combat;
    status |= QTest::qExec(&combat, argc, argv);

    TestCommand command;
    status |= QTest::qExec(&command, argc, argv);

    TestCrowd crowd;
    status |= QTest::qExec(&crowd, argc, argv);

    TestEconomy economy;
    status |= QTest::qExec(&economy, argc, argv);

    TestGeometry geometry;
    status |= QTest::qExec(&geometry, argc, argv);

    TestLog logSuite;
    status |= QTest::qExec(&logSuite, argc, argv);

    TestNav nav;
    status |= QTest::qExec(&nav, argc, argv);

    TestProtocol protocol;
    status |= QTest::qExec(&protocol, argc, argv);

    TestRecordStore recordStore;
    status |= QTest::qExec(&recordStore, argc, argv);

    TestScriptLoader scriptLoader;
    status |= QTest::qExec(&scriptLoader, argc, argv);

    TestStepRunner stepRunner;
    status |= QTest::qExec(&stepRunner, argc, argv);

    TestSupply supply;
    status |= QTest::qExec(&supply, argc, argv);

    TestStepWorker stepWorker;
    status |= QTest::qExec(&stepWorker, argc, argv);

    TestTargeting targeting;
    status |= QTest::qExec(&targeting, argc, argv);

    TestUnit unit;
    status |= QTest::qExec(&unit, argc, argv);

    TestWeapon weapon;
    status |= QTest::qExec(&weapon, argc, argv);

    return status;
}
