#pragma once

// 脚本加载：解析 JSON、逐条校验单元、汇总校验造价。任一步失败即整体拒绝，
// 不返回部分结果，调用方据此保证原战场状态不变。

#include <QByteArray>
#include <QString>
#include <QVector>

#include "domain/battlefield.h"
#include "domain/types.h"

// 脚本中的一个单元条目。
struct ScriptUnit {
    Side side = Side::Red;
    QString type;
    QString model;
    double x = 0.0;
    double y = 0.0;
    double speed = 0.0;   // 未指定时取型号的初始速度
    double heading = 0.0;  // 度，0 为 +x 方向
    int spawnStep = 0;
    int ammo = -1;         // 初始弹药，-1 表示按型号满弹
    int endurance = -1;  // 滞空步数，负数表示不限（地面单元）
};

// 一条校验错误。unitIndex 为 -1 表示与具体单元无关的整体错误。
struct ScriptError {
    int unitIndex = -1;
    QString message;
};

struct LoadResult {
    bool ok = false;
    int budget = 0;
    QVector<ScriptUnit> units;
    int redCost = 0;
    int blueCost = 0;
    // 想定里的经济系统开关：true 才结算矿场收入并允许增援采买，缺省为开。
    bool economy = true;
    QVector<ScriptError> errors;
};

class ScriptLoader {
public:
    // 从文件加载。
    static LoadResult load(const QString &path, const Battlefield &field);

    // 从 JSON 文本加载。测试直接用它，不必落盘。
    static LoadResult parse(const QByteArray &json, const Battlefield &field);

    // 已加载结果的双方造价合计。
    static int totalCost(const LoadResult &result);
};
