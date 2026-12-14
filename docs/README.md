# 项目文档总览

> 项目：可视化兵力部署与推演仿真系统（hexdivision，项目代号 HD）
> 课程：2026 年秋季学期《软件技术基础》课程实践项目，教员庄东晔
> 小组：第 1 组（邝代盛、朱昊天、刘泽霖、胡日升）
> 当前版本：v1.0（2026-12-14）
> 项目状态：**开发完毕，功能冻结，进入维护期（后续仅做 debug 与缺陷修复）**

本文件是全部项目文档的入口与维护基线。文档按课程软件生命周期（瀑布模型）组织：每个阶段有唯一主文档、明确编号与版本；规则只在一处定义，其余文档引用编号或链接，不复制第二份。

## 1 文档清单与瀑布阶段对应

| 阶段 | 文档 | 编号 | 版本 | 状态 | 说明 |
|---|---|---|---|---|---|
| 问题定义、可行性、计划 | [项目计划与可行性报告](project-plan.md) · [PDF](HD-PLAN-001-project-plan-v1.0.pdf) | HD-PLAN-001 | v1.0 | 定稿 | 背景、范围、可行性、瀑布阶段与里程碑、分工、风险、配置管理 |
| 需求分析 | [软件需求规格说明书](requirements.md) · [PDF](HD-SRS-001-requirements-v1.0.pdf) | HD-SRS-001 | v1.0 | 基线 | 三层需求、功能/非功能/约束、三类模型、追踪矩阵、型号表、脚本格式 |
| 概要设计 | [概要设计说明书](design.md) · [PDF](HD-HLD-001-design-v1.0.pdf) | HD-HLD-001 | v1.0 | 基线 | 分层架构、26 个模块、耦合内聚、面向对象设计、接口与数据、并发与联机 |
| 详细设计 | [详细设计说明书](detailed-design.md) · [PDF](HD-DLD-001-detailed-design-v1.0.pdf) | HD-DLD-001 | v1.0 | 基线 | 数据结构、公共数据定义、领域/推演/基础/表现层算法与接口、出错处理 |
| 编码实现 | 源码 `src/`、构建脚本、[过程记录](records.md) | — | — | 完成 | C++17 / Qt 5.14.2，`hdlib` 17 个模块、`hdapp3d` 9 个模块，构建零告警 |
| 测试 | [测试报告](test-report.md) · [PDF](HD-STR-001-test-report-v1.0.pdf) | HD-STR-001 | v1.0 | 定稿 | 四级测试、18 套件 183 项、集成/系统/验收、缺陷与回归、覆盖与遗留 |
| 部署与使用 | [用户操作手册](user-manual.md) · [PDF](HD-UM-001-user-manual-v1.0.pdf) | HD-UM-001 | v1.0 | 定稿 | 安装构建、三种模式、操作、机制速查、命令行、FAQ、限制 |
| 验收与总结 | [项目总结与验收自评](project-summary.md) · [PDF](HD-SUM-001-project-summary-v1.0.pdf) | HD-SUM-001 | v1.0 | 定稿 | 完成情况、质量度量、创新点、自评、后续维护、汇报/PPT 提纲 |
| 课程要求核查 | [课程要求与知识点符合性核查](course-compliance.md) · [PDF](HD-COMP-001-course-compliance-v1.0.pdf) | HD-COMP-001 | v1.0 | 定稿 | 课件原文 34 条逐条核对、九大知识点、评分构成、偏差与口径 |
| 课程汇报（交付物） | [课程汇报 PPT](HD-PPT-001-final-report-v1.0.pptx) · [PDF 预览](HD-PPT-001-final-report-v1.0.pdf) · [演讲者讲稿](HD-PPT-001-speaker-notes-v1.0.md) | HD-PPT-001 | v1.0 | 定稿 | 15 页（设计思路 / 实现技术 / AI 的使用 / 现场演示 / 知识点对照 / 总结）；485 个入场动画、14 处转场；末页「启动游戏」按钮（PowerPoint 运行程序动作，指向 build/hdapp3d/release/hddivision3d.exe）；讲稿约 2,700 字写入备注页；16:9、深色封面/结语 + 浅色正文 |
| 过程与变更记录 | [项目过程记录](records.md) · [PDF](HD-REC-001-records-v1.0.pdf) | HD-REC-001 | v1.0 | 持续更新 | 阶段进度、分工、评审/基线、变更日志、决策记录；历史条目全部保留 |
| 附录 A | [知识点对照表](appendix/knowledge-map.md) | — | v1.0 | 附录 | 九大知识点、分章知识点与证据的详细对照 |
| 附录 B | [视觉与玩法调研](appendix/inspiration-research.md) | — | v1.0 | 附录 | 前期同类作品拆解与美术/交互方案（历史调研，结论已并入设计） |
| 附录 C | [视图演进记录](appendix/view-migration.md) | — | v1.0 | 附录 | 2D → 3D → 2.5D 的分支与取舍记录 |
| 历史归档 | [v0.x 基线归档](archive/2026-12-14-v0.x/) | — | v0.1–v0.3 | 归档 | 2026-12-14 收尾前的旧版 Markdown 与旧版 PDF，原文保留，不再修改 |
| 构建工具 | [tools/README.md](../tools/README.md) | — | — | 维护 | Markdown → LaTeX → PDF 的生成脚本与约定 |

