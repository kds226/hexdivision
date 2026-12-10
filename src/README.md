# 源代码

Qt 5.14.2 + MinGW 7.3（64 位），qmake 构建，C++17。用 Qt Creator 打开 `hddivision.pro` 即可。

## 工程结构

```
src/
├── hddivision.pro     顶层工程，subdirs 按序构建 hdlib → hdapp3d → tests
├── hdlib/             静态库：领域层、推演层、基础层
│   ├── hdlib.pro      QT 只留 core / network / sql，不含 gui / widgets
│   ├── domain/        领域模块
│   ├── sim/           推演模块
│   ├── net/           联机模块
│   ├── infra/         SQLite 记录
│   └── core/          日志
├── hdapp3d/           2.5D 战场视图应用（程序化环境与战斗特效）
│   ├── hdapp3d.pro    QT 含 widgets / opengl / svg / network / sql
│   ├── app/main.cpp   入口
│   ├── core/          资源路径解析
│   ├── view/          场景、地形、程序化模型、阴影后期与相机
│   ├── ui/            启动封面、主窗口与自绘控件
│   └── assets/        模型、字体、想定脚本、CC0 UI 素材
└── tests/             单元测试，Qt Test，链接 hdlib
    ├── tests.pro
    └── tst_<模块>.cpp
```

`hdlib` 不链接 `QtWidgets`。领域层一旦引用界面头文件，本库编译即失败，
「领域层不依赖界面」由构建配置强制，不靠约定。

2D 版（`hdapp`）不在本分支，存档在 `legacy-2d`。

## 构建与测试

影子构建，产物不落进 `src/`。

```bash
export PATH="/e/Qt/5.14.2/mingw73_64/bin:/e/Qt/Tools/mingw730_64/bin:$PATH"
mkdir -p build && cd build
qmake ../src/hddivision.pro
mingw32-make -j4
```

Windows 命令行下等价写法：先运行 `E:\Qt\qt-env.cmd` 把工具链加入 PATH，再执行后三行。

## 产物与运行

| 产物 | 内容 |
|---|---|
| `build/hdlib/release/libhdlib.a` | 静态库 |
| `build/hdapp3d/release/hddivision3d.exe` | 3D 战场视图 |
| `build/tests/release/tests.exe` | 单元测试（14 套件 133 项） |

```bash
cd build
./hdapp3d/release/hddivision3d.exe                    # 打开主窗口
./hdapp3d/release/hddivision3d.exe --hud ui.png       # 3 秒后截整窗退出
./tests/release/tests.exe                             # 跑全部单元测试
```

运行参数、联机与回放见 [hdapp3d/README.md](hdapp3d/README.md)。

## 编码约定

模块 = 一个 `.h` + 一个同名 `.cpp`，同目录（[工程规范](../CONTRIBUTING.md) §4.2）。
新增模块要同时加进对应 `.pro` 的 `HEADERS` 与 `SOURCES`，在 `tests/` 补测试文件，
并在 `tests/main_tests.cpp` 注册套件。
编译选项含 `-Wall -Wextra`，零新增告警是验收要求（NFR-MAINT-04）。
