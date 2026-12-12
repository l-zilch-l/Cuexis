# Player 命令行选项

<!-- cuexis-meta
id: GUIDE-PLAYER_OPTIONS
status: current
authority: references
-->

状态：current（由 `tools/verification/gen_player_options.py` 从 `app/player/src/player_options.cpp` 生成，勿手改）

本页是 Player 选项的**单一可读来源**；`PLAYER_APPLICATION.md` 只保留结构说明并链接本页。
新增或删除选项时必须同步本生成器的描述表，否则生成器拒绝生成（比的是源码里的 flag 名）。

## 来源与时钟

| 选项 | 取值 | 重复 | 构建门控 | 含义 |
| --- | --- | --- | --- | --- |
| `--chart` | 路径 | 一次 | — | Chart 文本；与 `--project`、`--cxc` 互斥 |
| `--project` | 路径 | 一次 | — | 文件系统工程或 `cuexis.project.json`；与 `--chart`、`--cxc` 互斥 |
| `--cxc` | 路径 | 一次 | — | CXC 包定位；与 chart/project 互斥 |
| `--entry` | 相对路径 | 一次 | — | 项目/CXC 启动的显式相对条目；`--chart` 不可用 |
| `--mode` | `chart` / `host` / `audio` | 一次 | — | 启动 Load 使用的时钟 |
| `--candidate-entry` | 相对路径 | 一次 | `CUEXIS_EXPERIMENTAL_BUILD` | 候选入口；需要 `--project` 或 `--cxc` |

## 窗口、画幅与判定

| 选项 | 取值 | 重复 | 构建门控 | 含义 |
| --- | --- | --- | --- | --- |
| `--aspect` | `auto` / `W:H` | 一次 | — | 启动画幅；`auto` 取当前 drawable 最大已声明比例，`W:H` 为未旋转作者比；要求来源；执行测试线拒收 |
| `--rotate` | `0` / `90` / `180` / `270` | 一次 | — | 启动旋转角；省略为 0，无来源也允许；执行测试线按物理 target 生效 |
| `--judge` | 开关 | 一次 | — | 正式判定请求；需要恰一个来源，发行支持表决定是否可用 |
| `--keymap` | 路径 | 一次 | 运行时要求 `--judge` | 正式判定键位文件；只读普通宿主文件 |

## 冒烟与诊断

| 选项 | 取值 | 重复 | 构建门控 | 含义 |
| --- | --- | --- | --- | --- |
| `--smoke-test` | 开关 | 不查重 | — | 六帧后退出并安装表现 smoke hook；与 `--audio-smoke-test` 互斥 |
| `--audio-smoke-test` | 开关 | 不查重 | — | 九十帧后退出并安装音频 smoke hook |
| `--show-fps` | 开关 | 不查重 | — | 显示 FPS |
| `--debug-axes` | 开关 | 不查重 | — | 绘制调试轴 |
| `--shader-cache-dir` | 路径 | 一次 | — | OpenGL shader cache 目录 |
| `--frame-stats` | 路径前缀 | 一次 | — | 帧诊断导出前缀；仅普通播放，执行测试线按 `player.arguments.unknown` 拒收 |

## 候选与执行

| 选项 | 取值 | 重复 | 构建门控 | 含义 |
| --- | --- | --- | --- | --- |
| `--execution-test-only` | 开关 | 一次 | `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` | 执行测试播放器；与 smoke 互斥、与 H/T step 冲突 |
| `--gameplay-packed` | 路径 | 一次 | 运行时要求 `--execution-test-only` | 独立 Gameplay Packed 文件 |
| `--gameplay-configuration` | 路径 | 一次 | `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` | Gameplay 配置 |
| `--gameplay-config-budget` | 值 | 一次 | `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` | Gameplay 配置预算 |
| `--gameplay-h-step` | 值 | 一次 | `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` | Gameplay H 步长 |
| `--gameplay-presentation-step` | 值 | 一次 | `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` | Gameplay 表现步长 |
| `--gameplay-key` | 值 | 可重复 | `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` | Gameplay 键位 |
| `--execution-tail-input-deadline` | 值 | 一次 | `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE`，运行时要求 execution-test | tail 输入的截止时间 |

## 校验规则

- `chart` / `project` / `cxc` 三种来源互斥；`candidate-entry` 必须配合 `project` 或 `cxc`。
- 启用 gameplay 或 execution-test 时，必须同时给出 `candidate-entry`、`gameplay-configuration`、`gameplay-config-budget` 以及 H/T steps（execution-test 自己推导 Tick 位置，拒绝 H/T step）。
- gameplay 与两种 smoke 互斥；`--gameplay-packed` 与 tail deadline 只在 execution-test 下有效。
- 候选门控选项在非候选构建返回 `player.candidate.disabled`；未知参数返回 `player.arguments.unknown`。
- 布尔开关不检查重复；带值选项按实现分别返回 `player.arguments.duplicate_*` 或 `player.arguments.unknown`。
- `entry` 只用于 `project`/`cxc`，必须是相对路径；`chart` 不带 entry。
- `aspect` 需要来源；`rotate` 可无来源且省略为 0；两者各至多一次。
- `frame-stats` 与 `execution-test` 互斥（执行线不导出帧诊断）；`aspect` 在执行线拒收（host 尚不消费所选画幅）；`rotate` 在执行线随物理 target 生效。
- `judge` 需要恰一来源；`keymap` 只在 `judge` 下有效；单独 `--help` 输出帮助并退出 0，混用为参数错误。
