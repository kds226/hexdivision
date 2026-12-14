# 知识库与项目对照

对照依据：本地知识库 course/知识库（2026-12-08 版，第2–6章与附章）与当前 main 实现。
结论：

- 课程九大知识点中 6 项完整落地、3 项部分落地（并发程序设计、数据结构、资源管理）。
- 第2章软件工程、第3章 OOP 核心、第6章 Qt 控件/信号槽/事件覆盖较好；第4章数据结构与第5章搜索排序只用到标准库与算法应用，没有手写结构；Qt 图形框架未使用；附章并发只覆盖线程门面与互斥锁。
- 评分风险最高的是并发程序设计、Qt 图形框架、数据结构手写实现；文档口径问题已在 2026-12-08 按四层继承与 fight() 实现统一，并修正并发现状与失效链接。
- 视觉与交互：2026-12-10 完成程序化载具/炮塔、HDR 阴影后期、步兵动画、程序化植被/地面/远山与战斗特效；GLB 骨骼动画仍未接入。

> 后续状态（2026-12-14 收尾）：本文为知识点详细对照附录，保留原始分析与差距；统计/结论以 docs/course-compliance.md 与 docs/test-report.md 的 v1.0 为准。收尾复核：测试 18 套件 183 项；部署菜单开放 11 大类 30 型号；防空可自动锁定 UAV（TestStepRunner::antiAirEngagesUav）；空袭/飞机轰炸已删除；新增计划/手册/总结/核查文档。九大知识点仍为 6 项覆盖、3 项部分（并发、数据结构、资源管理）。

## 1 九大知识点

| # | 知识点 | 项目落点 | 状态 | 说明 |
|---|---|---|---|---|
| 1 | GUI 程序设计 | src/hdapp3d/ui/mainwindow.cpp、ui/widgets.cpp | 覆盖 | QWidget 窗口、QVBoxLayout/QHBoxLayout/QGridLayout、自绘控件、小地图 |
| 2 | OOP 程序设计实践 | src/hdlib/domain/weapon.h、unit.h | 覆盖 | Troops 抽象基类 → Army/Airforce 军种 → 10 个类型 → 30 个型号，fight() 纯虚、虚析构、行为判定虚函数 |
| 3 | 人机交互 | ui/mainwindow.cpp、view/scene.cpp | 覆盖 | 选中/框选、右键 MoveTo、暂停/单步/重置、部署、鼠标与键盘事件 |
| 4 | 并发程序设计 | hdlib/sim/stepworker、core/log | 部分 | StepWorker 独立线程门面与测试已有，但主窗口仍用主线程 QTimer 驱动推演 |
| 5 | 数据结构 | hdlib/domain、sim、nav | 部分 | 使用 QVector/std::vector、QHash、std::priority_queue（A*）；未手写线性表/链表/树 |
| 6 | 网络交互 | hdlib/net/protocol、server、client | 覆盖 | TCP 握手、快照广播、指令上行、越权拦截；有协议与主从测试 |
| 7 | 面向对象建模与分析 | docs/requirements.md §7、docs/design.md | 覆盖 | 用例模型、数据模型、类图、顺序图、活动图、状态图 |
| 8 | 资源管理 | hdlib/core、hdapp3d/core/assets、infra/recordstore | 部分 | unique_ptr、Qt 对象树、资源路径解析、SQLite；未展示进程内存/句柄等 OS 资源管理 |
| 9 | 数据库管理 | hdlib/infra/recordstore | 覆盖 | SQLite 建库、写局/快照/单元状态、按局查询与回放 |

## 2 分章对照

### 第2章 软件工程基础

| 知识点 | 项目证据 | 状态 |
|---|---|---|
| 软件生命周期阶段 | docs/records.md 阶段进度、四份交付文档 | 覆盖 |
| 需求分析与建模 | docs/requirements.md 全文与追踪矩阵 | 覆盖 |
| 模块化、耦合与内聚 | docs/design.md §4.1 按七级耦合/内聚定级 | 覆盖 |
| 软件测试分级、黑盒/白盒 | docs/test-report.md；tests 18 套件 183 项 | 覆盖 |
| 缺陷与回归管理 | test-report 缺陷表 P-01~P-06、T-01~T-06 | 覆盖 |

### 第3章 面向对象程序设计

| 知识点 | 项目证据 | 状态 |
|---|---|---|
| 抽象基类与多态 | weapon.h：Troops 纯虚 fight()；virtual ~Troops | 覆盖 |
| 继承四层结构 | Troops → Army/Airforce → Tank/Artillery/... → TankLight/TankMedium | 覆盖 |
| 虚函数与动态绑定 | fight() 由 Army/Airforce 覆盖；requiresLineOfSight()/canEngage()/ignoresObstacles() 由类型覆盖 | 覆盖 |
| 构造/析构顺序、虚析构 | Unit、Troops 均 virtual ~；unique_ptr 管理型号对象 | 覆盖 |
| 封装、静态成员 | WeaponRegistry::instance()、私有型号表 | 覆盖 |
| 动态内存与智能指针 | 全库 51 处 unique_ptr，容器持值/指针 | 覆盖 |
| const 引用、运算符重载 | 接口普遍 const &；Unit 删除拷贝构造与赋值 | 覆盖 |
| 函数重载 | 无自定义重载函数（仅删除的 operator=） | 未覆盖 |
| 自定义模板/泛型 | 仅使用标准库模板，无自写 template | 未覆盖 |

