#include "sim/steprunner.h"
#include <QSet>

#include "nav/navgrid.h"

#include <QDateTime>
#include <QUuid>
#include <QRandomGenerator>

#include <algorithm>

#include "domain/geometry.h"
#include "sim/crowdprobe.h"

namespace {
// 与场景雾层一致的目视半径：固定火箭炮为 0，雷达已压小，其他按原版模型。
double observerSight(const ModelSpec &spec)
{
    return spec.sight;
}

// 抛物线弹药（自行炮/导弹/固定火箭炮/反坦克与防空导弹）落地才结算伤害。
bool delayedImpact(const ModelSpec &spec)
{
    return spec.kind == AttackKind::Indirect
           || spec.type == QLatin1String("atgm")
           || spec.type == QLatin1String("antiair");
}

// 与渲染层的飞行时间大致对齐：世界距离 = 领域距离 × 0.3；步频 4 步/秒。
int impactDelaySteps(const ModelSpec &spec, double distance)
{
    double speed = 300.0, minFlight = 0.55, maxFlight = 1.2;
    if (spec.type == QLatin1String("artillery")) {
        if (spec.model == QLatin1String("rocket")) {
            speed = 150.0; minFlight = 2.6; maxFlight = 5.0;
        } else {
            speed = 260.0; minFlight = 1.1; maxFlight = 2.1;
        }
    } else if (spec.type == QLatin1String("missile")) {
        speed = 300.0; minFlight = 1.3; maxFlight = 2.4;
    } else if (spec.type == QLatin1String("atgm") || spec.type == QLatin1String("antiair")) {
        speed = 300.0; minFlight = 0.55; maxFlight = 1.2;
    }
    const double worldDist = distance * 0.3;
    const double flight = qBound(minFlight, worldDist / speed, maxFlight);
    return qMax(1, int(std::ceil(flight * 4.0)));
}
}

StepRunner::StepRunner(Battlefield field, const LoadResult &script, Log *log)
    : m_field(std::move(field)),
      m_log(log),
      m_chain(ModifierChain::standard()),
      m_rng(QRandomGenerator::global()->generate()) {
    // 视野带遮挡：目标与观察者之间被障碍物挡住即不可见
    m_visibility.reset(new OccludedVisibility(m_field));
    if (!script.ok || script.units.isEmpty()) {
        m_finished = true;
        m_state = RunState::Finished;
        m_result = Result::None;
        if (m_log != nullptr) {
            m_log->error(QStringLiteral("step"),
                         QString::fromUtf8("脚本未通过校验，推演无法开始"));
        }
        return;
    }
    m_script = script;
    buildUnits(script);
    setupAi();
    holdManualUnits();
}

StepRunner::~StepRunner() = default;

void StepRunner::setSeed(quint32 seed) {
    m_seed = seed;
    m_rng.seed(seed);
}

void StepRunner::setMaxSteps(int steps) {
    m_maxSteps = steps > 0 ? steps : 1;
}

void StepRunner::setStartingCash(int red, int blue) {
    m_startingCash[0] = std::max(0, red);
    m_startingCash[1] = std::max(0, blue);
    m_cash[0] = m_startingCash[0];
    m_cash[1] = m_startingCash[1];
}

int StepRunner::cash(Side side) const {
    // 累计的是 double，对外只给整数余额（向下取整，宁少给了也不多给）
    return static_cast<int>(m_cash[side == Side::Red ? 0 : 1]);
}

int StepRunner::incomePerSecond(Side side) const {
    if (!m_economy) {
        return 0;
    }
    // 一个矿场里不能同时有两方采矿——两边都在场就是「争夺中」，谁都产不出钱。
    // 于是每个矿场要么归在场的一方，要么停产，收入天然是零和的。
    int income = 0;
    for (const MineField &mine : m_field.mineFields()) {
        int redMiners = 0;
        int blueMiners = 0;
        for (const std::unique_ptr<Unit> &u : m_units) {
            if (!u->isAlive()) {
                continue;
            }
            // 只有采矿车在矿场内才产钱，别的兵种停在矿场里没有产出
            if (u->spec().type != QLatin1String("miner")) {
                continue;
            }
            if (!geometry::withinRange(mine.center, u->position(), mine.radius)) {
                continue;
            }
            if (u->side() == Side::Red) {
                ++redMiners;
            } else {
                ++blueMiners;
            }
        }
        if (redMiners > 0 && blueMiners > 0) {
            continue;  // 双方同场，争夺中，停产
        }
        income += (side == Side::Red ? redMiners : blueMiners) * kMineIncomePerSecond;
    }
    return income;
}

void StepRunner::accrueIncome() {
    if (!m_economy) {
        return;
    }
    for (int i = 0; i < 2; ++i) {
        const Side side = i == 0 ? Side::Red : Side::Blue;
        m_cash[i] += incomePerSecond(side) / kStepsPerSecond;
    }
}

Unit *StepRunner::spawnUnit(Side side, const QString &type, const QString &model,
                            const Vec2 &pos, double heading, const QString &unitId) {
    const WeaponRegistry &registry = WeaponRegistry::instance();
    const Troops *weapon = nullptr;
    for (const std::unique_ptr<Troops> &w : m_weapons) {
        if (w->spec().type == type && w->spec().model == model) {
            weapon = w.get();
            break;
        }
    }
    if (weapon == nullptr) {
        std::unique_ptr<Troops> created = registry.create(type, model);
        if (!created) {
            return nullptr;
        }
        weapon = created.get();
        m_weapons.push_back(std::move(created));
    }

    auto unit = std::unique_ptr<Unit>(new Unit(unitId, side, m_stepNo, weapon));
    unit->setPosition(pos);
    unit->setHeading(heading);
    unit->setBaseSpeed(weapon->spec().maxSpeed);
    unit->activate();
    Unit *raw = unit.get();
    m_units.push_back(std::move(unit));

    // 新到场的单元立刻有指令，否则 runAi 会把它当前压兵推向前线
    const QString &t = weapon->spec().type;
    AiOrder order;
    if (t == QLatin1String("miner")
        || (t == QLatin1String("artillery") && weapon->spec().model == QLatin1String("rocket"))) {
        order.role = 0;
    } else if (t == QLatin1String("radar") || t == QLatin1String("infantry")
               || t == QLatin1String("engineer") || t == QLatin1String("atgm")
               || t == QLatin1String("antiair")) {
        order.role = 2;
    }
    order.scout = pos;
    order.scoutDone = true;
    m_ai.insert(unitId, order);
    if (order.role == 0 || !aiSideEnabled(raw->side())) {
        raw->setHolding(true);
    }
    return raw;
}

StepRunner::ReinforcementResult StepRunner::requestReinforcement(Side side,
                                                                const QString &type,
                                                                const QString &model,
                                                                const Vec2 &pos) {
    ReinforcementResult result;
    if (!m_economy) {
        result.reason = QString::fromUtf8("经济系统已关闭，无法投送增援");
        return result;
    }
    if (m_finished) {
        result.reason = QString::fromUtf8("推演已结束，无法投送增援");
        return result;
    }
    const ModelSpec *spec = WeaponRegistry::instance().find(type, model);
    if (spec == nullptr) {
        result.reason = QString::fromUtf8("型号不存在：%1/%2").arg(type, model);
        return result;
    }
    if (spec->type == QLatin1String("miner")) {
        result.reason = QString::fromUtf8("采矿队由系统固定配发，不能增援");
        return result;
    }
    if (cash(side) < spec->cost) {
        result.reason = QString::fromUtf8("金钱不足（需要 %1，现有 %2）")
                            .arg(spec->cost)
                            .arg(cash(side));
        return result;
    }
    if (!m_field.contains(pos)) {
        result.reason = QString::fromUtf8("投放点在地图外");
        return result;
    }
    if (!m_field.isInOwnHalf(side, pos)) {
        result.reason = QString::fromUtf8("只能投放到本方半场");
        return result;
    }
    if (spec->type == QLatin1String("artillery") && spec->model == QLatin1String("rocket")
        && !m_field.inOwnBase(side, pos)) {
        result.reason = QString::fromUtf8("固定火箭炮只能部署在基地");
        return result;
    }
    if (m_field.blocked(pos)) {
        result.reason = QString::fromUtf8("投放点有障碍物");
        return result;
    }

    // 朝向：朝敌方一侧，红方 +x、蓝方 -x。
    const double heading = side == Side::Red ? 0.0 : 180.0;
    const QString unitId = QStringLiteral("%1-%2")
                               .arg(side == Side::Red ? QStringLiteral("R")
                                                      : QStringLiteral("B"))
                               .arg(m_units.size());
    if (spawnUnit(side, type, model, pos, heading, unitId) == nullptr) {
        result.reason = QString::fromUtf8("型号无法建造");
        return result;
    }

    m_cash[side == Side::Red ? 0 : 1] -= spec->cost;
    result.ok = true;
    result.unitId = unitId;
    return result;
}

void StepRunner::buildUnits(const LoadResult &script) {
    m_weapons.clear();
    m_units.clear();

    const WeaponRegistry &registry = WeaponRegistry::instance();

    for (const ScriptUnit &s : script.units) {
        // 同一型号只造一个对象，多个单元共用
        const Troops *weapon = nullptr;
        for (const std::unique_ptr<Troops> &w : m_weapons) {
            if (w->spec().type == s.type && w->spec().model == s.model) {
                weapon = w.get();
                break;
            }
        }
        if (weapon == nullptr) {
            std::unique_ptr<Troops> created = registry.create(s.type, s.model);
            if (created == nullptr) {
                // 型号写错/未注册：跳过这个单位，别把空指针塞进容器（下一个单位会崩）
                if (m_log != nullptr) {
                    m_log->warn(QStringLiteral("build"),
                                QString::fromUtf8("跳过未知型号 %1/%2").arg(s.type, s.model));
                }
                continue;
            }
            weapon = created.get();
            m_weapons.push_back(std::move(created));
        }

        auto unit = std::unique_ptr<Unit>(new Unit(QStringLiteral("%1-%2")
                                                       .arg(s.side == Side::Red ? QStringLiteral("R")
                                                                                : QStringLiteral("B"))
                                                       .arg(m_units.size()),
                                                   s.side, s.spawnStep, weapon));
        unit->setPosition(Vec2{s.x, s.y});
        unit->setHeading(s.heading);
        unit->setBaseSpeed(s.speed);
        unit->setEnduranceSteps(s.endurance);
        if (s.ammo >= 0) {
            unit->setAmmo(s.ammo);
        }
        // spawnStep 为 0 表示开局即在场（需求文档附录 B），构造时就置为行进态
        if (s.spawnStep <= 0) {
            unit->activate();
        }
        m_units.push_back(std::move(unit));
    }
}

// 手操方开局/重置时原地驻停：没有路径与移动指令就不按车头方向自动溜车。
void StepRunner::holdManualUnits()
{
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive() || u->state() == UnitState::Waiting) continue;
        // 采矿队始终自动去矿场，不纳入“手操静止”；其余单位开局驻停。
        if (u->spec().type == QLatin1String("miner")) continue;
        if (!aiSideEnabled(u->side()) && !u->hasPath() && !u->hasMoveTo()) {
            u->setHolding(true);
        }
    }
}

