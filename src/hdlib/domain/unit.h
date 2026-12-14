#pragma once

// 作战单元。承载战场上的动态状态：位置、方向、速度、生命值、弹药、索敌目标与状态机。
// 型号参数由 Troops 提供，本类只持有其指针，不复制参数。

#include <QString>

#include <vector>

#include "domain/geometry.h"
#include "domain/snapshot.h"
#include "domain/types.h"
#include "domain/weapon.h"

// 地形查询接口。单元只依赖这个抽象，不依赖战场具体实现，
// 由战场模块实现它（依赖倒置）。测试中用假实现替代。
class TerrainProbe {
public:
    virtual ~TerrainProbe() = default;

    // 给定点是否被障碍物阻挡。
    virtual bool blocked(const Vec2 &point) const = 0;
};

// 作战单元。构造后由推演层驱动：到上场步号调用 activate()，每步调用 update()。
class Unit {
public:
    Unit(const QString &id, Side side, int spawnStep, const Troops *weapon);
    virtual ~Unit() = default;

    Unit(const Unit &) = delete;
    Unit &operator=(const Unit &) = delete;

    // ---- 标识 ----
    const QString &id() const { return m_id; }
    Side side() const { return m_side; }
    int spawnStep() const { return m_spawnStep; }

    // ---- 型号 ----
    const Troops *weapon() const { return m_weapon; }
    const ModelSpec &spec() const { return m_weapon->spec(); }

    // ---- 位置与运动 ----
    const Vec2 &position() const { return m_pos; }
    void setPosition(const Vec2 &p) { m_pos = p; }
    double heading() const { return m_heading; }
    void setHeading(double degrees);  // 归一化到 [0, 360)

    // 最大转向角速度，单位：度/步。车体按此速度朝目标方向转动。
    void setTurnRate(double degreesPerStep) { m_turnRate = degreesPerStep; }
    double turnRate() const { return m_turnRate; }

    // 点到点行进：设置后每步朝目标点转向并前进，到达即清除。
    void setMoveTo(const Vec2 &point) { m_moveTo = point; m_hasMoveTo = true; }
    void clearMoveTo() { m_hasMoveTo = false; }
    bool hasMoveTo() const { return m_hasMoveTo; }
    const Vec2 &moveToPoint() const { return m_moveTo; }

    // 全局寻路结果：依次经过的路径点（不含起点，最后一点是目标）。
    void setPath(const std::vector<Vec2> &path, const Vec2 &goal);
    bool hasPath() const { return m_hasPath; }
    void clearPath();

    // 初始速度，单位：长度单位/步。默认取型号的 maxSpeed，可由脚本覆盖。
    double baseSpeed() const { return m_baseSpeed; }
    void setBaseSpeed(double speed);

    // 当前速度。随生命值线性折减：满血为初始速度，生命值归零时降为一半。
    double currentSpeed() const;

    // ---- 生命值 ----
    int currentHp() const { return m_hp; }
    int maxHp() const { return m_weapon->spec().maxHp; }
    bool isAlive() const { return m_state != UnitState::Dead; }
    UnitState state() const { return m_state; }
    DeathCause deathCause() const { return m_deathCause; }

    // 扣减生命值，夹取到 0；归零时状态置 Dead、原因置 Destroyed。
    void applyDamage(int damage);

    // ---- 弹药 ----
    int ammo() const { return m_ammo; }
    int maxAmmo() const { return m_weapon->spec().maxAmmo; }
    bool canFire() const { return isAlive() && m_ammo > 0 && m_weapon->isCombatant(); }
    // 消耗一发弹药。无弹药时返回 false。
    bool consumeAmmo();

    // 想定里直接指定初始弹药（负数表示用型号满弹）。
    void setAmmo(int value) {
        m_ammo = value < 0 ? maxAmmo() : qBound(0, value, maxAmmo());
        m_resupplyAtStep = -1;
    }

    // 回基地或被补给车照到：一次补满，并清掉「按周期补给」的计时。
    void refillAmmo() {
        m_ammo = maxAmmo();
        m_resupplyAtStep = -1;
    }

    // ---- 射速与补给 ----
    // 两步之间至少间隔的射击步数：同一时刻开了火，下一发要等够间隔。
    bool canFireAt(int step) const { return isAlive() && m_ammo > 0 && step >= m_nextFireStep; }
    void noteFired(int step, int intervalSteps) {
        m_nextFireStep = step + (intervalSteps > 0 ? intervalSteps : 1);
    }
    // 累计开火次数。渲染层据此判断「这一步真的打了一发」，而不是靠轮询目标猜。
    int shotsFired() const { return m_shotsFired; }
    // 打空后按补给周期补满；周期小于等于 0 表示不补给。
    void tickResupply(int step, int resupplySteps) {
        if (resupplySteps <= 0 || !isAlive() || m_ammo > 0) {
            return;
        }
        if (m_resupplyAtStep < 0) {
            m_resupplyAtStep = step + resupplySteps;
        } else if (step >= m_resupplyAtStep) {
            m_ammo = maxAmmo();
            m_resupplyAtStep = -1;
        }
    }

    // ---- 目标 ----
    const QString &targetId() const { return m_targetId; }
    void setTargetId(const QString &id) { m_targetId = id; }

    // 玩家指定的目标。非空时优先于自动索敌；目标失效后由推演层清除。
    const QString &overrideTarget() const { return m_overrideTarget; }
    void setOverrideTarget(const QString &id) { m_overrideTarget = id; }
    void clearOverrideTarget() { m_overrideTarget.clear(); }

    // 滞空步数。负数表示不限（地面单元）。由推演层每步递减，归零即撤出。
    int enduranceSteps() const { return m_enduranceSteps; }
    void setEnduranceSteps(int steps) { m_enduranceSteps = steps; }
    void consumeEndurance() { if (m_enduranceSteps > 0) { --m_enduranceSteps; } }

    // 待命：为真时本步不位移。改变方向或清除覆盖即解除。
    bool isHolding() const { return m_holding; }
    bool isEngaging() const { return m_engaging; }
    void setHolding(bool holding) { m_holding = holding; }

    // ---- 状态机 ----
    // 到上场步号时由推演层调用，Waiting → Moving。
    void activate();
    // 有目标时为 true，Moving ⇄ Engaging。
    void setEngaging(bool engaging);
    // 直接置为失效，用于越界滞留与按想定撤出。
    void retire(DeathCause cause);

    // ---- 推进 ----
    // 一步推进：算当前速度 → 按方向位移 → 用 probe 判定阻挡并截断。
    // dt 的单位是步，通常为 1。被阻挡时停在原地并置 Stopped。
    void update(double dt, const TerrainProbe &probe);

    // 导出当前状态。
    UnitSnapshot snapshot() const;

private:
    QString m_id;
    Side m_side;
    int m_spawnStep;
    const Troops *m_weapon;
    Vec2 m_pos;
    double m_heading = 0.0;
    double m_baseSpeed = 0.0;
    int m_hp = 0;
    int m_ammo = 0;
    QString m_targetId;
    UnitState m_state = UnitState::Waiting;
    DeathCause m_deathCause = DeathCause::None;
    QString m_overrideTarget;
    bool m_holding = false;
    bool m_engaging = false;
    double m_turnRate = 18.0;
    Vec2 m_moveTo{0.0, 0.0};
    bool m_hasMoveTo = false;
    std::vector<Vec2> m_path;
    std::size_t m_pathIndex = 0;
    bool m_hasPath = false;
    int m_enduranceSteps = -1;
    int m_nextFireStep = 0;
    int m_resupplyAtStep = -1;
    int m_shotsFired = 0;
};
