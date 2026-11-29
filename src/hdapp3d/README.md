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
| `--combatdemo` | 循环播放曳光弹与爆炸特效（截图/演示用） |

## 资源

模型、字体、脚本在 `src/hdapp3d/assets/`，随仓库分发：

```
assets/
  models/units/   坦克、装甲、火箭炮、雷达
  models/props/   树、石、房屋、草、木桶、木箱、栅栏
  models/mtn/     山体、山
  fonts/          Rajdhani、ZCOOL 庆科黄油体
  scripts/        bigmap.json 想定
```

运行期按以下顺序查找资源，找到即用：

1. 可执行文件同级 `assets/`
2. 仓库内 `src/hdapp3d/assets/`（源码树运行）
3. 构建机绝对路径兜底
## 模块

| 文件 | 职责 |
|---|---|
| \`app/main.cpp\` | 入口：SurfaceFormat、字体、参数、窗口生命周期 |
| \`view/scene.h\` / \`scene.cpp\` | 场景：地形布局、模型加载、GLW 渲染与相机；对外只暴露 \`BattleScene\` 接口与 \`createBattleScene()\` |
| \`ui/mainwindow.h\` / \`mainwindow.cpp\` | 主窗口：推演控制、部署、指令、日志 |
| \`ui/widgets.h\` / \`widgets.cpp\` | 自绘控件：图标按钮、状态块、单位卡、小地图 |
| \`core/assets.h\` / \`assets.cpp\` | 资源路径解析（exe 同级 → 源码树 → 绝对路径） |

\`scene.h\` 只含 \`SimUnit\`、\`BattleScene\` 接口与 \`registerMapObstacles()\`；GLW 及地形实现都在 \`scene.cpp\`，主窗口不依赖具体渲染类。
