# hexdivision

可视化兵力部署与推演仿真系统（Visualized Force Deployment and Simulation System）。

- 公开仓库（GitCode）：<https://gitcode.com/gcw_GtTHzau8/hexdivision>
- Gitee 镜像：<https://gitee.com/kds226/hexdivision>

红蓝双方在 2000×2000 战场上从对角出发，围绕三处矿场完成部署、争夺、推演与交战。客户端使用 C++17 / Qt 5.14.2，渲染为自研 OpenGL 3.3 等距管线；推演内核与界面分离，界面、记录与联机共用不可变快照。

[![Qt](https://img.shields.io/badge/Qt-5.14.2-41CD52?logo=qt&logoColor=white)](https://www.qt.io/)
[![C++](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=c%2B%2B&logoColor=white)]()
[![OpenGL](https://img.shields.io/badge/OpenGL-3.3-5586A4?logo=opengl&logoColor=white)]()
[![Tests](https://img.shields.io/badge/tests-183%20passed-brightgreen)]()
[![Build](https://img.shields.io/badge/build-0%20warnings-blue)]()
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11-lightgrey)]()

## 截图

| | |
|---|---|
| ![战场](assets/images/hero.png) | ![部署](assets/images/deploy.png) |
| 中部矿区交战（调试模式，双方 8 单位完整阵容） | 部署阶段（预算 2000、网格吸附） |
| ![迷雾](assets/images/fog.png) | ![人机](assets/images/ai.png) |
| 战争迷雾与选中单位（调试模式） | 单人对手 9 单位在中部矿场外围扇位（上帝视角） |

## 动图

| | |
|---|---|
| ![战斗演示](assets/images/demo.gif) | ![人机开局](assets/images/ai.gif) |
| 中部矿区交战（调试模式，40 帧 / 90 ms 连拍） | 单人对手 9 单位进入中部矿场外围扇位 |

## 功能

| 模块 | 说明 |
|---|---|
| 2.5D 渲染 | 自研 QOpenGLWidget 管线：实例化绘制、程序化地形与植被、迷雾可见性纹理、粒子与弹道特效 |
| 光影与后期 | HDR RGBA16F 离屏渲染、ACES 色调映射、bloom、FXAA-lite、暗角与颗粒；2048² 方向光阴影 + 3×3 PCF |
| 单位模型 | 地面载具由代码程序化生成，车体与炮塔独立网格；炮塔独立偏航与开火后坐；飞机/无人机使用 OBJ |
| 步兵动画 | 顶点着色器按单位状态驱动摆臂、迈腿、瞄准、后坐与倒地，不依赖骨骼文件 |
| 战斗反馈 | 炮口焰、点射/齐射、曳光与尾迹、命中火花、爆炸焦痕、瞬时动光、屏幕震动；固定火箭炮使用加重弹体、双层曳尾与更大落地爆炸 |
| 推演内核 | 固定步长、确定性随机、自动索敌、伤害裁决、弹药与预算约束；与界面零依赖，可独立测试 |
| 寻路与移动 | 50×50 网格 A*，40 单位格、障碍膨胀、禁止斜穿墙角、视线平滑；圆形占位避让；无人机直线移动 |
| 视野与密林 | 两层迷雾、障碍遮挡视线；密林内目标仅雷达/无人机可发现；只锁定当前可见目标；开火不暴露 |
| 结算 | 全灭判负；到达步数上限按“剩余造价 + 矿场×300 + 现金×0.2”积分判定，弹出结算面板 |
| 单人模式 | 玩家手操（开局驻停、右键移动/待命/改向/指定目标，开火自动）；对手 AI 为 9 单位固定阵容，开局前往中部矿场外围交错扇位散开，无目标回扇位、不推基地；单人内兵种移速 ×1.25 |
| 联机模式 | TCP 长连接，主机权威；协议 v2 帧带 CRC32 与严格校验；双方手动部署后开战，客户端上传指令，主机广播快照 |
| 调试模式 | 双方各 8 单位完整自检阵容 + 3 采矿队自动部署、自动对局；保留原三路分兵/守矿 AI 与原移速；可切观察方、重生成、返回主界面 |
| 经济与补给 | 每方 3 支免费采矿队分三路；独占矿场每车 +8 金/秒，争夺中停产；部署余款为开战现金，可投送增援；补给车 4 次库存、绿圈补弹、10 秒冷却、回基地补满 |
| 记录与回放 | SQLite 三表（run/snapshot/unit_state）逐步记录；按局读取快照回放；写库失败只提示、不中断推演 |
| 命令行工具 | 自动部署、推演步数、状态报告、截图/连拍、联机自动测试、回放、部署迷雾回归 |

## 快速开始

- Windows 10/11 x64：双击根目录 `startup.lnk`（指向 `build/hdapp3d/release/hddivision3d.exe`，Qt 运行库位于 exe 同目录）。
- 构建环境：Qt 5.14.2（MinGW 7.3 64-bit）与 MinGW-w64 GCC 7.3；本机约定 Qt 位于 `E:\Qt`，命令行入口 `E:\Qt\qt-env.cmd`。

```bash
cd build
qmake ../src/hddivision.pro
mingw32-make -j4
```

产物：

- `build/hdapp3d/release/hddivision3d.exe`：主程序
- `build/tests/release/tests.exe`：单元测试
- `build/hdlib/release/libhdlib.a`：推演内核静态库

运行与测试：

```bash
./build/hdapp3d/release/hddivision3d.exe
./build/tests/release/tests.exe
```

无界面冒烟与截图：

```bash
./build/hdapp3d/release/hddivision3d.exe --debug --steps 300 --report
./build/hdapp3d/release/hddivision3d.exe --deployauto --deploystart --steps 300 --god --camera 1000,1000,110 --hud shot.png
```

常用参数：

| 参数 | 作用 |
|---|---|
| `--steps N` | 直接推进 N 步 |
| `--god` | 关闭迷雾（上帝视角） |
| `--deploydemo / --deployauto / --deploystart` | 部署演示 / 当前方自动部署 / 部署后开战 |
| `--debug` | 启动调试模式（双方 AI 自动） |
| `--selectfirst / --movetest` | 选中首个红方单位 / 下发一次 MoveTo |
| `--host PORT / --join HOST` | 开房 / 加入联机 |
| `--replay` | 回放最近一局 |
| `--hud PATH / --shot PATH` | 保存整窗截图 / 纯场景截图后退出 |
| `--camera x,y,zoom` | 指定镜头中心（领域坐标）与缩放 |
| `--report` | 向标准输出打印状态与单位列表 |
| `--noeconomy` | 关闭经济系统后运行 |
| `--play / --combatdemo` | 自动开始 / 持续播放交战特效 |

## 操作

| 操作 | 效果 |
|---|---|
| 左键点单位 / 拖框 | 选中 / 框选 |
| 右键点地面 | MoveTo（A* 寻路，自动绕障） |
| 左键/中键/右键拖拽 | 平移相机；滚轮/方向键缩放与平移 |
| Q / E | 旋转视点（±15°） |
| 空格 | 开始 / 暂停 |
| 小地图点击 | 相机跳转 |
| 顶栏按钮 | 部署、待命、改向 90°、指定目标、取消覆盖、开房/加入/回放 |

完整操作与机制见 [用户手册](docs/MANUAL.md)。

## 架构

![分层结构](assets/images/fig-architecture.png)

```text
src/
├── hdlib/                  推演内核静态库（无界面依赖，可独立测试；17 个模块）
│   ├── domain/             单元、武器、战场、索敌、伤害裁决、几何
│   ├── sim/                固定步长推演、想定脚本、战术 AI、占位避让、线程门面
│   ├── nav/                A* 寻路网格与路径平滑
│   ├── infra/              SQLite 记录与回放
│   ├── net/                TCP 协议、主机、客户端、发现
│   └── core/               日志
├── hdapp3d/                2.5D 客户端（9 个模块 + 入口）
│   ├── app/                入口与命令行
│   ├── view/               地形、OpenGL 场景、程序化模型、相机、迷雾、阴影与后期
│   ├── ui/                 封面、主窗口、自绘控件、小地图、结算面板、联机大厅
│   ├── core/               资源路径解析
│   └── assets/             模型、字体、想定脚本、CC0 UI 素材
└── tests/                  Qt Test 单元测试（18 套件 183 项）
```

分层约束：`hdlib` 只依赖 Qt Core/Network/Sql，不包含界面头文件；`hdapp3d` 只做表现与交互。快照、指令、脚本格式由推演、记录、联机三方共享。设计细节见 [设计文档](docs/ARCHITECTURE.md)。

## 测试与质量

- `tests.exe`：18 套件 183 项，覆盖几何、单元、武器、战斗、索敌、脚本、推演、寻路、AI、联机协议、SQLite 记录、Worker 线程等；
- 构建开启 `-Wall -Wextra`，零告警；
- 推演确定性：同脚本、同指令、同种子结果一致；
- 另有联机双实例端到端、部署迷雾回归、截图专项与命令行冒烟；
- 当前限制见下文“已知限制”，测试明细见 [测试报告](docs/TESTING.md)。

## 文档

文档索引与维护约定见 [docs/README.md](docs/README.md)。PDF 由 `tools/build_docs_latex.py` 从 Markdown 生成。

| 文档 | 内容 |
|---|---|
| [需求规格说明](docs/REQUIREMENTS.md) · [PDF](docs/REQUIREMENTS.pdf) | 范围与约束、游戏规则、功能/非功能需求、数据接口、33 型号参数表、脚本格式 |
| [架构设计](docs/ARCHITECTURE.md) · [PDF](docs/ARCHITECTURE.pdf) | 分层架构与模块、面向对象设计、数据结构、推演/寻路/视野/AI/联机/存储/渲染、并发与错误处理 |
| [测试报告](docs/TESTING.md) · [PDF](docs/TESTING.pdf) | 单元/集成/系统/端到端测试、18 套件 183 项、缺陷与回归、覆盖与遗留 |
| [用户手册](docs/MANUAL.md) · [PDF](docs/MANUAL.pdf) | 启动与构建、三种模式、操作、机制速查、命令行、故障排查、限制 |
| [变更记录](CHANGELOG.md) · [完整历史](HISTORY.md) | 版本变更；早期阶段进度、分工、评审、逐条变更与决策完整保留在 HISTORY |
| [贡献指南](CONTRIBUTING.md) | 构建、测试、代码与文档约定、提交规范 |
| [致谢与素材](CREDITS.md) · [许可证](LICENSE) | 第三方素材与许可；项目代码与文档采用 MIT |
| [汇报演示](docs/presentation/) | [SLIDES.pptx](docs/presentation/SLIDES.pptx)、[SLIDES.pdf](docs/presentation/SLIDES.pdf)、[NOTES.md](docs/presentation/NOTES.md) |
| [文档索引](docs/README.md) | 文档清单、单一真相源与 PDF 构建约定 |

## 已知限制

- **并发**：`StepWorker` 线程门面已实现并有测试；主窗口仍由主线程 `QTimer` 驱动推演；联机 socket 在主线程事件循环异步执行。
- **数据结构与搜索**：以标准容器、`QHash`、`std::priority_queue`（A*）、`std::sort` 为主，无手写链表/树/排序；未使用 Qt 图形框架（地图为自绘 `QOpenGLWidget`）。
- **联机**：协议 v2、CRC32、严格校验、Script 同步与 Deploy 手动部署已完成并通过测试；主窗口的自动想定同步 UI 未接入，当前以 Deploy 同步双方手动部署。
- **界面与性能**：无自动化 UI 测试；以 1600×860 截图核对为主，1280×720 未单独自动化；低端集显帧率、内存、启动耗时未量化；仅验证 Windows x64。
- **内容**：无音效/BGM；步兵为程序化顶点动画，无 GLB 骨骼；飞机/无人机使用 OBJ；仅一张固定地图；干扰/工事/工兵建造仅接口预留；攻击机/战斗轰炸机保留数据但不部署，无空袭/轰炸功能。
- **平衡**：矿场固定、不可占领/摧毁；采矿队单型号；独占矿场 +8 金/秒/车（三矿 24/秒）；单人对手 9 单位、调试 8 单位；数值以 183 项回归与演示为准，未做大规模统计平衡。
- **运行环境**：仅 Windows 10/11 x64；根目录 `startup.lnk` 为工作区快捷方式，移动仓库后需重新指向 exe。

## 素材与致谢

地面载具、步兵、地形、植被、建筑与特效由本项目程序化生成；飞机/无人机、UI 图标、字体等第三方素材及其许可（CC0 / OFL）见 [CREDITS.md](CREDITS.md)。不使用商业游戏素材，不包含教学材料与未授权参考资料。

## 分支与许可

- `main`：交付分支；`personal/kds226`：个人收尾分支；两者保持同步。公开仓库：GitCode（主）与 Gitee（镜像）；两个远端保持同步。
- `legacy-2d` / `legacy-3d`：历史版本存档，不再维护。
- 项目代码与文档采用 [MIT License](LICENSE)；第三方素材遵循各自许可，详见 [CREDITS.md](CREDITS.md)。对外发布时请保留 `LICENSE`、`CREDITS.md` 与第三方许可文本。
