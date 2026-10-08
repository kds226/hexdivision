# hexdivision

**可视化兵力部署与推演模拟系统** —《软件技术基础》课程实践项目。

| 项 | 内容 |
|---|---|
| 课程 / 教员 | 软件技术基础（2026 秋）· 庄东晔 · 智能科学学院 |
| 项目代号 | HD |
| 小组 | 第 __ 组：邝代盛（组长，202405734048）、朱昊天、刘泽霖、胡日升 |
| 技术栈 | C++ / Qt（课件约束：必须使用 C++） |
| 当前阶段 | **需求分析** —— 编写《软件需求规格说明书》 |

---

## 一、目录结构

```
hexdivision/
├── README.md                本文件
├── CONTRIBUTING.md          ★ 工程规范（过程·文档·编号·Git·编码·伦理）
├── CHANGELOG.md             变更记录（基线登记在此）
├── .clang-format            C++ 代码风格（机器约束，不靠人工记忆）
├── .clang-tidy              静态检查规则
├── docs/                    项目级文档
│   ├── README.md            文档索引与生命周期对照
│   ├── requirements.md      《软件需求规格说明书》★
│   ├── requirements-baseline.md   需求基线附件（v1.0）
│   └── reference/           调研材料（文明六机制、开源调研、课件核对）
├── src/                     源代码：按子系统分目录，头文件与实现同目录
├── tests/                   测试代码
├── tools/                   辅助脚本
└── assets/                  图片与想定数据
```

## 二、为什么这样组织

**不按课程章节分目录，也不按生命周期分目录。** 参照真实开源项目的做法：

| 参照项目 | 其结构 | 我们采纳的做法 |
|---|---|---|
| [wesnoth](https://github.com/wesnoth/wesnoth)（C++ 六边形回合制战棋，与本项目形态最接近） | 根目录只有 `src/ data/ images/ sounds/ doc/` + README/CONTRIBUTING/COPYING/changelog + `.clang-tidy/.editorconfig` | 代码与素材分根；工具化配置放根目录；文档集中在一个 `docs/`，不再细分阶段目录 |
| [fheroes2](https://github.com/ihhub/fheroes2) | `src/{dist,engine,fheroes2,resources,thirdparty,tools}`，**按子系统分**，头文件与实现同目录 | `src/<子系统>/` 组织代码，`.h` 与 `.cpp` 同目录 |
| [triplea](https://github.com/triplea-game/triplea) | `docs/{admin,development,infrastructure,map-making,project}`，**按主题分，不按阶段** | `docs/` 扁平化，少量文档各管一个大主题 |

**三条原则**：

1. **路径全用 ASCII**——中文只出现在文档内容里。中文路径在构建工具、CI、跨平台协作中是隐患。
2. **文档按主题分，不按阶段分**——生命周期体现在文档**内容**与 `docs/README.md` 的对照表里，不体现在目录结构上。
3. **文档与代码就近放置**——项目级文档进 `docs/`；只管某个子系统的文档放 `src/<子系统>/README.md`，跟代码一起改。

**文档求少不求多**：一份文档能覆盖的绝不拆成两份；不为空目录建占位 README。
当前全仓库文档 8 份，随生命周期推进逐份补齐。

## 三、参与方式

1. 动手前先读 [CONTRIBUTING.md](CONTRIBUTING.md)；
2. 文档按 [docs/README.md](docs/README.md) 的清单编号与状态推进；
3. 提交信息格式：`<类型>: <简述>`；
4. 已冻结为基线的内容不要直接改，走变更流程。

## 四、许可与版权

课程课件及其转写件**不入库、不外传**（版权归授课教员）；不使用商业游戏素材；
参考的开源项目均为传染性许可证（GPL/AGPL），**只借鉴思路、不复制代码**。
详见 [CONTRIBUTING.md](CONTRIBUTING.md) 第 6 节。
