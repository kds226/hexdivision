# 详细设计说明书

| 项 | 内容 |
|---|---|
| 文档编号 | HD-DLD-001 |
| 版本 | v0.2 |
| 状态 | 草稿 |
| 依据 | 《软件需求规格说明书》HD-SRS-001 v0.3、《概要设计说明书》HD-HLD-001 v0.2 |
| 编写日期 | 2026-12-14 |

## 1 引言

### 1.1 编写目的

把概要设计的 20 个模块细化到可直接编码的程度：数据类型、数据结构、关键算法、接口签名、
数据库表与通信报文。**重点是把被多方共用的数据结构定死**——快照、指令、型号参数三者的字段一旦变动，
界面、记录、联机三处都要改。

### 1.2 范围

覆盖一期全部模块（`domain/*`、`sim/*`、`core/log`、`net/*`、`hdapp3d` 的 `view/*` 与 `ui/*`）与二期预留接口
（`infra/recordstore`）。不含界面美术细节与部署说明。

### 1.3 引用

- 需求编号（`FR-*`、`NFR-*`、`CON-*`）直接引用，不复述内容。
- 工程规范 CONTRIBUTING.md：命名、注释、日志、异常处理约定。
- 本文标注的库函数均为 Qt 5.14 / C++17 标准库，不引入第三方依赖。

## 2 数据结构设计

### 2.1 选型依据

课程给出两条判据：**「说明哪里用继承、哪里用容器」**、**「容器用链表或动态数组按变动频率选」**。
本项目据此逐项判定，结论先列，理由随后。

判定维度三条：

1. **变动频率**：元素插入删除是否频繁、是否在中间位置发生；
2. **访问模式**：以遍历为主还是以按键查找为主；
3. **规模**：默认每方 20 个单元、障碍物少于 20 个、型号固定 31 个。

### 2.2 数据结构总表

| 用途 | 结构 | 查找 | 插入/删除 | 选择理由 |
|---|---|---|---|---|
| 在场单元集合 | 顺序表 `QVector<Unit*>` | O(n) 遍历 | 尾部 O(1)，中间 O(n) | 每步需全量遍历，顺序访问缓存友好；单元数量小且增删只在开局与阵亡时发生 |
| 单元 ID 索引 | 哈希表 `QHash<QString,int>` | 平均 O(1) | 平均 O(1) | 按 ID 定位单元（点选、指令、回放）用哈希表；值为单元在顺序表中的下标 |
| 型号参数表 | 静态数组 `std::array<ModelSpec,32>` | O(1) 下标 | 不可变 | 32 个型号在编译期确定，随机访问 |
| 型号名索引 | 哈希表 `QHash<QString,int>` | 平均 O(1) | 不可变 | 脚本按 `type+model` 字符串查表 |
| 待执行指令 | 队列 `QQueue<Command>` | — | 尾部 O(1) | 先进先出，按步号顺序执行 |
| 障碍物 | 顺序表 `QVector<Obstacle>` | O(n) | 不可变 | 数量少于 20，线性扫描即可 |
| 矿场 | 顺序表 `QVector<MineField>` | O(n) | 不可变 | 只有 3 处，每步按单元逐个求距离，n 极小 |
| 每局快照序列 | 顺序表 `QVector<Snapshot>` | O(1) 按步号 | 尾部 O(1) | 回放按步号随机访问，索引即步号 |
| 修正项链 | 顺序表 `QVector<DamageModifier*>` | O(n) 遍历 | 尾部 O(1) | 数量固定（默认 6 项），全量累加 |
| 寻路网格 | 位图 `std::vector<unsigned char>` | O(1) 下标 | 构建时一次写入 | 50×30 格，只存可通行位，缓存友好 |
| 单元路径 | 顺序表 `std::vector<Vec2>` | 顺序读取 | 尾部 O(1) | 路径点按行进顺序使用，到达即前进下标 |
| AI 单位表 | 哈希表 `QHash<QString,AiOrder>` | 平均 O(1) | 平均 O(1) | 按单元 ID 查角色、散开点、决策节拍 |

### 2.3 继承与容器的分工

课程示例的层次是「基类 → 兵种 → 型号」。本项目照此建模，并明确**继承只用于分类，容器只用于聚合**：

| 层面 | 承担者 | 说明 |
|---|---|---|
| 分类 | 类继承 `Troops` → `Army`/`Airforce` → 10 个武器类型 → 具体型号 | 表达"是什么"，决定属性表与行为差异 |
| 聚合 | 容器 `QVector`、`QHash` | 表达"有哪些"，负责存储与检索 |

**不用继承表达聚合**（如不做 `class UnitList : public Unit`），**不用容器表达分类**（如不做
`QVector<Unit>` 里塞 `type` 字段再 `switch`）。越过这条边界，多态即退化成分支判断。

### 2.4 为什么不用链表

课件的判据是「按变动频率选」。本项目单元集合的变动只发生在两处：开局按脚本批量插入、单元阵亡时删除。
每步的 20 个元素全量遍历一次，删除用 `std::remove_if` 一趟压缩，顺序表的实际表现优于链表
（连续内存、无指针跳转、无逐节点释放）。

**切换条件**：若单元规模上升到数百，且每步有大量中间位置插入删除，则把在场单元集合换为双向链表，
单次删除由 O(n) 降为 O(1)。ID 索引保持哈希表不变，值改为链表迭代器。

链表在本项目中用于**已结束推演的历史局列表**：局数增长不可预知，只在头部插入、按时间倒序遍历，
不需要随机访问，符合链表的适用条件。

## 3 公共数据定义

三个被多方共用的结构在本文定死。字段变更须同步修改界面、记录、联机三处。

### 3.1 基本类型与单位约定

| 概念 | 类型 | 单位 | 说明 |
|---|---|---|---|
| 位置 | `struct Vec2 { double x, y; }`（定义在 `domain/geometry.h`） | 长度单位 | 原点在战场左上角，x 向右、y 向下 |
| 方向 | `double heading` | 度 | 0 为 +x 方向，顺时针为正 |
| 速度 | `double speed` | 长度单位/步 | 每步移动的距离 |
| 射程、视野 | `double` | 长度单位 | 与位置同一量纲 |
| 时间 | 步 `int stepNo` | 步 | 步长由想定给定，默认 50 毫秒/步 |
| 生命值、弹药 | `int` | — | 整数，不出现小数 |