void StepRunner::setMinerWavesEnabled(bool on)
{
    m_minerWaves = on;
    m_minerLane.clear();
    for (int i = 0; i < 2; ++i) { m_laneMiner[i].clear(); m_minerRespawnAt[i].clear(); }
    if (on) registerMinerSlots();
}

// 开局登记：每方三支采矿队按 setupAi 分到的路各占一个槽位；每路最多一支。
void StepRunner::registerMinerSlots()
{
    if (!m_minerWaves) return;
    m_minerLane.clear();
    for (int i = 0; i < 2; ++i) { m_laneMiner[i].clear(); m_minerRespawnAt[i].clear(); }
    const int laneCount = m_field.mineFields().size();
    if (laneCount <= 0) return;
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive() || u->spec().type != QLatin1String("miner")) continue;
        const int si = u->side() == Side::Red ? 0 : 1;
        int lane = m_ai.value(u->id()).routeMine;
        if (lane < 0 || lane >= laneCount || m_laneMiner[si].contains(lane)) {
            lane = -1;
            for (int k = 0; k < laneCount; ++k) {
                if (!m_laneMiner[si].contains(k)) { lane = k; break; }
            }
        }
        if (lane < 0) continue;   // 路已满：绝不重复生成
        m_minerLane.insert(u->id(), lane);
        m_laneMiner[si].insert(lane, u->id());
    }
}

// 给新生成的采矿队绑定路线（含角落路的黄色车道中途点），随后由 runAi 自动开往矿场。
void StepRunner::assignMinerLane(Unit *unit, int lane)
{
    if (unit == nullptr) return;
    const QVector<MineField> &mines = m_field.mineFields();
    if (lane < 0 || lane >= mines.size()) return;
    const int si = unit->side() == Side::Red ? 0 : 1;
    AiOrder order = m_ai.value(unit->id());
    order.role = 0;
    order.routeMine = lane;
    order.scout = unit->position();
    order.scoutDone = true;
    order.laneMidDone = false;
    order.hasLaneMid = false;
    order.nextDecision = m_stepNo + 20;
    order.retreating = false;
    order.playerControlled = false;

    int neMine = -1, swMine = -1;
    double neD = 1e18, swD = 1e18;
    for (int i = 0; i < mines.size(); ++i) {
        const double dNe = geometry::distanceSquared(mines[i].center,
            Vec2{m_field.width() * 0.9, m_field.height() * 0.1});
        const double dSw = geometry::distanceSquared(mines[i].center,
            Vec2{m_field.width() * 0.1, m_field.height() * 0.9});
        if (dNe < neD) { neD = dNe; neMine = i; }
        if (dSw < swD) { swD = dSw; swMine = i; }
    }
    if (lane == neMine || lane == swMine) {
        const BaseArea *base = baseOf(unit->side());
        const Vec2 baseC = base != nullptr ? base->center
            : Vec2{unit->side() == Side::Red ? 300.0 : m_field.width() - 300.0,
                   unit->side() == Side::Red ? 300.0 : m_field.height() - 300.0};
        const Vec2 endC = mines[lane].center;
        const double ddx = endC.x - baseC.x;
        const double ddy = endC.y - baseC.y;
        const double dl = std::sqrt(ddx * ddx + ddy * ddy);
        if (dl > 1.0) {
            const double bend = (lane == neMine) ? 0.085 : -0.085;
            const double ctrlX = (baseC.x + endC.x) * 0.5 + (-ddy / dl) * dl * bend;
            const double ctrlY = (baseC.y + endC.y) * 0.5 + (ddx / dl) * dl * bend;
            order.laneMid = Vec2{0.25 * baseC.x + 0.5 * ctrlX + 0.25 * endC.x,
                                 0.25 * baseC.y + 0.5 * ctrlY + 0.25 * endC.y};
            order.hasLaneMid = true;
        }
    }
    m_ai.insert(unit->id(), order);
    m_minerLane.insert(unit->id(), lane);
    m_laneMiner[si].insert(lane, unit->id());
    m_minerRespawnAt[si].remove(lane);
}

// 每一路单独计时：该路采矿队阵亡后开始冷却，冷却结束且该路仍无存活采矿队才补一支。
void StepRunner::phaseMinerWaves()
{
    if (!m_minerWaves || m_finished) return;
    const QVector<MineField> &mines = m_field.mineFields();
    static const double offs[3][2] = {{-90.0, 24.0}, {44.0, -96.0}, {112.0, 96.0}};
    for (Side side : {Side::Red, Side::Blue}) {
        const int si = side == Side::Red ? 0 : 1;
        for (int lane = 0; lane < mines.size(); ++lane) {
            Unit *cur = findUnit(m_laneMiner[si].value(lane));
            if (cur != nullptr && cur->isAlive()) {
                m_minerRespawnAt[si].remove(lane);
                continue;
            }
            if (!m_minerRespawnAt[si].contains(lane)) {
                m_minerRespawnAt[si].insert(lane, m_stepNo + kMinerRespawnSteps);
                if (m_log != nullptr) {
                    m_log->debug(QStringLiteral("economy"),
                                 QString::fromUtf8("第 %1 步：%2 第 %3 路采矿队阵亡，%4 秒后补员")
                                     .arg(m_stepNo).arg(side == Side::Red ? QStringLiteral("红") : QStringLiteral("蓝"))
                                     .arg(lane + 1).arg(kMinerRespawnSteps / 4));
                }
                continue;
            }
            if (m_stepNo < m_minerRespawnAt[si].value(lane)) continue;
            const BaseArea *base = baseOf(side);
            const Vec2 bc = base != nullptr ? base->center
                : Vec2{side == Side::Red ? 300.0 : m_field.width() - 300.0,
                       side == Side::Red ? 300.0 : m_field.height() - 300.0};
            const Vec2 pos{qBound(70.0, bc.x + offs[lane % 3][0], m_field.width() - 70.0),
                           qBound(70.0, bc.y + offs[lane % 3][1], m_field.height() - 70.0)};
            const QString id = QStringLiteral("%1-%2").arg(side == Side::Red ? QStringLiteral("R") : QStringLiteral("B"))
                                   .arg(m_units.size());
            Unit *nu = spawnUnit(side, QStringLiteral("miner"), QStringLiteral("standard"),
                                 pos, side == Side::Red ? 0.0 : 180.0, id);
            if (nu != nullptr) {
                assignMinerLane(nu, lane);
                if (m_log != nullptr) {
                    m_log->debug(QStringLiteral("economy"),
                                 QString::fromUtf8("第 %1 步：%2 第 %3 路下一波采矿队 %4 已在基地生成")
                                     .arg(m_stepNo).arg(side == Side::Red ? QStringLiteral("红") : QStringLiteral("蓝"))
                                     .arg(lane + 1).arg(nu->id()));
                }
            }
        }
    }
}

void StepRunner::reset() {
    m_stepNo = 0;
    m_finished = false;
    m_result = Result::None;
    m_state = RunState::Idle;
    m_rng.seed(m_seed);
    m_pending.clear();
    m_pendingStrikes.clear();
    m_receipts.clear();
    m_supplyCooldownUntil.clear();
    m_bombCooldownUntil.clear();
    m_airstrike = Airstrike();
    m_cash[0] = m_startingCash[0];
    m_cash[1] = m_startingCash[1];
    buildUnits(m_script);
    holdManualUnits();
    m_minerLane.clear();
    for (int i = 0; i < 2; ++i) { m_laneMiner[i].clear(); m_minerRespawnAt[i].clear(); }
    if (m_minerWaves) registerMinerSlots();
}

CommandReceipt StepRunner::submit(const Command &command) {
    CommandReceipt receipt;
    receipt.id = command.id;
    receipt.appliedStep = m_stepNo + 1;

    // 空中打击不占场上单位：不给 unitId 也能提交，实际校验（现金/航线/是否已有打击）在 applyCommands 里做。
    if (command.type == CmdType::Airstrike) {
        m_pending.append(command);
        receipt.accepted = true;
        return receipt;
    }

    Unit *unit = findUnit(command.unitId);
    if (unit == nullptr) {
        receipt.reason = QString::fromUtf8("单元不存在");
        return receipt;
    }
    if (unit->side() != command.side) {
        receipt.reason = QString::fromUtf8("不能指挥敌方单元");
        return receipt;
    }
    if (!unit->isAlive()) {
        receipt.reason = QString::fromUtf8("单元已失效");
        return receipt;
    }
    if (command.type == CmdType::SetTarget) {
        Unit *target = findUnit(command.targetId);
        if (target == nullptr) {
            receipt.reason = QString::fromUtf8("目标不存在");
            return receipt;
        }
        if (unit->spec().type == QLatin1String("supply")) {
            // 补给车指定的是我方补给对象，不是敌方攻击目标
            if (target->side() != command.side) {
                receipt.reason = QString::fromUtf8("补给车只能指定我方单位");
                return receipt;
            }
        } else if (target->side() == command.side) {
            receipt.reason = QString::fromUtf8("目标不是敌方单元");
            return receipt;
        }
        if (!target->isAlive()) {
            receipt.reason = QString::fromUtf8("目标已失效");
            return receipt;
        }
    }

    if (m_ai.contains(unit->id())) {
        m_ai[unit->id()].playerControlled = true;
    }

    m_pending.append(command);
    receipt.accepted = true;
    return receipt;
}

QVector<CommandReceipt> StepRunner::takeReceipts() {
    QVector<CommandReceipt> out = m_receipts;
    m_receipts.clear();
    return out;
}

// 指令编号用 UUID 前 8 位。避免模块内维护全局计数器（那会构成公共耦合），
// 同时保证多进程下编号不重复。
QString StepRunner::makeCommandId() {
    const QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return QStringLiteral("cmd-") + uuid.left(8);
}

Unit *StepRunner::findUnit(const QString &unitId) const {
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (u->id() == unitId) {
            return u.get();
        }
    }
    return nullptr;
}

// 每步开头应用待执行指令。放在投放与推进之前，本步即可生效。
void StepRunner::applyCommands() {
    for (const Command &cmd : m_pending) {
        CommandReceipt receipt;
        receipt.id = cmd.id;
        receipt.appliedStep = m_stepNo;

        if (cmd.type == CmdType::Airstrike) {
            QString reason;
            const bool ok = callAirstrike(cmd.side, Vec2{cmd.pointX, cmd.pointY},
                                          Vec2{cmd.point2X, cmd.point2Y}, &reason);
            receipt.accepted = ok;
            if (!ok) receipt.reason = reason;
            m_receipts.append(receipt);
            continue;
        }

        Unit *unit = findUnit(cmd.unitId);
        if (unit == nullptr || !unit->isAlive()) {
            receipt.reason = QString::fromUtf8("单元已不存在");
            m_receipts.append(receipt);
            continue;
        }

        switch (cmd.type) {
        case CmdType::SetHeading:
            unit->setHeading(cmd.heading);
            unit->setHolding(false);
            break;
        case CmdType::SetTarget:
            unit->setOverrideTarget(cmd.targetId);
            unit->setHolding(false);
            break;
        case CmdType::Hold:
            unit->setHolding(true);
            break;
        case CmdType::ClearOverride:
            unit->clearOverrideTarget();
            unit->setHolding(false);
            break;
        case CmdType::Airstrike:
            break;   // 已在进入 switch 前处理
        case CmdType::MoveTo: {
            const Vec2 goal{cmd.pointX, cmd.pointY};
            if (unit->spec().type == QLatin1String("aircraft")) {
                unit->setMoveTo(goal);   // 空军/无人机走直线，不做地面 A* 绕障
            } else {
                NavGrid grid(m_field, 40.0, 10.0);
                std::vector<Vec2> path;
                if (grid.findPath(unit->position(), goal, path) && !path.empty()) {
                    unit->setPath(path, goal);
                } else {
                    unit->setMoveTo(goal);
                }
            }
            unit->setHolding(false);
            break;
        }
        }

        receipt.accepted = true;
        m_receipts.append(receipt);
    }
    m_pending.clear();
}

