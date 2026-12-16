# 贡献指南

## 环境与构建

- Windows 10/11 x64；Qt 5.14.2（MinGW 7.3 64-bit）与 MinGW-w64 GCC 7.3；本机 Qt 位于 `E:\Qt`，命令行入口 `E:\Qt\qt-env.cmd`。
- 构建：`cd build && qmake ../src/hddivision.pro && mingw32-make -j4`。
- 测试：`build/tests/release/tests.exe`（18 套件 183 项）；提交前全量通过，构建保持 `-Wall -Wextra` 零告警。
- 运行：`build/hdapp3d/release/hddivision3d.exe`；常用冒烟参数见 [README](README.md) 与 [用户手册](docs/MANUAL.md)。

## 代码约定

- `hdlib` 不依赖界面：只允许 Qt Core/Network/Sql 与标准库；`hdapp3d` 只做表现与交互。
- 共享契约只有三类：快照（`Snapshot`）、指令（`Command`）、脚本（`LoadResult`/`ScriptUnit`）。修改任一类必须同步推演、界面、记录、联机与测试。
- 型号参数唯一来源是 `src/hdlib/domain/weapon.cpp`；文档附录由该表生成或与之核对，不另立数值。
- 坐标与单位：领域坐标 2000×2000；世界坐标 = 领域 × 0.3 − 300；固定 4 步/秒；速度单位“领域单位/步”。
- 新行为先补单元测试；涉及 AI、经济、联机、记录的改动同时跑相关专项与命令行冒烟。
- 不提交构建产物、`_work/`、教学材料/参考资料、截图临时文件；不修改无关模块的格式。

## 提交与分支

- 分支：`main` 为交付分支；`personal/kds226` 为个人收尾分支；历史分支 `legacy-2d`、`legacy-3d` 不再维护。
- 提交格式：`<type>(<scope>): <中文简述>`；type 用 `feat/fix/param/refactor/docs/chore/test`，scope 用模块名（如 `ai`、`fx`、`docs`）。
- 一次提交只做一件事；代码与对应文档/测试同次提交或相邻提交，保持仓库可构建。
- 修改数值、规则或交互后，在 [CHANGELOG.md](CHANGELOG.md) 对应版本下补充条目；同步 `docs/REQUIREMENTS.md`（若需求变化）、`docs/ARCHITECTURE.md`（若结构/接口变化）、`docs/TESTING.md`（若测试范围变化）。

## 文档与截图

- 文档入口：[docs/README.md](docs/README.md)；单一真相源约定见该文件。完整历史见 [HISTORY.md](HISTORY.md)，版本变更见 [CHANGELOG.md](CHANGELOG.md)。
- `README.md` 的截图位于 `assets/images/`，使用当前版本 exe 重新拍摄，覆盖旧图；不保留与现有界面不符的旧截图。
- PDF 由 `python tools/build_docs_latex.py` 从 Markdown 生成；不手改 PDF；文档清单与构建脚本保持一致。
- 汇报材料（`SLIDES.pptx`、`SLIDES.pdf`、`NOTES.md`）在 `docs/presentation/`；更新后同步 [docs/README.md](docs/README.md)。
- 许可：代码与文档采用 MIT（[LICENSE](LICENSE)）；第三方素材见 [CREDITS.md](CREDITS.md)。

## 发布与维护

- 当前版本 v1.0，功能冻结；后续仅修复缺陷与文档勘误，版本号按 v1.0.x 递增。
- 修复流程：复现 → 定位 → 最小修复 → 全量 183 项 + 相关专项（联机 e2e、部署迷雾、截图）→ 更新 [CHANGELOG.md](CHANGELOG.md) 与受影响的文档/PDF → 提交并推送两分支。