**步长与速度的关系**：默认 50 毫秒/步，即每秒 20 步。中型坦克初始速度 2.0 长度单位/步，
跨越 2000 长度的战场需 1000 步（50 秒）。

### 3.2 型号参数 `ModelSpec`

| 字段 | 类型 | 说明 |
|---|---|---|
| `type` | `QString` | 武器类型标识，如 `tank` |
| `model` | `QString` | 型号标识，如 `medium` |
| `name` | `QString` | 界面显示名，如「中型坦克」 |
| `cost` | `int` | 造价 |
| `maxHp` | `int` | 初始生命值 |
| `maxSpeed` | `double` | 初始速度 |
| `attack` | `int` | 攻击力；0 表示不参与攻击 |
| `defense` | `int` | 防御力 |
| `range` | `double` | 射程；0 表示不攻击 |
| `maxAmmo` | `int` | 弹药上限；0 表示不消耗弹药 |
| `sight` | `double` | 视野半径 |
| `kind` | `AttackKind` | `Direct` 直射 / `Indirect` 曲射 / `None` 不攻击 |
| `domain` | `UnitDomain` | `Ground` 地面 / `Air` 空中 |

`ModelSpec` 是**不可变值对象**：只在型号表中存在一份，单元持有其指针，不复制、不修改。

**关于武器的组织**：课程示例把「型号」与「武器类型」画成组合关系（如 99A 组合火炮）。
本项目把武器的可测参数（射程、攻击力、攻击方式、弹种）**展平进型号参数表**，不单设武器类。
理由是三价的：一是每个型号只配一种武器，不存在一型号多武器的情况；
二是武器没有独立的生命周期与状态，无法成为独立对象的候选；
三是展平后型号查表一次到位，不必再解一层引用。
若将来出现「一个型号可挂多种武器、按目标切换」的需求，再把武器抽出为独立类，届时只改本模块。

### 3.3 状态快照 `Snapshot`

界面渲染、SQLite 记录、网络广播三方共用，是全系统最关键的共享结构。

| 字段 | 类型 | 说明 |
|---|---|---|
| `stepNo` | `int` | 步序号，开局为 0 |
| `elapsedMs` | `qint64` | 本局已运行毫秒数 |
| `units` | `QVector<UnitSnapshot>` | 在场单元快照，**按单元 ID 升序排列**，保证渲染与序列化顺序确定 |
| `redAlive` / `blueAlive` | `int` | 双方在场单元数 |
| `redCost` / `blueCost` | `int` | 双方剩余造价（阵亡单元不计） |
| `finished` | `bool` | 是否已分胜负 |
| `result` | `Result` | `None` / `RedWin` / `BlueWin` / `Draw` |

`UnitSnapshot` 字段：

| 字段 | 类型 | 说明 |
|---|---|---|
| `id` | `QString` | 单元编号 |
| `type` / `model` | `QString` | 型号标识，渲染时据此取显示名与图标 |
| `side` | `Side` | `Red` / `Blue` |
| `pos` | `Vec2` | 位置 |
| `speed` | `double` | 当前速度（已随生命值折减） |
| `heading` | `double` | 当前方向 |
| `hp` / `maxHp` | `int` | 生命值 |
| `ammo` / `maxAmmo` | `int` | 弹药 |
| `targetId` | `QString` | 当前索敌目标；空串表示无目标 |
| `targetX` / `targetY` | `double` | 目标位置；目标不在渲染表时仍能画弹道 |
| `hasTargetPos` | `bool` | 是否带有效目标位置 |
| `state` | `UnitState` | `Waiting` / `Moving` / `Engaging` / `Stopped` / `Dead` |
| `deathCause` | `DeathCause` | 失效原因，仅 `Dead` 时有值；状态报告据此说明「为什么没了」 |
| `spawnStep` | `int` | 上场步号 |
| `shotsFired` | `int` | 累计开火次数，渲染层据此触发开火特效 |

**快照必须是不可变值语义**：跨线程传递时不加锁，界面与网络层各自持有一份副本。

### 3.4 指令 `Command`

| 字段 | 类型 | 说明 |
|---|---|---|
| `side` | `Side` | 下达方 |
| `unitId` | `QString` | 目标单元 |
| `type` | `CmdType` | `SetHeading` / `SetTarget` / `Hold` / `ClearOverride` |
| `heading` | `double` | 仅 `SetHeading` 使用 |
| `targetId` | `QString` | 仅 `SetTarget` 使用 |
| `id` | `QString` | 指令标识，由下达方生成，用于匹配回执 |

指令是**人对自动索敌的覆盖**：不指令则按自动索敌交战，一旦 `SetTarget` 则优先该目标，
目标失效、脱离射程或视线不畅时自动退回自动索敌；`ClearOverride` 清除覆盖。
`Hold` 使单元不位移但仍可交战，改向或清除覆盖即解除。

**生效时机**：指令不带生效步号。提交时立即校验，通过后入队，在**下一步开头**应用，
早于投放与推进，因此本步即可生效。生效步号由回执告知。

**指令执行有回执**。每条指令携带 `id`，执行方回一条结果：

| 回执字段 | 含义 |
|---|---|
| `id` | 与指令的 `id` 对应 |
| `appliedStep` | 实际生效的步号；未生效时为空 |
| `accepted` | 是否执行 |
| `reason` | 未执行的原因：单元已失效 / 越权 / 目标不可见 / 目标已在射程外 |

回执让界面能告诉用户「这条指令到底生效没有」，而不是发出去就没了；联机时客户端也据此确认。
来源：参考项目 `Command-Control-Simulation` 的 `on_command_completed(command_id, success)`。

### 3.5 枚举约定

