# hdapp3d

3D 战场视图。独立可执行，链接 hdlib，与 2D 版 hdapp 共用推演与脚本。

## 构建

```bash
cd build
qmake ../src/hddivision.pro
mingw32-make -j4
```

产物：`build/hdapp3d/release/hddivision3d.exe`。

## 运行

```bash
./build/hdapp3d/release/hddivision3d.exe
```

参数：

| 参数 | 作用 |
|---|---|
| `--hud <png>` | 3 秒后截整窗退出 |
| `--shot <png>` | 3 秒后截 3D 视口退出 |
| `--steps <n>` | 启动后先推演 n 步 |
| `--god` | 关闭战争迷雾 |
| `--deploydemo` | 进入部署模式并放 3 个演示单位 |

## 资源依赖

模型、字体、图标当前按绝对路径读取：

- 模型：`_work/models/`（单位、道具）、`_work/models/mtn/`（山体、桥）
- 字体与图标：`_work/gl3d/assets/`

接入资源系统前，移动仓库需同步拷贝上述目录。