void StepRunner::setupAi()
{
    m_ai.clear();

    Vec2 own[2] = {{0.0, 0.0}, {0.0, 0.0}};
    int ownN[2] = {0, 0};
    for (const auto &u : m_units) {
        if (!u->isAlive()) continue;
        const int side = u->side() == Side::Red ? 0 : 1;
        own[side].x += u->position().x;
        own[side].y += u->position().y;
        ++ownN[side];
    }
    for (int i = 0; i < 2; ++i) {
        if (ownN[i] > 0) { own[i].x /= ownN[i]; own[i].y /= ownN[i]; }
    }

    // 三处矿场：东北角、西南角、中央。开局按「东北 / 西南 / 中央」三路分兵。
    const QVector<MineField> &mines = m_field.mineFields();
    int neMine = -1, swMine = -1, centerMine = -1;
    double neD = 1e18, swD = 1e18, centerD = 1e18;
    for (int i = 0; i < mines.size(); ++i) {
        const Vec2 c = mines[i].center;
        const double dNe = geometry::distanceSquared(c, Vec2{m_field.width() * 0.9, m_field.height() * 0.1});
        const double dSw = geometry::distanceSquared(c, Vec2{m_field.width() * 0.1, m_field.height() * 0.9});
        const double dC = geometry::distanceSquared(c, Vec2{m_field.width() * 0.5, m_field.height() * 0.5});
        if (dNe < neD) { neD = dNe; neMine = i; }
        if (dSw < swD) { swD = dSw; swMine = i; }
        if (dC < centerD) { centerD = dC; centerMine = i; }
    }
    if (centerMine < 0) centerMine = 0;
    if (neMine < 0) neMine = centerMine;
    if (swMine < 0) swMine = centerMine;

    QHash<QString, int> routeOf;
    // 计数器必须按阵营分开，否则红蓝会拿到不同的分路，变成一边三路一边被错位。
    int minerIdx[2] = {0, 0}, tankIdx[2] = {0, 0}, armorIdx[2] = {0, 0};
    int infIdx[2] = {0, 0}, otherIdx[2] = {0, 0};
    for (const auto &u : m_units) {
        if (!u->isAlive()) continue;
        const int side = u->side() == Side::Red ? 0 : 1;
        const QString &t = u->spec().type;
        int route = centerMine;
        if (t == QLatin1String("miner")) {
            const int seq[3] = {neMine, swMine, centerMine};
            route = seq[minerIdx[side]++ % 3];
        } else if (t == QLatin1String("tank")) {
            // 常规阵容只有一辆坦克：留在中央主力；额外坦克再去角落。
            const int seq[3] = {centerMine, swMine, neMine};
            route = seq[tankIdx[side]++ % 3];
        } else if (t == QLatin1String("armor")) {
            const int seq[3] = {neMine, swMine, centerMine};
            route = seq[armorIdx[side]++ % 3];
        } else if (t == QLatin1String("infantry")) {
            const int seq[3] = {neMine, swMine, centerMine};
            route = seq[infIdx[side]++ % 3];
        } else if (t == QLatin1String("atgm") || t == QLatin1String("antiair")
                   || t == QLatin1String("engineer")) {
            const int seq[3] = {neMine, swMine, centerMine};
            route = seq[otherIdx[side]++ % 3];
        }
        if (route < 0) route = centerMine;
        // 蓝方走红方的 180° 镜像路线：红 NE ↔ 蓝 SW、红 SW ↔ 蓝 NE、中央不变。
        if (side == 1) {
            if (route == neMine) route = swMine;
            else if (route == swMine) route = neMine;
        }
        routeOf.insert(u->id(), route);
    }

    QHash<int, int> seen;
    for (const auto &u : m_units) {
        if (!u->isAlive()) continue;
        const int side = u->side() == Side::Red ? 0 : 1;
        const double dx = own[1 - side].x - own[side].x;
        const double dy = own[1 - side].y - own[side].y;
        const double len = std::sqrt(dx * dx + dy * dy);
        const double fx = len > 1e-6 ? dx / len : 1.0;
        const double fy = len > 1e-6 ? dy / len : 0.0;
        const double rx = -fy;
        const double ry = fx;

        AiOrder order;
        order.routeMine = routeOf.value(u->id(), centerMine);
        const QString &type = u->spec().type;
        const bool sensor = type == QLatin1String("radar")
                            || (type == QLatin1String("aircraft")
                                && u->spec().model == QLatin1String("uav"));
        if (type == QLatin1String("miner")
            || (type == QLatin1String("artillery") && u->spec().model == QLatin1String("rocket"))) {
            order.role = 0;   // 只有采矿队与固定火箭炮原地；自行炮要前出到中央路
        } else if (sensor || type == QLatin1String("infantry") || type == QLatin1String("engineer")
                   || type == QLatin1String("atgm") || type == QLatin1String("antiair")) {
            order.role = 2;
        }
        const int idx = seen[side]++;
        const double lateral = (double(idx) - 1.5) * 70.0;

        if (order.routeMine >= 0 && order.routeMine < mines.size()) {
            const MineField &mf = mines[order.routeMine];
            order.scout = mf.center;
            if (sensor) {
                order.scout.x = mf.center.x + fx * 120.0 + rx * lateral * 0.4;
                order.scout.y = mf.center.y + fy * 120.0 + ry * lateral * 0.4;
            } else if (order.role != 0) {
                order.scout.x = mf.center.x + rx * lateral * 0.8;
                order.scout.y = mf.center.y + ry * lateral * 0.8;
            }
        } else {
            const double depth = order.role == 1 ? len * 0.30 : (order.role == 2 ? len * 0.12 : 0.0);
            order.scout.x = u->position().x + rx * lateral + fx * depth;
            order.scout.y = u->position().y + ry * lateral + fy * depth;
        }
        order.scout.x = qBound(60.0, order.scout.x, m_field.width() - 60.0);
        order.scout.y = qBound(60.0, order.scout.y, m_field.height() - 60.0);
        order.scoutDone = (order.role == 0);
        order.fx = fx;
        order.fy = fy;

        // 采矿队去角落矿时先走到黄色车道中途点，再折向矿场；避免寻路把红方矿工先带进中央。
        if (type == QLatin1String("miner")
            && (order.routeMine == neMine || order.routeMine == swMine)
            && order.routeMine >= 0 && order.routeMine < mines.size()) {
            const BaseArea *base = baseOf(u->side());
            const Vec2 baseC = base != nullptr ? base->center
                                               : Vec2{u->side() == Side::Red ? 300.0 : m_field.width() - 300.0,
                                                      u->side() == Side::Red ? 300.0 : m_field.height() - 300.0};
            const Vec2 endC = mines[order.routeMine].center;
            const double ddx = endC.x - baseC.x;
            const double ddy = endC.y - baseC.y;
            const double dl = std::sqrt(ddx * ddx + ddy * ddy);
            if (dl > 1.0) {
                const double bend = (order.routeMine == neMine) ? 0.085 : -0.085;
                const double ctrlX = (baseC.x + endC.x) * 0.5 + (-ddy / dl) * dl * bend;
                const double ctrlY = (baseC.y + endC.y) * 0.5 + (ddx / dl) * dl * bend;
                order.laneMid = Vec2{0.25 * baseC.x + 0.5 * ctrlX + 0.25 * endC.x,
                                     0.25 * baseC.y + 0.5 * ctrlY + 0.25 * endC.y};
                order.hasLaneMid = true;
            }
        }

        m_ai.insert(u->id(), order);
        if (order.role == 0) {
            u->setHolding(true);
        }
    }
}

// 直接把伤害记到某个单元头上：给想定脚本与回归测试摆初始伤亡，不走战斗判定。
bool StepRunner::damageUnit(const QString &unitId, int amount)
{
    Unit *unit = findUnit(unitId);
    if (unit == nullptr || !unit->isAlive() || amount <= 0) {
        return false;
    }
    unit->applyDamage(amount);
    return true;
}

void StepRunner::setBaseArea(Side side, const Vec2 &center, double radius)
{
    m_field.setBaseArea(side, center, radius);
}

bool StepRunner::hasBase(Side side) const
{
    return baseOf(side) != nullptr;
}

const BaseArea *StepRunner::baseOf(Side side) const
{
    const QVector<BaseArea> &bases = m_field.baseAreas();
    for (const BaseArea &base : bases) {
        if (base.owner == side) {
            return &base;
        }
    }
    return nullptr;
}

void StepRunner::resupplyPass()
{
    // 基地补给：任何战斗单位在本方基地圈内自动补满；固定火箭炮例外（4 发打完不补）。
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive()) continue;
        if (u->spec().type == QLatin1String("supply")) {
            // 补给车回基地自动补满 4 次补给库存
            if (m_field.inOwnBase(u->side(), u->position())) u->refillAmmo();
            continue;
        }
        if (u->weapon() == nullptr || !u->weapon()->isCombatant()) continue;
        if (u->spec().maxAmmo <= 0 || u->ammo() >= u->maxAmmo()) continue;
        if (u->spec().type == QLatin1String("artillery")
            && u->spec().model == QLatin1String("rocket")) {
            continue;
        }
        if (m_field.inOwnBase(u->side(), u->position())) {
            u->refillAmmo();
        }
    }

    // 补给车：只给被指定的友军补给；目标进入绿圈且冷却结束才补满，消耗 1 次库存。
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive() || u->spec().type != QLatin1String("supply")) continue;
        Unit *truck = u.get();
        if (truck->ammo() <= 0) continue;
        const QString targetId = truck->overrideTarget();
        if (targetId.isEmpty()) continue;
        Unit *tgt = findUnit(targetId);
        if (tgt == nullptr || !tgt->isAlive() || tgt->side() != truck->side() || tgt == truck) continue;
        // 固定火箭炮不吃补给；不需要补给的也不触发冷却
        if (tgt->spec().type == QLatin1String("artillery")
            && tgt->spec().model == QLatin1String("rocket")) continue;
        if (tgt->weapon() == nullptr || !tgt->weapon()->isCombatant()) continue;
        if (tgt->spec().maxAmmo <= 0 || tgt->ammo() >= tgt->maxAmmo()) continue;
        if (!geometry::withinRange(truck->position(), tgt->position(), m_supplyRadius)) continue;
        if (m_stepNo < m_supplyCooldownUntil.value(truck->id(), -1000000)) continue;

        tgt->refillAmmo();
        truck->consumeAmmo();
        truck->clearOverrideTarget();
        m_supplyCooldownUntil.insert(truck->id(), m_stepNo + kSupplyCooldownSteps);
        if (m_log != nullptr) {
            m_log->debug(QStringLiteral("supply"),
                         QString::fromUtf8("第 %1 步：补给车 %2 为 %3 补满弹药，库存 %4，冷却 %5 秒")
                             .arg(m_stepNo).arg(truck->id(), tgt->id())
                             .arg(truck->ammo()).arg(kSupplyCooldownSteps / 4));
        }
    }
}

