# hexdivision

> 可视化兵力部署与推演仿真系统（Visualized Force Deployment and Simulation System）

[![Qt](https://img.shields.io/badge/Qt-5.14.2-41CD52?logo=qt&logoColor=white)](https://www.qt.io/)
[![C++](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=c%2B%2B&logoColor=white)]()
[![OpenGL](https://img.shields.io/badge/OpenGL-3.3-5586A4?logo=opengl&logoColor=white)]()
[![Tests](https://img.shields.io/badge/tests-158%20passed-brightgreen)]()
[![Build](https://img.shields.io/badge/build-0%20warnings-blue)]()
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11-lightgrey)]()

红蓝双方在 2000x2000 的方形战场上从对角出发（红方左上、蓝方右下），围绕三处矿场完成部署、争夺、推演与交战。系统采用 C++17 / Qt 5.14，
自研 OpenGL 3.3 等距渲染管线（程序化低模、HDR + 阴影 + 后期），推演内核与界面完全分离；推演结果以不可变快照在界面、
记录与联机三方共享。

![hexdivision 演示](assets/images/demo.gif)

## 快速启动

- Windows：双击根目录《启动游戏.lnk》（等价于运行 `build/hdapp3d/release/hddivision3d.exe`，Qt 运行库已部署在 exe 同目录）。
- 联机对战在正式开战前（大厅、房间浏览、等待对手/加入中）按 `Esc` 或点「返回封面」可退出联机并回到封面；等待页另有「退出联机」按钮。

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
| 胜负判定 | 一方全灭即分胜负；到达步数上限（默认 1200，可调）按「剩余造价 + 矿场×300 + 现金×0.2」积分判定，结束时弹结算面板 |
| 战术 AI | 按兵种分固定/前压/跟随，开局散开探图、发现敌人后接近射程开火；玩家指令可随时接管 |
| 部署阶段 | 启动封面「调试模式 / 联网对战」；顶栏「选择阵容」选红方或蓝方后「部署」才可用，部署菜单按大类 → 型号两级展开（型号带造价），当前开放坦克/装甲/火炮/步兵/雷达/无人机六类共 17 个型号；网格吸附、示例部署、导出想定 |
| 战争迷雾 | 视野、已探索记忆、敌我视角切换；迷雾在地表与模型上一致生效 |
| 密林与侦察 | 密林内单位默认不可锁定，雷达/无人机探测或近距离单位发现后暴露；雷达远程无武装，无人机近程无武装且仅步兵可反制；发现后树冠半透明 |
| 战术光带 | 射程圈、视野圈、弹道和移动路径用发光渐变三角带绘制，外辉光内亮芯；路径从车辆当前位置起算，Chaikin 切角成曲线并带方向箭头 |
| 联机与回放 | 主机广播快照、客户端上传指令；协议 v2 帧带 CRC32 与版本校验、想定同步；SQLite 逐步记录，支持回放 |
| 交战表现 | 交战单位细红圈、交战连线、曳光弹、爆炸粒子、伤害数字与战报日志 |
| 经济系统 | 采矿车开赴矿场产金（场内每辆每秒 +4，同一矿场双方不能同时开采），开战金钱等于部署余款，推演中可花金钱在本方半场投送增援 |
| 矿场争夺 | 三处矿场都在「红方左上—蓝方右下」对角线的中垂线上，双方路程相等；AI 占矿多就守、少就攻近且守备弱的场子，攒够钱还会补兵补车 |
| 经济开关 | 顶栏「经济」按钮或想定顶层 economy: false 可整体关闭矿场收入、占矿统计、增援投送与 AI 采买，推演中途切换立即生效 |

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
└── tests/                  Qt Test 单元测试（18 套件 174 项）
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
./build/tests/release/tests.exe               # 运行 158 项单元测试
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

- `tests.exe`：18 套件 177 项，覆盖几何、单元、武器、战斗、索敌、脚本、推演、寻路、AI、联机协议、SQLite 记录、Worker 线程等；
- 构建脚本无警告（`-Wall -Wextra`）；
- 推演确定性：同脚本 + 同指令 + 同种子结果一致；
- 快照/指令/脚本三类共享结构改动需同步界面、记录、联机并补测试，规范见 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 文档

| 文档 | 内容 |
|---|---|
| [需求规格说明书](docs/requirements.md) · [PDF](docs/HD-SRS-001-requirements-v0.3.pdf) | 功能域、约束、型号表、脚本格式、追踪矩阵 |
| [概要设计说明书](docs/design.md) · [PDF](docs/HD-HLD-001-design-v0.2.pdf) | 四层结构、模块划分与依赖、接口与数据设计 |
| [详细设计说明书](docs/detailed-design.md) · [PDF](docs/HD-DLD-001-detailed-design-v0.2.pdf) | 数据结构、接口签名、关键算法 |
| [测试报告](docs/test-report.md) · [PDF](docs/HD-STR-001-test-report-v0.2.pdf) | 环境、用例、缺陷与手动测试清单 |
| [知识库对照](docs/knowledge-map.md) | 课程知识点与项目实现、差距与改进建议 |
| [视觉与玩法调研](docs/inspiration-research.md) | 同类作品、UI/美术方案、AI 与实施路线 |
| [过程记录](docs/records.md) | 阶段进度、变更记录与待办 |
| [视图演进](docs/view-migration.md) | 2D → 3D → 2.5D 的演进与取舍 |

## 素材与致谢

- 地面载具与步兵：本项目程序化生成（代码内建模，无外部模型文件）；
- 飞机、无人机与部分场景道具：Quaternius（CC0）；UI 图标与面板：Kenney（CC0）；字体：Rajdhani、ZCOOL（OFL）；想定脚本自写；
- 不使用商业游戏素材，课程课件与教师材料不入库；
- 全部素材位于 `src/hdapp3d/assets/`（约 21 MB），随仓库提交。

## 已知限制

- 单位之间有占位碰撞（圆形半径 18，失效即刻让位），但寻路网格仍只含静态障碍，拥堵时只能靠局部避障绕行，极窄隘口仍可能排队；
- 火炮为固定单位，暂不支持转移阵地与架设表现；
- 目标选择按距离最近，尚无兵种优先级；
- 无音效与 BGM；仅一张想定地图；
- 步兵为程序化顶点动画，尚无 GLB 骨骼动画（Walk/Run/Shoot/Death 24 段片段未接入）；飞机/无人机仍用旧 OBJ；
- 远山、雾霾与部分单位材质仍需调参；无音效；陆地植被数量较大时低端机帧率未量化；
- 经济系统只有「矿场产金」一种收入，没有占领点、补给线或科技升级；采矿车只有 1 个型号，不计入「10 类武器 × 3 型号」的指标；
- 矿场是固定圆形区域，不可被占领（不翻旗、不归属某方）、摧毁或干扰，「归属」只体现为「此刻谁在里面开采」；
- UI 与联机仅有手动测试清单，尚无自动化测试。

## 分支

- `main`：当前开发分支（2.5D 版本）；
- `legacy-2d` / `legacy-3d`：历史版本存档，不再维护。

- 弹药与补给：弹药打空自动回本方基地圈补满；另有「补给车」跟随弹药最少的友军，靠近即补。
