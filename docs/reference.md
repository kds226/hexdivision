# 调研参考材料

> 需求获取阶段的分析成果（文档分析法）。正式结论以《软件需求规格说明书》及其基线附件为准。

| 章 | 内容 |
|---|---|
| 一 | 课件原文核对（题设事实） |
| 二 | 《文明六》机制参考（三轮调研合并） |
| 三 | 开源同类项目调研 |

---

## 一、课件原文核对

> 方法：直接渲染课件 PDF 对应页并放大查看原图，逐项核对文字与图示，不依赖 OCR 转写。
> 核对日期：2026-10-08。
> 已核对页：第1章 p13（实践项目）、第2章(41页版) p9（数据流图）、第2章(41页版) p10（UML 类图）

---

### 一、第2章 p10 · UML 类图（需求模型示例）

**核心要素**：指挥员 · 兵力 · 兵种 · 地理信息 · 红蓝阵营

| 类 | 属性 / 方法 |
|---|---|
| **指挥员 (Commander)** | 代号 String；姓名/军衔 String；阵营 {红方, 蓝方}；指挥层级 战略/战役/战术；+ 下达命令(兵力, 任务)；+ 研判态势(地理信息) |
| **兵力 (Force) «abstract»** | 番号 String；兵力数量 int（人）；编成 兵种[ ]；部署位置 地理信息；状态 集结/机动/交战；+ 机动(路线)；+ 展开(地域)；+ 上报态势() |
| **兵种 «enumeration»** | **步兵、装甲兵、炮兵、防空兵、侦察兵、电子对抗兵**（+ 火力指数()） |
| **红方兵力 / 蓝方兵力** | 番号、兵力数量、兵种构成；+ 突击() / + 防御() |
| **地理信息 (GeoInfo)** | 名称 String；坐标 (x, y)；**地形类型：山地 / 河流 / 平原**；面积 km²；通行性 好/中/差；+ 通行判定(兵种)；+ 距离计算(地理信息) |

**核对结论（重要）**：

1. **兵种枚举只有 6 个，没有空军**；
2. **地形类型只列了「山地 / 河流 / 平原」三种**——没有丘陵、森林、沼泽、道路、城镇；
3. 通行性用「好 / 中 / 差」三级，且有一个 `通行判定(兵种)` 方法（说明通行性按兵种区分）。

---

### 二、第1章 p13 · 实践项目配图（放大核对）

项目名：**可视化兵力部署与推演仿真模拟系统**

配图是一张**经典六角格兵棋地图**（hex-and-counter wargame 风格），可辨认的要素：

| 图上要素 | 观察结果 |
|---|---|
| 六边形网格 | 有，每格标注坐标（如 30,12 / 32,14 / 33,15 / 36,15 / 37,17 等） |
| 地形 | 绿色地面、带树木图标的格（森林）、带山地图标的格 |
| 河流 / 边界 | 蓝色实线 |
| **道路** | **黄色线条（这是图上确实存在的要素，但类图里没有列）** |
| 城镇 / 城区 | 灰色格 + 建筑图标 |
| **作战单元** | **矩形纸板式计数器**，印有军事符号与数字（如 4-3、1-2-7 之类），**形似坦克/步兵车辆侧影** |
| 红色箭头 | 攻击/机动方向箭头（兵棋惯用符号） |

**核对结论**：

1. **配图是纯陆地战场**，未见到空中单位；
2. **图上出现了类图未列出的地形要素（道路、森林、城镇）**——说明课件的类图是**简化示意**，实际战场要素可以更丰富；
3. 作战单元采用**兵棋计数器**形式，带有 2~3 组数字（兵棋惯例为 攻击力-防御力-移动力），可作为单元属性设计的参照；
4. 项目中**没有出现空军**。

---

### 三、与现行方案的差异（由此核对暴露）

| 项 | 课件原文 | 现行方案 | 处置 |
|---|---|---|
| 地形种类 | 山地 / 河流 / 平原（类图）；实际图上有森林、道路、城镇 | 平原、丘陵、森林、沼泽、河流、山地、道路 | 课件类图是简化示意，**适度扩展有据**（图上有森林与道路）；但**沼泽无出处**，需重新论证 |
| 兵种 | 6 个，无空军 | 8 个（+ 工兵 + 空军） | **工兵可由"建造者/军事工程师"类推，且图上无对应**；**空军无出处** |
| 防空兵 | 在枚举中 | 已保留 | 防空兵需要空中目标才成立，这是**支持加空军**的唯一间接证据 |
| 通行性 | 好/中/差 三级 | 按地形消耗移动力 | 可折算：好=1、中=2、差=3/不可通行 |

---

### 四、这条核对带来的两个待决问题

1. **沼泽是否保留**：课件无出处，且其"不可通行"作用已被山地与河流覆盖，属于重复设计；
2. **空军是否保留**：课件兵种枚举无空军，地形与配图均为陆战视角——**本项目题设应判定为"陆军推演系统"**。加空军属于**扩展**，需要显式声明理由，并建议向教员确认。

---

## 二、《文明六》机制参考

> 三轮《文明六》调研的合并稿。
> **信息源**：Civilopedia（游戏内百科）原文 + Civilization Wiki + 社区实测。凡引用处均标注来源链接。
> 属参考材料；正式结论以《软件需求规格说明书》及其基线附件为准。

### 第一部分 · 机制总览与开源参考（首轮调研）

> 调研范围：① 文明六的可借鉴机制；② 同类开源项目与可复用技术；③ 六边形网格的技术方案；④ 素材与工具。
> 说明：凡标注「参考」的数值均来自公开资料，用于设计参照；凡标注「本项目自定」的数值是本小组的设计决策，可按需调整。

---

### 一、调研结论摘要

1. **《文明六》与本项目同构的部分是"地图 + 机动 + 交战 + 回合 + 胜负"这五块**，可直接借鉴其成熟机制与手感；而"科技/文化/宗教/外交/城市经营"这一整套文明发展体系与本项目无关，**必须整体裁掉**，否则范围失控。
2. 课件第 10 页的 UML 类图已经把本项目的核心要素定好了：**指挥员 · 兵力 · 兵种 · 地理信息 · 红蓝阵营**。本项目的兵种枚举（步兵/装甲兵/炮兵/防空兵/侦察兵/电子对抗兵）应当**直接沿用课件**，而不是照搬文明六的兵种表。
3. 课件第 9 页的数据流图给出了推演的信息流：**筹划 → 部署 → 兵力池 → 对抗推演引擎 → 态势**。因此本项目的**回合阶段划分应当与该数据流图对齐**，做到"需求—建模—设计"三处一致。
4. 课件第 18 页用"AI 决策传 mode 参数"作为**控制耦合**的反面例子，并给出"拆分独立策略函数"的改进方案。本项目的 AI 模块设计应**主动采用该改进方案（策略分离）**，这是能直接体现"贴合课程内容"的设计点。
5. 技术上可行且有成熟参照：六边形网格数学（Red Blob Games 指南）、Qt 的 `QGraphicsScene/QGraphicsView` 地图渲染（官方 40000 Chips 例子）、开源同类项目可直接对照架构。