| 枚举 | 取值 | 用途 |
|---|---|---|
| `Side` | `Red`、`Blue` | 阵营；红方在左上角、蓝方在右下角 |
| `UnitState` | `Waiting`、`Moving`、`Engaging`、`Stopped`、`Dead` | 单元状态机 |
| `AttackKind` | `Direct`、`Indirect`、`None` | 直射需视线通畅，曲射不要求 |
| `UnitDomain` | `Ground`、`Air` | 空中单元越障；防空武器只打空中目标 |
| `RunState` | `Idle`、`Running`、`Paused`、`Finished` | 推演运行状态 |
| `DeathCause` | `None`、`Destroyed`、`OutOfBounds`、`Retired` | 失效原因：被击毁 / 越界后滞留 / 按想定撤出 |
| `Result` | `None`、`RedWin`、`BlueWin`、`Draw` | 结局 |

### 3.6 纯几何接口

几何运算集中为 `domain/geometry`，全部是**无状态纯函数**，只依赖标准库数学函数，不引用任何业务头文件。
按课程第 2 章第 15 页的示例组织：距离计算与范围判断各自独立，互不依赖。

| 函数 | 语义 | 复杂度 |
|---|---|---|
| `double distanceSquared(Vec2 a, Vec2 b)` | 两点距离的平方 | O(1) |
| `bool withinRange(Vec2 a, Vec2 b, double range)` | 两点距离是否不超过 `range`，内部比较平方值 | O(1) |
| `bool rectContains(Rect r, Vec2 p)` | 点是否在轴对齐矩形内 | O(1) |
| `bool segmentHitsRect(Vec2 a, Vec2 b, Rect r)` | 线段是否穿过轴对齐矩形 | O(1) |

**全程不开方**：射程与视野判定一律比较平方值，避免每步对每个候选目标做开方运算。

## 4 领域层详细设计

### 4.1 `domain/weapon`

型号表是**编译期常量数组**，按下标与哈希表两条路径访问。

| 内容 | 实现 |
|---|---|
| 32 个型号参数 | `static const std::array<ModelSpec,32> kModels` |
| 型号名索引 | `static QHash<QString,int> kIndex`，键为 `type + "/" + model` |
| 查表接口 | `const ModelSpec* find(const QString& type, const QString& model)` |
| 枚举接口 | `QStringList types()`、`QStringList modelsOf(const QString& type)` |

`WeaponRegistry::create()` 是**工厂方法**：按「类型 + 型号」创建对应的具体型号对象，返回 `Troops` 基类指针。
上层不出现型号 `switch`。新增型号只加类与一条表项，不改既有代码（NFR-MAINT-01）。

攻击入口为 `Troops::fight(const AttackRequest&)`，返回 `AttackOutcome`（是否开火、基础伤害、未开火原因）：

| 类 | `fight()` 规则 |
|---|---|
| `Army`（陆军） | 前置判定通过后，直射型号要求视线通畅；曲射型号不判视线 |
| `Airforce`（空军） | 前置判定通过即开火；越障飞行，不做地形视线判定 |

前置判定（`basicFight()`）依次检查：是否参战、目标是否有效、剩余弹药、目标领域、射程。这些是军种层共用的规则；
差异只在军种层的覆盖里。攻击最终仍由 `CombatResolver::resolve()` 结算修正链与随机系数，`fight()` 只决定"能不能打、打多少基础伤害"。

### 4.2 `domain/unit`

武器按四层继承组织（对应课程第 3 章 p26 的武器指控系统示例），行为差异靠虚函数而非分支。

| 层次 | 类 | 职责 |
|---|---|---|
| 顶层基类 | `Troops`（抽象） | 声明 `spec()`、`fight()` 与四类行为判定，`fight()` 为纯虚函数 |
| 军种 | `Army`、`Airforce`（均可实例化派生） | 覆盖 `fight()`：陆军判视线，空军越障不判 |
| 类型 | `Tank`、`Artillery`、`Aircraft` 等 10 个 | 定义该类共有的行为模板（直射/曲射、对空、越障） |
| 型号 | `TankLight`、`TankMedium` 等 30 个 | 只提供型号标识，参数取自型号表 |

`Unit` 持有 `const Troops*`，调用 `weapon()->fight(req)` 时按实际型号动态派发到
`Army` 或 `Airforce` 的实现，型号层不重复写攻击逻辑。

**速度随生命值折减**（FR-MOVE-04）：

```
currentSpeed = maxSpeed * (0.5 + 0.5 * hp / maxHp)
```

生命值满时为初始速度，归零时降为一半。折减系数在每次 `update()` 前重算，不缓存。

**状态机迁移**：

| 当前 | 事件 | 迁移到 |
|---|---|---|
| `Waiting` | 到达上场步号 | `Moving` |
| `Moving` | 射程内出现可见敌方且弹药大于 0 | `Engaging` |
| `Engaging` | 目标失效或脱离射程 | `Moving` |
| `Moving` | 遇障碍或到达边界 | `Stopped` |
| `Stopped` | 方向被改变 | `Moving` |
| 任意活动态 | 生命值小于等于 0 | `Dead` |

`update(double dt)` 固定「算当前速度 → 按方向位移 → 判定阻挡并截断」三步骨架；攻击行为不放在 `Unit` 内，而由 `Troops::fight()` 与基类的行为判定虚函数提供。

**路径跟随**：Unit 增加 `std::vector<Vec2> m_path`、路径下标与 `m_hasPath`。设置路径时同时记录最终目标；
每步优先朝当前路径点转向与前进，到达阈值后推进下标，全部到达后清空路径并转入待命。
没有路径时退回原有的「朝 MoveTo 目标直接行驶」分支，再被阻挡时使用局部避障。



### 4.3 `domain/battlefield`

| 接口 | 说明 |
|---|---|
| `bool isInOwnHalf(Side, Vec2)` | 红方 `x < width/2`，蓝方 `x > width/2` |
| `bool blocked(Vec2)` | 点落在任一障碍物矩形内即被阻挡 |
| `bool blockedSegment(Vec2 a, Vec2 b)` | 对每个障碍物调用 `geometry::segmentHitsRect`，任一命中即阻挡 |
| `bool inDenseForest(Vec2)` | 点落在任一密林圆形区域内 |
| `setForestZones(QVector<ForestZone>)` | 注册密林圆形区域，推演与渲染共用同一组数据 |
| `Vec2 toPixel(Vec2)` / `Vec2 fromPixel(Vec2)` | 战场坐标与像素坐标互换 |

