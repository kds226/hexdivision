# 文档索引

hexdivision（可视化兵力部署与推演仿真系统），当前版本 v1.0（2026-12-15）。

- 公开仓库（GitCode）：<https://gitcode.com/gcw_GtTHzau8/hexdivision>
- Gitee 镜像：<https://gitee.com/kds226/hexdivision>

## 核心文档

| 文档 | 内容 | PDF |
|---|---|---|
| [REQUIREMENTS](REQUIREMENTS.md) | 范围与约束、游戏规则、功能/非功能需求、数据接口、33 型号参数表、脚本格式 | [REQUIREMENTS.pdf](REQUIREMENTS.pdf) |
| [ARCHITECTURE](ARCHITECTURE.md) | 分层架构与模块、面向对象设计、核心数据结构、推演/寻路/视野/AI/联机/存储/渲染、并发与错误处理 | [ARCHITECTURE.pdf](ARCHITECTURE.pdf) |
| [TESTING](TESTING.md) | 单元/集成/系统/端到端测试、18 套件 183 项、缺陷与回归、覆盖与遗留 | [TESTING.pdf](TESTING.pdf) |
| [MANUAL](MANUAL.md) | 运行与构建、三种模式、操作、机制速查、命令行、故障排查、限制 | [MANUAL.pdf](MANUAL.pdf) |

## 项目级文档

| 文档 | 内容 |
|---|---|
| [README](../README.md) | 项目概览、动图与截图、功能、快速开始、架构、测试、限制、素材 |
| [CHANGELOG](../CHANGELOG.md) | 版本变更与发布说明 |
| [HISTORY](../HISTORY.md) | 2026-10 至 2026-12-16 的完整阶段进度、分工、评审、变更与决策记录 |
| [CONTRIBUTING](../CONTRIBUTING.md) | 构建、代码/文档约定、提交规范、发布流程 |
| [CREDITS](../CREDITS.md) · [LICENSE](../LICENSE) | 第三方素材与许可 |
| [汇报演示](presentation/) | [SLIDES.pptx](presentation/SLIDES.pptx)、[SLIDES.pdf](presentation/SLIDES.pdf)、[NOTES.md](presentation/NOTES.md) |

## 约定

- **单一真相源**：需求与行为以 `REQUIREMENTS.md` 为准；模块、接口与算法以 `ARCHITECTURE.md` 为准；数值以源码 `src/hdlib/domain/weapon.cpp` 为准（REQUIREMENTS 附录 A 与之核对）；测试结果以 `tests.exe` 与 `TESTING.md` 为准。
- **PDF 生成**：`python tools/build_docs_latex.py` 从 Markdown 生成 LaTeX 与 `docs/*.pdf`；不手改 PDF。
- **图片与动图**：文档图片位于 `assets/images/`，由当前版本 exe 拍摄；README 含 `demo.gif`（战斗）与 `ai.gif`（人机开局）。
- **历史**：完整阶段与逐条变更记录在 [HISTORY](../HISTORY.md)；旧版文档可从 Git 历史（2026-12-16 之前提交）查看。
