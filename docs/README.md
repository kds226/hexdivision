# 文档索引

项目：hexdivision（可视化兵力部署与推演仿真系统）。当前版本 v1.0，2026-12-15。

## 核心文档

| 文档 | 内容 | PDF |
|---|---|---|
| [需求规格说明](requirements.md) | 范围与约束、游戏规则、功能/非功能需求、数据接口、33 型号参数表、脚本格式 | [HD-SRS-001](HD-SRS-001-requirements-v1.0.pdf) |
| [设计文档](design.md) | 分层架构与模块、面向对象设计、核心数据结构、推演/寻路/视野/AI/联机/存储/渲染、并发与错误处理 | [HD-HLD-001](HD-HLD-001-design-v1.0.pdf) |
| [测试报告](test-report.md) | 单元/集成/系统/端到端测试、18 套件 183 项、缺陷与回归、覆盖与遗留 | [HD-STR-001](HD-STR-001-test-report-v1.0.pdf) |
| [用户手册](user-manual.md) | 运行与构建、三种模式、操作、机制速查、命令行、故障排查、限制 | [HD-UM-001](HD-UM-001-user-manual-v1.0.pdf) |

## 项目级文档

| 文档 | 内容 |
|---|---|
| [README](../README.md) | 项目概览、截图、功能、快速开始、架构、测试、限制、素材 |
| [CHANGELOG](../CHANGELOG.md) | 版本节点与近期改动 |
| [CONTRIBUTING](../CONTRIBUTING.md) | 构建、代码/文档约定、提交规范、发布流程 |
| [汇报演示](presentation/) | 汇报 PPT、PDF 预览与讲稿 |

## 约定

- **单一真相源**：需求编号与行为以 `requirements.md` 为准；模块、接口与算法以 `design.md` 为准；数值以源码 `src/hdlib/domain/weapon.cpp` 为准（附录 A 与之核对）；测试结果以 `tests.exe` 与 `test-report.md` 为准。
- **PDF 生成**：`python tools/build_docs_latex.py` 从 Markdown 生成 LaTeX 与 `docs/HD-*-v1.0.pdf`；不手改 PDF，构建说明见 [tools/README.md](../tools/README.md)。
- **截图**：`README.md` 与文档用图位于 `assets/images/`，随版本更新；不使用与当前界面不符的旧图。
- **历史**：旧版文档与教学材料不单独保留在 `docs/`；需要时查 Git 历史（2026-12-15 之前的提交）。