void StepRunner::issueNavMove(Unit *unit, const Vec2 &goal)
{
    if (unit->spec().type == QLatin1String("aircraft")) {
        unit->setMoveTo(goal);
        unit->setHolding(false);
        return;
    }
    NavGrid grid(m_field, 40.0, 10.0);
    std::vector<Vec2> path;
    if (grid.findPath(unit->position(), goal, path) && !path.empty()) {
        unit->setPath(path, goal);
        unit->setHolding(false);
        return;
    }
    unit->setMoveTo(goal);
    unit->setHolding(false);
}

void StepRunner::runAi()
{
    // 不能因 AI 关闭就整段跳过：采矿队在任何模式下都由 AI 自动往返矿场。
    const bool anyAi = m_aiEnabled && (m_aiSide[0] || m_aiSide[1]);
    // 矿场态势：每处矿场里双方各有多少辆车、多少个战斗单位。
    // 收入规则是「同场即停产」，所以「占了几处」= 有本方采矿车且没有对方采矿车的矿场数。
    struct MineInfo {
        int redMiners = 0;
        int blueMiners = 0;
        int redCombat = 0;
        int blueCombat = 0;
    };
    const QVector<MineField> &mines = m_field.mineFields();
    QVector<MineInfo> mineInfo(mines.size());
    for (const auto &u : m_units) {
        if (!u->isAlive() || u->state() == UnitState::Waiting) {
            continue;
        }
        const bool miner = u->spec().type == QLatin1String("miner");
        for (int i = 0; i < mines.size(); ++i) {
            if (!geometry::withinRange(mines[i].center, u->position(), mines[i].radius)) {
                continue;
            }
            MineInfo &info = mineInfo[i];
            if (u->side() == Side::Red) {
                (miner ? info.redMiners : info.redCombat) += 1;
            } else {
                (miner ? info.blueMiners : info.blueCombat) += 1;
            }
        }
    }
    int redOwned = 0;
    int blueOwned = 0;
    for (const MineInfo &info : mineInfo) {
        if (info.redMiners > 0 && info.blueMiners == 0) {
            ++redOwned;
        } else if (info.blueMiners > 0 && info.redMiners == 0) {
            ++blueOwned;
        }
    }

    for (const auto &u : m_units) {
        if (!u->isAlive()) continue;
        Unit *unit = u.get();
        auto it = m_ai.find(unit->id());
        if (it == m_ai.end()) {
            AiOrder order;
            order.scout = unit->position();
            order.scoutDone = false;
            it = m_ai.insert(unit->id(), order);
        }
        AiOrder &order = it.value();
        // 手操补给车也要跑“靠近指定友军”的自动接近逻辑；其余手操兵种才整体跳过 AI。
        if (order.playerControlled && unit->spec().type != QLatin1String("supply")) continue;
        // 玩家手操方：AI 不接管战斗单位的移动/追击/撤退/补给跟随/采买，只保留自动索敌与开火。
        // 采矿队例外：类似 MOBA 小兵，始终自动前往自己那一路矿场。
        const bool isMinerUnit = unit->spec().type == QLatin1String("miner");
        const bool isSupplyUnit = unit->spec().type == QLatin1String("supply");
        const bool aiSide = m_aiEnabled && m_aiSide[unit->side() == Side::Red ? 0 : 1];
        if (!aiSide && !isMinerUnit && !isSupplyUnit) continue;

        // 抢占态势：自己占的矿场不比对面少就转入防御（守住已有的），
        // 少了就去抢「距离近、守备弱」的矿场。
        const bool isRed = unit->side() == Side::Red;
        const int ownMines = isRed ? redOwned : blueOwned;
        const int foeMines = isRed ? blueOwned : redOwned;
        const bool defending = ownMines >= foeMines;

        // 选矿场的打分：距离打底，敌方车辆与守军按威胁加权，争夺中的场子再降权。
        auto scoreMine = [&](int index) {
            const MineInfo &info = mineInfo[index];
            const int foeMiners = isRed ? info.blueMiners : info.redMiners;
            const int foeCombat = isRed ? info.blueCombat : info.redCombat;
            const int ownMiners = isRed ? info.redMiners : info.blueMiners;
            const double dx = mines[index].center.x - unit->position().x;
            const double dy = mines[index].center.y - unit->position().y;
            double score = std::sqrt(dx * dx + dy * dy);
            score += 900.0 * double(foeMiners);
            score += 160.0 * double(foeCombat);
            if (foeMiners > 0 && ownMiners > 0) {
                score += 1200.0;  // 争夺中：进去也挖不出钱，除非去打下来
            }
            if (defending) {
                score += ownMiners > 0 ? -600.0 : 400.0;  // 防御时优先守自己那几处
            }
            return score;
        };

        // 这个矿场对采矿车是否安全：对方没有车在里面挖，也没有敌兵压到圈边上。
        auto mineSafeForMiner = [&](int index, bool red) {
            const MineInfo &info = mineInfo[index];
            if ((red ? info.blueMiners : info.redMiners) > 0) {
                return false;
            }
            for (const auto &candidate : m_units) {
                if (!candidate->isAlive() || !(candidate->weapon() != nullptr && candidate->weapon()->isCombatant())
                    || candidate->side() == (red ? Side::Red : Side::Blue)) {
                    continue;
                }
                if (geometry::withinRange(mines[index].center, candidate->position(),
                                          mines[index].radius + 60.0)) {
                    return false;
                }
            }
            return true;
        };

        // 采矿车不认敌人只认矿场：挑一处安全的矿场，进场就停车开采；
        // 场内出现对手就挪去别的场子，绝不与对方同场挖矿。
        if (unit->spec().type == QLatin1String("miner")) {
            if (!m_economy || mines.isEmpty()) {
                continue;
            }
            // 生存第一：敌兵贴到 140 以内就撤回本方角。
            {
                double threat = 1e18;
                for (const auto &candidate : m_units) {
                    if (!candidate->isAlive() || !(candidate->weapon() != nullptr && candidate->weapon()->isCombatant())
                        || candidate->side() == unit->side()
                        || candidate->spec().type == QLatin1String("miner")) {
                        continue;   // 采矿车本身没有威胁，别把对面那辆车当敌情
                    }
                    const double dx = candidate->position().x - unit->position().x;
                    const double dy = candidate->position().y - unit->position().y;
                    threat = qMin(threat, std::sqrt(dx * dx + dy * dy));
                }
                if (threat < 140.0) {
                    const double home = isRed ? 160.0 : m_field.width() - 160.0;
                    const double hx = home - unit->position().x;
                    const double hy = home - unit->position().y;
                    if (std::sqrt(hx * hx + hy * hy) > 100.0 && m_stepNo >= order.nextDecision) {
                        issueNavMove(unit, Vec2{home, home});
                        order.nextDecision = m_stepNo + 40;
                    }
                    continue;
                }
            }
            int here = -1;
            for (int i = 0; i < mines.size(); ++i) {
                if (geometry::withinRange(mines[i].center, unit->position(), mines[i].radius)) {
                    here = i;
                    break;
                }
            }
            if (here >= 0 && (order.routeMine < 0 || here == order.routeMine)) {
                // 已经到自己的矿就停住；只是路过别的矿（去角落矿的路线会经过中央）不驻留。
                unit->setHolding(true);
                continue;
            }
            int best = -1;
            double bestScore = 1e18;
            // 三路分工：优先去自己分到的那处矿；被敌人占住/压住再按安全度换场。
            if (order.routeMine >= 0 && order.routeMine < mines.size()
                && mineSafeForMiner(order.routeMine, isRed)) {
                best = order.routeMine;
            } else {
                for (int i = 0; i < mines.size(); ++i) {
                    if (i == here) {
                        continue;
                    }
                    if (!mineSafeForMiner(i, isRed)) {
                        continue;
                    }
                    const double score = scoreMine(i);
                    if (score < bestScore) {
                        bestScore = score;
                        best = i;
                    }
                }
            }
            if (best >= 0 && best == order.routeMine && order.hasLaneMid && !order.laneMidDone) {
                if (geometry::withinRange(unit->position(), order.laneMid, 130.0)) {
                    order.laneMidDone = true;
                } else {
                    if (m_stepNo >= order.nextDecision) {
                        issueNavMove(unit, order.laneMid);
                        order.nextDecision = m_stepNo + 40;
                    }
                    continue;
                }
            }
            if (best >= 0) {
                if (m_stepNo >= order.nextDecision) {
                    issueNavMove(unit, mines[best].center);
                    order.nextDecision = m_stepNo + 30;
                }
                continue;
            }
            // 三处都不安全：退到最顺路那处矿场的圈外待命，等自家的兵把路打开再进场。
            int waitIdx = -1;
            double waitScore = 1e18;
            for (int i = 0; i < mines.size(); ++i) {
                if (i == here) {
                    continue;
                }
                const double score = scoreMine(i);
                if (score < waitScore) {
                    waitScore = score;
                    waitIdx = i;
                }
            }
            if (waitIdx >= 0 && m_stepNo >= order.nextDecision) {
                const MineField &field = mines[waitIdx];
                const double cx = isRed ? 0.0 : m_field.width();
                const double cy = isRed ? 0.0 : m_field.height();
                double ux = cx - field.center.x;
                double uy = cy - field.center.y;
                const double len = std::sqrt(ux * ux + uy * uy);
                if (len > 1.0) {
                    ux /= len;
                    uy /= len;
                } else {
                    ux = 0.0;
                    uy = 0.0;
                }
                const Vec2 stage{field.center.x + ux * (field.radius + 70.0),
                                 field.center.y + uy * (field.radius + 70.0)};
                issueNavMove(unit, stage);
                order.nextDecision = m_stepNo + 40;
            }
            continue;
        }

        // 补给车：玩家手操时只服务被指定的友军（SetTarget 指定我方单位）；AI 方自动找最缺弹的友军。
        if (unit->spec().type == QLatin1String("supply")) {
            if (!aiSide) {
                Unit *tgt = findUnit(unit->overrideTarget());
                const bool usable = tgt != nullptr && tgt->isAlive() && tgt != unit
                    && tgt->side() == unit->side() && tgt->weapon() != nullptr
                    && tgt->weapon()->isCombatant() && tgt->spec().maxAmmo > 0
                    && tgt->ammo() < tgt->maxAmmo()
                    && !(tgt->spec().type == QLatin1String("artillery")
                         && tgt->spec().model == QLatin1String("rocket"));
                if (!usable) {
                    if (!unit->overrideTarget().isEmpty()) unit->clearOverrideTarget();
                    if (!unit->hasPath() && !unit->hasMoveTo()) unit->setHolding(true);
                    continue;
                }
                const double dx = tgt->position().x - unit->position().x;
                const double dy = tgt->position().y - unit->position().y;
                const double dist = std::sqrt(dx * dx + dy * dy);
                if (dist > m_supplyRadius * 0.72 && m_stepNo >= order.nextDecision) {
                    issueNavMove(unit, tgt->position());
                    order.nextDecision = m_stepNo + 20;
                } else if (dist <= m_supplyRadius * 0.72) {
                    unit->setHolding(true);
                }
                continue;
            }
            // AI 补给车：库存打空先回基地补满
            if (unit->ammo() <= 0) {
                const BaseArea *base = baseOf(unit->side());
                if (base != nullptr && !m_field.inOwnBase(unit->side(), unit->position())
                    && m_stepNo >= order.nextDecision) {
                    issueNavMove(unit, base->center);
                    order.nextDecision = m_stepNo + 30;
                } else if (base != nullptr) {
                    unit->setHolding(true);
                }
                continue;
            }
            Unit *neediest = nullptr;
            double worst = 1.0001;
            for (const auto &mate : m_units) {
                if (!mate->isAlive() || mate->side() != unit->side() || mate.get() == unit) {
                    continue;
                }
                if (mate->weapon() == nullptr || !mate->weapon()->isCombatant() || mate->maxAmmo() <= 0) {
                    continue;
                }
                const double ratio = double(mate->ammo()) / double(mate->maxAmmo());
                if (ratio < worst) {
                    worst = ratio;
                    neediest = mate.get();
                }
            }
            if (neediest == nullptr) {
                unit->clearOverrideTarget();
                // 全员弹药满：不再趴基地，跟着主力战斗群一起推进。
                Unit *anchor = nullptr;
                double bestScore = -1e18;
                for (const auto &mate : m_units) {
                    if (!mate->isAlive() || mate->side() != unit->side() || mate.get() == unit) continue;
                    if (mate->weapon() == nullptr || !mate->weapon()->isCombatant()) continue;
                    if (mate->spec().type == QLatin1String("miner")) continue;
                    const double dxc = mate->position().x - m_field.width() * 0.5;
                    const double dyc = mate->position().y - m_field.height() * 0.5;
                    const double score = mate->spec().cost * 2.0
                                         - std::sqrt(dxc * dxc + dyc * dyc) * 0.15;
                    if (score > bestScore) { bestScore = score; anchor = mate.get(); }
                }
                if (anchor != nullptr) {
                    if (!geometry::withinRange(unit->position(), anchor->position(), m_supplyRadius * 0.7)
                        && m_stepNo >= order.nextDecision) {
                        issueNavMove(unit, anchor->position());
                        order.nextDecision = m_stepNo + 30;
                    } else {
                        unit->setHolding(true);
                    }
                } else {
                    unit->setHolding(true);
                }
                continue;
            }
            unit->setOverrideTarget(neediest->id());
            const double dx = neediest->position().x - unit->position().x;
            const double dy = neediest->position().y - unit->position().y;
            const double dist = std::sqrt(dx * dx + dy * dy);
            if (dist > m_supplyRadius * 0.8 && m_stepNo >= order.nextDecision) {
                issueNavMove(unit, neediest->position());
                order.nextDecision = m_stepNo + 30;
            } else {
                unit->setHolding(true);
            }
            continue;
        }

        // 弹药打光：不再找人打，先开回本方基地补满；基地圈内由 resupplyPass 直接补。
        if (unit->spec().maxAmmo > 0 && unit->ammo() <= 0) {
            const BaseArea *base = baseOf(unit->side());
            if (base != nullptr && !m_field.inOwnBase(unit->side(), unit->position())
                && m_stepNo >= order.nextDecision) {
                issueNavMove(unit, base->center);
                order.nextDecision = m_stepNo + 40;
            } else if (base == nullptr) {
                unit->setHolding(true);
            }
            continue;
        }

        // 当前是否被本方任何单位目视（含密林规则）；AI 追击只认这个，不读全图。
        auto spottedNow = [&](const Unit *candidate) -> bool {
            if (candidate == nullptr) return false;
            const bool forest = m_field.inDenseForest(candidate->position());
            for (const auto &obs : m_units) {
                if (!obs->isAlive() || obs->side() != unit->side()) continue;
                const ModelSpec &os = obs->spec();
                double r = os.sight;
                if (forest) {
                    if (os.type == QLatin1String("radar")) r = os.sight;
                    else if (os.type == QLatin1String("aircraft")) r = 300.0;
                    else r = 90.0;
                }
                if (r <= 0.0) continue;
                if (geometry::withinRange(obs->position(), candidate->position(), r)) return true;
            }
            return false;
        };
        const Unit *target = nullptr;
        if (!unit->targetId().isEmpty()) {
            target = findUnit(unit->targetId());
        }
        // 武器射程内才有 targetId；AI 需要更早发现敌人，按视野半径另行搜索。
        if (target == nullptr || !target->isAlive()) {
            target = nullptr;
            double best = 420.0;
            for (const auto &candidate : m_units) {
                if (!candidate->isAlive() || candidate->side() == unit->side()) {
                    continue;
                }
                // 两层迷雾：AI 只能追击当前被友军目视到的目标，不靠全图透视。
                if (!spottedNow(candidate.get())) {
                    continue;
                }
                const double dx = candidate->position().x - unit->position().x;
                const double dy = candidate->position().y - unit->position().y;
                const double dist = std::sqrt(dx * dx + dy * dy);
                if (dist < best && !m_field.blockedSegment(unit->position(), candidate->position())) {
                    best = dist;
                    target = candidate.get();
                }
            }
        }
        const bool hasTarget = target != nullptr && target->isAlive();
        const double range = unit->spec().range;

        // 残血（30% 以下）先脱离战场回基地待命：修不了血，但能停下送人头，
        // 顺便把弹药补满再上去。走回圈里后原地待命，由后续补给/增援接手。
        if (hasTarget && unit->maxHp() > 0 && unit->currentHp() * 10 <= unit->maxHp() * 3) {
            const BaseArea *base = baseOf(unit->side());
            const bool home = base != nullptr
                              && geometry::withinRange(unit->position(), base->center, base->radius * 0.8);
            if (!home && m_stepNo >= order.nextDecision) {
                const Vec2 fallback = base != nullptr ? base->center : unit->position();
                // 丢掉目标，否则 nextDecision 到期前它还会站在射程里对射，一步都不退
                unit->setTargetId(QString());
                issueNavMove(unit, fallback);
                order.nextDecision = m_stepNo + 50;
                order.retreating = true;
                continue;
            }
            if (home) {
                unit->setHolding(true);
                continue;
            }
        }

        if (hasTarget) {
            const double dx = target->position().x - unit->position().x;
            const double dy = target->position().y - unit->position().y;
            const double dist = std::sqrt(dx * dx + dy * dy);
            // 远程单位（火炮/火箭炮/反坦克导弹车）被贴脸就往后撤，保持射程优势：
            // 撤到 0.8 倍射程处，别退到基地圈外去送。
            if (range >= 280.0 && dist < range * 0.55 && dist > 1.0 && m_stepNo >= order.nextDecision) {
                // 同样要先松开目标，不然 engaging 会把它钉在原地继续对射
                unit->setTargetId(QString());
                const Vec2 away{unit->position().x - dx / dist * range * 0.5,
                                unit->position().y - dy / dist * range * 0.5};
                issueNavMove(unit, Vec2{qBound(60.0, away.x, m_field.width() - 60.0),
                                        qBound(60.0, away.y, m_field.height() - 60.0)});
                order.nextDecision = m_stepNo + 30;
                continue;
            }
            if (order.role != 0 && dist > range * 0.85 && m_stepNo >= order.nextDecision) {
                issueNavMove(unit, target->position());
                order.nextDecision = m_stepNo + 45;
            }
            continue;
        }

        if (order.role == 0) { unit->setHolding(true); continue; }

        // 抢矿：手头没有目标时，防御方退回本方矿场看家，进攻方奔「近且守备弱」的矿场。
        if (m_economy && !mines.isEmpty()) {
            int goal = -1;
            double bestGoal = 1e18;
            // 三路分兵：东北角 / 西南角 / 中央，各路守住自己分到的矿，不再一窝蜂挤中央。
            if (order.routeMine >= 0 && order.routeMine < mines.size()) {
                goal = order.routeMine;
            } else if (defending) {
                for (int i = 0; i < mines.size(); ++i) {
                    const int ownMiners = isRed ? mineInfo[i].redMiners : mineInfo[i].blueMiners;
                    if (ownMiners <= 0) {
                        continue;
                    }
                    const double dx = mines[i].center.x - unit->position().x;
                    const double dy = mines[i].center.y - unit->position().y;
                    const double dist = std::sqrt(dx * dx + dy * dy);
                    if (dist < bestGoal) {
                        bestGoal = dist;
                        goal = i;
                    }
                }
            }
            if (goal < 0) {
                for (int i = 0; i < mines.size(); ++i) {
                    const double score = scoreMine(i);
                    if (score < bestGoal) {
                        bestGoal = score;
                        goal = i;
                    }
                }
            }
            if (goal >= 0) {
                const double dx = mines[goal].center.x - unit->position().x;
                const double dy = mines[goal].center.y - unit->position().y;
                const double dist = std::sqrt(dx * dx + dy * dy);
                if (dist > 200.0 && m_stepNo >= order.nextDecision) {
                    issueNavMove(unit, mines[goal].center);
                    order.nextDecision = m_stepNo + 45;
                    continue;
                }
                if (dist <= 200.0 && !unit->hasPath() && !unit->hasMoveTo()) {
                    unit->setHolding(true);
                    continue;
                }
            }
        }
        if (order.scoutDone) {
            // 到达散开位置后短暂停留，再沿进攻方向推进一段，形成边散开边探图的节奏。
            // 雷达/无人机只推到观测线就停住，不给对面当靶子。
            const bool sensor = unit->spec().type == QLatin1String("radar")
                                || (unit->spec().type == QLatin1String("aircraft")
                                    && unit->spec().model == QLatin1String("uav"));
            if (m_stepNo >= order.nextDecision) {
                Vec2 next{order.scout.x + order.fx * 150.0, order.scout.y + order.fy * 150.0};
                next.x = qBound(60.0, next.x, m_field.width() - 60.0);
                next.y = qBound(60.0, next.y, m_field.height() - 60.0);
                if (sensor) {
                    const double line = m_field.width() * 0.5;
                    if (isRed ? next.x > line + 120.0 : next.x < line - 120.0) {
                        unit->setHolding(true);
                        order.nextDecision = m_stepNo + 200;
                        continue;
                    }
                }
                const double ndx = next.x - unit->position().x;
                const double ndy = next.y - unit->position().y;
                if (std::sqrt(ndx * ndx + ndy * ndy) > 40.0) {
                    order.scout = next;
                    order.scoutDone = false;
                    order.nextDecision = m_stepNo + 80;
                    issueNavMove(unit, order.scout);
                    continue;
                }
            }
            unit->setHolding(true);
            continue;
        }

        const double dx = order.scout.x - unit->position().x;
        const double dy = order.scout.y - unit->position().y;
        if (std::sqrt(dx * dx + dy * dy) < 24.0) {
            order.scoutDone = true;
            unit->setHolding(true);
            continue;
        }
        if (!unit->hasPath() && !unit->hasMoveTo()) {
            issueNavMove(unit, order.scout);
        }
    }

    if (anyAi) aiSpendCash();
}

