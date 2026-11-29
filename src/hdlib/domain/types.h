#pragma once

// 跨模块共用的枚举。定义集中在此，避免各模块互相包含。

// 阵营。红方在战场左半区。
enum class Side {
    Red,
    Blue,
};

// 单元状态机的状态。
enum class UnitState {
    Waiting,   // 已部署，未到上场步号
    Moving,    // 行进中
    Engaging,  // 有射程内目标，正在交战
    Stopped,   // 遇障碍或到达边界而停住
    Dead,      // 已失效
};

// 失效原因。状态报告据此说明「为什么没了」。
enum class DeathCause {
    None,
    Destroyed,    // 被击毁
    OutOfBounds,  // 越界后滞留
    Retired,      // 按想定撤出
};

// 一局的结局。
enum class Result {
    None,
    RedWin,
    BlueWin,
    Draw,
};

// 推演运行状态。
enum class RunState {
    Idle,
    Running,
    Paused,
    Finished,
};
