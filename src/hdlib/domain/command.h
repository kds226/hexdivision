#pragma once

// 人对自动索敌的覆盖。指令带编号，执行后回一条回执，界面据此告诉用户是否生效。

#include <QString>

#include "domain/types.h"

enum class CmdType {
    SetHeading,     // 改变行进方向
    SetTarget,      // 指定攻击目标，覆盖自动索敌
    Hold,           // 原地待命
    ClearOverride,  // 清除目标覆盖与待命状态
    MoveTo,         // 向指定点行进
};

struct Command {
    QString id;
    Side side = Side::Red;
    QString unitId;
    CmdType type = CmdType::SetHeading;
    double heading = 0.0;  // 度，0 为 +x 方向
    QString targetId;      // 仅 SetTarget 使用
    double pointX = 0.0;   // 仅 MoveTo 使用，战场坐标
    double pointY = 0.0;
};

// 指令回执。accepted 为假时 reason 说明原因；为真时 appliedStep 给出生效步号。
struct CommandReceipt {
    QString id;
    bool accepted = false;
    int appliedStep = -1;
    QString reason;
};
