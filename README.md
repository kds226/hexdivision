# hexdivision

可视化兵力部署与推演模拟系统。

| 项 | 内容 |
|---|---|
| 项目代号 | HD |
| 小组 | 第 1 组：邝代盛（组长，202405734048）、朱昊天、刘泽霖、胡日升 |
| 技术栈 | C++ / Qt |
| 当前阶段 | 需求分析——需求规格说明书 v0.1 已出，待评审 |

## 进度

- **已完成**：项目方案基线（八兵种体系、克制与伤害裁决、回合流程、设施与工程、联机方案）；
  《软件需求规格说明书》v0.1，含 Word 与 PDF 两种交付件、8 张图表。
- **进行中**：小组内评审与组间交叉评审。
- **下一步**：评审通过后升 v1.0 冻结需求基线，转入概要设计。

## 目录

```text
hexdivision/
├── README.md                       项目说明
├── CONTRIBUTING.md                 工程规范
├── CHANGELOG.md                    版本与基线变更
├── .clang-format  .clang-tidy      C++ 风格与静态检查
├── docs/
│   ├── requirements.md             《软件需求规格说明书》源文件
│   ├── requirements-baseline.md    需求基线（SRS 附件 A1~A3）
│   ├── reference.md                调研参考材料
│   ├── HD-SRS-001-requirements-v0.1.docx   Word 交付件
│   ├── HD-SRS-001-requirements-v0.1.pdf    PDF 交付件
│   └── process-log.md              分工、待办、会议、评审、变更
├── assets/diagrams/                图表源文件（mermaid，8 张）
├── assets/images/                  图表导出件（PNG，供两种交付件引用）
├── tools/                          生成脚本（图表 / Word / LaTeX PDF）
├── build/                          构建中间产物（不入库）
└── src/                            源代码（概要设计阶段起建立）
```

全仓库六份文档。只对某个子系统有意义的说明与代码放一起，即 `src/<子系统>/README.md`。

## 生成交付件

Word 与 PDF 两种交付件都由 `docs/requirements.md` 与 `assets/diagrams/` 生成，改动正文后重跑：

```powershell
pwsh tools/build_figures.ps1        # 图表：assets/diagrams/*.mmd -> assets/images/*.png
python tools/build_srs_docx.py      # Word 交付件
python tools/build_srs_latex.py     # PDF 交付件（需 xelatex）
```

依赖：Python 3（python-docx、Pillow、PyMuPDF）、draw.io Desktop、TeX Live（xelatex + ctex）。
Word 交付件的目录是域，打开后按 F9 更新即可。

## 参与方式

1. 动手前读一遍 [CONTRIBUTING.md](CONTRIBUTING.md)；
2. 代码写在自己的模块分支上（规范 §9.1、§9.2），**分支下必须有 README 写明输入输出**（规范 §9.3）；
3. 新增文档先取编号（规范 §2.2），写完在 `CHANGELOG.md` 登记；
4. 提交信息写 `<类型>: <简述>`（规范 §6.1）；
5. 基线冻结后的内容要改动，走变更流程（规范 §6.2）；
6. 提交前对照规范 §8.2 的自检清单逐条过一遍；
7. 提交前跑 `npm run lint:docs` 检查文档结构。

课程知识点要求与本项目的逐条对照见
`D:\虚拟C盘\大学计算\计算机软件基础\课程要求与知识点对照.md`——属课程侧材料，不在本仓库内。

## 版权

课程课件及其转写件不入库、不外传；不使用商业游戏素材；参考的开源项目只借鉴思路、不复制代码。
详见 [CONTRIBUTING.md](CONTRIBUTING.md) §7。
