# 变更记录

## 2026-10-08 · 图表改用 TikZ，增补总体方案与 PDF 交付件

- **图表重画**：8 张图（新增系统构成图）改用 TikZ 绘制，单色系、矢量输出；
  一份 `.tex` 源同时供 LaTeX 直接嵌入与 Word 引用（300 dpi PNG）。原 mermaid 图源已移除。
- **内容修订**：新增「2.5 系统总体方案」（一局推演、系统构成、核心机制、参与模式、可复现性），
  使读者先掌握全貌再读需求；去掉正文中"参照某游戏""此前讨论过"等上下文残留与仓库内部路径引用。
- **新增 PDF 交付件** `docs/HD-SRS-001-requirements-v0.1.pdf`（35 页），由 `tools/build_srs_latex.py`
  用 xelatex 编译，图表为矢量。
- 新增 `tools/build_srs_latex.py`；`tools/build_srs_docx.py` 改为按图片引用生成。
## 2026-10-08 · 需求规格说明书补 ER 模型并出 Word 版

- 需求建模补 **ER 图**（实体-属性-关系），与 UML 类图并列作为数据模型的两种表达；图源 7 张。
- 新增 Word 交付件 `docs/HD-SRS-001-requirements-v0.1.docx`（30 页 / 32 表 / 7 图 / 约 9400 字）：
  含封面、目录（域，可 F9 更新）、页码、图表编号与题注。
- 新增 `tools/build_srs_docx.py`：由 `docs/requirements.md` 与 `assets/` 自动生成该 Word 件，可复现。
- 新增 `assets/images/`（图表导出件，供 Word 引用）。
## 2026-10-08 · 软件需求规格说明书初稿

新增 `docs/requirements.md`（HD-SRS-001，v0.1）：三层需求条目化——约束条件 12 条、
功能需求 68 条（13 个域）、非功能需求 21 条（ISO 六特性）；含数据流图、用例模型、数据模型、
行为模型四类模型与四张 mermaid 图源（`assets/diagrams/`）；含需求追踪矩阵与评审安排。

未评审，通过后升 v1.0 并冻结为需求基线。
基线与重要变更，按时间倒序。基线规则见 [CONTRIBUTING.md](CONTRIBUTING.md) 第 1、4 节。

## 2026-10-08 · 需求基线与工程结构定型

### 需求基线（未评审）

方案基线建立，见 [docs/requirements-baseline.md](docs/requirements-baseline.md)。要点：

- 兵种 8 个 = 课件给定的 6 个（步兵/装甲兵/炮兵/防空兵/侦察兵/电子对抗兵）+ 工兵 + 空军；
- 伤害公式 `30 × e^(Δ强度/25) × random(0.75,1.25)`；
- 克制主循环 步兵 +10 → 装甲兵 +10 → 炮兵 +5 → 步兵；防空兵 +15 → 空军；
- 空军必须驻留基地、作战半径有限；
- 设施 6 类：指挥所（兼空军基地）、野战机场、防御工事、桥梁、隧道、道路；
- 联机采用确定性同步：只同步命令 + 同步随机数 + 回合末哈希校验；
- 删去沼泽（课件地形只列山地/河流/平原，且其作用已被山地与河流覆盖）。

调研过程材料见 [docs/reference.md](docs/reference.md)。

### 工程结构

- 路径全用 ASCII；文档按主题分而非按生命周期分；文档与代码就近放置；
- 五份规范合并为 `CONTRIBUTING.md`，分工/会议/评审/变更合并为 `docs/process-log.md`，
  文明六三轮调研合并为 `docs/reference.md`；
- 删除全部占位 README 与空目录，文档总数定为 6 份；
- 代码风格与静态检查由 `.clang-format`、`.clang-tidy` 约束。

结构选型依据见 [README.md](README.md)「为什么这样组织」。

### 说明

课件及其转写件不入库（版权归授课教员）。需求基线尚未评审，通过后冻结为 v1.0。
