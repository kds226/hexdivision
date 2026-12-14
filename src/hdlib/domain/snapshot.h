#pragma once

// 状态快照。界面渲染、推演记录与联机广播三方共用，字段一旦变动三处都要改。
// 快照是不可变值语义：跨线程传递时不加锁，各使用方各持一份副本。

#include <QString>
#include <QVector>

#include "domain/geometry.h"
#include "domain/types.h"

// 单个单元在某一步的状态。
struct UnitSnapshot {
    QString id;
    QString type;
    QString model;
    Side side = Side::Red;
    Vec2 pos;
    double speed = 0.0;      // 当前速度，单位：长度单位/步
    double heading = 0.0;    // 当前方向，单位：度，0 为 +x 方向
    int hp = 0;
    int maxHp = 0;
    int ammo = 0;
    int maxAmmo = 0;
    QString targetId;        // 空串表示无目标
    double targetX = 0.0;    // 目标位置；即使目标不在快照里也保留
    double targetY = 0.0;
    bool hasTargetPos = false;
    double moveToX = 0.0;    // AI 当前下达的行进点，观战与回归测试都要用
    double moveToY = 0.0;
    bool hasMoveTo = false;
    UnitState state = UnitState::Waiting;
    DeathCause deathCause = DeathCause::None;
    int spawnStep = 0;
    int shotsFired = 0;      // 累计开火次数，渲染层据此触发开火特效
};

// 一步的完整快照。units 按单元编号升序排列，保证渲染与序列化顺序确定。
struct Snapshot {
    int stepNo = 0;
    qint64 elapsedMs = 0;
    QVector<UnitSnapshot> units;
    int redAlive = 0;
    int blueAlive = 0;
    int redCost = 0;
    int blueCost = 0;
    int redCash = 0;          // 红方现金余额
    int blueCash = 0;         // 蓝方现金余额
    int redIncome = 0;        // 红方每秒收入（采矿车产出）
    int blueIncome = 0;       // 蓝方每秒收入
    int redMines = 0;         // 红方占住的矿场数
    int blueMines = 0;        // 蓝方占住的矿场数
    bool finished = false;
    Result result = Result::None;
    // 超时判胜负用的积分：剩余造价 + 矿场×300 + 现金×0.2。
    int redScore = 0;
    int blueScore = 0;
    // 正在进行的空中打击航线（红方/蓝方共用一条；轰炸机离场后清除）。
    bool hasAirstrike = false;
    double airstrikeFromX = 0.0;
    double airstrikeFromY = 0.0;
    double airstrikeToX = 0.0;
    double airstrikeToY = 0.0;
};