> 旧版文档（v0.x）没有删除，完整保存在 `docs/archive/2026-12-14-v0.x/`，同时保留在 git 历史中。v1.0 是收尾整理后的正式基线。

## 2 单一真相源

| 事实类型 | 唯一维护位置 | 其他文档的做法 |
|---|---|---|
| 课程要求原文与出处 | `course/大作业要求梳理.md`、`course/原页截图/` | 引用条目号；不复制原文 |
| 需求编号、验收标准、范围边界 | `requirements.md` | 设计/测试/总结引用 `FR-*`、`NFR-*`、`CON-*` |
| 型号参数、造价、射程、视野 | 源码 `src/hdlib/domain/weapon.cpp`；镜像表见 `requirements.md` 附录 A | 其他文档只引用型号名或附录 A，不另抄一份全表 |
| 模块划分、依赖、耦合内聚 | `design.md` | 其他文档引用模块名与章节 |
| 数据结构、公共字段、算法、协议 | `detailed-design.md` | 其他文档引用结构名与章节 |
| 测试套件、通过数、缺陷记录 | `test-report.md`；实际结果由 `tests.exe` 产出 | 引用套件名与总数；不写过期数字 |
| 操作步骤与命令行参数 | `user-manual.md`、`README.md` 快速开始 | 其他文档只给场景，不重复按键步骤 |
| 过程、决策、变更、待办 | `records.md` | 其他文档写“决策见 records 日期条目” |
| 课程要求符合性、评分口径 | `course-compliance.md` | 总结/答辩引用其结论 |
| 知识点与课程内容的对应 | `appendix/knowledge-map.md` | 核查文档引用其章节 |

## 3 文档基线与变更控制

1. **功能冻结**：v1.0 之后不再新增功能；只接受缺陷修复、文档勘误与构建修复。
2. **变更登记**：任何代码或文档变更先登记到 `records.md` 的“变更记录”，写明现象、原因、改动、验证与影响；旧条目只追加不覆盖。
3. **版本规则**：功能或基线变更升 v1.x（本次收尾为 v1.0）；纯缺陷修复升 v1.0.x；文档勘误在修订记录中登记。
4. **评审与基线**：2026-12-14 组内评审通过，形成 v1.0 文档基线；课程验收前不再重写结构，只做勘误。评审记录见 `records.md`。
5. **历史保留**：每次基线归档到 `docs/archive/<日期>-<版本>/`；旧文档内容不删除。
6. **PDF 生成**：`python tools/build_docs_latex.py` 由 Markdown 生成 LaTeX 并编译 `docs/HD-*-v1.0.pdf`；构建环境与依赖见 `tools/README.md`。

## 4 阅读顺序

- 首次了解项目：本文件 → `README.md` → `project-summary.md` → `user-manual.md`。
- 对照课程要求/准备答辩：`course-compliance.md` → `appendix/knowledge-map.md` → `project-summary.md` 的“汇报与 PPT 提纲” → 成品 `HD-PPT-001`（讲稿见备注页或独立 Markdown）。
- 检查需求/设计/测试一致性：`requirements.md` §7 追踪矩阵 → `design.md` §3–§6 → `detailed-design.md` → `test-report.md`。
- 查历史决策：`records.md`（按日期倒序，全部历史条目保留）。

## 5 状态与已知缺口

- 代码：功能开发完成；18 套件 183 项测试全部通过；构建零告警；联机双实例 e2e 与雾回归通过。
- 文档：本表所列 v1.0 文档与 PDF 已全部生成；汇报 PPT、PDF 预览与讲稿已生成；旧版归档保留。
- 已知缺口（不影响交付，详见 `project-summary.md` §8 与 `course-compliance.md` §5）：主窗口仍由主线程 QTimer 驱动推演（`StepWorker` 线程门面已实现未接入）；数据结构以标准容器与 A* 应用为主，无手写链表/树；并发与资源管理知识点为部分覆盖；界面与联机无自动化 UI 测试；低端集显帧率未量化；无音效；飞机类仅无人机可部署（攻击机/轰炸机数据保留、不开放，空中打击功能已按需求删除）。
- 后续：只做 bug 修复与稳定性维护，不新增功能；修复后更新 `test-report.md` 与 `records.md`，重新生成受影响 PDF。