**像素换算**：视图维护 `double scale`（像素/长度单位）与 `Vec2 origin`（平移量），
`toPixel(p) = (p - origin) * scale`。缩放时保持鼠标位置对应的战场点不变。

本模块只做「战场语义」判定，几何计算一律委托 `domain/geometry`，自身不含求交算法。

### 4.4 `domain/targeting`

索敌规则（FR-COMBAT-01、FR-COMBAT-02）：射程内、可见、最近的敌方有效单元。

| 步骤 | 判定 |
|---|---|
| 1 | 跳过同阵营、非活动态、未到上场步号的单元 |
| 2 | 目标领域与自身攻击方式兼容：防空只打空中，其余默认打地面 |
| 3 | 调用 `geometry::withinRange` 判定是否在射程内（内部比较平方值，不开方） |
| 4 | 直射武器额外要求 `battlefield::blockedSegment` 为假（视线通畅）；曲射不要求 |
| 5 | 取 `geometry::distanceSquared` 最小者；相等时取 ID 字典序较小者，保证结果确定 |

**复杂度**：单元数 n 时单次索敌 O(n)，一步内全部单元索敌 O(n²)。默认 n=20，即每步 400 次比较，
可忽略。若规模上升，可引入网格桶分区，把候选集限定在目标所在格及相邻格。

**视野的解耦**：视野判定以回调方式传入，一期恒返回可见，二期接真实视野时只替换回调，
本模块不改。

### 4.5 `domain/combat`

伤害计算按固定顺序执行，顺序不可调换。

| 步骤 | 计算 |
|---|---|
| 1 | 攻方强度 = 攻方型号攻击力 + Σ 修正项链 |
| 2 | 守方强度 = 守方型号防御力 + Σ 修正项链 |
| 3 | 强度差 `d = 攻方强度 - 守方强度` |
| 4 | 基础伤害 = 攻方型号攻击力 |
| 5 | 随机系数 = 播撒于 `[0.75, 1.25]` 的均匀随机数 |
| 6 | 伤害 = `round(基础伤害 * exp(d / 25.0) * 随机系数)` |
| 7 | 结果夹取到 `[0, 守方当前生命值]`，并扣减守方生命值 |

**修正项链的累加顺序**固定为：型号基础 → 克制关系 → 地形与工事 → 侧翼 → 失血 → 干扰。
顺序固定是为了让同一局势每次都算出同样的修正明细，便于解释与复盘。

**可解释性**：`resolve()` 除返回伤害值外，同时返回每条修正项的名称与数值，界面据此展示
「为什么打出这个数」，对应需求的「事后可解释」（FR-COMBAT-06）。

**随机数的归属与确定性**：随机数发生器由 `StepRunner` **持有实例**并逐局播种，**不使用全局实例**
——全局随机会构成公共耦合，多个模块共用同一状态，既破坏可测性也破坏可复现性。
同一脚本、同一指令序列、同一种子必须得到同一结果（NFR-REL-01）。

## 5 推演层详细设计

### 5.1 `sim/steprunner`

一步的执行序列固定为五段，顺序不可调换。应用待执行指令发生在五段之前：

| 段 | 动作 |
|---|---|
| 0 | 应用上一步积压的指令，回执记录生效步号 |
| 1 | 投放在本步到场的单元（`Waiting` → `Moving`） |
| 2 | 逐个单元执行推进：更新速度、位移、阻挡截断 |
| 3 | 逐个单元执行索敌，写入 `targetId` |
| 4 | 对锁定目标的单元执行裁决：扣弹药、算伤害、扣生命值 |
| 4.5 | 结算矿场收入：统计停在矿场内的采矿车，按每秒 4 金折成每步 1 金 |
| 5 | 清理生命值归零的单元，更新统计，产出快照并广播 |

**执行顺序对结果的影响**：第 2 段全部推进完成后再进入第 3 段索敌，避免「先动的单位先看到目标」
造成的顺序偏差。这条是确定性的前提。

**单一节拍驱动**：全局只有一个定时器触发 `step()`，不在模块内另设定时器。
参考项目 `Tanks` 用两个定时器分别驱动移动（450 毫秒）与射击（550 毫秒），两者不同步，
会出现「移动了但本步没射击」的中间态。本系统每步必须整体推进、产出统一快照，因此只用一个节拍。

**运行状态机**：`Idle` → `Running` ⇄ `Paused` → `Finished`；任意态可 `reset()` 回 `Idle`。

**停止的时机**：主线程置停止标志后，推演线程在**步边界**检查并退出，保证不会停在半步中间（FR-CONC-04）。

### 5.2 `sim/scriptloader`

加载分三步，任一步失败即整体拒绝，原战场状态不变。

| 步 | 校验内容 | 失败提示 |
|---|---|---|
| 1 | JSON 语法、必填字段 | 行号与缺失字段名 |
| 2 | 型号标识存在 | 未知型号名并列出可用型号 |
| 3 | 位置在本方半场、造价不超上限 | 单元标识、实际坐标或造价、上限值 |

**两层校验的顺序**：先逐条校验单元（语法与型号），再汇总校验全局约束（造价）。这样造价校验
能给出准确的双方总额，而不是在第一个超额单元处中断。

### 5.3 `nav/navgrid`

把战场离散为 40 单位的方格（默认 50×30），障碍矩形按单位半径膨胀后标记为不可通行。

| 项 | 设计 |
|---|---|
| 构建 | 遍历 `Battlefield::obstacles()`，把膨胀矩形覆盖的格子置 1；越界格子视为不可通行 |
| 搜索 | A*，八邻域；代价 1 / √2；启发式取 octile 距离；斜向移动要求两个正交邻格均可通行，禁止穿墙角 |
| 平滑 | 从当前点向后找最远可直达（`blockedSegment`）的路径点，删除冗余拐点 |
| 失败 | 返回空；调用方退回直接 MoveTo 与局部避障 |
| 起终点 | 若落在障碍格，向周围 6 格内找最近可通行格 |

