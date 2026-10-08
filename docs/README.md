# 文档索引

> 项目级文档放本目录；**只对某个子系统有意义的文档与代码放一起**（`src/<子系统>/README.md`）。
> 文档编号、版本与写法见 [CONTRIBUTING.md](../CONTRIBUTING.md) 第 2 节。

---

## 一、文档清单

| 文件 | 对应生命周期阶段（课件 2.2） | 编号 | 状态 |
|---|---|---|---|
| [scope.md](scope.md) | 定义期 · 问题定义 | HD-SCP-001 | 待编写 |
| [feasibility.md](feasibility.md) | 定义期 · 可行性研究 | HD-FSR-001 | 待编写 |
| **[requirements.md](requirements.md)** | 定义期 · **需求分析** | **HD-SRS-001** | **★ 当前阶段** |
| [requirements-baseline.md](requirements-baseline.md) | 需求分析（SRS 附件） | HD-SRS-001-A1~A3 | 已封版 v1.0，待评审 |
| [design.md](design.md) | 开发期 · 概要设计 | HD-HLD-001 | 待编写 |
| [detailed-design.md](detailed-design.md) | 开发期 · 详细设计 | HD-DLD-001 | 待编写 |
| [test-report.md](test-report.md) | 开发期 · 测试 | HD-STR-001 | 待编写 |
| [maintenance.md](maintenance.md) | 维护期 · 运行维护 | HD-MNT-001 | 待编写 |
| [process-log.md](process-log.md) | 贯穿全程（分工/会议/评审/变更） | — | 持续追加 |
| [reference/](reference/) | 需求获取的调研材料 | — | 已归档 |

> `scope.md`、`feasibility.md` 等项目背景由课件直接给定，篇幅可精炼，但**必须存在**——
> 缺一份即视为该阶段未完成（见 CONTRIBUTING.md 第 1 节）。

---

## 二、生命周期阶段 ↔ 文档 对照

课件 2.2 节给出软件生命周期的三阶段九项任务与产出物，本项目的对应关系：

```
软件定义期                        软件开发期                        运行维护期
├─ 问题定义 ──→ scope.md          ├─ 概要设计 ──→ design.md          └─ 运行维护 ──→ maintenance.md
├─ 可行性研究 → feasibility.md    ├─ 详细设计 ──→ detailed-design.md
└─ 需求分析 ──→ requirements.md ★ ├─ 编码实现 ──→ src/
                                  └─ 测试 ─────→ test-report.md
```

---

## 三、参考材料（reference/）

调研阶段的分析成果，属**过程材料**而非交付物；正式结论以 SRS 及其基线附件为准。

| 文件 | 内容 | 使用的获取方法 |
|---|---|---|
| [civ6-mechanics.md](reference/civ6-mechanics.md) | 《文明六》机制参考：三轮调研合并（机制总览 / 战斗机制深度 / 与现行方案的对照检查） | 文档分析 |
| [open-source-survey.md](reference/open-source-survey.md) | 开源同类项目调研：14 组关键词量化普查 + 6 个项目源码结构分析 + 雷同规避 + 许可风险 | 文档分析 |
| [courseware-notes.md](reference/courseware-notes.md) | 课件原文逐图核对结论（兵种枚举、地形类型、项目性质） | 文档分析 |

> 课件要求的正规获取方法为：访谈、问卷、观察、文档分析、头脑风暴。
> 本项目实际采用**文档分析 + 组内头脑风暴**，头脑风暴记录见 [process-log.md](process-log.md)。