// AI 花掉攒下的钱：预算够就按固定顺序补一辆兵，投在自己的角上。
// 这样「占矿场 → 换兵力」这条链在观战者眼里是能看见的。
void StepRunner::aiSpendCash() {
    if (m_finished || !m_economy) {
        return;
    }
    struct Buy {
        const char *type;
        const char *model;
    };
    static constexpr int kBuyThreshold = 200;
    static constexpr std::size_t kMaxUnitsPerSide = 11;

    for (int s = 0; s < 2; ++s) {
        if (!m_aiSide[s]) continue;   // 手操方不自动采买，增援由玩家自己点
        const Side side = s == 0 ? Side::Red : Side::Blue;
        int count = 0;
        for (const auto &u : m_units) {
            if (u->isAlive() && u->side() == side) {
                ++count;
            }
        }
        if (count >= int(kMaxUnitsPerSide)) {
            continue;
        }
        if (m_cash[s] < double(kBuyThreshold)) {
            continue;
        }
        // 补兵冷却：两次之间至少隔 kBuyCooldown 步。
        // 不然开局那笔余钱会在头几秒全换成单位，看着像凭空刷出一排坦克。
        static constexpr int kBuyCooldown = 120;
        if (m_stepNo - m_lastBuyStep[s] < kBuyCooldown) {
            continue;
        }
        // 采矿队是固定配发的，不参与采买；这里只看补给车。
        int supplyCount = 0;
        for (const auto &u : m_units) {
            if (!u->isAlive() || u->side() != side) {
                continue;
            }
            if (u->spec().type == QLatin1String("supply")) {
                ++supplyCount;
            }
        }

        // 再看对面是什么构成，按克制关系下单，而不是永远买同一辆车。
        int foeArmor = 0;
        int foeSoft = 0;
        int foeAir = 0;
        int ownAntiAir = 0;
        for (const auto &u : m_units) {
            if (!u->isAlive()) {
                continue;
            }
            const QString &type = u->spec().type;
            if (u->side() == side) {
                if (type == QLatin1String("antiair")) {
                    ++ownAntiAir;
                }
                continue;
            }
            if (type == QLatin1String("tank") || type == QLatin1String("armor")
                || type == QLatin1String("antiair")) {
                ++foeArmor;
            } else if (type == QLatin1String("infantry") || type == QLatin1String("atgm")
                       || type == QLatin1String("engineer")) {
                ++foeSoft;
            } else if (type == QLatin1String("aircraft")) {
                ++foeAir;
            }
        }

        Buy pick;
        if (supplyCount == 0 && count >= 5) {
            pick = Buy{"supply", "truck"};
        } else if (foeAir > 0 && ownAntiAir == 0) {
            pick = Buy{"antiair", "spaag"};     // 对面有飞机而自己没防空，先补防空
        } else if (foeAir > ownAntiAir) {
            pick = Buy{"antiair", "portable"};
        } else if (foeArmor * 2 > foeArmor + foeSoft) {
            pick = Buy{"atgm", "vehicle"};      // 装甲多就上反坦克车
        } else if (foeSoft * 2 > foeArmor + foeSoft) {
            pick = Buy{"artillery", "light"};   // 步兵多就用面杀伤
        } else {
            static const Buy kRotation[] = {
                Buy{"tank", "medium"},
                Buy{"atgm", "portable"},
                Buy{"tank", "heavy"},
                Buy{"infantry", "rifle"},
            };
            pick = kRotation[std::size_t(m_stepNo / 200)
                             % (sizeof(kRotation) / sizeof(kRotation[0]))];
        }
        const ModelSpec *spec = WeaponRegistry::instance().find(QLatin1String(pick.type), QLatin1String(pick.model));
        if (spec == nullptr || m_cash[s] < double(spec->cost)) {
            continue;
        }
        // 在本方角上按固定顺序找一块空地下兵。
        const bool red = side == Side::Red;
        bool placed = false;
        for (int ring = 0; ring < 6 && !placed; ++ring) {
            for (int k = -ring; k <= ring && !placed; ++k) {
                const double ox = k * 110.0;
                const double oy = (ring - std::abs(k)) * 110.0;
                const double x = red ? 240.0 + ox : m_field.width() - 240.0 - ox;
                const double y = red ? 240.0 + oy : m_field.height() - 240.0 - oy;
                const Vec2 pos{x, y};
                if (x < 80.0 || y < 80.0 || x > m_field.width() - 80.0 || y > m_field.height() - 80.0) {
                    continue;
                }
                if (m_field.blocked(pos)) {
                    continue;
                }
                bool crowded = false;
                for (const auto &other : m_units) {
                    if (other->isAlive() && geometry::withinRange(other->position(), pos, 70.0)) {
                        crowded = true;
                        break;
                    }
                }
                if (crowded) {
                    continue;
                }
                const QString type = QLatin1String(pick.type);
                const QString model = QLatin1String(pick.model);
                const QString unitId = QStringLiteral("%1-%2")
                    .arg(red ? QStringLiteral("R") : QStringLiteral("B"))
                    .arg(m_units.size());
                if (spawnUnit(side, type, model, pos, red ? 45.0 : 225.0, unitId) != nullptr) {
                    m_cash[s] -= double(spec->cost);
                    m_lastBuyStep[s] = m_stepNo;
                    placed = true;
                }
            }
        }
        (void)placed;
    }
}

