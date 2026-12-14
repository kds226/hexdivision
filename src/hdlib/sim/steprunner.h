#pragma once

// 推演步进：按固定序列推进一局，每步产出一份不可变快照。
// 一步的顺序固定为：投放 → 推进 → 索敌 → 裁决 → 清理与快照，顺序改变会改变结果。
// 随机数发生器由本类持有并逐局播种，不使用全局实例。

#include <QHash>
#include <QRandomGenerator>
#include <QSet>
#include <QString>
#include <QVector>

#include <memory>
#include <vector>

#include "core/log.h"
#include "domain/battlefield.h"
#include "domain/command.h"
#include "domain/combat.h"
#include "domain/snapshot.h"
#include "domain/targeting.h"
#include "domain/types.h"
#include "domain/unit.h"
#include "domain/weapon.h"
#include "sim/scriptloader.h"

class StepRunner {
public:
    // 由脚本构造。units 为空或战场非法时构造出的对象处于 Finished 状态。
    StepRunner(Battlefield field, const LoadResult &script, Log *log = nullptr);
    ~StepRunner();

    StepRunner(const StepRunner &) = delete;
    StepRunner &operator=(const StepRunner &) = delete;

    // 设定随机种子。同一脚本、同一指令序列、同一种子应得到同一结果。
    void setSeed(quint32 seed);

    // 最大步数，到达后判平局。默认 5000。
    void setMaxSteps(int steps);

    // 开局现金。界面在开战前把双方部署剩余额度作为启动资金。
    void setStartingCash(int red, int blue);
    int cash(Side side) const;

    // 每秒基础产出：每辆停在矿场内的采矿车每秒产出多少金钱。
    static constexpr int kMineIncomePerSecond = 2;
    // 仿真步频：界面每 250ms 推进一步，即每秒 4 步。
    static constexpr double kStepsPerSecond = 4.0;
    // 每步产出 = 采矿车数量 × kMineIncomePerSecond / kStepsPerSecond。
    static constexpr double kIncomePerMinerPerStep =
        kMineIncomePerSecond / kStepsPerSecond;

    // 当前每秒收入（由停在矿场内的采矿车数量决定）。
    int incomePerSecond(Side side) const;

    // 战斗中花钱投送增援。成功返回 true 并附单元编号，失败时 reason 说明原因。
    struct ReinforcementResult {
        bool ok = false;
        QString unitId;
        QString reason;
    };
    ReinforcementResult requestReinforcement(Side side, const QString &type,
                                            const QString &model, const Vec2 &pos);

    // 回到开局状态。步号归零、单元复原、随机数按当前种子重新播种。
    void reset();

    // 提交一条指令。立即校验并返回回执，指令在下一步生效。
    CommandReceipt submit(const Command &command);

    // 取走待读回执。
    QVector<CommandReceipt> takeReceipts();

    // 生成指令编号。界面用。
    static QString makeCommandId();

    // 推进一步。
    void step();

    int stepNo() const { return m_stepNo; }
    bool finished() const { return m_finished; }
    Result result() const { return m_result; }
    RunState state() const { return m_state; }

    // 当前状态的快照。
    Snapshot snapshot() const;

    // 当前状态的文字报告，供命令行核对与报告区展示。
    QString reportText() const;

    // 经济系统开关：关掉后不结算矿场收入、不接受增援、AI 不争矿也不采买。
    // 推演中途也可以切换，下一步生效。
    void setEconomyEnabled(bool enabled) { m_economy = enabled; }
    bool economyEnabled() const { return m_economy; }
    // 联机主机由两名玩家各自指挥，关闭 AI 自动接管。
    void setAiEnabled(bool enabled) {
        m_aiEnabled = enabled;
        m_aiSide[0] = enabled;
        m_aiSide[1] = enabled;
        if (!enabled) holdManualUnits();
    }
    // 单方手操：该方所有单位不再由 AI 自动移动/采买，开局原地驻停；索敌开火仍自动。
    void setAiSideEnabled(Side side, bool enabled) {
        m_aiSide[side == Side::Red ? 0 : 1] = enabled;
        if (!enabled) holdManualUnits();
    }
    void setManualSide(Side side) { setAiSideEnabled(side, false); }
    // 补给车：每次补给后冷却 10 秒（4 步/秒），回基地自动补满 4 次库存。
    static constexpr int kSupplyCooldownSteps = 40;
    static constexpr int kBombCooldownSteps = 8;   // 飞机沿航线每 2 秒投一轮炸弹
    static constexpr int kAirstrikeCost = 250;     // 呼叫一次轰炸机的现金花费
    // 呼叫空中打击：扣 250 现金、从 from 沿直线飞往 to，航线下方敌方地面单位挨炸。
    // free=true 仅调试观察用：不检查/不扣现金。
    bool callAirstrike(Side side, const Vec2 &from, const Vec2 &to, QString *reason = nullptr, bool free = false);
    // 采矿队按路自动往返；阵亡后每路单独冷却，冷却结束补一支，不花经济、不重复生成。
    static constexpr int kMinerRespawnSteps = 40;    // 4 步/秒 → 10 秒
    void setMinerWavesEnabled(bool on);
    bool aiSideEnabled(Side side) const { return m_aiEnabled && m_aiSide[side == Side::Red ? 0 : 1]; }

