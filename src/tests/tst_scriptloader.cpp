// sim/scriptloader 的单元测试。

#include "tst_scriptloader.h"

#include <QtTest>

#include "domain/battlefield.h"
#include "sim/scriptloader.h"

namespace {

// 默认战场 2000 × 1200，红方 x ≤ 1000，蓝方 x > 1000。
Battlefield field() {
    return Battlefield(2000.0, 1200.0);
}

const char *kValidScript = R"({
  "budget": 2000,
  "units": [
    {"side": "red",  "type": "tank", "model": "medium", "x": 300,  "y": 600,
     "speed": 2.0, "heading": 0, "spawnStep": 0},
    {"side": "blue", "type": "tank", "model": "light",  "x": 1700, "y": 600,
     "speed": 2.5, "heading": 180, "spawnStep": 5}
  ]
})";

}  // namespace

void TestScriptLoader::validScript() {
    const LoadResult r = ScriptLoader::parse(QByteArray(kValidScript), field());

    QVERIFY2(r.ok, qPrintable(r.errors.isEmpty() ? QString() : r.errors.first().message));
    QCOMPARE(r.units.size(), 2);
    QCOMPARE(r.budget, 2000);
    QCOMPARE(r.redCost, 280);   // 中型坦克
    QCOMPARE(r.blueCost, 170);  // 轻型坦克
    QCOMPARE(ScriptLoader::totalCost(r), 450);

    QCOMPARE(r.units.at(0).side, Side::Red);
    QCOMPARE(r.units.at(0).type, QStringLiteral("tank"));
    QCOMPARE(r.units.at(0).heading, 0.0);
    QCOMPARE(r.units.at(1).spawnStep, 5);
    QCOMPARE(r.units.at(1).heading, 180.0);
}

// speed、heading、spawnStep 可省略，省略时取型号初始速度与零值。
void TestScriptLoader::defaultsAreApplied() {
    const QByteArray json = R"({
      "budget": 2000,
      "units": [
        {"side": "red", "type": "tank", "model": "medium", "x": 300, "y": 600}
      ]
    })";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(r.ok);
    QCOMPARE(r.units.size(), 1);
    QCOMPARE(r.units.at(0).speed, 2.0);  // 中型坦克的初始速度
    QCOMPARE(r.units.at(0).heading, 0.0);
    QCOMPARE(r.units.at(0).spawnStep, 0);
}

void TestScriptLoader::brokenJson() {
    const LoadResult r = ScriptLoader::parse(QByteArray("{ not json"), field());

    QVERIFY(!r.ok);
    QVERIFY(!r.errors.isEmpty());
    QVERIFY(r.errors.first().message.contains(QString::fromUtf8("JSON 语法错误")));
}

void TestScriptLoader::missingBudget() {
    const QByteArray json = R"({"units": []})";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QVERIFY(r.errors.first().message.contains(QStringLiteral("budget")));
}

void TestScriptLoader::missingUnits() {
    const QByteArray json = R"({"budget": 2000})";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QVERIFY(r.errors.first().message.contains(QStringLiteral("units")));
}

void TestScriptLoader::emptyUnits() {
    const QByteArray json = R"({"budget": 2000, "units": []})";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QVERIFY(!r.errors.isEmpty());
}

void TestScriptLoader::missingCoordinate() {
    const QByteArray json = R"({
      "budget": 2000,
      "units": [{"side": "red", "type": "tank", "model": "medium", "x": 300}]
    })";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QCOMPARE(r.errors.first().unitIndex, 0);
    QVERIFY(r.errors.first().message.contains(QLatin1String("x")));
}

void TestScriptLoader::unknownModel() {
    const QByteArray json = R"({
      "budget": 2000,
      "units": [{"side": "red", "type": "tank", "model": "nope", "x": 300, "y": 600}]
    })";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QCOMPARE(r.errors.first().unitIndex, 0);
    QVERIFY(r.errors.first().message.contains(QString::fromUtf8("未知型号")));
}

// 红方单元放在右半区，应被拒绝。
void TestScriptLoader::outOfOwnHalf() {
    const QByteArray json = R"({
      "budget": 2000,
      "units": [{"side": "red", "type": "tank", "model": "medium", "x": 1500, "y": 600}]
    })";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QVERIFY(r.errors.first().message.contains(QString::fromUtf8("不在本方半场")));
}

void TestScriptLoader::outOfBattlefield() {
    const QByteArray json = R"({
      "budget": 2000,
      "units": [{"side": "red", "type": "tank", "model": "medium", "x": 300, "y": 5000}]
    })";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QVERIFY(r.errors.first().message.contains(QString::fromUtf8("超出战场范围")));
}

// 造价超限时一次报出双方总额，而不是在第一个超额单元处中断。
void TestScriptLoader::overBudget() {
    // 每方各一台中型坦克（造价 280），预算只给 150，双方都超限
    const QByteArray json = R"({
      "budget": 150,
      "units": [
        {"side": "red",  "type": "tank", "model": "medium", "x": 300,  "y": 600},
        {"side": "blue", "type": "tank", "model": "medium", "x": 1700, "y": 600}
      ]
    })";
    const LoadResult r = ScriptLoader::parse(json, field());

    QVERIFY(!r.ok);
    QCOMPARE(r.redCost, 280);
    QCOMPARE(r.blueCost, 280);
    // 两侧都超限，应各报一条
    int budgetErrors = 0;
    for (const ScriptError &e : r.errors) {
        if (e.message.contains(QString::fromUtf8("超过上限"))) {
            ++budgetErrors;
        }
    }
    QCOMPARE(budgetErrors, 2);
}
