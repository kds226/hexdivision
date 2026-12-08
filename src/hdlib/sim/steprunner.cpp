#include "sim/steprunner.h"

#include "nav/navgrid.h"

#include <QDateTime>
#include <QUuid>
#include <QRandomGenerator>

#include <algorithm>

#include "domain/geometry.h"
#include "sim/crowdprobe.h"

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
}

StepRunner::~StepRunner() = default;

void StepRunner::setSeed(quint32 seed) {
    m_seed = seed;
    m_rng.seed(seed);
}

void StepRunner::setMaxSteps(int steps) {
    m_maxSteps = steps > 0 ? steps : 1;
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
        // spawnStep 为 0 表示开局即在场（需求文档附录 B），构造时就置为行进态
        if (s.spawnStep <= 0) {
            unit->activate();
        }
        m_units.push_back(std::move(unit));
    }
}

void StepRunner::reset() {
    m_stepNo = 0;
    m_finished = false;
    m_result = Result::None;
    m_state = RunState::Idle;
    m_rng.seed(m_seed);
    m_pending.clear();
    m_receipts.clear();
    buildUnits(m_script);
}

CommandReceipt StepRunner::submit(const Command &command) {
    CommandReceipt receipt;
    receipt.id = command.id;
    receipt.appliedStep = m_stepNo + 1;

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
        if (target->side() == command.side) {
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
        case CmdType::MoveTo: {
            const Vec2 goal{cmd.pointX, cmd.pointY};
            NavGrid grid(m_field, 40.0, 10.0);
            std::vector<Vec2> path;
            if (grid.findPath(unit->position(), goal, path) && !path.empty()) {
                unit->setPath(path, goal);
            } else {
                unit->setMoveTo(goal);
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
        const QString &type = u->spec().type;
        if (type == QLatin1String("artillery") || type == QLatin1String("radar")) {
            order.role = 0;
        } else if (type == QLatin1String("infantry") || type == QLatin1String("engineer")
                   || type == QLatin1String("atgm") || type == QLatin1String("antiair")) {
            order.role = 2;
        }
        const int idx = seen[side]++;
        const double lateral = (double(idx) - 1.5) * 70.0;
        const double depth = order.role == 1 ? len * 0.30 : (order.role == 2 ? len * 0.12 : 0.0);
        order.scout.x = u->position().x + fx * depth * 0.0 + rx * lateral;
        order.scout.y = u->position().y + fy * depth * 0.0 + ry * lateral;
        order.scout.x = qBound(60.0, order.scout.x, m_field.width() - 60.0);
        order.scout.y = qBound(60.0, order.scout.y, m_field.height() - 60.0);
        // 先横向散开，再按角色向前推进一段。
        order.scout.x += fx * depth;
        order.scout.y += fy * depth;
        order.scoutDone = (order.role == 0);
        order.fx = fx;
        order.fy = fy;

        m_ai.insert(u->id(), order);
        if (order.role == 0) {
            u->setHolding(true);
        }
    }
}

void StepRunner::issueNavMove(Unit *unit, const Vec2 &goal)
{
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
        if (order.playerControlled) continue;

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

        if (hasTarget) {
            const double dx = target->position().x - unit->position().x;
            const double dy = target->position().y - unit->position().y;
            const double dist = std::sqrt(dx * dx + dy * dy);
            if (order.role != 0 && dist > range * 0.85 && m_stepNo >= order.nextDecision) {
                issueNavMove(unit, target->position());
                order.nextDecision = m_stepNo + 45;
            }
            continue;
        }

        if (order.role == 0) { unit->setHolding(true); continue; }
        if (order.scoutDone) {
            // 到达散开位置后短暂停留，再沿进攻方向推进一段，形成边散开边探图的节奏。
            if (m_stepNo >= order.nextDecision) {
                Vec2 next{order.scout.x + order.fx * 150.0, order.scout.y + order.fy * 150.0};
                next.x = qBound(60.0, next.x, m_field.width() - 60.0);
                next.y = qBound(60.0, next.y, m_field.height() - 60.0);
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
    phaseTarget();
    phaseResolve();
    phaseCleanup();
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

    for (const std::unique_ptr<Unit> &u : m_units) {
        if (!u->isAlive()) {
            continue;
        }
        if (!u->weapon()->isCombatant() || u->ammo() <= 0) {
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
                geometry::withinRange(u->position(), picked->position(), u->spec().range) &&
                (!u->weapon()->requiresLineOfSight() ||
                 !m_field.blockedSegment(u->position(), picked->position()));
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

        if (target == nullptr) {
            target = TargetSelector::nearest(*u, raw, m_field, *m_visibility);
        }

        u->setTargetId(target != nullptr ? target->id() : QString());
        u->setEngaging(target != nullptr);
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

        const Damage damage = CombatResolver::resolve(*u, *target, m_chain, ctx);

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
        m_result = Result::Draw;
        if (m_log != nullptr) {
            m_log->info(QStringLiteral("step"),
                        QString::fromUtf8("到达最大步数 %1，判平局").arg(m_maxSteps));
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
        s.units.append(u->snapshot());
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
    return s;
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

    return QString::fromUtf8("第 %1 步　红方 %2 单元 / 造价 %3　蓝方 %4 单元 / 造价 %5　%6")
        .arg(s.stepNo)
        .arg(s.redAlive)
        .arg(s.redCost)
        .arg(s.blueAlive)
        .arg(s.blueCost)
        .arg(status);
}
