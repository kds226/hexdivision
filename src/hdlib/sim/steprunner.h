#pragma once

// 推演步进：按固定序列推进一局，每步产出一份不可变快照。
// 一步的顺序固定为：投放 → 推进 → 索敌 → 裁决 → 清理与快照，顺序改变会改变结果。
// 随机数发生器由本类持有并逐局播种，不使用全局实例。

#include <QHash>
#include <QRandomGenerator>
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

private:
    void buildUnits(const LoadResult &script);
    void applyCommands();
    Unit *findUnit(const QString &unitId) const;
    void phaseSpawn();
    void phaseMove();
    void phaseTarget();
    void phaseResolve();
    void phaseCleanup();
    double nextRandomFactor();

    // 简单战术 AI：按兵种分前压/跟随/固定，开局散开，发现目标后接近到射程内。
    struct AiOrder {
        int role = 1;      // 0=固定，1=前压，2=跟随
        Vec2 scout{0.0, 0.0};
        double fx = 1.0;
        double fy = 0.0;
        bool scoutDone = false;
        bool playerControlled = false;
        int nextDecision = 0;
    };
    void setupAi();
    void runAi();
    void issueNavMove(Unit *unit, const Vec2 &goal);
    QHash<QString, AiOrder> m_ai;

    Battlefield m_field;
    Log *m_log = nullptr;
    LoadResult m_script;

    // 型号对象长期持有，单元只保存其指针。
    std::vector<std::unique_ptr<WeaponType>> m_weapons;
    std::vector<std::unique_ptr<Unit>> m_units;

    QVector<Command> m_pending;
    QVector<CommandReceipt> m_receipts;

    ModifierChain m_chain;
    std::unique_ptr<OccludedVisibility> m_visibility;

    int m_stepNo = 0;
    int m_maxSteps = 5000;
    bool m_finished = false;
    Result m_result = Result::None;
    RunState m_state = RunState::Idle;
    quint32 m_seed = 0;
    QRandomGenerator m_rng;
};