---

### 二、文明六机制要点（可借鉴部分）

#### 2.1 地图与地形

- 地图由**六边形（hex）网格**构成，每个格有地形属性与游戏效果。参考：[Terrain (Civ6)](https://civilization.fandom.com/wiki/Terrain_(Civ6))
- **基础地形**：草原、平原、沙漠、苔原、雪原；每种均有**丘陵变体**（丘陵表示地势起伏，不是"地形特征"）。参考：[Civ6 Analyst: Terrain](https://well-of-souls.com/civ/civ6_terrain.html)
- **地形特征**：森林、雨林、沼泽、泛滥平原、绿洲、礁石、冰、火山土等。参考：同上
- **移动力消耗**（参考）：

  | 地形 | 移动力消耗 |
  |---|---|
  | 平地（草原/平原/沙漠/苔原） | 1 |
  | 丘陵 | 2 |
  | 森林 / 雨林 / 沼泽 | 2 |
  | 丘陵 + 森林（叠加） | 3 |
  | 跨越河流 | 3 |
  | 山脉 | 不可通行（后期科技可打通隧道） |

- **关键规则**：进入某格需要**付得起该格的移动力**，移动力不足则该回合进不去（不是"进入后剩余归零"）。这条规则会显著影响战术手感。
- **地形防御加成**（参考，来自爱好者解析）：丘陵、森林等提供 +3 战斗力修正。
- 地图尺寸（参考）：标准局 84×54，大型局 96×60。参考：[Map (Civ6)](https://civilization.fandom.com/wiki/Map_(Civ6))

#### 2.2 战斗系统

- 所有军事单位 **100 生命值（HP）**，降到 0 即被消灭。
- 五维战斗属性：**生命值 / 近战强度（Combat Strength, CS）/ 远程强度（Ranged Strength, RS）/ 攻城强度（Bombard Strength）/ 射程（Range）**。
  - 近战单位攻击与防守均用 CS；
  - 远程单位**防守时**用 CS，**攻击时**用 RS；
  - 射程 1 = 只能打相邻格，射程 2 = 相邻或隔一格。
  - 参考：[Unit Combat Statistics (Civilopedia)](https://www.civilopedia.net/en-US/gathering-storm/concepts/combat_5/)
- **伤害公式（参考，已核实）**：

```text
  伤害(HP) = 30 × e^(0.04 × (攻方强度 − 守方强度)) × random(80%, 120%)
  ```

  即强度差每 +1 约提升 4% 伤害；强度差约 ±17 时伤害翻倍/减半。
  参考：[Combat (Civ6) — Damage formula](https://civilization.fandom.com/wiki/Combat_(Civ6))、[CivFanatics 公式推导](https://forums.civfanatics.com/threads/hans-lemurson-figures-out-the-combat-formula.606147/)

- **侧翼与支援（参考，已核实）**：
  - **侧翼**：攻方每有一个**友军与目标相邻**，攻方 +2 CS，可叠加（攻方自己不算）。
  - **支援**：同理，防守方每有一个友军与之相邻（且该友军与攻方相邻）则 +2 CS。
  - 参考：[Flanking and Support (Civ6)](https://civilization.fandom.com/wiki/Flanking_and_Support_(Civ6))
- **控制区（Zone of Control）**：进入敌方近战单位相邻格会使移动结束——这是"穿插封锁"战术的机制来源。
- **其他修正**：设防（Fortification）、兵种相克、情报优势、晋升等。

#### 2.3 回合结构与参与方式

- 严格的**回合制**：一方完成本回合全部操作 → 结束回合 → 另一方（或 AI）行动 → 下一回合。
- 多人模式包含：**热座（同一台电脑轮流）**、**联机（局域网/互联网）**、**云端轮流**。
- AI 行为由**议程（Agenda）** 系统驱动，表现为偏好与态度；难度提升主要靠**给 AI 加成**（资源/产能），而不是让它变聪明。参考：[Agendas (Civilopedia)](https://www.civilopedia.net/en-US/gathering-storm/concepts/diplo_13/)、[Difficulty levels explained](https://www.reddit.com/r/civ6/comments/5azx3n/difficulty_levels_explained/)

#### 2.4 胜负条件

参考：[Victory (Civ6)](https://civilization.fandom.com/wiki/Victory_(Civ6))

| 文明六的胜利方式 | 本项目是否借鉴 |
|---|---|
| 征服胜利（占领所有对手的原始首都） | **主胜利条件**（占领敌方指挥所/全歼） |
| 分数胜利（回合上限时比分最高） | **兜底胜利条件**（回合上限比积分） |
| 科技 / 文化 / 宗教 / 外交胜利 | 裁掉（无对应玩法） |

---

### 三、同类开源项目与可复用技术

| 项目 | 语言/技术 | 与本项目的相关性 | 可借鉴点 |
|---|---|---|
| [Freeciv](https://freeciv.fandom.com/wiki/Map_format) | C，GPL | 开源文明复刻，**支持六边形地图与 tileset** | 六边形地图的数据组织方式、地形/单位配置外置为数据文件的思路 |
| [Unciv](https://github.com/yairm210/unciv) | Kotlin + libGDX | Civ5 的开源复刻（Android/桌面） | 规则与游戏内容**数据驱动**（JSON 规则集）、UI 与逻辑分离 |
| [C-evo](https://blakessanctum.wordpress.com/2023/11/12/c-evo-distant-horizon-civilization-2-freeciv-like-opensource-fan-game/) | Delphi，源码开放 | Civ2 风格开源实现 | AI 决策的模块化组织 |
| [The Battle for Wesnoth](https://github.com/wesnoth/wesnoth) | **C++** | **六边形回合制战棋**，形态最贴近本项目 | 六边形寻路、地形防御加成、单位 HP/移动力/攻击次数的回合结算模型 |
| [fheroes2](https://github.com/ihhub/fheroes2) | C++ | 回合制策略引擎重制 | 存档/回放（本项目的"复盘"功能可参照） |
| [Warzone 2100](https://github.com/Warzone2100/warzone2100) | C++ | 即时战略 + 单位编成 | 单位编成与部署数据结构 |

**结论**：本项目形态 = 文明六的**地图与战斗骨架** + Wesnoth 式的**回合制战棋结算**；语言用 C++，符合课件约束条件。

---

### 四、六边形网格技术方案

主要参照：[Red Blob Games — Hexagonal Grids](https://www.redblobgames.com/grids/hexagons/)（该领域公认的权威指南，附多语言实现）

- **坐标系统**：推荐用 **轴向坐标（axial, q,r）存储**，算法中临时换算为**立方坐标（cube, q,r,s，满足 q+r+s=0）**。
  - 轴向/立方坐标支持向量运算（加减、缩放），**偏移坐标（offset）不支持**，这是算法简繁的关键分野。
  - 若地图是规整矩形，也可用 **doubled 坐标**（推荐用于矩形地图）。
- **关键算法**（指南均有伪代码）：邻居（6 邻域）、距离、直线绘制、范围（range）、旋转/反射、环形与螺旋、视野（field of view）、**hex ↔ 像素坐标互转**、**寻路**。
- **本项目需要的算法清单**：邻居查询、距离计算、可达范围（移动力预算内的 BFS/Dijkstra）、A\* 寻路、攻击范围判定、视线/遮蔽（可选）。
- **Qt 渲染方案**：`QGraphicsScene` + `QGraphicsView`。
  - 官方权威例子：[40000 Chips](https://doc.qt.io/qt-6/qtwidgets-graphicsview-chip-example.html)（演示大规模图元场景的导航与交互，正是"大地图 + 大量单位"的场景）。
  - 参考讨论：[Getting started with a Tile-based game in Qt using QGraphicsScene](https://stackoverflow.com/questions/9119933/getting-started-with-a-tile-based-game-in-qt-using-qgraphicsscene-and-qgraphicsv)
  - 思路：每个 hex 一个 `QGraphicsPolygonItem`，单位一个 `QGraphicsPixmapItem`；用 `setPos` / 视图缩放实现平移缩放；用场景坐标反算 hex 坐标实现点击拾取。

---

### 五、素材与工具

| 类别 | 可用资源 |
|---|---|
| 六边形贴图素材 | [itch.io 免费 Hex Based 素材集](https://itch.io/game-assets/free/tag-hex-based)（40+ 套，含六边形 tileset）；自制 SVG 亦可（六边形是规则多边形，代码生成即可） |
| 地图编辑 | [Tiled](https://github.com/mapeditor/tiled)（通用瓦片地图编辑器，可导出为工程项目的数据文件） |
| 建模与画图 | draw.io（本机已装桌面版 + 已接 MCP，可导出 PNG/SVG/PDF，用于 UML 类图、用例图、数据流图、状态图、活动图、顺序图） |
| 六边形数学库（可选参考） | [fananek/hex-grid](https://github.com/fananek/hex-grid)（C++）；C# 的 hexx；也可直接按 Red Blob 指南自实现（约 200 行，更利于"代码可删可改"） |

---

### 六、从文明六到本项目的裁剪与转化

#### 6.1 保留 / 裁剪对照

| 文明六模块 | 本项目处置 |
|---|---|
| 六边形地图、地形、移动力 | 保留（地形种类简化到与本项目相关） |
| 单位 HP / 战斗力 / 射程 / 伤害公式 | 保留（数值体系简化） |
| 地形与防御修正、侧翼支援、控制区 | 保留（战术深度的来源） |
| 回合制推进 | 保留 |
| 战争迷雾 / 侦察 | 保留（对应"侦察兵""情报"） |
| 城市经营、生产、科技树、文化、宗教、外交、伟人、贸易 | 全部裁掉 |
| 六种胜利方式 | 仅保留"征服"与"分数（回合上限）"两种 |

#### 6.2 转化为军事推演的对应关系

| 文明六概念 | 本项目概念 |
|---|---|
| 文明/领袖 | 红方指挥员 / 蓝方指挥员 |
| 单位（Unit） | 作战单元（编制单位） |
| 单位类型（近战/远程/骑兵/攻城） | 兵种：步兵 / 装甲兵 / 炮兵 / 防空兵 / 侦察兵 / 电子对抗兵 |
| 城市 | 指挥所 / 据点 |
| 占领城市 | 占领指挥所 / 全歼守军 |
| 地形防御加成 | 地形对兵种的通行性与防御修正 |
| 侧翼与支援 | 协同攻击与相互支援 |
| 战争迷雾 | 战场侦察与情报共享 |

#### 6.3 待确认的项目参数（本项目自定，草案）

| 项目 | 草案取值 | 依据 |
|---|---|---|
| 地图形状 | 六边形，flat-top（与文明六一致） | 文明六 |
| 地图尺寸 | 36 × 24 ≈ 864 格（可选 48 × 32） | 课件示例地图为单屏可显示的中等规模 |
| 地形种类 | 平原 / 丘陵 / 森林 / 河流 / 沼泽 / 山地 / 据点和城镇 | 文明六地形表裁剪 |
| 移动力消耗 | 平原 1；丘陵、森林、沼泽 2；丘陵+森林 3；跨河 3；山地不可通行 | 文明六 |
| 单位属性 | 番号、兵种、兵力数量、位置、生命值(100)、攻击力、防御力、射程、机动速度、弹药、状态 | 文明六五维属性 + 课件 UML 类图属性 |
| 伤害公式 | `伤害 = 30 × e^(0.04 × (攻方强度 − 守方强度)) × random(80%,120%)` | 文明六公式 |
| 协同加成 | 侧翼/支援各 +2 战斗力，可叠加 | 文明六 |
| 推演方式 | 回合制，每回合 6 阶段（与课件数据流图对齐） | 课件第 9 页 + 文明六 |
| 参与模式 | 双人热座 / 人机对战 / 联机对战 | 课件"网络交互"知识点 |
| AI 决策 | 策略分离（激进/保守/撤退独立函数）+ 威胁评估 | 课件第 18 页"控制耦合改进方案" |
| 胜负条件 | 占领敌方指挥所 或 全歼敌方兵力；回合上限时按积分判胜负 | 文明六"征服 + 分数" |
| 复盘存储 | SQLite 保存每回合态势快照 | 课件"数据库管理"知识点 |

---

### 七、本项目与课件知识点的映射（用于后续设计阶段自证）

| 课件第 1 章列的实践项目知识点 | 本项目落点 |
|---|---|
| GUI 程序设计 | Qt 地图渲染、指令面板、态势显示 |
| OOP 程序设计实践 | 单元/兵力/地形/推演引擎的类层次 |
| 人机交互 | 选中、路径预览、指令下达、回合结束确认 |
| 并发程序设计 | 网络收发线程、推演计算线程 |
| 数据结构 | 六边形网格存储、优先队列 A\*、图结构 |
| 网络交互 | 联机对战（主机权威 + 状态同步） |
| 面向对象建模与分析 | 本阶段的需求分析与三类建模 |
| 资源管理 | 线程、内存、地图与素材文件管理 |
| 数据库管理 | SQLite 推演记录与复盘 |

---

### 八、参考资料清单

1. [Terrain (Civ6) — Civilization Wiki](https://civilization.fandom.com/wiki/Terrain_(Civ6))
2. [Combat (Civ6) — Civilization Wiki](https://civilization.fandom.com/wiki/Combat_(Civ6))
3. [Flanking and Support (Civ6) — Civilization Wiki](https://civilization.fandom.com/wiki/Flanking_and_Support_(Civ6))
4. [Victory (Civ6) — Civilization Wiki](https://civilization.fandom.com/wiki/Victory_(Civ6))
5. [Map (Civ6) — Civilization Wiki](https://civilization.fandom.com/wiki/Map_(Civ6))
6. [Unit Combat Statistics — Civilopedia](https://www.civilopedia.net/en-US/gathering-storm/concepts/combat_5/)
7. [Civilization VI Analyst: Terrain — well-of-souls.com](https://well-of-souls.com/civ/civ6_terrain.html)
8. [Hans Lemurson 战斗公式推导 — CivFanatics](https://forums.civfanatics.com/threads/hans-lemurson-figures-out-the-combat-formula.606147/)
9. [Red Blob Games — Hexagonal Grids](https://www.redblobgames.com/grids/hexagons/)
10. [Red Blob Games — Hexagon 实现指南（多语言代码）](https://www.redblobgames.com/grids/hexagons/implementation.html)
11. [Qt 40000 Chips 示例](https://doc.qt.io/qt-6/qtwidgets-graphicsview-chip-example.html)
12. [QGraphicsScene 类文档](https://doc.qt.io/qt-6/qgraphicsscene.html)
13. [Unciv — GitHub](https://github.com/yairm210/unciv)
14. [The Battle for Wesnoth — GitHub](https://github.com/wesnoth/wesnoth)
15. [Freeciv 地图格式（含六边形说明）](https://freeciv.fandom.com/wiki/Map_format)
16. [Tiled 地图编辑器](https://github.com/mapeditor/tiled)
17. [itch.io 免费六边形素材](https://itch.io/game-assets/free/tag-hex-based)

---

### 第二部分 · 战斗机制深度调研（第二轮）

> 用途：《需求规格说明书》需求获取（文档分析法）材料 + 战斗模型的设计依据。
> 说明：标注「参考」的数值来自公开资料（已注明出处）；标注「本项目」的是我们的设计决策。
> 调研日期：2026-10-08。

---

### 一、属性体系

文明六的军事单位有 **6 项战斗相关属性**（参考：[Unit Combat Statistics — Civilopedia](https://www.civilopedia.net/en-US/gathering-storm/concepts/combat_5/)）：

| 属性 | 含义 | 用法 |
|---|---|---|
| **生命值 HP** | 所有单位统一 **100 HP** | 归零即被消灭 |
| **近战强度 CS** | 通用战斗力 | 近战单位攻防都用；远程单位**仅防守时**用 |
| **远程强度 RS** | 远程攻击力 | 攻击时用 RS 对比目标的 CS |
| **攻城强度 BS** | 对区域/城防的破坏力 | 可打单位但效果差；陆战单位不能同时有 RS 和 BS |
| **射程 Range** | 远程攻击距离 | Range 2 = 相邻格或隔一格 |
| **对空强度 AA** | 对空防御 | 自动拦截范围内的空中目标 |

**关键设计事实**：**所有单位 HP 相同（100）**，强弱差异完全由"强度值"体现，而不是血量。这让"以质胜量"成为可能——这是本项目战斗力模型要继承的核心思想。

### 二、伤害公式

**参考公式**（[Combat (Civ6)](https://civilization.fandom.com/wiki/Combat_(Civ6))，wiki 版本）：

```text
伤害(HP) = 30 × e^(0.04 × (攻方强度 − 守方强度)) × randomBetween(80%, 120%)
```

社区实测版本（[CivFanatics 公式推导](https://forums.civfanatics.com/threads/hans-lemurson-figures-out-the-combat-formula.606147/)，748 个样本拟合）为：

```text
伤害(HP) = 30 × e^((攻方强度 − 守方强度) / 25) × random(0.75, 1.25)
```

> 两版差异在**随机区间**（wiki 80%~120% vs 实测 75%~125%）。两式等价（0.04 = 1/25）。

**工程要点**：

- 差值 **+10** → 打出 150% 伤害、承受 67% 伤害（约等于 1.5 倍优势）；
- 差值 **±17** → 伤害翻倍 / 减半；
- 差值 **>30** → 基本一击必杀，意义不大（强度差只在 0~30 区间有战术价值）；
- 伤害是**指数型**的，不是线性的——这决定了"质量优势"比"数量优势"更值钱，是设计上的重要取舍。

**本项目建议直接采用该公式结构**，并把它作为一条**可验证需求**写入 SRS（给定强度差，期望伤害必须落在理论值 ±5% 内）。

### 三、战斗修正项全表（11 类）

这是文明六战斗系统最"健全"的部分，也是我们原创设计要超越的基准。

| # | 修正项 | 数值（参考） | 出处 |
|---|---|---|
| 1 | **地形防御** | 丘陵、森林等给**占据该格的单位**加成（+3 量级）；跨河攻击给防守方加成；[Combat (Civ6)](https://civilization.fandom.com/wiki/Combat_(Civ6)) |
| 2 | **设防 Fortification** | 上回合未移动/未行动 **+3**；连续两回合未动 **+6**；要塞等工事立即给两回合设防；同上 |
| 3 | **侧翼 Flanking** | 攻方每有一个友军与**目标**相邻，攻方 **+2**，可叠加（攻方自身不计）；[Flanking and Support](https://civilization.fandom.com/wiki/Flanking_and_Support_(Civ6)) |
| 4 | **支援 Support** | 同上，作用于**防守方**；同上 |
| 5 | **兵种相克** | **近战 vs 反骑兵 +5**；**反骑兵 vs 轻/重/骑射骑兵 +10**；[Combat (Civ6)](https://civilization.fandom.com/wiki/Combat_(Civ6)) |
| 6 | **攻击类型** | 陆战远程单位攻击城市时 **−17 RS**；海军远程不受此惩罚；[City combat](https://civilization.fandom.com/wiki/City_combat_(Civ6)) |
| 7 | **情报** | 对敌方动向的情报等级带来修正（外交可见度）；同上 |
| 8 | **晋升 Promotions** | 战斗积累 XP，升级获得永久修正；[Promotion (Civ6)](https://civilization.fandom.com/wiki/Promotion_(Civ6)) |
| 9 | **失血惩罚** | 单位 HP 越低，战斗力越弱（负反馈，避免残兵死战）；[Combat (Civ6)](https://civilization.fandom.com/wiki/Combat_(Civ6)) |
| 10 | **编队加成** | 两个同类单位合成 **军/舰队 +10**；三个合成 **集团军/无敌舰队 +17**（对空仍 +7）；[Unit (Civ6)](https://civilization.fandom.com/wiki/Unit_(Civ6)) |
| 11 | **战略资源短缺** | 资源不足时战斗力下降；[Combat (Civ6)](https://civilization.fandom.com/wiki/Combat_(Civ6)) |

**另有战术机制**：

- **控制区 ZOC**：近战单位与城市相邻的格子构成控制区；单位进入敌方 ZOC 后**本回合不能再移动出去**（但仍可攻击）。这是"封锁/穿插"战术的机制基础。（[Zone of control](https://civilization.fandom.com/wiki/Zone_of_control_(Civ6))）
- **视野与视线**：远程单位**只能打自己看得见的目标**；丘陵、森林阻挡视线；晋升"哨戒"可忽略森林/雨林遮挡。（[Sight (Civ6)](https://civilization.fandom.com/wiki/Sight_(Civ6))）
- **治疗**：城市中心 **20 HP/回合**；己方/盟友领土 **15**；中立 **10**；敌境 **5**。（社区数据，[CivFanatics](https://forums.civfanatics.com/threads/faster-healing-in-my-own-territory.604023/)）
- **编队成本**：军为单单位的 150%，集团军 200%，战略资源三倍。

### 四、移动力规则

（参考：[Movement (Civ6)](https://civilization.fandom.com/wiki/Movement_(Civ6))、[Terrain (Civ6)](https://civilization.fandom.com/wiki/Terrain_(Civ6))）

| 情形 | 消耗 |
|---|---|
| 平地 | 1 |
| 丘陵 / 森林 / 雨林 / 沼泽 | 2 |
| 丘陵 + 森林（叠加） | 3 |
| **跨河** | **2 + 目标格消耗**（平地即 3） |
| 山脉 | 不可通行 |
| 上/下船（Embark/Disembark） | 3（不足 3 则耗尽本回合） |
| 道路 | 降低消耗（技术解锁后跨河不额外惩罚） |

**关键规则**：进入某格必须**付得起该格的消耗**，付不起就进不去（不是"进入后归零"）。这条规则直接决定了"要不要冒险上山"这类战术决策。

### 五、城市 / 据点战斗（对应本项目的"指挥所"）

（参考：[City combat (Civ6)](https://civilization.fandom.com/wiki/City_combat_(Civ6))）

- 城市**基础强度** = max(文明最强陆军/海军单位的 CS − 10, 驻军单位的基础 CS)
- **城墙提供独立血条**：古代城墙 50 HP，每级 +50，上限 150；钢铁科技后城市自动获得防御，HP 200（Gathering Storm 中 400）
- **城墙提供 +3 CS/级**（最多 +9）；城墙被摧毁则失去该加成
- **城墙保护主城 HP**：完整时攻击几乎打不动主城（每次 5~10 伤害）；城墙 <80% 开始漏伤；**<20~30% 才算破城**，主城开始承受全额伤害
- **城市远程打击**：拥有城墙的城市/据点获得远程反击，RS = 文明最强远程单位的 RS；城防被完全摧毁则失去反击能力

**对本项目的启发**：我们的"指挥所/据点"应当有**两层血条**（工事层 + 兵力层），这比课件的"据点"概念深一层，且完全原创于课件之上。

### 六、单位分类体系

文明六的陆战单位分为：**近战、反骑兵、重骑兵、轻骑兵、骑射骑兵、远程、攻城、侦察、支援**（破城锤、攻城塔、军事工程师、医疗兵、补给车队、观测气球、防空）。

**本项目不照搬**，而是用课件的兵种枚举：**步兵、装甲兵、炮兵、防空兵、侦察兵、电子对抗兵**，但**借鉴其"兵种相克矩阵"的组织方式**。

### 七、对项目的启示：直接可用 / 必须改造

| 文明六机制 | 本项目处置 |
|---|---|
| HP 统一 100 + 强度值决定强弱 | 直接采用 |
| 指数型伤害公式 | 直接采用（作为一条可验证需求） |
| 侧翼 / 支援 / 设防 / 地形修正 | 采用，并升级为**可扩展修正项链**（见原创设计） |
| 控制区 ZOC | 采用 |
| 视线遮挡 + 远程需可见 | 采用 |
| 治疗与补给 | 采用（数值简化） |
| 编队（军/集团军） | 采用（对应"兵力编成"） |
| 城墙双层血条 | 改造为"工事层 + 兵力层" |
| 晋升 / XP | 保留但降级（简化到 2~3 级） |
| 战略资源、科技解锁单位 | 裁掉（无生产体系） |
| 单位种类（骑士/弓箭手等） | 换成课件兵种枚举 |
| 情报（外交可见度） | 🔁 **改造为"战场侦察 + 电子对抗"**（原创点，见设计要点） |

---

### 参考链接

1. [Unit Combat Statistics — Civilopedia](https://www.civilopedia.net/en-US/gathering-storm/concepts/combat_5/)
2. [Combat (Civ6) — Civilization Wiki](https://civilization.fandom.com/wiki/Combat_(Civ6))
3. [Flanking and Support (Civ6)](https://civilization.fandom.com/wiki/Flanking_and_Support_(Civ6))
4. [Zone of control (Civ6)](https://civilization.fandom.com/wiki/Zone_of_control_(Civ6))
5. [Sight (Civ6)](https://civilization.fandom.com/wiki/Sight_(Civ6))
6. [City combat (Civ6)](https://civilization.fandom.com/wiki/City_combat_(Civ6))
7. [Unit (Civ6)（编队）](https://civilization.fandom.com/wiki/Unit_(Civ6))
8. [Movement (Civ6)](https://civilization.fandom.com/wiki/Movement_(Civ6))
9. [Terrain (Civ6)](https://civilization.fandom.com/wiki/Terrain_(Civ6))
10. [Promotion (Civ6)](https://civilization.fandom.com/wiki/Promotion_(Civ6))
11. [Hans Lemurson 战斗公式实测推导 — CivFanatics](https://forums.civfanatics.com/threads/hans-lemurson-figures-out-the-combat-formula.606147/)
12. [单位治疗速率讨论 — CivFanatics](https://forums.civfanatics.com/threads/faster-healing-in-my-own-territory.604023/)

---

### 第三部分 · 与现行方案的对照检查（第三轮）

> 方法：从 Civilopedia（游戏内百科，一手资料）逐节拉取原文，与《兵种与设施基线 v2》及历轮讨论方案逐条比对。
> 已核实的原文页面：Air Combat（Air Bases / Patrols / Air Strikes / Interceptions）、Line of Sight、Combat Bonuses、Zone of Control、Movement Points、Roads、Formations、Rivers、City Combat、Terrain and Features。

---

### 一、检查结果总表

| # | 文明六规则（原文核实） | 本方案处置 |
|---|---|---|
| 1 | 进入格子的移动力消耗由**目标格地形**决定 | 一致 |
| 2 | **攻击也消耗移动力**（*"Units expend Movement points to enter tiles, **to attack other units**, or to pillage…"*） | 我们没写；**需补** |
| 3 | 跨河 = **2 移动力 + 目标格消耗** | 我们写"跨河 3"（结果相同但表述错，丘陵对岸应是 4）；**需修正** |
| 4 | 道路使单位**忽略地形惩罚**（*"All roads allow units to ignore terrain-based movement penalties"*） | 未涉及；建议新增（工兵可铺路） |
| 5 | 进入敌方 ZOC 必须停止移动，**不管还剩多少移动力** | 已采纳；一致 |
| 6 | **远程与攻城单位不产生 ZOC** | 未区分；**需补** |
| 7 | **骑兵单位可无视敌方 ZOC** | 未区分；**需补**（本项目：装甲兵对应） |
| 8 | **河流阻断所有单位的 ZOC** | 未涉及；**需补** |
| 9 | 被 ZOC 停住的单位若仍有移动力**可以攻击** | 近似；一致 |
| 10 | **侧翼**：需 **2 个以上**相邻**近战**友军才算被包夹，每个**额外**近战友军 +2 | 我们写"每个相邻友军 +2"（条件过于宽松）；**需修正** |
| 11 | **支援**：防守时每个相邻友军 +2 | 一致 |
| 12 | 侧翼/支援需 **Military Tradition** 市政解锁 | 未涉及；不采纳（本项目无科技体系） |
| 13 | 设防：未动 +3 / 连续两回合未动 +6；要塞立即给 2 回合设防 | 已采纳；一致 |
| 14 | 兵种相克：近战 +5 vs 反骑兵；反骑兵 +10 vs 骑兵 | 我们自定义主循环（+10/+5）；一致（自定，合理） |
| 15 | 地形防御加成（丘陵、森林等给**占据者**加成） | 已采纳；一致 |
| 16 | **失血惩罚**：单位 HP 越低战斗力越弱 | 未写；**需补**（重要：防残兵死战） |
| 17 | 治疗：城市 20 / 己方 15 / 中立 10 / 敌境 5 HP 每回合 | 已采纳；一致 |
| 18 | **围攻**：据点周围 **6 格**全被敌方占据/控制/不可通行 → **不能回血**（*"will not recover lost health"*） | 未涉及；**强烈建议新增**（规则极简、战术深度大） |
| 19 | 城防**双层血条**：城墙独立 HP + 主城 HP | 已采纳（工事层 + 兵力层）；一致 |
| 20 | 陆战远程单位攻城 **−17 RS** | 未写；建议新增 |
| 21 | 编队：军 +10 / 集团军 +17（HP 不增加） | 不采纳（我们的"兵力"本身就是多兵种编成） |
| 22 | **视线**：障碍物（如山地）阻挡；**站高地或飞行单位可越过障碍** | 我们写"丘陵森林阻挡视线"；**需修正** |
| 23 | 远程单位只能攻击看得见的目标 | 已采纳；一致 |
| 24 | 空军：必须驻基地、作战半径有限、巡逻拦截、出击 50% 血量门槛 | v2 已采纳；一致 |
| 25 | 所有单位 HP 统一 100 | 已采纳；一致 |
| 26 | 指数型伤害公式 | 已采纳；一致 |
| 27 | 空军在基地**不拦截**，须起飞巡逻 | v2 已采纳；一致 |
| 28 | 多个拦截单位：强度最高者拦截，其余各 +5 | v2 已采纳；一致 |

**统计**：一致 14 条、需修正 6 条、建议新增 5 条、明确不采纳 3 条。

---

### 二、需修正项的准确表述

#### 修正 1：跨河消耗

文明六：跨越河流需要 **2 移动力，再加上目标格的移动力消耗**。

- 平地过河 = 2 + 1 = 3
- 过河进入丘陵 = 2 + 2 = **4**（我们原方案固定为 3，是错的）

#### 修正 2：侧翼条件

原文：*"If an enemy melee unit is surrounded by **2 or more** adjacent friendly **melee** units during an attack, it is considered flanked, granting a **+2 combat bonus to the melee attacker for each additional flanking melee unit**."*

- 必须**至少 2 个**相邻友军近战单位，才算"被包夹"；
- 加成按**额外的**近战友军计算；
- **只有近战单位**能提供侧翼（炮兵、侦察兵等不算）。

#### 修正 3：视线

原文：*"Generally, there must be no obstructions, such as a Mountain, between a ranged unit and its target. **Units on Hills or flying can often see over obstructing terrain.**"*

- 阻挡视线的是**山地类障碍物**；
- **站在高地上**的单位可以越过障碍看到；
- **飞行单位**无视遮挡。
- 我们原方案写成"丘陵、森林阻挡视线"是错的——丘陵恰恰是**获得视野**的手段。

#### 修正 4：ZOC 的三个例外

- **远程与攻城单位不产生 ZOC**（我们的炮兵不产生）；
- **骑兵类可无视敌方 ZOC**（我们的装甲兵对应，可考虑赋予"突破"能力）；
- **河流阻断 ZOC**（隔河不会被控制区锁住）。

#### 修正 5：攻击消耗移动力

攻击是一次行动，**要花移动力**。这条决定了"一个单元一回合能移动并攻击几次"，是回合内节奏的关键。

#### 修正 6：失血惩罚

单位 HP 越低，战斗力越弱（负反馈，避免残兵死战到底）。本项目数值自定（建议：每损失 10% HP，战斗力 −1）。

---

### 三、建议新增项

#### 新增 1：围攻（合围断补给）最有价值

原文：据点周围 **6 格**全部处于敌方占据、敌方控制区或不可通行 → 该据点**不能恢复血量**。

- 规则实现极简（遍历 6 个邻格）；
- 战术深度大：**合围**成为独立战术目标，玩家要为"围住"和"突围"做决策；
- 与本项目"兵力部署"主题高度契合。

#### 新增 2：陆战远程单位攻城惩罚

陆战远程单位攻击据点时远程强度 **−17**（海军远程不受此限）。用于体现"炮兵需要专门的攻城准备"，避免炮兵一家独大。

#### 新增 3：道路

道路使单位**忽略地形移动惩罚**，由工兵铺设。作为工兵的第二项作业（与架桥、筑垒并列）。

#### 新增 4：装甲兵无视控制区

对应文明六"骑兵无视 ZOC"，给装甲兵一个明确的"突破"定位。

#### 新增 5：高地为视野优势地形

站上高地的单位视线不受低处障碍阻挡——这正是我们**侦察兵**应该抢占的位置，与"电子侦察"形成互补。

---

### 四、明确不采纳项及理由

| 文明六机制 | 不采纳理由 |
|---|---|
| 侧翼/支援需科技解锁 | 本项目无科技/市政体系，一局之内规则恒定 |
| 单位合并编队（军 / 集团军） | 本项目的"兵力"本身就是多兵种编成，再叠一层合并会造成概念重叠 |
| 宣战与战争疲劳 | 属于外交/战略层，本项目一开局即为对抗态势 |

---

### 五、本次检查对方案的影响清单

需要在正式方案中改写的条目：

1. 移动力规则：补"攻击消耗移动力"、修正跨河表述、补"道路忽略地形惩罚"；
2. 控制区规则：补三个例外（远程不产生、装甲兵无视、河流阻断）；
3. 侧翼规则：改为"≥2 个相邻近战友军、按额外单位计 +2、仅近战提供"；
4. 视线规则：改为"山地类障碍阻挡、高地可越过、飞行无视"；
5. 新增"围攻"与"失血惩罚"两条裁决规则；
6. 新增"陆战远程攻城 −17"；
7. 侦察兵的战术价值从"视野最大"进一步明确为"抢占高地获得越障视野"。

---

---

## 三、开源同类项目调研

> 用途：《需求规格说明书》需求获取（文档分析法）材料 + 后续概要设计阶段的技术选型依据。
> 方法：GitHub Search API 量化检索（按 star 排序）14 组关键词 + 对 6 个最相关项目做源码结构级分析。
> 调研日期：2026-10-08。

---

### 一、检索方法说明

不使用"随手搜两个项目"的方式，而是按 **14 组关键词**在 GitHub 上做量化普查，每组取 star 数前 6~8 名，再对命中的项目按"形态接近度"分层：

关键词组：`hex wargame`、`topic:hex-grid`、`topic:wargame`、`topic:turn-based-strategy`、`hexagonal grid`、`wargame simulation`、`hex strategy language:C++`、`civilization clone`、`topic:hexmap`、`military simulation strategy game`、`兵棋`、`hex board game engine`、`topic:hexagonal-grid`、`wargame AI hex`

---

### 二、项目清单（按形态接近度分层）

#### 第 1 层：形态几乎相同（C++ / 六边形 / 回合制 / 战棋）

| 项目 | 星 | 语言 | 许可 | 说明 |
|---|---|---|---|---|
| [wesnoth/wesnoth](https://github.com/wesnoth/wesnoth) | 6917 | **C++** | GPL-2.0 | 开源回合制战棋，六边形地图、地形防御、回合结算——**本项目最主要参照** |
| [ihhub/fheroes2](https://github.com/ihhub/fheroes2) | 3495 | **C++** | GPL-2.0 | 英雄无敌 II 引擎重制：地图探索 + 回合制战斗 + 存档回放 |
| [afwbkbc/glsmac](https://github.com/afwbkbc/glsmac) | 636 | **C++** | AGPL-3.0 | 《半人马座阿尔法星》开源重制（文明血统的 4X） |
| [Robosturm/Commander_Wars](https://github.com/Robosturm/Commander_Wars) | 301 | **C++** | LGPL-3.0 | 高级战争类回合制战术游戏 |
| [shreyasnisal/Vaporum](https://github.com/shreyasnisal/Vaporum) | 1 | **C++** | 无 | **WinSock2 联网 + 六边形 + 回合制坦克对战**——虽小但三要素齐全，联网部分值得看 |
| [ejrh/hex](https://github.com/ejrh/hex) | 10 | **C++** | MIT | 轻量"回合制策略游戏引擎" |

#### 第 2 层：兵棋 / 推演引擎（规则与数据分离）

| 项目 | 星 | 语言 | 许可 | 说明 |
|---|---|---|---|---|
| [triplea-game/triplea](https://github.com/triplea-game/triplea) | 1581 | Java | GPL-3.0 | **回合制兵棋 + 棋盘游戏引擎**（类 Axis & Allies），含大厅服务器与 HTTP 客户端 |
| [Panopticon-AI-team/panopticon](https://github.com/Panopticon-AI-team/panopticon) | 125 | TS | Apache-2.0 | **兵棋推演平台，兼容强化学习智能体** |
| [sudasana/armcom2](https://github.com/sudasana/armcom2) | 114 | Python | 无 | Armoured Commander II：二战坦克车组 Roguelike，六边形地图 |
| [remance/Masendor](https://github.com/remance/Masendor) | 148 | Python | MIT | 历史战役模拟推演 |
| [yiyuezhuo/Late-Qing-Naval-Combat-Demo](https://github.com/yiyuezhuo/Late-Qing-Naval-Combat-Demo) | 15 | C# | MIT | **甲午海战历史推演**，含数据/本地化工具链 |
| [yiyuezhuo/Hex-Wargame-JavaScript](https://github.com/yiyuezhuo/Hex-Wargame-JavaScript) | 38 | JS | MIT | **经典六角格兵棋**（含想定编辑器），规则体系完整 |
| [captainfzw/WarGamePlatform](https://github.com/captainfzw/WarGamePlatform) | 5 | Python | 无 | 一个兵棋平台 |
| [shouyuantianxia/…Combat-and-Verification-Platform-Design](https://github.com/shouyuantianxia/Algorithmic-Game-Theory-Application-on-Multi-agent-Combat-and-Verification-Platform-Design) | 65 | Python | 无 | 本科毕设《多智能体博弈兵棋推演理论与验证平台设计》（强化学习） |

#### 第 3 层：文明类复刻（同时列出，用于说明"为什么我们不选它当主参照"）

| 项目 | 星 | 语言 | 许可 | 说明 |
|---|---|---|---|---|
| [Freeciv](https://freeciv.fandom.com/wiki/Map_format) | — | C | GPL-2.0 | 文明 2 复刻，支持六边形 tileset |
| [yairm210/Unciv](https://github.com/yairm210/unciv) | — | Kotlin | GPL-3.0 | 文明 5 复刻，规则 JSON 数据驱动 |
| [axx0/Civ2-clone](https://github.com/axx0/Civ2-clone) | 108 | C# | GPL-3.0 | 文明 2 重制 |
| [C-evo](https://blakessanctum.wordpress.com/2023/11/12/c-evo-distant-horizon-civilization-2-freeciv-like-opensource-fan-game/) | — | Delphi | 源码开放 | 文明 2 风格 |

#### 第 4 层：六边形网格库（只取数学与数据结构，不取玩法）

| 项目 | 星 | 语言 | 许可 | 可借鉴 |
|---|---|---|---|---|
| [vonWolfehaus/von-grid](https://github.com/vonWolfehaus/von-grid) | 391 | JS | MIT | 六边形/方形网格系统 |
| [Hexworks/mixite](https://github.com/Hexworks/mixite) | 193 | Kotlin | Apache-2.0 | **GUI 无关的六边形网格库**，多种网格布局 |
| [jeremyz/godot-hexgrid](https://github.com/jeremyz/godot-hexgrid) | 156 | GDScript | MIT | 专为"六角格棋盘游戏"设计的框架，主题含 `astar`/`lineofsight`/`wargame` ——**功能清单可直接对照** |
| [pgeerkens/HexGridUtilitiesForGames](https://github.com/pgeerkens/HexGridUtilitiesForGames) | 147 | C# | MIT | 寻路 + 视野（FOV） |
| [romlok/godot-gdhexgrid](https://github.com/romlok/godot-gdhexgrid) | 216 | GDScript | MIT | 六边形网格实现 |

---

### 三、深度架构分析：wesnoth/src 目录（最重要的一节）

Wesnoth 与我们的**语言相同（C++）、形态相同（六边形回合制）**，其 `src/` 目录本身就是一份"这类系统该有哪些模块"的权威答案。逐目录对应到本项目：

| Wesnoth 目录/文件 | 职责 | 本项目对应模块 |
|---|---|---|
| `map/` | 地图与六边形坐标 | 地图模块（六边形网格、坐标换算） |
| `terrain/` | 地形定义与地形规则 | 地形模块 |
| `units/` + `movetype.cpp` | 单位定义、移动类型（按地形+兵种决定消耗） | 作战单元 + **兵种通行矩阵** |
| `pathfind/` | 寻路（A\*、可达域） | 机动模块 |
| `actions/` | 行动执行（移动、攻击等） | 行动/命令模块 |
| `attack_prediction.cpp` | **战斗结果预测** | 交战裁决 + 战斗预测（原创功能） |
| `formula/` | **公式引擎**（规则以公式描述，而非硬编码） | 战斗力计算（数据驱动） |
| `ai/` | AI 决策 | 敌方指挥 AI |
| `whiteboard/` | **白板推演**（正式下令前的沙盘） | 计划推演（原创功能） |
| `replay/` | 回放 | 复盘回放 |
| `savegame/` + `serialization/` | 存档与序列化 | 推演记录存取（SQLite） |
| `synced_context` / `synced_commands` / `random_synced` / `synced_checkup` | **确定性同步**：只同步命令、同步随机数、哈希校验 | **联机对战架构（关键借鉴）** |
| `play_controller` / `playsingle_controller` / `playmp_controller` | 单机/联机/回放共用同一回合控制器 | 推演引擎的统一抽象 |
| `team.cpp` / `side_controller.hpp` | 阵营与各方控制权 | 红蓝阵营、控制权交接 |
| `game_state` / `game_board` | 全局状态与棋盘 | 战场态势 |
| `server/` + `network_asio.cpp` + `wesnothd_connection.cpp` | 联机服务器与网络层 | 联机模块 |
| `gui/` + `widgets/` + `display.cpp` + `draw_manager.cpp` | 界面与绘制 | GUI 模块 |
| `statistics.cpp` | 战果统计 | 推演统计与评分 |
| `mt_rng.cpp` / `random_deterministic.cpp` | 随机数（含确定性随机） | 裁决随机数（必须可复现） |

**结论**：我们的模块划分将参照这套结构，但按项目规模裁剪。其中 **`synced_*`（确定性同步）** 与 **`formula/`（公式引擎）** 是两项最能体现设计深度的借鉴，且**极少有课程作业会做到这一层**。

#### 其他项目的可借鉴点

- **TripleA**：`game-app` / `http-clients` / `lobby_server.yaml` / `triplea_maps.yaml` 的结构说明——**规则与地图数据外置**，引擎与内容分离；这是我们"想定文件（scenario）可编辑"需求的依据。
- **Panopticon**：兵棋平台 + RL 智能体接口——提示我们把 **AI 决策接口与推演引擎解耦**（便于后续接更强 AI，呼应课件"避免控制耦合"）。
- **godot-hexgrid**：其主题标签 `astar`、`lineofsight`、`wargame` 正好是一份**功能自查清单**（寻路、视线、战斗），可用于核对我们的需求是否遗漏。
- **Vaporum**：`Code/` + `Run/` 的极简结构 + WinSock2 联网，说明**小规模项目也能实现联网回合制**，做法上不必上重型框架。

---

### 四、雷同规避策略

**判断**：其它小组若做同类选题，最可能的检索路径是"开源 文明 → FreeCiv / Unciv / C-evo"。这三个项目**知名度最高、最容易被同时找到**。

**我们的差异化路径**：

1. **主参照选 Wesnoth（C++、六边形、回合制、同语言）**，而不是 FreeCiv/Unciv（C / Kotlin，且是"文明发展"型，与我们形态不符）。
2. **补参照选 TripleA（兵棋引擎）与 Vaporum（联网六边形回合制）**，覆盖"兵棋规则"与"联网"两个维度。
3. **战斗模型以文明六的指数伤害公式为基准**（这是一个有量化数据支撑的选择，而不是"抄个开源项目"）。
4. **架构上做两项超出课程作业常规深度的事**：确定性同步的联机、公式引擎驱动的战斗力计算（见《原创设计要点》）。
5. 引用文献中**明确列出检索方法与筛选理由**（见第一节），即使与他人引用同名项目，也能体现独立调研过程。

### 五、许可证提醒（写进约束条件）

- Wesnoth（GPL-2.0）、fheroes2（GPL-2.0）、glsmac（AGPL-3.0）、TripleA（GPL-3.0）均为**传染性许可证**：直接复制其代码会使本项目被迫同样开源。
- **本项目的处置**：**只借鉴架构思想与算法思路，不复制任何代码**；六边形网格数学按公开教材（Red Blob Games）自实现；美术素材不使用商业游戏资源。
- 这一条同时呼应课件第 2 章 2.6 节"软件工程伦理"，可写入 SRS 的约束条件。

---

### 参考链接

1. [wesnoth/wesnoth](https://github.com/wesnoth/wesnoth) ｜ [源码 src/ 目录](https://github.com/wesnoth/wesnoth/tree/master/src)
2. [triplea-game/triplea](https://github.com/triplea-game/triplea)
3. [ihhub/fheroes2](https://github.com/ihhub/fheroes2)
4. [afwbkbc/glsmac](https://github.com/afwbkbc/glsmac)
5. [shreyasnisal/Vaporum](https://github.com/shreyasnisal/Vaporum)
6. [ejrh/hex](https://github.com/ejrh/hex)
7. [Panopticon-AI-team/panopticon](https://github.com/Panopticon-AI-team/panopticon)
8. [sudasana/armcom2](https://github.com/sudasana/armcom2)
9. [yiyuezhuo/Hex-Wargame-JavaScript](https://github.com/yiyuezhuo/Hex-Wargame-JavaScript)
10. [yiyuezhuo/Late-Qing-Naval-Combat-Demo](https://github.com/yiyuezhuo/Late-Qing-Naval-Combat-Demo)
11. [jeremyz/godot-hexgrid](https://github.com/jeremyz/godot-hexgrid)
12. [Hexworks/mixite](https://github.com/Hexworks/mixite)
13. [pgeerkens/HexGridUtilitiesForGames](https://github.com/pgeerkens/HexGridUtilitiesForGames)
14. [yairm210/unciv](https://github.com/yairm210/unciv)
15. [Freeciv 地图格式（六边形说明）](https://freeciv.fandom.com/wiki/Map_format)

---