void StepRunner::step() {
    if (m_finished) {
        return;
    }
    if (m_state == RunState::Idle) {
        m_state = RunState::Running;
        if (m_log != nullptr) {
            m_log->info(QStringLiteral("step"), QString::fromUtf8("推演开始"));
        }
    }

    ++m_stepNo;
    applyCommands();
    phaseSpawn();
    runAi();
    phaseMove();
    phaseBombing();          // 飞机沿直线航线飞过时，对航线下方敌方地面单位投弹
    applyPendingStrikes();   // 之前发射的导弹/火箭/炮弹在此刻落地结算
    resupplyPass();   // 进基地圈/靠近补给车就补满，早于索敌开火

    // 收入按推进后的位置结算：开进矿场当步就算，开出当步就断
    accrueIncome();
    phaseTarget();
    phaseResolve();
    phaseCleanup();
    phaseMinerWaves();   // 采矿队阵亡后按路冷却补员（不耗经济）
}

// 第一段：投放到场的单元。
void StepRunner::phaseSpawn() {
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (u->state() == UnitState::Waiting && m_stepNo >= u->spawnStep()) {
            u->activate();
            if (m_log != nullptr) {
                m_log->debug(QStringLiteral("step"),
                             QString::fromUtf8("%1 上场").arg(u->id()));
            }
        }
    }
}

// 第二段：逐个单元推进。全部推进完成后再索敌，避免先动的单元先看到目标。
void StepRunner::phaseMove() {
    // 本步的占位名单：活着且已到场的单元互相占位，失效的立刻让位。
    std::vector<const Unit *> occupied;
    occupied.reserve(m_units.size());
    for (const std::unique_ptr<Unit> &u : m_units) {
        occupied.push_back(u.get());
    }

    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive()) {
            continue;
        }
        // 空中单元按步消耗滞空时间，归零即撤出战场
        if (u->enduranceSteps() >= 0) {
            u->consumeEndurance();
            if (u->enduranceSteps() == 0) {
                u->retire(DeathCause::Retired);
                continue;
            }
        }
        // 目标在射程内则停车开火，脱离后继续行进。
        bool engaging = false;
        if (!u->targetId().isEmpty()) {
            const Unit *target = findUnit(u->targetId());
            if (target != nullptr && target->isAlive()) {
                const double dx = target->position().x - u->position().x;
                const double dy = target->position().y - u->position().y;
                const double dist = std::sqrt(dx * dx + dy * dy);
                engaging = dist <= u->spec().range;
            }
        }
        u->setEngaging(engaging);
        // 有路径但被挡住时重算一次；失败则退回局部避障。
        if (u->hasPath() && !engaging && u->state() == UnitState::Stopped) {
            NavGrid grid(m_field, 40.0, 10.0);
            std::vector<Vec2> path;
            if (grid.findPath(u->position(), u->moveToPoint(), path) && !path.empty()) {
                u->setPath(path, u->moveToPoint());
            } else {
                u->clearPath();
            }
        }
        u->update(1.0, CrowdProbe(m_field, occupied, *u));
    }
}

// 第三段：逐个单元索敌。
void StepRunner::phaseTarget() {
    QVector<Unit *> raw;
    raw.reserve(m_units.size());
    for (const std::unique_ptr<Unit> &u : m_units) {
        raw.append(u.get());
    }

    // 密林隐蔽：林内目标只有在同阵营雷达/无人机探测范围内才可被锁定（普通目视/近身发现都不行）。
    QSet<QString> forestDetected[2];
    auto sideIndex = [](Side s) { return s == Side::Red ? 0 : 1; };
    for (const std::unique_ptr<Unit> &target : m_units) {
        if (!target->isAlive() || !m_field.inDenseForest(target->position())) {
            continue;
        }
        for (const std::unique_ptr<Unit> &observer : m_units) {
            if (!observer->isAlive() || observer->side() == target->side()) {
                continue;
            }
            // 密林隐蔽：只有雷达车和无人机的视野能发现林中单位；普通目视/近身/有人机都不行。
            const bool radar = observer->spec().type == QLatin1String("radar");
            const bool uav = observer->spec().type == QLatin1String("aircraft")
                             && observer->spec().model == QLatin1String("uav");
            if (!radar && !uav) continue;
            const double r = observer->spec().sight;
            if (r <= 0.0) continue;
            if (geometry::withinRange(observer->position(), target->position(), r)) {
                forestDetected[sideIndex(observer->side())].insert(target->id());
            }
        }
    }

    // 队友目视到的目标：固定火箭炮必须由其他友军提供目标，自己 0 视野。
    QSet<QString> spotted[2];
    for (const std::unique_ptr<Unit> &target : m_units) {
        if (!target->isAlive()) continue;
        for (const std::unique_ptr<Unit> &observer : m_units) {
            if (!observer->isAlive() || observer->side() == target->side()) continue;
            const double r = observerSight(observer->spec());
            if (r <= 0.0) continue;
            // 密林里的目标只有雷达/无人机/近身单位能发现，和 phaseTarget 的密林规则一致。
            if (m_field.inDenseForest(target->position())
                && !forestDetected[sideIndex(observer->side())].contains(target->id())) {
                continue;
            }
            if (geometry::withinRange(observer->position(), target->position(), r)) {
                spotted[sideIndex(observer->side())].insert(target->id());
            }
        }
    }

    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive()) {
            continue;
        }
        // 空中打击的轰炸机只沿红色航线飞过投弹，不自动锁敌停车（否则会在射程边缘停住，炸不到航线下方）。
        if (m_airstrike.active && u->id() == m_airstrike.unitId) {
            u->setTargetId(QString());
            continue;
        }
        if (!u->weapon()->isCombatant()) {
            u->setTargetId(QString());
            continue;
        }
        // 正在脱战的单位不再重新锁敌，否则 phaseTarget 每次都会把它钉回原地对射
        auto orderIt = m_ai.constFind(u->id());
        if (orderIt != m_ai.constEnd() && orderIt->retreating) {
            u->setTargetId(QString());
            continue;
        }
        // 打空一个基数后按补给周期补满，否则部队几秒哑火，后半场再无交火。
        // 弹药只在本方基地圈内或补给车旁边补满（见 resupplyPass）。
        if (u->ammo() <= 0) {
            u->setTargetId(QString());
            continue;
        }

        Unit *target = nullptr;

        // 玩家指定过目标时优先它；一旦不合格即清除覆盖，退回自动索敌
        if (!u->overrideTarget().isEmpty()) {
            Unit *picked = findUnit(u->overrideTarget());
            const bool usable =
                picked != nullptr && picked->isAlive() &&
                picked->side() != u->side() &&
                u->weapon()->canEngage(picked->spec().domain) &&
                (picked->spec().type != QLatin1String("aircraft") ||
                 u->spec().type == QLatin1String("infantry")) &&
                geometry::withinRange(u->position(), picked->position(), u->spec().range) &&
                (!m_field.inDenseForest(picked->position()) ||
                 forestDetected[sideIndex(u->side())].contains(picked->id())) &&
                (!u->weapon()->requiresLineOfSight() ||
                 !m_field.blockedSegment(u->position(), picked->position())) &&
                spotted[sideIndex(u->side())].contains(picked->id());
            if (usable) {
                target = picked;
            } else {
                u->clearOverrideTarget();
                if (m_log != nullptr) {
                    m_log->debug(QStringLiteral("command"),
                                 QString::fromUtf8("%1 的指定目标不再可用，退回自动索敌")
                                     .arg(u->id()));
                }
            }
        }

        if (target == nullptr && u->weapon()->spec().manualTarget) {
            // 固定火箭炮只打玩家点名的目标，不参与自动索敌。
            u->setTargetId(QString());
            u->setEngaging(false);
            continue;
        }
        if (target == nullptr) {
            QVector<Unit *> candidates;
            candidates.reserve(raw.size());
            const QSet<QString> &seen = forestDetected[sideIndex(u->side())];
            for (Unit *candidate : raw) {
                if (candidate == nullptr || !candidate->isAlive() || candidate->side() == u->side()) {
                    continue;
                }
                if (candidate->spec().type == QLatin1String("aircraft") &&
                    u->spec().type != QLatin1String("infantry")) {
                    continue;
                }
                // 两层迷雾：只能锁定当前被友军目视/探测到的目标，曾在视野里的不算。
                if (!spotted[sideIndex(u->side())].contains(candidate->id())) {
                    continue;
                }
                if (!m_field.inDenseForest(candidate->position()) || seen.contains(candidate->id())) {
                    candidates.append(candidate);
                }
            }
            target = TargetSelector::smart(*u, candidates, m_field, *m_visibility);
        }

        u->setTargetId(target != nullptr ? target->id() : QString());
        u->setEngaging(target != nullptr);
    }
    for (int i = 0; i < 2; ++i) {
        m_spotted[i] = spotted[i];
    }
}

