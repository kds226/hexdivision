# hexdivision

> 可视化兵力部署与推演仿真系统（Visualized Force Deployment and Simulation System）

> **项目状态：开发完毕（v1.0，2026-12-14 功能冻结），进入维护期；后续仅做 debug 与缺陷修复，不新增功能。**
> 文档基线：[docs/README.md](docs/README.md)；课程要求核查：[docs/course-compliance.md](docs/course-compliance.md)；验收自评：[docs/project-summary.md](docs/project-summary.md)。

[![Qt](https://img.shields.io/badge/Qt-5.14.2-41CD52?logo=qt&logoColor=white)](https://www.qt.io/)
[![C++](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=c%2B%2B&logoColor=white)]()
[![OpenGL](https://img.shields.io/badge/OpenGL-3.3-5586A4?logo=opengl&logoColor=white)]()
[![Tests](https://img.shields.io/badge/tests-183%20passed-brightgreen)]()
[![Build](https://img.shields.io/badge/build-0%20warnings-blue)]()
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11-lightgrey)]()

红蓝双方在 2000x2000 的方形战场上从对角出发（红方左上、蓝方右下），围绕三处矿场完成部署、争夺、推演与交战。系统采用 C++17 / Qt 5.14，
自研 OpenGL 3.3 等距渲染管线（程序化低模、HDR + 阴影 + 后期），推演内核与界面完全分离；推演结果以不可变快照在界面、
记录与联机三方共享。

![hexdivision 演示](assets/images/demo.gif)

## 快速启动

- Windows：双击根目录《启动游戏.lnk》（等价于运行 `build/hdapp3d/release/hddivision3d.exe`，Qt 运行库已部署在 exe 同目录）。
- 联机对战在正式开战前（大厅、房间浏览、等待对手/加入中）按 `Esc` 或点「返回封面」可退出联机并回到封面；等待页另有「退出联机」按钮。

## 当前玩法要点

- 单人：己方作战单位开局原地驻停，右键地面移动 /「改向 / 待命 / 指定目标」，索敌与开火自动；采矿队自动往返矿场；对手 AI 行动。补给车选中后点「指定目标」再点我方单位，靠近进入绿圈补满弹药；每次补给后冷却 10 秒、共 4 次库存，回基地补满。
- 联机：双方各自手动部署己方（客户端用 Deploy 报文上传），开战后双方作战单位手操、开火自动；协议 v2 带 CRC32 与版本/字段严格校验；协议层 Script 同步有测试，主窗口当前以 Deploy 同步手动部署。
- 调试：双方 AI 自动对局，可切换观察红/蓝，可返回主界面。
- 飞机：仅无人机可部署（侦察、反隐，视野 200，不攻击）；攻击机/轰炸机不开放部署，也没有轰炸/空中打击机制。
- 分档：坦克/装甲越重血越高、越慢、伤害越高、同档射程一致；导弹车射程统一 240、越重血越少/越慢/伤害越高；雷达同血、越重越慢、视野越大；四类均越高越贵。

## 特性

| 模块 | 说明 |
|---|---|
| 2.5D 等距渲染 | 自研 QOpenGLWidget 渲染管线：实例化绘制、地形/植被/建筑/水面、迷雾可见性纹理、粒子与弹道特效 |
| 单位模型 | 地面载具由代码程序化生成低模，车体与炮塔分开网格；炮塔独立偏航、开火后坐；飞机/无人机仍用 OBJ |
| 光影与后期 | HDR 离屏渲染（RGBA16F）、ACES 色调映射、bloom、FXAA-lite、暗角与颗粒；2048² 方向光阴影 + 3×3 PCF |
| 步兵动画 | 行军摆臂迈腿、交战瞄准前倾、开火后坐、阵亡倒地；全部由顶点着色器按单位状态形变，不依赖骨骼文件 |
| 战场环境 | 程序化阔叶/针叶/枯树与树簇、三平面地面细节纹理、多圈远山、地图外崖壁与荒地 |
| 战斗反馈 | 炮口焰、点射/齐射、曳光与导弹尾迹、命中火花、爆炸焦痕、瞬时动光、屏幕震动；射击由快照累计开火次数驱动，并带射速与弹药补给 |
| 推演内核 | 固定步长推进、确定性随机、自动索敌、伤害裁决、弹药与造价约束；与界面零依赖，可独立测试 |
| 全局寻路 | 40 单位网格 A\* 寻路、障碍膨胀、禁止斜穿墙角、视线平滑；MoveTo 指令逐路径点行驶 |
| 胜负判定 | 一方全灭即分胜负；到达步数上限（默认 1680 ≈ 7 分钟，可调）按「剩余造价 + 矿场×300 + 现金×0.2」积分判定，结束时弹结算面板 |
| 战术 AI | 按兵种分固定/前压/跟随，开局散开探图、发现敌人后接近射程开火；玩家指令可随时接管 |
| 部署阶段 | 封面三入口：单人模式先到独立选方页（红/蓝 + 返回主界面/Esc），选中后对手按脚本预部署 6 单位、己方必须手动部署；联机双方各自手动部署后由主机合并开战；仅调试模式双方自动生成。部署菜单 11 大类 30 个可部署型号：坦克/装甲/火炮/导弹/步兵/反坦克/雷达/飞机（仅无人机）/防空/工兵/支援；网格吸附、清空、导出想定；固定火箭炮仅基地圈 |
| 战争迷雾 | 视野、已探索记忆、敌我视角切换；迷雾在地表与模型上一致生效 |
| 密林与侦察 | 密林内敌方单位普通目视完全不可见，只有雷达车或无人机视野才能发现并锁定；发现后树冠半透明，小地图/标签同步显隐；林中单位开火不自动暴露 |
| 战术光带 | 射程/视野/补给绿圈、弹道与移动路径用发光渐变绘制；地面路径从车辆当前位置接出、Chaikin 圆滑并贴地，无箭头；无人机直线移动（不做地面 A*）；补给车绿圈为补给范围，指定我方单位后靠近补满 |
| 联机与回放 | 主机权威广播快照、客户端上传指令/Deploy 手动部署；协议 v2 帧带 CRC32 与版本/字段严格校验、协议层 Script 同步测试；SQLite 逐步记录与回放；联机 e2e 通过 |
| 交战表现 | 交战单位细红圈、交战连线、曳光弹、爆炸粒子、伤害数字与战报日志；延迟弹药落地才结算；射速/弹药基数 |
| 防空与无人机 | 无人机仅侦察（视野 200、无攻击、直线越障）；防空仅对空并可自动锁定空中目标；步兵可打无人机；攻击机/轰炸机仅数据保留、不部署；无空袭/轰炸功能 |
| 经济系统 | 采矿队自动前往三路矿场（每路最多 1 支、不占预算；阵亡后该路 10 秒补员）；矿场每秒 +2，同一矿场双方不能同时开采；开战金钱等于部署余款，推演中可花金钱在本方半场投送增援 |
| 矿场争夺 | 三处矿场都在「红方左上—蓝方右下」对角线的中垂线上，双方路程相等；AI 占矿多就守、少就攻近且守备弱的场子，攒够钱还会补兵补车 |
| 经济开关 | 顶栏「经济」按钮或想定顶层 economy: false 可整体关闭矿场收入、占矿统计、增援投送与 AI 采买，推演中途切换立即生效 |
| 调试观察 | 双方 AI 自动对局，保留战争迷雾并可切换观察红/蓝；支持重生成、返回主界面 |

## 截图

| | |
|---|---|
| ![战场](assets/images/hero.png) | ![部署](assets/images/deploy.png) |
| 交战中的 2.5D 战场 | 部署阶段（网格吸附 + 预算） |
| ![迷雾](assets/images/fog.png) | ![AI 散开](assets/images/ai.png) |
| 战争迷雾与选中单位 | 战术 AI 开局散开推进 |

## 架构

![分层结构](assets/images/fig-architecture.png)

```text
src/
├── hdlib/                  推演内核静态库（无界面依赖，可独立测试）
│   ├── domain/             单元、武器、战场、索敌、伤害裁决
│   ├── sim/                固定步长推演、想定脚本、战术 AI
│   ├── nav/                全局寻路网格（A* + 视线平滑）
│   ├── core/ infra/        日志、SQLite 记录
│   ├── net/                TCP 协议、主机、客户端
│   └── ...
├── hdapp3d/                2.5D 客户端
│   ├── app/                入口与命令行参数
│   ├── view/               地形数据、OpenGL 场景、程序化模型、相机、迷雾、阴影与后期
│   ├── ui/                 启动封面、主窗口、自绘控件、小地图
│   ├── core/               资源路径解析
│   └── assets/             模型、字体、想定脚本、CC0 UI 素材
├── tools/                  文档构建脚本（Markdown → LaTeX → PDF）
└── tests/                  Qt Test 单元测试（18 套件 183 项）
```

分层约束：`hdlib` 只依赖 Qt Core/Network/Sql，包含任何界面头文件即编译失败；
`hdapp3d` 只做表现与交互。快照、指令、脚本格式由推演、记录、联机三方共享。

## 快速开始

### 环境

- Windows 10/11 x64
- Qt 5.14.2（MinGW 7.3 64-bit 套件）与 MinGW-w64 GCC 7.3
- 本机约定 Qt 安装于 `E:\Qt`，命令行入口 `E:\Qt\qt-env.cmd`

### 构建

```bash
cd build
qmake ../src/hddivision.pro
mingw32-make -j4
```

产物：

- `build/hdapp3d/release/hddivision3d.exe`：2.5D 主程序
- `build/tests/release/tests.exe`：单元测试
- `build/hdlib/release/libhdlib.a`：推演内核静态库

### 运行与测试

```bash
./build/hdapp3d/release/hddivision3d.exe      # 启动游戏
./build/tests/release/tests.exe               # 运行 183 项单元测试
```

无界面冒烟（用于截图/CI）：

```bash
./build/hdapp3d/release/hddivision3d.exe --deploydemo --deployauto --deploystart --steps 240 --god --hud shot.png
```

### 常用命令行参数

| 参数 | 作用 |
|---|---|
| `--steps N` | 直接推进 N 步 |
| `--god` | 上帝视角（关闭迷雾） |
| `--deploydemo / --deployauto / --deploystart` | 部署演示 / 自动部署 / 部署后开战 |
| `--selectfirst` | 选中第一个红方单位 |
| `--movetest` | 对首个单位下发一次 MoveTo 指令 |
| `--host PORT / --join HOST` | 开房 / 加入联机 |
| `--replay` | 回放最近一局 |
| `--hud PATH / --shot PATH` | 保存带 HUD 截图 / 纯场景截图后退出 |
| `--seq PREFIX` | 连拍 40 帧到 PREFIX_0.png …，用于抓交火瞬间 |
| `--camera x,y,zoom` | 指定镜头中心（领域坐标）与缩放，便于截图复现 |
| `--covershot PATH` | 保存启动封面截图后退出 |
| `--menushot PATH` | 保存部署菜单截图后退出 |
| `--report` | 输出状态报告 |
| `--noeconomy` | 关闭经济系统后运行 |
| `--play` | 自动开始推演 |
| `--combatdemo` | 持续播放交战特效 |

## 操作

| 操作 | 效果 |
|---|---|
| 左键点单位 / 拖框 | 选中 / 框选 |
| 右键点地面 | MoveTo（A\* 寻路，自动绕障） |
| 左键/中键/右键拖拽 | 平移相机；滚轮/方向键缩放与平移 |
| Q / E | 旋转视点（±15°） |
| 空格 | 开始 / 暂停 |
| 小地图点击 | 相机跳转 |
| 顶栏按钮 | 部署、待命、改向 90°、指定目标、取消覆盖、开房/加入/回放 |

## 测试与质量

- `tests.exe`：多层套件 183 项，覆盖几何、单元、武器、战斗、索敌、脚本、推演、寻路、AI、联机协议、SQLite 记录、Worker 线程等；
- 构建脚本无警告（`-Wall -Wextra`）；
- 推演确定性：同脚本 + 同指令 + 同种子结果一致；
- 快照/指令/脚本三类共享结构改动需同步界面、记录、联机并补测试，规范见 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 文档

文档体系与单一真相源见 [docs/README.md](docs/README.md)；v1.0 全套文档与 PDF 如下（旧版归档在 [docs/archive/2026-12-14-v0.x/](docs/archive/2026-12-14-v0.x/)）：

| 文档 | 内容 |
|---|---|
| [项目计划与可行性报告](docs/project-plan.md) · [PDF](docs/HD-PLAN-001-project-plan-v1.0.pdf) | 问题定义、可行性、瀑布阶段/里程碑、分工、风险、配置管理、验收与执行偏差 |
| [需求规格说明书](docs/requirements.md) · [PDF](docs/HD-SRS-001-requirements-v1.0.pdf) | 三层需求、范围边界、12 类 33 型号、规则、三类模型、追踪矩阵、脚本格式 |
| [概要设计说明书](docs/design.md) · [PDF](docs/HD-HLD-001-design-v1.0.pdf) | 分层结构、26 模块、耦合内聚、面向对象、接口与数据、并发、联机、视觉 |
| [详细设计说明书](docs/detailed-design.md) · [PDF](docs/HD-DLD-001-detailed-design-v1.0.pdf) | 数据结构选型、公共数据契约、领域/推演/基础/表现层算法、协议 v2、DB |
| [测试报告](docs/test-report.md) · [PDF](docs/HD-STR-001-test-report-v1.0.pdf) | 四级测试、18 套件 183 项、集成/系统/验收、缺陷 P/T 表、覆盖与遗留 |
| [用户操作手册](docs/user-manual.md) · [PDF](docs/HD-UM-001-user-manual-v1.0.pdf) | 启动/构建、三模式、操作、机制速查、命令行、FAQ、限制 |
| [项目总结与验收自评](docs/project-summary.md) · [PDF](docs/HD-SUM-001-project-summary-v1.0.pdf) | 完成情况、质量度量、创新点、评分自查、自评 29/30、维护计划、PPT 提纲 |
| [课程汇报 PPT](docs/HD-PPT-001-final-report-v1.0.pptx) · [PDF](docs/HD-PPT-001-final-report-v1.0.pdf) · [演讲者讲稿](docs/HD-PPT-001-speaker-notes-v1.0.md) | 18 页：初步构想 → 开发过程 → 底层模块 → 地图与数据 → 一步推演 → 视野判定 → 迷雾 → 寻路 → 兵种与型号 → 选目标与命中 → 补给/矿场/经济 → 快照与指令 → 联机 → 记录与回放 → AI 的使用 → 现场演示 → 致谢；P2 纯构想、P3 课件瀑布图、P4 目录树+四层；P5/P6/P9/P11/P12/P13/P14/P15 配真实代码，P10/P16 配课件原图；全部文字 ≥14pt（页码除外）；559 个入场动画、17 处转场；讲稿写入备注页（约 3,500 字） |
| [课程要求与知识点符合性核查](docs/course-compliance.md) · [PDF](docs/HD-COMP-001-course-compliance-v1.0.pdf) | 课件原文 34 条逐条、九大知识点、评分构成、偏差与答辩口径 |
| [项目过程记录](docs/records.md) · [PDF](docs/HD-REC-001-records-v1.0.pdf) | 阶段、分工、待办、评审/基线、变更日志（历史条目全部保留） |
| [文档总览](docs/README.md) | 瀑布阶段对应、单一真相源、基线与变更控制、阅读顺序 |
| [知识库对照](docs/appendix/knowledge-map.md) | 九大知识点、分章对照、差距与建议 |
| [视觉与玩法调研](docs/appendix/inspiration-research.md) | 历史调研：同类作品、UI/美术、AI 与实施路线 |
| [视图演进记录](docs/appendix/view-migration.md) | 历史记录：2D → 3D → 2.5D 的演进与取舍 |

## 素材与致谢

- 地面载具与步兵：本项目程序化生成（代码内建模，无外部模型文件）；
- 飞机、无人机与部分场景道具：Quaternius（CC0）；UI 图标与面板：Kenney（CC0）；字体：Rajdhani、ZCOOL（OFL）；想定脚本自写；
- 不使用商业游戏素材，课程课件与教师材料不入库；
- 全部素材位于 `src/hdapp3d/assets/`（约 21 MB），随仓库提交。

## 已知限制与维护说明

- **项目状态**：v1.0 开发完毕、功能冻结；后续只做 debug 与 bug 修复，不新增功能。缺陷修复升 v1.0.x，并更新 docs/records.md、docs/test-report.md 与受影响 PDF。
- **并发**：StepWorker 线程门面已实现并有 3 项测试；主窗口仍用主线程 QTimer 驱动推演（FR-CONC-01 部分）；联机 socket 在主线程事件循环异步执行。
- **数据结构/搜索**：以标准容器、QHash、std::priority_queue（A*）、std::sort 为主，无手写链表/树/排序；Qt 图形框架未使用（地图为自绘 QOpenGLWidget）；属知识点部分覆盖，见课程核查。
- **联机**：协议 v2、CRC32、严格校验、Script 协议同步与 Deploy 手动部署已完成并通过测试；主窗口的自动想定同步 UI 未接入，当前以 Deploy 同步双方手动部署。
- **UI/性能**：无自动化 UI 测试；1600×860 截图核对为主，1280×720 未单独自动化；低端集显帧率、内存、启动耗时未量化；仅 Windows x64 验证。
- **内容**：无音效/BGM；步兵为程序化顶点动画，无 GLB 骨骼；飞机/无人机仍用 OBJ；仅一张固定地图；EW/FAC（干扰/工事/工兵建造）仅接口预留；攻击机/战斗轰炸机数据保留但不部署，空袭/飞机轰炸已删除。
- **经济/平衡**：矿场固定、不可占领/摧毁；采矿队单型号；收入 8 金/秒（三矿 24 金/秒）；AI 与数值以 183 项回归与演示为准，未做大规模统计平衡。
- **文档**：v1.0 为收尾重写；旧版保留在 docs/archive/2026-12-14-v0.x/；历史变更保留在 docs/records.md。

## 分支与维护

- main：当前交付分支（v1.0）；personal/kds226：个人收尾分支；二者同步到同一收尾提交；远端为 Gitee 私有仓库。
- legacy-2d / legacy-3d：历史版本存档，不再维护。
- 维护原则：功能冻结；只修缺陷；改前登记 docs/records.md；改后跑 18 套件 183 项 + 相关专项（部署迷雾 6/6、联机 e2e、截图）；同步文档与 PDF；不提交构建产物/课程材料。