    // ---- 基地补给 ----
    // 弹药打光的单位开回本方基地圈内即补满；补给车靠到友军附近也会补。
    void setBaseArea(Side side, const Vec2 &center, double radius);
    bool hasBase(Side side) const;
    const BaseArea *baseOf(Side side) const;
    void setSupplyRadius(double radius) { m_supplyRadius = radius; }
    double supplyRadius() const { return m_supplyRadius; }

    // 直接把伤害记到某个单元头上。给想定脚本和回归测试摆初始伤亡用。
    bool damageUnit(const QString &unitId, int amount);

private:
    void buildUnits(const LoadResult &script);
    // 按当前战场与单元取舍现金：每步调用，累加矿场产出的零头。
    void accrueIncome();
    // AI 攒够钱就补兵，让矿场收入变成战力。
    void aiSpendCash();

    // 在一局进行中把一个新单元投放到战场上。
    Unit *spawnUnit(Side side, const QString &type, const QString &model,
                    const Vec2 &pos, double heading, const QString &unitId);
    void applyCommands();
    Unit *findUnit(const QString &unitId) const;
    void phaseSpawn();
    void phaseMove();
    void phaseTarget();
    void phaseResolve();
    void applyPendingStrikes();
    void phaseCleanup();
    double nextRandomFactor();
    // 超时积分：剩余兵力造价 + 矿场×300 + 现金×0.2，用于步数上限到达时判胜负。
    int scoreOf(Side side) const;

    // 已经发射、尚未落地的抛物线弹药：命中步才结算伤害。
    struct PendingStrike {
        QString attackerId;
        QString targetId;
        Side attackerSide = Side::Red;
        ModelSpec attackerSpec;
        Vec2 attackerPos;
        int impactStep = 0;
        double randomFactor = 1.0;
    };
    QVector<PendingStrike> m_pendingStrikes;

    // 简单战术 AI：按兵种分前压/跟随/固定，开局散开，发现目标后接近到射程内。
    struct AiOrder {
        int role = 1;      // 0=固定，1=前压，2=跟随
        int routeMine = -1; // 三路分工：0/1/2 对应东北角矿、西南角矿、中央矿；-1=自适应
        Vec2 laneMid{0.0, 0.0}; // 角落矿路线的中途路点：让采矿队沿着黄色指引线走，不先挤中央
        bool hasLaneMid = false;
        bool laneMidDone = false;
        Vec2 scout{0.0, 0.0};
        double fx = 1.0;
        double fy = 0.0;
        bool scoutDone = false;
        bool playerControlled = false;
        bool retreating = false;   // 残血脱战回基地，补满再归队
        int nextDecision = 0;
    };
    void setupAi();
    void runAi();
    void holdManualUnits();
    void registerMinerSlots();
    void assignMinerLane(Unit *unit, int lane);
    void phaseMinerWaves();
    void phaseBombing();
    void resupplyPass();
    void issueNavMove(Unit *unit, const Vec2 &goal);
    QHash<QString, AiOrder> m_ai;
    QSet<QString> m_spotted[2];   // 上一小步各阵营当前目视到的目标，AI 只追这些

    Battlefield m_field;
    Log *m_log = nullptr;
    LoadResult m_script;

    // 型号对象长期持有，单元只保存其指针。
    std::vector<std::unique_ptr<Troops>> m_weapons;
    std::vector<std::unique_ptr<Unit>> m_units;

    QVector<Command> m_pending;
    QVector<CommandReceipt> m_receipts;

    ModifierChain m_chain;
    std::unique_ptr<OccludedVisibility> m_visibility;

    int m_stepNo = 0;
    bool m_economy = true;
    bool m_aiEnabled = true;
    bool m_aiSide[2] = {true, true};
    bool m_minerWaves = false;
    QHash<QString, int> m_minerLane;          // 采矿队 unitId → 所属路（矿场下标）
    QHash<int, QString> m_laneMiner[2];       // 阵营 → 路 → 当前采矿队 unitId
    QHash<int, int> m_minerRespawnAt[2];      // 阵营 → 路 → 下一波生成步号
    QHash<QString, int> m_supplyCooldownUntil; // 补给车 unitId → 可再次补给的步号
    QHash<QString, int> m_bombCooldownUntil;   // 飞机 unitId → 下一轮投弹步号
    struct Airstrike {
        bool active = false;
        Side side = Side::Red;
        Vec2 from, to;
        QString unitId;
    };
    Airstrike m_airstrike;
    int m_lastBuyStep[2] = {-9999, -9999};   // 上次补兵的步号，防开局一口气刷满
    int m_maxSteps = 5000;
    double m_supplyRadius = 120.0;  // 补给车绿圈半径（领域单位，36 世界单位）
    // 现金按 double 累计，兑换成像素级的整数余额对外暴露。
    double m_cash[2] = {0.0, 0.0};
    int m_startingCash[2] = {0, 0};
    bool m_finished = false;
    Result m_result = Result::None;
    RunState m_state = RunState::Idle;
    quint32 m_seed = 0;
    QRandomGenerator m_rng;
};
