# hexdivision

可视化兵力部署与推演模拟系统。

| 项 | 内容 |
|---|---|
| 项目代号 | HD |
| 小组 | 第 __ 组：邝代盛（组长，202405734048）、朱昊天、刘泽霖、胡日升 |
| 技术栈 | C++ / Qt |
| 当前阶段 | 需求分析 |

## 进度

- **已完成**：项目方案基线——八兵种体系、克制与伤害裁决、回合流程、设施与工程、联机方案
- **进行中**：需求分析与建模，产出《软件需求规格说明书》
- **下一步**：概要设计

## 目录

```text
hexdivision/
├── README.md                       项目说明
├── CONTRIBUTING.md                 工程规范
├── CHANGELOG.md                    版本与基线变更
├── .clang-format  .clang-tidy      C++ 风格与静态检查
├── docs/
│   ├── requirements.md             《软件需求规格说明书》
│   ├── requirements-baseline.md    需求基线（SRS 附件 A1~A3）
│   ├── reference.md                调研参考材料
│   ├── HD-SRS-001-requirements-v0.1.docx   《软件需求规格说明书》Word 交付件
│   ├── HD-SRS-001-requirements-v0.1.pdf    《软件需求规格说明书》PDF 交付件
│   └── process-log.md              分工、待办、会议、评审、变更
├── assets/tikz/                    图表源文件（TikZ，8 张，矢量）
├── assets/images/                  图表导出件（300 dpi PNG，供 Word 引用）
├── tools/                          生成脚本（Word / LaTeX PDF / 图表）
├── build/                          构建中间产物（不入库）
└── src/                            源代码
```

全仓库六份文档。只对某个子系统有意义的说明与代码放一起，即 `src/<子系统>/README.md`。

## 参与方式

1. 动手前读一遍 [CONTRIBUTING.md](CONTRIBUTING.md)；
2. 新增文档先取编号（规范 §2.2），写完在 `CHANGELOG.md` 登记；
3. 提交信息写 `<类型>: <简述>`（规范 §6.1）；
4. 基线冻结后的内容要改动，走变更流程（规范 §6.2）；
5. 提交前跑 `npm run lint:docs` 检查文档结构。

课程知识点要求与本项目的逐条对照，见课程工作区的《课程要求与知识点对照》——属课程侧材料，
不在本仓库内。

## 版权

课程课件及其转写件不入库、不外传；不使用商业游戏素材；参考的开源项目只借鉴思路、不复制代码。
详见 [CONTRIBUTING.md](CONTRIBUTING.md) §7。
