// infra/recordstore 的单元测试。用内存库，不落盘。

#include "tst_recordstore.h"

#include <QtTest>

#include "infra/recordstore.h"

namespace {

Snapshot makeSnapshot(int stepNo, int redAlive, double x) {
    Snapshot s;
    s.stepNo = stepNo;
    s.redAlive = redAlive;
    s.blueAlive = 1;

    UnitSnapshot u;
    u.id = QStringLiteral("R-1");
    u.type = QStringLiteral("tank");
    u.model = QStringLiteral("medium");
    u.side = Side::Red;
    u.pos = Vec2{x, 600.0};
    u.hp = 100 + stepNo;
    u.ammo = 5;
    u.maxHp = 160;
    u.maxAmmo = 8;
    u.state = UnitState::Moving;
    s.units.append(u);
    return s;
}

}  // namespace

void TestRecordStore::opensInMemory() {
    RecordStore store(QStringLiteral(":memory:"));
    QVERIFY(store.isOpen());
}

void TestRecordStore::beginAndFinishRun() {
    RecordStore store(QStringLiteral(":memory:"));
    QVERIFY(store.isOpen());

    const int runId = store.beginRun(3, 2);
    QVERIFY(runId > 0);

    QVERIFY(store.finishRun(runId, Result::RedWin, 48));

    const QVector<RunInfo> runs = store.listRuns();
    QCOMPARE(runs.size(), 1);
    QCOMPARE(runs.first().id, runId);
    QCOMPARE(runs.first().result, QStringLiteral("redWin"));
    QCOMPARE(runs.first().steps, 48);
    QCOMPARE(runs.first().redUnits, 3);
    QCOMPARE(runs.first().blueUnits, 2);
}

void TestRecordStore::appendAndLoadSnapshots() {
    RecordStore store(QStringLiteral(":memory:"));
    const int runId = store.beginRun(1, 1);
    QVERIFY(runId > 0);

    QVERIFY(store.appendSnapshot(runId, makeSnapshot(0, 1, 900.0)));
    QVERIFY(store.appendSnapshot(runId, makeSnapshot(1, 1, 902.0)));
    QVERIFY(store.appendSnapshot(runId, makeSnapshot(2, 1, 904.0)));

    const QVector<Snapshot> loaded = store.loadRun(runId);
    QCOMPARE(loaded.size(), 3);
    // 按步号升序
    QCOMPARE(loaded.at(0).stepNo, 0);
    QCOMPARE(loaded.at(1).stepNo, 1);
    QCOMPARE(loaded.at(2).stepNo, 2);

    // 快照内容应完整还原
    QCOMPARE(loaded.at(1).units.size(), 1);
    QCOMPARE(loaded.at(1).units.first().pos.x, 902.0);
    QCOMPARE(loaded.at(1).units.first().hp, 101);
}

void TestRecordStore::listRunsIsNewestFirst() {
    RecordStore store(QStringLiteral(":memory:"));
    const int first = store.beginRun(1, 1);
    const int second = store.beginRun(2, 2);
    QVERIFY(first > 0 && second > first);

    const QVector<RunInfo> runs = store.listRuns();
    QCOMPARE(runs.size(), 2);
    QCOMPARE(runs.at(0).id, second);
    QCOMPARE(runs.at(1).id, first);
}

void TestRecordStore::rejectsWriteWithoutRun() {
    RecordStore store(QStringLiteral(":memory:"));
    QVERIFY(!store.appendSnapshot(0, makeSnapshot(0, 1, 900.0)));
    QVERIFY(!store.finishRun(0, Result::Draw, 0));
}