### 第4章 数据结构基础

| 知识点 | 项目证据 | 状态 |
|---|---|---|
| 抽象数据类型 | Troops/Unit/Snapshot 等类封装数据与操作 | 覆盖 |
| 顺序表 | QVector/std::vector 存单元、快照、路径 | 覆盖 |
| 链表 | 无手写链表 | 未覆盖 |
| 栈与队列 | A* 用 std::priority_queue（堆）；待执行命令用 QVector 追加 | 部分 |
| 树与二叉树 | 未使用树结构 | 未覆盖 |
| 图与遍历、最短距离 | nav/navgrid 在 50×50 网格上做 A*（图搜索应用） | 部分 |
| 哈希表 | QHash 用于 ID 索引、AI 单位表 | 覆盖 |
| 时间复杂度/空间复杂度 | 代码注释与文档有局部说明，未系统分析 | 部分 |

### 第5章 搜索与排序

| 知识点 | 项目证据 | 状态 |
|---|---|---|
| 线性搜索 | targeting.cpp 遍历候选取最近 | 覆盖 |
| 二分查找 | 未使用 | 未覆盖 |
| 哈希搜索 | QHash 平均 O(1) 索引 | 覆盖 |
| 排序 | steprunner.cpp 用 std::sort 对快照单元排序 | 部分 |
| 堆与堆排序 | std::priority_queue 用于 A* 开放表（堆操作） | 部分 |
| 冒泡/快排/插入/希尔/选择/归并 | 均未手写 | 未覆盖 |

### 第6章 Qt GUI 开发

| 知识点 | 项目证据 | 状态 |
|---|---|---|
| Widgets 与窗口类 | QMainWindow/QWidget/QDialog 组件 | 覆盖 |
| 布局管理 | mainwindow.cpp 使用 QHBoxLayout/QVBoxLayout/QGridLayout | 覆盖 |
| 标签、按钮、数据控件 | ui/widgets.cpp 自绘按钮、单位卡、状态块 | 覆盖 |
| 信号与槽 | mainwindow.cpp 31 处 connect | 覆盖 |
| 事件机制与处理 | view/scene.cpp 重写鼠标、滚轮、键盘事件 | 覆盖 |
| QGraphics 图形框架 | 全工程 0 处 QGraphics*；视图为自绘 QOpenGLWidget | 未覆盖 |

### 附章 资源管理技术

| 知识点 | 项目证据 | 状态 |
|---|---|---|
| 进程与线程 | StepWorker 线程门面（测试覆盖）；主窗口未接入 | 部分 |
| 互斥与同步 | core/log 用 QMutex/QMutexLocker | 部分 |
| 信号量、PV、死锁 | 未使用 QSemaphore，无死锁/生产消费演示 | 未覆盖 |
| 进程间通信 | TCP socket（net/protocol）作为跨进程通信 | 覆盖 |
| 文件与数据库资源 | 资源路径解析、SQLite 记录库 | 覆盖 |

## 3 差距与建议

| 优先级 | 差距 | 建议 | 代价 |
|---|---|---|---|
| P0 | 文档结构表述落后于 Troops 四层继承与 fight() 实现；并发章节曾把 StepWorker 写成已接入；概设引用未入库的 course/ 文件 | 已按四层+fight 统一文档、修正并发当前状态、引用改为本文件 | 已完成 |
| P1 | 并发知识点只停留在库与测试，主窗口仍主线程驱动 | 把 StepWorker moveToThread 接入 MainWindow，替换 QTimer 驱动推演 | 约半天 |
| P2 | Qt 图形框架知识点未覆盖 | 用小地图改为 QGraphicsView/QGraphicsScene/QGraphicsItem 实现，兼顾框选与相机框 | 约半天 |
| P3 | 数据结构手写实现缺失 | 增加一个小型自写结构并在产品中使用（如环形缓冲用于命令/网络收包），补单测与复杂度说明 | 约半天 |
| P4 | 搜索/排序知识点覆盖弱 | 在回放/记录查询中使用二分或有序容器并注释复杂度；文档列出已有 std::sort 与堆的使用 | 约 2 小时 |
| P5 | OS 资源管理概念未体现 | 文档补充线程、互斥、套接字、文件句柄与 SQLite 连接的资源视图；无需强行改代码 | 约 1 小时 |

## 4 维护

知识库为本地课程参考（course/知识库，不入库）。知识库更新后，按章节核对本表；项目侧新增模块或算法时同步补证据。