### 5.4 战术 AI

`StepRunner` 持 `QHash<QString, AiOrder>`，每步在推进前更新：

| 字段 | 含义 |
|---|---|
| role | 0 固定（火炮/雷达）、1 前压（坦克/装甲/飞机）、2 跟随（步兵/工兵/反坦克/防空） |
| scout / fx / fy | 当前散开或探图目标、本方进攻方向 |
| playerControlled | 玩家下达过指令后置位，AI 不再干预 |
| nextDecision | 下次允许重新下达移动指令的步号，避免每步重算路径 |

规则：开局按垂直进攻方向横向散开；到达后停留若干步，再沿进攻方向推进 150 单位；视野 420 内
发现可见敌人后，前压/跟随类单位接近到射程 85% 内，固定类保持原地。玩家指令优先于 AI。

### 5.5 `sim/crowdprobe`

单元与单元之间的占位碰撞。**不复用寻路网格**，也不给 `Unit` 增加邻居参数：
`CrowdProbe` 实现 `TerrainProbe`，把「地形阻挡」与「他人占位」合成一次查询，`StepRunner::phaseMove()`
每步构造一次占位名单，再逐个单元注入 `Unit::update()`。原有的 ±35°/±70°/±100°/±140° 局部避障
因此自动同时绕开人群，不必改推进算法。

| 接口 | 签名 | 说明 |
|---|---|---|
| 构造 | `CrowdProbe(const Battlefield &, const std::vector<const Unit *> &units, const Unit &self)` | 只读引用，不持有所有权 |
| 查询 | `bool blocked(const Vec2 &) const override` | 地形为真即真；空中单元直接为假 |
| 占位判定 | `static bool occupies(const Unit &)` | 存活、非 `Waiting`、且 `!ignoresObstacles()` |

常数：`kUnitRadius = 18.0`，两单元可接近到圆心距 36。

| 情形 | 处理 | 理由 |
|---|---|---|
| 生命周期未到（`Waiting`） | 不占位 | 后续波次不会把自己人卡在出生点 |
| 已失效（`Dead`） | 立刻不占位 | 对应需求「生命值归零即失去进攻和阻挡能力」 |
| 空中单元（`ignoresObstacles()`） | 双向都不占位 | 越障飞行，不与地面车辆争道 |
| 起步就重叠（部署或脚本叠放） | 不互相阻挡，允许滑出 | 否则两个重叠单元永久僵死 |

复杂度：每次查询 O(在场上限)，单步 O(单元数²)，在每方 6–20 单元规模下可忽略。

### 5.6 经济与矿场

金钱只有两份，红蓝各一个 `double`，放在 `StepRunner` 里，不另设模块：收入是每步加一个
定值，投送是一次「查表 + 校验 + 造单元」，都不需要独立的状态机。

| 接口 | 签名 | 说明 |
|---|---|---|
| 起始金钱 | `void setStartingCash(int red, int blue)` | 开战时由表现层传入部署后的余款 |
| 查询 | `int cash(Side) const` / `int incomePerSecond(Side) const` | 前者向下取整，后者给界面显示 |
| 投送 | `ReinforcementResult requestReinforcement(Side, type, model, const Vec2 &pos)` | 成功才扣钱；失败只返回原因，不改变状态 |

**收入换算**：题面以「每秒」为单位，推演以「步」为节拍。界面定时器 250 毫秒一步，
故 `kStepsPerSecond = 4.0`、`kMineIncomePerSecond = 4`，每步每辆采矿车实际进账 1 金
（`kIncomePerMinerPerStep = 4 / 4 = 1`）。收入放在第 4.5 段（推进之后）而不是第 6 段之后，
避免「本步刚开进场就立刻产金」的一步偏差。

| 校验顺序 | 条件 | 拒绝理由 |
|---|---|---|
| 1 | 推演未结束、存在装载结果 | 推演已结束，无法投送增援 |
| 2 | `type/model` 在型号表中 | 未知型号 |
| 3 | `cash >= spec.cost` | 金钱不足（需要 N，现有 M） |
| 4 | 落点在战场矩形内 | 落点越界 |
| 5 | 落点在本方半场 | 只能投放到本方半场 |
| 6 | 落点无地形障碍 | 投放点有障碍物 |

通过后走与脚本装载同一条路：复用 `m_weapons` 里的型号实例（同型号共用一个 `Troops` 对象），
经 `spawnUnit()` 造 `Unit` 并入 `m_units`，同时注册 AI 分档（火炮/雷达固定，其余跟随），
最后扣 `spec.cost`。这样增援单元的推进、索敌、交战与开局单元完全同构，没有第二套逻辑。

**矿场**：`MineField{center, radius}` 存在 `Battlefield` 里，`isInMineField()` 用
`geometry::withinRange` 判定；三处默认位置（2000×2000 坐标系下的 (1800,200)、(200,1800)、
(1000,1000)，半径同为 100）由表现层的 `registerMapMines()` 注册，领域层不感知地图长相。
三处都落在「红方左上角—蓝方右下角」这条对角线的中垂线（x + y = 2000）上，因此红蓝双方到任一
矿场的直线距离完全相同（1811 / 1811 / 1414），不存在「谁家的矿场」。

**开采与争夺**：`incomePerSecond(side)` 逐个矿场结算——先数该场里的红、蓝采矿车数量：
`if (redMiners > 0 && blueMiners > 0) continue;`（同一矿场绝不允许双方同时开采），否则只给
在场一方 `miners × 4` 金/秒。`accrueIncome()` 每步进账 `income / 4`（4 步 = 1 秒）。
战报里的「矿场数」= 有本方采矿车且没有对方采矿车的矿场数（`Snapshot::redMines/blueMines`）。

**采矿车的取舍**：`runAi()` 里采矿车单走一段，优先级是「活着 → 独占一处 → 圈外待命」：

