# hdapp3d

2.5D 等距战场视图。独立可执行，链接 hdlib；2D 版存档在 `legacy-2d` 分支。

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
| `--deployauto` | 按剩余预算自动部署 |
| `--deploystart` | 自动部署后直接开战 |
| `--selectfirst` | 选中首个在场单位 |
| `--combatdemo` | 循环播放曳光弹与爆炸特效（截图/演示用） |
| `--host <端口>` | 以主机身份开房监听 |
| `--join <主机:端口>` | 以客户端身份加入 |
| `--play` | 启动后自动按 250ms 步进 |
| `--replay` | 回放数据库中最近一局记录 |

## 联机与回放

- 主界面 `开房 / 加入 / 回放 / 断开` 四个按钮：主机本地跑推演并广播每步快照，客户端只渲染主机快照、指令上传主机；
- 每步快照写入 `hddivision.db`（与可执行文件同目录），`回放` 读取最近一局非空记录并按 250ms 步进重现；
- 联机消息统一进入战报日志，格式 `联机：…`。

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
| `app/main.cpp` | 入口：SurfaceFormat、字体、参数、窗口生命周期 |
| `view/scene.h` / `scene.cpp` | 场景：地形布局、模型加载、GLW 渲染与相机；对外只暴露 `BattleScene` 接口与 `createBattleScene()` |
| `ui/mainwindow.h` / `mainwindow.cpp` | 主窗口：推演控制、部署、指令、日志、联机与回放 |
| `ui/widgets.h` / `widgets.cpp` | 自绘控件：图标按钮、状态块、单位卡、小地图 |
| `core/assets.h` / `assets.cpp` | 资源路径解析（exe 同级 → 源码树 → 绝对路径） |

`scene.h` 只含 `SimUnit`、`BattleScene` 接口与 `registerMapObstacles()`；GLW 及地形实现都在 `scene.cpp`，主窗口不依赖具体渲染类。

## 部署

1. 点顶栏 `部署`：进入上帝视角，红方左半场被染红，左上角出现操作提示；
2. 点兵种（坦克/装甲/火炮/步兵/反坦克），选中项前面带 `●`；
3. 地图上以绿色格子标出可放置位置，点击自动吸附到格子；放下的单位带橙色底座与黄色光柱，右键删除最近单位；预算不足/位置有障碍/超出半场都会在战报里提示；
4. 点 `示例` 可一键放好 6 个单位（调试/演示用）；
5. `导出` 写 `assets/scripts/deployed.json`，`清空` 重置；
6. 放好后点 `开始`：用部署结果替换红方，蓝方取自 bigmap.json，开打。

## 战场操作

| 操作 | 效果 |
|---|---|
| 左键点车辆 | 选中，单位底部出现金色方框 |
| 右键点地面 | 已选中单位改向该点行进（等效 SetHeading） |
| 左键拖拽 | 旋转相机 |
| 滚轮 | 缩放 |
| 顶栏按钮 | 待命 / 改向90° / 指定目标 / 取消覆盖 |

河道与溪流为通行障碍，只有两座桥处留缺口，单位必须走桥。

## 视角

等距正交相机（固定 45° 方位、38° 俯角），不支持旋转：

| 操作 | 效果 |
|---|---|
| 左键/中键/右键拖拽 | 平移战场 |
| 滚轮 | 缩放（视野半高 55–260） |

单位使用低多边形 3D 模型，与地形/植被同一套素材；阴影 pass 已移除，植被合并为单次绘制。