// 第四段：对锁定目标的单元执行裁决。
void StepRunner::phaseResolve() {
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive() || u->targetId().isEmpty()) {
            continue;
        }
        Unit *target = nullptr;
        for (const std::unique_ptr<Unit> &candidate : m_units) {
            if (candidate->id() == u->targetId()) {
                target = candidate.get();
                break;
            }
        }
        if (target == nullptr || !target->isAlive()) {
            u->setTargetId(QString());
            continue;
        }
        // 射速：同一波交火不必每步都打一发，按型号的射击间隔出手。
        if (!u->canFireAt(m_stepNo)) {
            continue;
        }

        CombatContext ctx;
        ctx.attackerType = u->spec().type;
        ctx.defenderType = target->spec().type;
        ctx.attackerHpLossPercent =
            u->maxHp() > 0 ? (u->maxHp() - u->currentHp()) * 100 / u->maxHp() : 0;
        ctx.defenderHpLossPercent =
            target->maxHp() > 0 ? (target->maxHp() - target->currentHp()) * 100 / target->maxHp() : 0;
        ctx.randomFactor = nextRandomFactor();
        // 干扰区内协同失效；守方处于本方工事内时获得防御加成
        ctx.attackerJammed = m_field.jammedAt(u->side(), u->position());
        ctx.defenderInFortification =
            m_field.fortificationBonus(target->side(), target->position()) > 0;

        // 侧翼：目标周围 100 单位内与本方同阵营的单元数
        int flank = 0;
        for (const std::unique_ptr<Unit> &candidate : m_units) {
            if (candidate.get() == u.get() || !candidate->isAlive()) {
                continue;
            }
            if (candidate->side() != u->side()) {
                continue;
            }
            if (geometry::withinRange(candidate->position(), target->position(), 100.0)) {
                ++flank;
            }
        }
        ctx.flankCount = flank;

        // 攻击入口走多态：由型号所属军种（Army / Airforce）判定能否开火。
        // 陆军直射武器判视线，曲射不判；空军越障飞行，不做地形视线判定。
        const double dx = target->position().x - u->position().x;
        const double dy = target->position().y - u->position().y;
        AttackRequest req;
        req.ammo = u->ammo();
        req.distance = std::sqrt(dx * dx + dy * dy);
        req.targetAir = target->spec().domain == UnitDomain::Air;
        req.lineOfSight = !m_field.blockedSegment(u->position(), target->position());
        req.targetAlive = target->isAlive();

        const AttackOutcome outcome = u->weapon()->fight(req);
        if (!outcome.fired) {
            if (m_log != nullptr) {
                m_log->debug(QStringLiteral("combat"),
                             QString::fromUtf8("%1 未能对 %2 开火：%3")
                                 .arg(u->id(), target->id(), outcome.reason));
            }
            continue;
        }

        if (delayedImpact(u->spec())) {
            // 发射时只扣弹药、记开火；伤害等落点步再算，避免“一发射目标就暴毙”。
            u->consumeAmmo();
            u->noteFired(m_stepNo, u->spec().fireInterval());
            PendingStrike strike;
            strike.attackerId = u->id();
            strike.targetId = target->id();
            strike.attackerSide = u->side();
            strike.attackerSpec = u->spec();
            strike.attackerPos = u->position();
            strike.impactStep = m_stepNo + impactDelaySteps(u->spec(), req.distance);
            strike.randomFactor = ctx.randomFactor;
            m_pendingStrikes.push_back(strike);
            if (m_log != nullptr) {
                m_log->debug(QStringLiteral("combat"),
                             QString::fromUtf8("%1 向 %2 发射，弹药 %3/%4，预计第 %5 步命中")
                                 .arg(u->id(), target->id())
                                 .arg(u->ammo()).arg(u->maxAmmo())
                                 .arg(strike.impactStep));
            }
            continue;
        }

        const Damage damage = CombatResolver::resolve(*u, *target, m_chain, ctx);
        u->noteFired(m_stepNo, u->spec().fireInterval());

        if (m_log != nullptr) {
            m_log->debug(QStringLiteral("combat"),
                         QString::fromUtf8("%1 攻击 %2，强度 %3 对 %4，伤害 %5")
                             .arg(u->id(), target->id())
                             .arg(damage.attackerStrength)
                             .arg(damage.defenderStrength)
                             .arg(damage.value));
        }
    }
}

// 飞机轰炸：攻击机/轰炸机按 MoveTo 直线航线飞行时，飞过敌方地面单位上空就投弹。
// 命中范围就是红色航线两侧的走廊；无人机（无攻击力）不投弹；固定弹药数=炸弹数。
void StepRunner::phaseBombing()
{
    static constexpr double kDetectRadius = 100.0;   // 航线两侧多近发现目标
    static constexpr double kBlastRadius = 120.0;    // 炸弹覆盖半径（领域单位）
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive() || u->spec().type != QLatin1String("aircraft") || u->spec().attack <= 0) continue;
        if (!u->hasMoveTo()) continue;               // 只沿玩家指定的直线航线轰炸；到点即停
        if (u->ammo() <= 0) continue;
        if (m_stepNo < m_bombCooldownUntil.value(u->id(), -1)) continue;

        bool overEnemy = false;
        for (const std::unique_ptr<Unit> &t : m_units) {
            if (!t->isAlive() || t->side() == u->side()) continue;
            if (t->spec().domain != UnitDomain::Ground) continue;
            if (geometry::withinRange(u->position(), t->position(), kDetectRadius)) { overEnemy = true; break; }
        }
        if (!overEnemy) continue;

        const int damage = qMax(20, u->spec().attack * 2);
        int hits = 0;
        for (const std::unique_ptr<Unit> &t : m_units) {
            if (!t->isAlive() || t->side() == u->side()) continue;
            if (t->spec().domain != UnitDomain::Ground) continue;
            if (!geometry::withinRange(u->position(), t->position(), kBlastRadius)) continue;
            const int dmg = qMin(damage, t->currentHp());
            t->applyDamage(dmg);
            ++hits;
            if (m_log != nullptr) {
                m_log->debug(QStringLiteral("bomb"),
                             QString::fromUtf8("第 %1 步：%2 轰炸航线下的 %3，伤害 %4")
                                 .arg(m_stepNo).arg(u->id(), t->id()).arg(dmg));
            }
        }
        u->consumeAmmo();   // 消耗 1 枚炸弹（同时会触发渲染层的开火事件）
        m_bombCooldownUntil.insert(u->id(), m_stepNo + kBombCooldownSteps);
        if (hits == 0) {
            // 检测圈里有目标但不在爆炸圈（正常不会发生），仍消耗一轮冷却
        }
    }
    // 空中打击的轰炸机：飞到航线终点就离场，并清掉红色航线。
    if (m_airstrike.active) {
        Unit *au = findUnit(m_airstrike.unitId);
        if (au == nullptr || !au->isAlive()) {
            m_airstrike.active = false;
        } else if (!au->hasMoveTo()) {
            au->retire(DeathCause::Retired);
            m_airstrike.active = false;
        }
    }
}

// 呼叫空中打击：花 250 现金，从 from 沿直线飞往 to，航线下方敌方地面单位挨炸；一次只能有一波。
bool StepRunner::callAirstrike(Side side, const Vec2 &from, const Vec2 &to, QString *reason, bool free)
{
    auto fail = [&](const QString &why) {
        if (reason != nullptr) *reason = why;
        if (m_log != nullptr) m_log->debug(QStringLiteral("airstrike"), why);
        return false;
    };
    if (m_finished) return fail(QString::fromUtf8("推演已结束，无法呼叫空中打击"));
    if (m_airstrike.active) return fail(QString::fromUtf8("上一波空中打击尚未结束"));
    if (!m_field.contains(from) || !m_field.contains(to)) return fail(QString::fromUtf8("航线超出地图"));
    const double dist = std::hypot(to.x - from.x, to.y - from.y);
    if (dist < 150.0) return fail(QString::fromUtf8("航线太短（至少 150）"));
    if (!free && cash(side) < kAirstrikeCost) {
        return fail(QString::fromUtf8("金钱不足（空中打击需要 %1，现有 %2）")
                        .arg(kAirstrikeCost).arg(cash(side)));
    }
    const int si = side == Side::Red ? 0 : 1;
    if (!free) m_cash[si] -= kAirstrikeCost;
    const QString id = QStringLiteral("%1-A%2").arg(side == Side::Red ? QStringLiteral("R") : QStringLiteral("B"))
                           .arg(m_units.size());
    const double heading = std::atan2(to.y - from.y, to.x - from.x) * 180.0 / 3.14159265358979323846;
    Unit *u = spawnUnit(side, QStringLiteral("aircraft"), QStringLiteral("bomber"), from, heading, id);
    if (u == nullptr) {
        if (!free) m_cash[si] += kAirstrikeCost;
        return fail(QString::fromUtf8("轰炸机生成失败"));
    }
    u->setMoveTo(to);
    u->setHolding(false);
    if (m_ai.contains(id)) {
        m_ai[id].playerControlled = true;
        m_ai[id].role = 1;
        m_ai[id].scoutDone = true;
    }
    m_airstrike.active = true;
    m_airstrike.side = side;
    m_airstrike.from = from;
    m_airstrike.to = to;
    m_airstrike.unitId = id;
    if (m_log != nullptr) {
        m_log->debug(QStringLiteral("airstrike"),
                     QString::fromUtf8("%1 呼叫空中打击：(%2,%3) → (%4,%5)，花费 %6")
                         .arg(side == Side::Red ? QStringLiteral("红") : QStringLiteral("蓝"))
                         .arg(from.x, 0, 'f', 0).arg(from.y, 0, 'f', 0)
                         .arg(to.x, 0, 'f', 0).arg(to.y, 0, 'f', 0)
                         .arg(free ? QStringLiteral("0（调试）") : QString::number(kAirstrikeCost)));
    }
    return true;
}