| 情形 | 行为 |
|---|---|
| 敌兵进入 140 | 撤回本方角（红 (160,160)，蓝 (1840,1840)） |
| 已在某矿场内且无敌方采矿车 | `setHolding(true)` 驻留开采 |
| 场内出现对方采矿车 | 30 步后改投别处，绝不与对方同场 |
| 目标矿场不安全（对方车在场，或敌兵压到半径 + 60） | 跳过不选 |
| 三处都不安全 | 退到最顺路那处矿场的圈外（半径 + 70）待命，每 40 步重算一次 |

**战斗单位的争夺策略**：`runAi()` 开头先统计三处矿场的红蓝车辆/战斗单位数，得到
`redOwned/blueOwned`；每个单位取 `defending = 己方占矿数 >= 对方占矿数`，再用打分函数
`scoreMine()` 选目标矿场：

```
score = 直线距离
      + 900 × 敌方采矿车数     // 有敌车的场子基本等于放弃
      + 160 × 敌方战斗单位数   // 守备越弱越值得抢
      + 1200（双方都有车，进去也挖不出钱）
      + 防御 ? (己方有车 ? -600 : +400) : 0
```

防御态去守「己方有车」的矿场，进攻态扑「近且守备弱」的矿场；到 200 以内停下驻守。
没有矿场时这段逻辑不生效，行为与本轮改动前一致（`tst_steprunner` 的既有断言全部保持不变）。

**AI 花钱**：`aiSpendCash()` 在 `runAi()` 末尾调用。己方单位少于 9 且现金 ≥ 220 时，按
「中型坦克 → 便携反坦克 → 步枪兵 → 重型坦克」（每 200 步轮换）的顺序在本方角上找一个空位补兵；
如果家里已经没有采矿车，则优先补车（造价 140），保证现金流不会因为一次伏击就断掉。

**经济开关**：经济系统可以整体关闭，供只想看战术对抗的演示使用。开关只有一个布尔量
`StepRunner::m_economy`，经 `setEconomyEnabled(bool)` 设置，默认开启，四类行为一起让路：

| 被关掉的东西 | 位置 | 关闭后的表现 |
|---|---|---|
| 矿场收入 | `incomePerSecond()` / `accrueIncome()` | 恒返回 0，一步都不进账 |
| 占矿统计 | `snapshot()` | 循环改用空列表，`redMines/blueMines` 恒 0 |
| 增援投送 | `requestReinforcement()` | 直接拒绝，理由「经济系统已关闭，无法投送增援」，不扣钱 |
| AI 采买与抢矿 | `aiSpendCash()` / `runAi()` | 采买直接返回；采矿车与战斗单位都不再为矿场行动，回到按角色推进的旧路线 |

钱本身不被清空：现有余额仍在，只是既不增长也花不出去，重新打开后从那一刻继续结算，
因此中途切换不需要重启推演。想定可在 JSON 顶层写 `"economy": false` 指定默认关（缺省为开，
老想定不受影响）；界面顶栏「经济 开 / 关」按钮与命令行 `--noeconomy` 都是同一入口，
按钮状态永远等于「想定允许 且 玩家没关」，想定写死 false 时点按钮也不会打开。

## 6 基础层详细设计

### 6.1 `core/log`

| 级别 | 用途 |
|---|---|
| `DEBUG` | 每步推进的中间量，默认关闭 |
| `INFO` | 推演开始与结束、裁决结果、胜负判定 |
| `WARN` | 越权指令、脚本字段缺失但可用默认值、网络重连 |
| `ERROR` | 脚本加载失败、数据库不可写、端口占用 |

格式：`时间 级别 [模块] 消息`。默认输出到标准错误，可通过命令行参数 `--log-file` 写入文件。
交战裁决、机动消耗、视野判定必须输出可追溯日志（工程规范 §4.7）。

### 6.2 `infra/recordstore`（二期）

三张表，`snapshot.payload` 与 `unit_state` 存在冗余：前者用于整局回放，后者用于按单元查轨迹。

```sql
CREATE TABLE run (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  started_at  TEXT    NOT NULL,
  result      TEXT    NOT NULL,
  steps       INTEGER NOT NULL
);
CREATE TABLE snapshot (
  run_id  INTEGER NOT NULL REFERENCES run(id),
  step_no INTEGER NOT NULL,
  payload TEXT    NOT NULL,
  PRIMARY KEY (run_id, step_no)
);
CREATE TABLE unit_state (
  run_id  INTEGER NOT NULL,
  step_no INTEGER NOT NULL,
  unit_id TEXT    NOT NULL,
  x       REAL,
  y       REAL,
  hp      INTEGER,
  ammo    INTEGER,
  PRIMARY KEY (run_id, step_no, unit_id)
);
```

索引：`snapshot(run_id, step_no)` 主键已覆盖按局按步查询；`unit_state` 另建
`idx_unit_state_unit(run_id, unit_id, step_no)` 支持查单个单元的轨迹。

### 6.3 `net/protocol`

消息以「4 字节长度前缀 + JSON 正文」封装。JSON 的键为英文，值按第 3 节的结构序列化。

| 消息 | 方向 | 主要字段 |
|---|---|---|
| `Hello` | 客户端 → 主机 | `side` |
| `Welcome` | 主机 → 客户端 | `accepted`、`reason` |
| `Snapshot` | 主机 → 客户端 | `stepNo`、`units`、四项统计、`finished`、`result` |
| `Command` | 客户端 → 主机 | 指令各字段 |
| `Ack` | 主机 → 客户端 | `id`、`accepted`、`appliedStep`、`reason` |
| `Bye` | 双向 | — |

信封统一带 `type` 与 `version`，因此各消息正文不重复版本字段。

**版本校验**：解析层不因版本不符丢帧，握手时比较 `version` 与主机版本，不一致则回
`Welcome(accepted=false, reason)` 后断开。把检查放在握手而非解析层，是为了给出明确提示，
否则表现为「连得上但没有响应」。

**越权拦截**：主机在握手时登记每个连接的阵营，此后该连接发来的指令阵营必须与登记一致，
不一致则回 `Ack(accepted=false, reason="越权指令")` 并丢弃。**不信任指令自带的阵营字段。**

