# 源代码

Qt 5.14.2 + MinGW 7.3（64 位）工程，qmake 构建，C++17。

## 构建

采用影子构建，构建产物不落进 `src/`。

```bash
export PATH="/e/Qt/5.14.2/mingw73_64/bin:/e/Qt/Tools/mingw730_64/bin:$PATH"
mkdir -p build && cd build
qmake ../src/hddivision.pro
mingw32-make -j4
```

Windows 命令行下等价写法：先运行 `E:\Qt\qt-env.cmd` 把工具链加入 PATH，再执行后三行。

## 运行

```bash
cd build/release
./hddivision.exe             # 打开主窗口
./hddivision.exe --version   # 打印版本，用于构建产物冒烟检查
```

## 目录

| 路径 | 内容 |
|---|---|
| `main.cpp` | 程序入口，解析命令行标志 |
| `app/` | 应用层 |
| `app/mainwindow.h` `mainwindow.cpp` | 主窗口 |
| `app/version.h` | 版本与项目标识 |
| `hddivision.pro` | qmake 工程文件 |

模块约定：一个模块 = 一个 `.h` + 一个同名 `.cpp`，同目录（[工程规范](../CONTRIBUTING.md) §4.2）。
编译选项含 `-Wall -Wextra`，零新增告警是验收要求之一（NFR-MAINT-04）。
