# 顶层工程：静态库 → 应用 → 测试，按序构建。
# 模块约定见 CONTRIBUTING.md §4.2：一个模块 = 一个 .h + 一个同名 .cpp，同目录。

TEMPLATE = subdirs
CONFIG += ordered

SUBDIRS = \
    hdlib \
    hdapp3d \
    tests
