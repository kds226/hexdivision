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
    Airstrike,      // 呼叫空中打击：pointX/Y 为航线起点，point2X/Y 为终点（不占 unitId）
};

struct Command {
    QString id;
    Side side = Side::Red;
    QString unitId;
    CmdType type = CmdType::SetHeading;
    double heading = 0.0;  // 度，0 为 +x 方向
    QString targetId;      // 仅 SetTarget 使用
    double pointX = 0.0;   // MoveTo 目标点 / Airstrike 航线起点
    double pointY = 0.0;
    double point2X = 0.0;  // 仅 Airstrike 使用：航线终点
    double point2Y = 0.0;
};

// 指令回执。accepted 为假时 reason 说明原因；为真时 appliedStep 给出生效步号。
struct CommandReceipt {
    QString id;
    bool accepted = false;
    int appliedStep = -1;
    QString reason;
};
