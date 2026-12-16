# 源代码

## 目录

- `hdlib/`：推演内核静态库（17 个模块），无界面依赖；`domain/`、`sim/`、`nav/`、`infra/`、`net/`、`core/`。
- `hdapp3d/`：2.5D 客户端（9 个模块 + `app/main.cpp`）；`view/` 为 OpenGL 场景，`ui/` 为窗口与控件，`core/assets` 解析资源路径。
- `tests/`：Qt Test 单元测试（18 套件 183 项），链接 `hdlib`。

## 构建与测试

```bash
cd build
qmake ../src/hddivision.pro
mingw32-make -j4
./tests/release/tests.exe
```

产物与运行参数见根目录 [README](../README.md)；分层约束、模块职责与核心算法见 [设计文档](../docs/design.md)；编码与提交约定见 [CONTRIBUTING](../CONTRIBUTING.md)。

## 约定

- `hdlib` 只依赖 Qt Core/Network/Sql 与标准库；不得包含 `hdapp3d` 或界面头文件。
- 快照、指令、脚本格式为三方共享契约；改动需同步 `hdapp3d`、`infra`、`net` 与测试。
- 型号参数以 `hdlib/domain/weapon.cpp` 为准；资源在 `hdapp3d/assets/`。