// 第四段之后：让已经飞到的导弹/火箭/炮弹落地，在命中时点重新裁决伤害。
void StepRunner::applyPendingStrikes()
{
    for (int i = 0; i < m_pendingStrikes.size();) {
        const PendingStrike strike = m_pendingStrikes.at(i);
        if (m_stepNo < strike.impactStep) {
            ++i;
            continue;
        }
        m_pendingStrikes.removeAt(i);

        Unit *target = findUnit(strike.targetId);
        if (target == nullptr || !target->isAlive()) {
            if (m_log != nullptr) {
                m_log->debug(QStringLiteral("combat"),
                             QString::fromUtf8("第 %1 步：%2 的弹药命中时目标已不存在，落空")
                                 .arg(m_stepNo).arg(strike.attackerId));
            }
            continue;
        }
        Unit *attacker = findUnit(strike.attackerId);

        CombatContext ctx;
        ctx.attackerType = strike.attackerSpec.type;
        ctx.defenderType = target->spec().type;
        ctx.attackerHpLossPercent = 100;
        if (attacker != nullptr && attacker->isAlive() && attacker->maxHp() > 0) {
            ctx.attackerHpLossPercent =
                (attacker->maxHp() - attacker->currentHp()) * 100 / attacker->maxHp();
        }
        ctx.defenderHpLossPercent = target->maxHp() > 0
            ? (target->maxHp() - target->currentHp()) * 100 / target->maxHp() : 0;
        ctx.randomFactor = strike.randomFactor;
        const Vec2 attackerPos = (attacker != nullptr && attacker->isAlive())
            ? attacker->position() : strike.attackerPos;
        ctx.attackerJammed = m_field.jammedAt(strike.attackerSide, attackerPos);
        ctx.defenderInFortification =
            m_field.fortificationBonus(target->side(), target->position()) > 0;
        int flank = 0;
        for (const std::unique_ptr<Unit> &candidate : m_units) {
            if (!candidate->isAlive() || candidate->side() != strike.attackerSide
                || candidate->id() == strike.attackerId) {
                continue;
            }
            if (geometry::withinRange(candidate->position(), target->position(), 100.0)) {
                ++flank;
            }
        }
        ctx.flankCount = flank;

        const Damage damage = CombatResolver::compute(strike.attackerSpec, target->spec(),
                                                      m_chain, ctx, target->currentHp());
        target->applyDamage(damage.value);
        if (m_log != nullptr) {
            m_log->debug(QStringLiteral("combat"),
                         QString::fromUtf8("第 %1 步：%2 的延迟弹命中 %3，伤害 %4（剩余 %5/%6）")
                             .arg(m_stepNo).arg(strike.attackerId).arg(target->id())
                             .arg(damage.value).arg(target->currentHp()).arg(target->maxHp()));
        }
    }
}

// 第五段：清理与统计，判胜负。
void StepRunner::phaseCleanup() {
    int redAlive = 0;
    int blueAlive = 0;
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (u->isAlive()) {
            (u->side() == Side::Red ? redAlive : blueAlive) += 1;
        }
    }

    if (redAlive == 0 || blueAlive == 0) {
        m_finished = true;
        m_state = RunState::Finished;
        if (redAlive == 0 && blueAlive == 0) {
            m_result = Result::Draw;
        } else if (redAlive == 0) {
            m_result = Result::BlueWin;
        } else {
            m_result = Result::RedWin;
        }
        if (m_log != nullptr) {
            m_log->info(QStringLiteral("step"),
                        QString::fromUtf8("推演结束于第 %1 步").arg(m_stepNo));
        }
        return;
    }

    if (m_stepNo >= m_maxSteps) {
        m_finished = true;
        m_state = RunState::Finished;
        // 到点不再一律判平：按积分比大小，只在一模一样时才平局。
        // 原来「红方 9 个单位还占着矿」和「蓝方剩 2 个」会被判平，优势方等于白打。
        const int redScore = scoreOf(Side::Red);
        const int blueScore = scoreOf(Side::Blue);
        if (redScore > blueScore) {
            m_result = Result::RedWin;
        } else if (blueScore > redScore) {
            m_result = Result::BlueWin;
        } else {
            m_result = Result::Draw;
        }
        if (m_log != nullptr) {
            const QString verdict = m_result == Result::RedWin
                                        ? QString::fromUtf8("红方胜")
                                        : (m_result == Result::BlueWin ? QString::fromUtf8("蓝方胜")
                                                                       : QString::fromUtf8("平局"));
            m_log->info(QStringLiteral("step"),
                        QString::fromUtf8("到达最大步数 %1，按积分判定：红方 %2 分 / 蓝方 %3 分，%4")
                            .arg(m_maxSteps)
                            .arg(redScore)
                            .arg(blueScore)
                            .arg(verdict));
        }
    }
}

double StepRunner::nextRandomFactor() {
    return 0.75 + 0.5 * m_rng.generateDouble();
}

Snapshot StepRunner::snapshot() const {
    Snapshot s;
    s.stepNo = m_stepNo;
    s.elapsedMs = 0;
    s.finished = m_finished;
    s.result = m_result;

    for (const std::unique_ptr<Unit> &u : m_units) {
        // 未上场与已失效的单元都不算在场兵力
        if (!u->isAlive() || u->state() == UnitState::Waiting) {
            continue;
        }
        UnitSnapshot us = u->snapshot();
        us.hasMoveTo = u->hasMoveTo();
        us.moveToX = u->moveToPoint().x;
        us.moveToY = u->moveToPoint().y;
        if (!us.targetId.isEmpty()) {
            for (const std::unique_ptr<Unit> &t : m_units) {
                if (t->id() == us.targetId) {
                    us.targetX = t->position().x;
                    us.targetY = t->position().y;
                    us.hasTargetPos = true;
                    break;
                }
            }
        }
        s.units.append(us);
        if (u->side() == Side::Red) {
            s.redAlive += 1;
            s.redCost += u->spec().cost;
        } else {
            s.blueAlive += 1;
            s.blueCost += u->spec().cost;
        }
    }

    std::sort(s.units.begin(), s.units.end(),
              [](const UnitSnapshot &a, const UnitSnapshot &b) { return a.id < b.id; });

    s.redCash = cash(Side::Red);
    s.blueCash = cash(Side::Blue);
    s.redIncome = incomePerSecond(Side::Red);
    s.blueIncome = incomePerSecond(Side::Blue);
    // 经济系统关掉时，矿场既不算收入也不算「占矿」——否则界面会显示一个不产钱的归属。
    for (const MineField &mine : m_economy ? m_field.mineFields() : QVector<MineField>()) {
        // 占矿判定与收入同一条规则：场内有本方采矿车且没有对方采矿车
        int redMiners = 0;
        int blueMiners = 0;
        for (const std::unique_ptr<Unit> &u : m_units) {
            if (!u->isAlive()
                || u->spec().type != QLatin1String("miner")
                || !geometry::withinRange(mine.center, u->position(), mine.radius)) {
                continue;
            }
            (u->side() == Side::Red ? redMiners : blueMiners) += 1;
        }
        if (redMiners > 0 && blueMiners == 0) {
            ++s.redMines;
        } else if (blueMiners > 0 && redMiners == 0) {
            ++s.blueMines;
        }
    }
    s.redScore = scoreOf(Side::Red);
    s.blueScore = scoreOf(Side::Blue);
    if (m_airstrike.active) {
        s.hasAirstrike = true;
        s.airstrikeFromX = m_airstrike.from.x;
        s.airstrikeFromY = m_airstrike.from.y;
        s.airstrikeToX = m_airstrike.to.x;
        s.airstrikeToY = m_airstrike.to.y;
    }
    return s;
}

// 超时积分：剩余兵力造价 + 矿场×300 + 现金×0.2。
// 造价反映「手里还有多少家底」，矿场反映「控图」，现金反映「还能不能继续买」，
// 三项都是答辩现场能一句话解释清楚的量。
int StepRunner::scoreOf(Side side) const {
    double score = 0.0;
    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive() || u->side() != side || u->state() == UnitState::Waiting) {
            continue;
        }
        score += u->spec().cost;
    }
    if (m_economy) {
        for (const MineField &mine : m_field.mineFields()) {
            int own = 0;
            int foe = 0;
            for (const std::unique_ptr<Unit> &u : m_units) {
                if (!u->isAlive() || u->spec().type != QLatin1String("miner")
                    || !geometry::withinRange(mine.center, u->position(), mine.radius)) {
                    continue;
                }
                (u->side() == side ? own : foe) += 1;
            }
            if (own > 0 && foe == 0) {
                score += 300.0;
            }
        }
    }
    score += cash(side) * 0.2;
    return int(score);
}

QString StepRunner::reportText() const {
    const Snapshot s = snapshot();

    QString status;
    if (!m_finished) {
        status = QString::fromUtf8("进行中");
    } else {
        switch (m_result) {
        case Result::RedWin:
            status = QString::fromUtf8("红方胜");
            break;
        case Result::BlueWin:
            status = QString::fromUtf8("蓝方胜");
            break;
        case Result::Draw:
            status = QString::fromUtf8("平局");
            break;
        case Result::None:
            status = QString::fromUtf8("未开始");
            break;
        }
    }

    return QString::fromUtf8("第 %1 步　红方 %2 单元 / 造价 %3 / 金钱 %4（+%5/s）/ 矿场 %6"
                             "　蓝方 %7 单元 / 造价 %8 / 金钱 %9（+%10/s）/ 矿场 %11　%12")
        .arg(s.stepNo)
        .arg(s.redAlive)
        .arg(s.redCost)
        .arg(s.redCash)
        .arg(s.redIncome)
        .arg(s.redMines)
        .arg(s.blueAlive)
        .arg(s.blueCost)
        .arg(s.blueCash)
        .arg(s.blueIncome)
        .arg(s.blueMines)
        .arg(status);
}
