# hexdivision

可视化兵力部署与推演模拟系统。

| 项 | 内容 |
|---|---|
| 项目代号 | HD |
| 小组 | 第 1 组：邝代盛（组长，202405734048）、朱昊天、刘泽霖、胡日升 |
| 技术栈 | C++17 / Qt 5.14（Widgets + OpenGL + SQL + Network） |
| 当前阶段 | 编码与测试完成，2.5D 等距战场视图已并入主工程；需求、概要设计与详细设计待评审，交付件 PDF 待重出 |

## 进度

- 需求：HD-SRS-001 v0.2——15 个功能域、77 条功能需求、13 条约束、21 条非功能需求，
  采用「矩形战场 + 脚本部署 + 实时步进 + 自动索敌 + 弹药与造价约束 + 10 类武器 × 3 型号」，
  双人联机为必须实现项。
- 设计：HD-HLD-001 概要设计 v0.1（四层结构、16 个模块，清单已按 2.5D 版更新）、HD-DLD-001 详细设计 v0.1（数据结构、接口、算法）。
- 代码：`hdlib` 14 个模块（domain 6、sim 3、core 1、infra 1、net 3）与 3 个头文件型公共定义；
  `hdapp3d` 5 个模块（入口、资源、场景、主窗口、自绘控件）。编译零告警。
- 测试：HD-STR-001 测试报告 v0.1；13 个套件、121 项单元测试全部通过。
- 联机：双进程主从对推已跑通，每步快照写入 SQLite（`hddivision.db`），支持回放。
- 待办、已知差异与变更记录：[docs/records.md](docs/records.md)。

## 目录

```text
hexdivision/
├── README.md                       项目说明
├── CONTRIBUTING.md                 工程规范（协作、文档、代码、质量、参考资源）
├── docs/
│   ├── requirements.md             软件需求规格说明书（含附录 A 型号表、附录 B 脚本格式）
│   ├── design.md                   概要设计说明书
│   ├── detailed-design.md          详细设计说明书
│   ├── test-report.md              测试报告
│   ├── view-migration.md            视图演进记录（3D → 2.5D）与已知问题
│   ├── records.md                  阶段进度、分工、待办与变更记录
│   ├── HD-SRS-001-requirements-v0.2.docx / .pdf
│   ├── HD-HLD-001-design-v0.1.pdf
│   ├── HD-DLD-001-detailed-design-v0.1.pdf
│   └── HD-STR-001-test-report-v0.1.pdf
├── course/                         课程材料：大作业要求梳理、原页截图、知识库
├── assets/
│   ├── diagrams/                   图表源文件（mermaid，8 张）
│   ├── images/                     图表导出件（PNG，供交付件引用）
│   └── scripts/                    想定脚本（bigmap.json、example.json）
└── src/                            Qt 工程（qmake subdirs）
    ├── hddivision.pro              顶层工程
    ├── hdlib/                      静态库：领域层、推演层、基础层
    ├── hdapp3d/                    2.5D 等距战场视图应用
    └── tests/                      单元测试（Qt Test，13 套件）
```

项目文档 7 份（README、工程规范、需求、概要设计、详细设计、测试报告、过程记录）；课程材料集中在 `course/`。只对某个子系统有意义的说明与代码放一起，即 `src/<子系统>/README.md`。

## 构建与运行

```bash
# 先把 Qt 与 MinGW 的 bin 加进 PATH；Windows 可先运行 E:\Qt\qt-env.cmd
mkdir -p build && cd build
qmake ../src/hddivision.pro
mingw32-make -j4
./hdapp3d/release/hddivision3d.exe    # 2.5D 主程序
./tests/release/tests.exe             # 13 套件 121 项
```

main 分支只构建 2.5D 版；2D 版存档在 `legacy-2d` 分支，不参与构建。运行参数、联机与回放见
[src/hdapp3d/README.md](src/hdapp3d/README.md)。

## 参与方式

1. 动手前读一遍 [CONTRIBUTING.md](CONTRIBUTING.md)；
2. 代码写在自己的模块分支上（规范 §9.1、§9.2），**分支下必须有 README 写明输入输出**（规范 §9.3）；
3. 新增文档先取编号（规范 §2.2），写完在 `docs/records.md` 的变更记录里登记；
4. 提交信息写 `<类型>: <简述>`（规范 §6.1）；
5. 基线冻结后的内容要改动，走变更流程（规范 §6.2）；
6. 提交前对照规范 §8.2 的自检清单逐条过一遍。

课程知识点要求与本项目的逐条对照见
`D:\虚拟C盘\大学计算\计算机软件基础\课程要求与知识点对照.md`——属课程侧材料，不在本仓库内。

## 版权

课程课件及其转写件不入库、不外传；不使用商业游戏素材；参考的开源项目只借鉴思路、不复制代码。
详见 [CONTRIBUTING.md](CONTRIBUTING.md) §7。
