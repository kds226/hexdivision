# 源代码

Qt 5.14.2 + MinGW 7.3（64 位），qmake 构建，C++17。用 Qt Creator 打开 `hddivision.pro` 即可。

## 工程结构

```
src/
├── hddivision.pro     顶层工程，subdirs 按序构建 hdlib → hdapp → tests
├── hdlib/             静态库：领域层、推演层、基础层
│   ├── hdlib.pro      QT 只留 core，不含 widgets
│   └── domain/        领域模块
├── hdapp/             GUI 应用，链接 hdlib
│   ├── hdapp.pro
│   ├── main.cpp
│   └── ui/            界面模块
└── tests/             单元测试，Qt Test，链接 hdlib
    ├── tests.pro
    └── tst_<模块>.cpp
```

`hdlib` 只链接 `QtCore`，不链接 `QtWidgets`。领域层一旦引用界面头文件，本库编译即失败，
「领域层不依赖界面」由构建配置强制，不靠约定。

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
| `build/hdapp/release/hddivision.exe` | 图形界面程序 |
| `build/tests/release/tests.exe` | 单元测试 |

```bash
cd build
./hdapp/release/hddivision.exe --version     # 冒烟检查，不依赖图形环境
./hdapp/release/hddivision.exe               # 打开主窗口
./tests/release/tests.exe                    # 跑全部单元测试
```

## 编码约定

模块 = 一个 `.h` + 一个同名 `.cpp`，同目录（[工程规范](../CONTRIBUTING.md) §4.2）。
新增模块要同时加进 `hdlib.pro` 的 `HEADERS` 与 `SOURCES`，并在 `tests/` 补对应测试。
编译选项含 `-Wall -Wextra`，零新增告警是验收要求（NFR-MAINT-04）。