**完整性**：正文 JSON 之外不额外加校验和；TCP 本身保证字节完整性。若需防篡改，二期在正文外
追加 SHA-256 摘要（FR-NET-08）。

### 6.4 `net/server`

| 职责 | 实现 |
|---|---|
| 监听 | `QTcpServer::listen(QHostAddress::Any, port)` |
| 客户端管理 | `QHash<QTcpSocket*, ClientState>`，记录阵营与握手状态 |
| 广播快照 | 每步结束后对全部已握手客户端发送 `Snapshot` |
| 指令接收 | 解析后校验阵营归属，越权则回 `Ack(rejected)` 并记 `WARN` |
| 断线处理 | 移除该客户端，主机继续推演（FR-NET-05） |

**不做线程**：`QTcpSocket` 是异步非阻塞的，跑在主线程事件循环；快照广播与界面渲染在同一线程，
不会并发访问快照。

### 6.5 `net/client`

| 职责 | 实现 |
|---|---|
| 连接 | `QTcpSocket::connectToHost`，握手超时 5 秒 |
| 上行指令 | 用户操作转 `Command` 发出，等 `Ack` 确认后方可再发同类指令 |
| 下行快照 | 收到后替换本地快照并触发界面重绘 |
| 步号校验 | 期望步号与实际不符则提示并中止同步（FR-NET-06） |
| 断线 | 提示重连，不保存本地推演状态（客户端不计算） |

## 7 表现层详细设计

### 7.1 窗口与视图结构

QWidget 主窗口默认 1600×860，启动时先显示 1280×800 封面；点「单人模拟」后进入主窗口。

| 区域 | 位置 | 说明 |
|---|---|---|
| 顶栏 | 上方两行 | 开始/单步/重置/迷雾/经济；选择阵容/部署/清空/示例/导出/联机 |
| 左列 | 左侧 | 部署入口与 8 大类 22 型号 |
| 战场视图 | 中部 | QOpenGLWidget，占剩余空间 |
| 右侧面板 | 右侧 | 单位卡、小地图、任务卡、目标与覆盖指令 |
| 战报 | 底部 | 最近若干步状态与交战日志 |

窗口缩放时顶栏与战报高度固定，战场自适应剩余空间；小地图按战场比例绘制。

### 7.2 渲染管线

渲染全部在 view/scene 的 BattleView 中完成，OpenGL 3.3 core，正交等距相机。
模型统一为 MeshData，实例数据 8 个 float（位置 xyz、偏航、缩放、染色 rgb）。
drawMesh() 只上传实例缓冲并绘制，不绑定着色器，因此可在阴影、主场景两套 program 下复用。

每帧绘制顺序：

1. 更新单位插值、炮塔角、后坐、步兵步态与粒子；
2. drawShadowPass()：2048² 深度纹理，画地形、植被、建筑、单位、残骸；
3. 绑定 RGBA16F 场景 FBO，画天空、地形、水面、道具、单位、残骸、粒子、3D 弹道；
4. drawPost()：亮部提取、两次高斯模糊、ACES 合成、FXAA-lite、暗角、颗粒；
5. 切回默认 FBO，画 2D 叠层（小地图标记、部署格、选择框、交战连线、选中环）。

阴影采样用 3×3 PCF，法线偏移 0.85、深度偏移 0.0009；光源相机放在太阳一侧。
后期参数集中在 drawPost()，曝光 1.12、bloom 0.85、亮部阈值 0.95。

### 7.3 程序化载具

载具在 scene.cpp 的「程序化载具」段生成，不加载外部 OBJ：

- VBuild：顶点 9 float（位置、法线、颜色）+ 索引；提供 plate、chamfer、cyl、quad 等基元；
- Rig：记录炮塔转轴（pivotX/Y）与炮口位置（muzzleX/Y）；
- finishVehicle()：把车体/炮塔按同一包围盒归一化，最长边=1、XZ 居中、底面贴 y=0；
  炮塔只缩放不平移，实例绘制时再补转轴偏移；
- buildTank/buildApc/buildArtillery/buildMlrs/buildSam/buildRadar/buildSoldier 分别生成型号；
- 飞机/无人机仍由 loadObj 加载 OBJ。

绘制时车体与炮塔各一批实例：车体用单位位置与朝向，炮塔用 turretOrigin() 与 turretYaw，
后坐沿炮管向后偏移；阴影通道用同一批实例和轻量 shadow program。

### 7.4 步兵动画与残骸

步兵只有一块程序化网格，没有骨骼。顶点着色器接收每个步兵自己的 uniform：

| uniform | 含义 |
|---|---|
| uInfantry | 是否按步兵规则形变 |
| uWalk / uWalkAmp | 行走相位与幅度 |
| uDeath | 倒地进度 0–1 |
| uAim / uRecoilInf | 瞄准前倾与开火后坐 |

形变在模型空间完成：腿 y<0.45、手臂 y 0.50–0.85 且 |z|>0.12；左右两侧反相，行走时摆臂迈腿；
有目标时上身略前倾，开火时向后顿；死亡时绕脚底前倾倒地。

步兵不进普通残骸实例批，改为每个单位单独绘制，以便传各自的相位。阵亡后尸体保留 2.2 秒，
fall 进度在 updateWrecks 中推进，随后移除；残骸冒烟沿用现有粒子系统。

### 7.5 相机、输入与调试参数

- 相机：m_target + 方位角/俯角 + 正交缩放；yaw 默认 90°、pitch 38°；
- 缩放范围 10–170，滚轮缩放，Q/E 旋转 15°，方向键或拖拽平移；
- 选中：左键点选/框选；右键地面 MoveTo；小地图点击跳转；
- 调试：--camera x,y,zoom 固定机位截图；--hud/--shot 保存截图后退出；
- 场景提供 grab() 以便命令行截图。

### 7.6 信号槽连接

| 发送方 | 信号 | 接收方 | 槽 |
|---|---|---|---|
| StepRunner | snapshotReady(Snapshot) | BattleView | onSnapshot |
| StepRunner | snapshotReady(Snapshot) | ReportPanel | appendReport |
| StepRunner | finished(Result) | MainWindow | onFinished |
| BattleView | unitPicked(QString) | InfoPanel | showUnit |
| 控制按钮 | clicked | MainWindow | 对应控制槽 |
| InfoPanel | commandIssued(Command) | 本地 StepRunner 或 net/client | applyCommand |
| net/server | remoteCommand(Command) | StepRunner | enqueueCommand |

信号槽一律用函数指针语法；同一份界面代码服务单机与联机，MainWindow 启动时决定指令去向。

### 7.7 环境与战斗表现

环境生成在 view/terrain 与 view/scene：

- 树种选择：按高度与 fbm 噪声决定阔叶/针叶/枯树；森林区内按原密度，开阔地生成 3–6 棵一簇的小树林；
- 地面细节：makeGroundTex 生成 256² 可平铺纹理，世界着色器三平面采样；
- 远山与地图边缘：两圈山体 + 崖壁裙边，顶点色随距离变暗；
- 道具模型槽扩到 13 个（阔叶树、针叶树、枯树及原有道具）。

战斗表现的数据流：

Unit::consumeAmmo() 累加 m_shotsFired → Unit::snapshot() 写 UnitSnapshot.shotsFired →
StepRunner 快照 → net/protocol 序列化 → BattleView 的 SimUnit.shotsFired →
渲染层比较帧间增量，按 ModelSpec 的弹种参数排点射/齐射。

射速与补给在领域层：

- ModelSpec::fireInterval() 与 resupplySteps() 按型号返回步数；
- Unit::canFireAt()/noteFired() 控制射击间隔；
- Unit::tickResupply() 在弹药打空后按周期补满；
- StepRunner 的 phaseTarget/phaseResolve 调用以上接口，保持推演确定性。

调试参数：--seq PREFIX 连续保存 40 帧，用于抓炮口焰/命中瞬间；--camera 固定机位。

### 7.8 密林与侦察

密林区域由 `ForestZone` 描述（圆心 + 半径），与地形森林圆心一致。`StepRunner::phaseTarget` 每步计算
雷达/无人机对林内目标的探测集合，自动索敌候选与手动目标都先过该集合；非步兵单位不能锁定无人机。
渲染层在雷达探出林内目标时把树冠 alpha 降到 0.28，便于观察。

### 7.9 从参考项目看到但未采纳的做法

| 做法 | 出处 | 不采纳的理由 |
|---|---|---|
| 多目标锁定列表 | Fast-Combat-Simulation | 一期每单元只锁定一个目标已满足要求 |
| 把弹药建成独立飞行单元 | 同上 | 攻击即时结算；要建模飞行物还需弹道、拦截、飞行时间 |
| 位置与速度用分量存储 | 同上 | 二维平面、单元数少，脚本按速度+方向输入；将来规模扩大再改 |
| 六自由度姿态 | 同上 | 二维平面战场只需朝向角 |
| 自行实现观察者接口 | Command-Control-Simulation | Qt 信号槽即观察者，且属课程评分项 |
| 用字符串宏连接信号槽 | Tanks、TankBattle | 失去编译期检查 |

## 8 出错处理

| 场景 | 处理 |
|---|---|
| 脚本 JSON 语法错误 | 报行号与列号，拒绝加载 |
| 必填字段缺失 | 报字段名与所属单元，拒绝加载 |
| 型号标识不存在 | 报未知标识并列出可用型号，拒绝加载 |
| 位置越出本方半场 | 报单元标识与实际坐标，拒绝加载 |
| 造价超上限 | 报双方总额与上限，拒绝开局 |
| 推演中断线（主机侧） | 记 `WARN`，移除客户端，继续推演 |
| 推演中断线（客户端侧） | 提示已断开，界面禁用操作，不允许继续本地推演 |
| 协议版本不符 | 提示版本不一致并断开，不尝试兼容 |
| 数据库不可写 | 记 `ERROR`，推演继续，报告区提示记录失败 |

## 9 测试用例设计

用例按模块组织，`tests/` 下每个被测模块一个文件（概设 §3.4）。

| 模块 | 用例 | 预期 |
|---|---|---|
| `weapon` | 32 个型号全部可查；未知型号返回空 | 全部命中，未知返回 `nullptr` |
| `unit` | 生命值满、半、零三点的当前速度 | 分别为初始速度、0.75 倍、0.5 倍 |
| `battlefield` | 点在自身半场、对方半场、边界线上 | 前两者真，边界按红方归属 |
| `geometry` | 两点距离平方：同点、水平、对角 | 依次为 0、边长平方、2 倍边长平方 |
| `geometry` | 射程判定：边界值、略小、略大 | 边界判在射程内 |
| `geometry` | 线段穿过矩形、擦过顶点、完全在外 | 前两者为真，后者为假 |
| `battlefield` | 线段穿过障碍物、擦过顶点、完全在外 | 前两者判为阻挡 |
| `targeting` | 无目标、单目标、多目标取最近、距离相等取小 ID | 依次为无、该目标、最近者、小 ID 者 |
| `targeting` | 目标在射程外、弹药为零、目标已阵亡 | 均不选中 |
| `combat` | 攻守同值（强度差 0）、攻方强 10、守方强 10 | 系数分别约为 1、1.49、0.67 |
| `combat` | 伤害不使生命值为负 | 夹取到 0 |
| `scriptloader` | 合法脚本、缺字段、型号不存在、越半场、超造价 | 依次为通过、四类错误 |
| `steprunner` | 单步与连续推进到同一步 | 快照完全一致 |
| `steprunner` | 暂停后单步、恢复后连续 | 步号连续不跳 |
| `protocol` | 快照编解码往返 | 解码结果与原始快照逐字段相等 |
| `protocol` | 版本号不符 | 握手失败 |
| `nav/navgrid` | 直线上有/无障碍、目标四面封死 | 有解且不穿障碍；无解返回失败 |
| `steprunner` | 火炮固定、坦克散开推进、玩家指令接管 | 火炮不动；坦克离开出生点不冒进；接管后 AI 不再改路径 |
| `server` | 越权指令（红方客户端指挥蓝方单元） | 拒绝并回 `Ack(rejected)` |
