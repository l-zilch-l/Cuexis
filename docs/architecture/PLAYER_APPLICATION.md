# Player 应用结构

状态：现行应用结构

更新日期：2026-12-16

<!-- cuexis-meta
id: ARCH-PLAYER_APPLICATION
status: active
authority: owns
-->

`cuexis_player` 是参考播放器，不是安装进 SDK 的组件。宿主集成走 `PlaybackSession`。Player 自己组合窗口、OpenGL backend、音频设备和帧循环。

本页描述普通播放路径的应用结构。2026-10-09 的同步循环与 owner 耦合审查保留在
[历史报告](../stage_reports/stages/stage-07/03-rpa-legacy/design/2026-10-09-realtime-architecture-review.md)，
不能代表后续 candidate 实施。当前执行协调与各 owner 的职责见
[ADR 0046](../adr/0046-realtime-playback-coordination.md)和
[实时宿主边界](../api/realtime-host-boundary.md)，存储、恢复及缓存见
[执行状态、恢复与准备路径](execution-state-and-recovery.md)；实施/接受状态见
[CURRENT_STATUS](../CURRENT_STATUS.md)。不能据此直接把 PreparedPlayback 或 SDL renderer 移到 worker。

正式内容路径是：

```text
PlaybackSource
  -> PlaybackSession::prepareLoad / commit
  -> IPresentationRenderer::prepare / activate
  -> RuntimeTimeline
  -> PlaybackSession::update / extractFrame
  -> IPresentationRenderer::submit / present
```

CuexisAudio 使用后端无关的 `IAudioTransport`。SDL、OpenGL 和 AudioSDL 类型只出现在装配源文件和 smoke 源文件里。

普通窗口和 smoke 剧本将控制动作转换为 `PlayerCommand`，交给 `PlayerController::apply`。启动时，`preparePlayerLoadBundle` 在创建设备前准备内容，`adoptStartupLoad` 直接接管。应用状态为 `Empty`、`Loaded`、`Playing`、`Paused`、`Stopped`、`Failed`，独立于公共 `playback::SessionState`。命令表位于 `cuexis_player_support`，事务实现在 `player_control_transaction.cpp`。

显式 `--execution-test-only` 使用独立的候选控制循环，由实时 owner 消费控制命令。该入口只供实验验证，不能作为正式支持行或默认 SDK 的准入依据。

## 1. 依赖

```text
cuexis_player_support
  -> cuexis_core / cuexis_json_support

cuexis_player 控制源文件
  -> cuexis_playback / cuexis_presentation_renderer / cuexis_audio / cuexis_player_support

cuexis_player 装配源文件与 smoke 源文件
  -> cuexis_platform_sdl / cuexis_render_opengl / cuexis_audio_sdl
```

`cuexis_player_support` 拥有偏好、音频 profile、配置目录、session 配置身份和应用命令表。它不进入安装列表。它的源文件不包含 Playback、SDL、OpenGL、AudioSDL 或 nlohmann JSON DOM。Playback 不反向依赖 Player 或 `cuexis_player_support`。

应用层支持库位于 `app/`：`app/player_support` 创建 `cuexis_player_support`，`app/execution_host` 创建 `cuexis_execution_host_support`。根 CMake 在 `engine` 之后按条件创建它们（Player 开启或其支持测试开启时创建 player_support；候选且 Player 或相关测试开启时创建 execution_host_support），`engine/CMakeLists.txt` 不创建任何 app 目标，Player OFF 的 headless 配置仍构建并测试 player_support。

`cuexis_player` 直接链接 Playback、audio、AudioSDL、core、filesystem、platform_sdl、render、render_opengl、player_support 和 spdlog。`IPresentationRenderer` 经 `cuexis_render_opengl` 的公开依赖到达控制源文件，Player 不再为它增加一条直接 CMake 链接。

### 1.1 分发目录与资源位置

Player 不进入 SDK 安装树。打包目标 `cuexis_player_dist` 生成一个自包含目录
`dist/cuexis-player-<display-version>-<system>-<linkage>-<build-type>/`，其内容是 Player 可执行
文件、它实际加载的运行时库、默认资源位置 `assets/`、`VERSION.txt`、`README.txt`、项目 notices
和 `licenses/` 下的第三方版权文本。一个目录只对应一个 flavor：static/shared 与 Debug/Release
不得合并。

默认资源位置相对可执行文件解析，与构建树一致：

```text
<distribution>/cuexis_player.exe
<distribution>/assets/charts
<distribution>/assets/projects/<project-name>
<distribution>/assets/schemas
```

`player_assembly.cpp` 的 `playerExecutableBase()` 与 `player_app.cpp` 的 schema/project 查找都以
可执行文件目录为根，因此从分发目录直接启动 Player 时不需要开发机 PATH，也不需要 Cuexis 源码树
的 `assets/`。门禁 `cuexis_player_distribution` 把分发目录复制到别处、在清理过的 PATH 下启动
Player，并要求 `--bogus`、缺失 chart 参数与不可读 chart 分别返回
`player.arguments.unknown`、`player.arguments.chart_path_missing` 和 `player.chart.open_failed`；
`--smoke-test` 仍需要窗口与 GPU。

## 2. 可执行文件入口

`app/player/src/main.cpp` 创建 `PlayerLogger`，调用 `cuexis::player::run`，把 `Result` 错误和逃出的异常写成日志后返回进程退出码。播放逻辑从 `run` 开始。

同一 target 共有 13 个 `.cpp`（`app/player/CMakeLists.txt:1-28`）。除下文各节单列的入口与控制器外，
还有三份纯支撑文件：

| 源文件 | 职责 |
| --- | --- |
| `player_log.cpp` | 进程日志。OpenGL 配置可以拿走它的 `LogSink` |
| `frame_diagnostics.cpp` | `--frame-stats` 的帧和音频行导出 |
| `snapshot_scene.cpp` | 把 `FrameSnapshot` 的调试轴追加到后端无关的 `RenderScene` |

其余基础源文件：`player_app.cpp`（组合根）、`player_options.cpp`、`player_assembly.cpp`、
`player_control.cpp`、`player_control_frame_loop.cpp`、`player_control_transaction.cpp`、
`player_gameplay.cpp`、`player_smoke.cpp`、`player_state_name.cpp`。
候选构建（`CUEXIS_ENABLE_CHART_V5_CANDIDATE`）再追加 `execution_host*.cpp` 与
`player_execution.cpp`（`app/player/CMakeLists.txt:32-35`）。

## 3. 源文件

### 3.1 `player_app.cpp`

组合根。`run` 在这个翻译单元里声明 `AudioClipStore`、`PlayerController`、SDL runtime、窗口和 `OpenGlBackend`，所以这些对象的析构顺序由这里的声明顺序决定。它调用其他文件，不写帧循环正文。

启动顺序：

1. `parsePlayerOptions`。
2. 解析可执行文件目录。没有 `--chart` 也没有 `--project` 时，`--smoke-test` 使用 `assets/projects/stage3_project`，其他启动使用 `assets/projects/stage1d_project`。
3. 读取偏好和音频 profile。`--smoke-test` 与 `--audio-smoke-test` 使用临时目录 `cuexis-player-smoke-config`，并删除已知的 `preferences.json` 和 `system-default` profile，避免读到本机配置。普通启动使用 `userConfigDirectory`。
4. 创建 `AudioClipStore`、SDL runtime、窗口、`PlayerSurface` 和 OpenGL backend。可选 `--shader-cache-dir` 在 backend 创建后设置。
5. 构造 `PlayerControlPorts`：`makeSource` 是 `openConfiguredPlaybackSource`，`prepareClip` 是 `preparePlayerAudioClip`，`openAudio` 是 `makePlayerAudioOpener`。
6. 内容准备与接管：先用 `preparePlayerLoadBundle` 在设备/会话之外准备第一个 bundle，再构造 `PlayerController` 并调用 `adoptStartupLoad` 接管它；启动 Load 不经过命令表（`player_control.cpp` 明说“Adoption bypasses the command table only because the startup Load is not a user command”），接管后由控制器发布 `Loaded`。
7. 记录一次 drawable 尺寸，并写出 effective window 日志（音频设备是否打开来自 `controller.audio()`）。
8. `apply(Play)`。
9. smoke 或 audio-smoke 时安装 `PlayerHooks`。`--frame-stats` 存在时创建 `FrameDiagnostics`。
10. `runPlayerFrameLoop`。
11. 写出最终音频状态和 frame-stats，然后 `OpenGlBackend::close` 和 `controller.shutdown()`。

### 3.2 `player_options.cpp`

只解析命令行，不读取工程，也不包含 SDL。

完整选项表（19 项，含构建门控、重复规则与校验规则）见生成页
[PLAYER_OPTIONS](../guides/PLAYER_OPTIONS.md)；本页不再复述选项。

### 3.3 `player_assembly.cpp`

平台工厂和三个窄接口的唯一实现。

- `playerExecutableBase` / `playerProjectDirectory` 使用 SDL 的可执行文件目录，不使用当前工作目录。
- `preparePlayerAudioClip` 从已准备的主音乐字节做 WAV 解码，并注册进 `AudioClipStore`。它不激活任何内容。
- `makePlayerAudioOpener` 返回 `PlayerAudioOpener`：输入目标 clip、gain 和起始 source 位置，输出 `PlayerAudioSeat`。空 clip 表示目标没有音轨，返回空 seat，控制层据此丢掉上一个设备。
- `openSeatForProfile` 先建 `SdlAudioSubsystem` 和 `SdlAudioTransport`。`system-default` 走 `SdlAudioTransport::create`。具名 profile 先枚举，再按 driver 与名称唯一匹配，然后 `createForDevice`。随后 `applyGain`、`load`，并在起始位置大于 0 时 `seekMs`。新设备从 source 原点开始，这一步把保留的位置补上；它仍在允许失败的激活阶段内。
- `createPlayerRuntime` 初始化 SDL 并记录 video driver。
- `createPlayerWindow` 使用偏好里的宽、高和全屏，窗口可调整、高 DPI，并请求 OpenGL。
- `createPlayerBackend` 按偏好的 vsync 配置 GL context，创建 `OpenGlBackend`，并记录版本、厂商和 renderer 字符串。
- `logEffectiveWindow` 读取一次 drawable 尺寸。日志只报告实际宽高，以及音频设备是否打开。
- `makePlayerSurface` 返回 `SdlPlayerSurface`。`quitRequested` 每帧调用一次 `pollEvents`。
- `SdlPlayerAudioSeat` 拥有 SDL subsystem 和 transport，把 `recheckBoundDevice`、`prepareReplacement`、`activateReplacement`、`applyGain` 和 `unload` 转到具体 transport。

### 3.4 `app/player_support` 命令表

`player_command.hpp` 只依赖 `cuexis_core`，因此应用状态机可以无 GPU、无窗口、无音频设备地测试。

| 类型 | 内容 |
| --- | --- |
| `PlayerAppState` | `Empty` / `Loaded` / `Playing` / `Paused` / `Stopped` / `Failed` |
| `PlayerCommandKind` | `Load` / `Play` / `Pause` / `Stop` / `Seek` / `Retry` / `Reload` / `Rebuild` |
| `PlayerReloadPolicy` | `KeepChartTime` / `RestartAtZero` |
| `PlayerTransportObservation` | `None` / `Playing` / `Paused` / `Stopped` / `Ended` / `Error` |

`evaluatePlayerCommand` 是纯转换表，返回要发布的状态或稳定拒绝：`player.command.transaction_in_progress`、`player.command.not_loaded`、`player.command.not_playing`、`player.command.failed`、`player.command.duplicate`、`player.command.unknown`。重复命令的上下文带 `duplicate=true`，调用方据此报告“已经处于该状态”而不是非法转换。事务进行中（load、reload、rebuild）时所有命令都被拒绝，因此不存在重入。

`observeTransportState` 把设备观察折进应用状态：`Ended` 只在应用正在播放时停住它，`Error` 进入 `Failed`，其他观察不改变状态，所以没有音轨的 ChartClock 会话不会因为“长度未知”被停掉。

`validateSeekTargetMs` 要求目标有限且非负；负时长表示可播放长度未知，只检查下界；目标不被夹取。

### 3.5 `player_control.cpp`

`PlayerController` 拥有活动 bundle、应用状态和固定事务顺序。这个翻译单元包含 Playback、presentation renderer、后端无关 audio 和 player_support。它不包含 SDL、`platform_sdl`、`render_opengl`、`audio_sdl` 或 GLAD。

`apply` 先查命令表，再按 kind 分派到 `runLoad` / `runRetry` / `runReload` / `runRebuild` / `runPlay` / `runPause` / `runStop` / `runSeek`。命令按值接收，因为显式 `PlaybackSource` 只能移动一次。只有成功时才发布 `decision.state`；失败保留原状态，除非该阶段已经显式进入 `Failed`。

`PlayerController` 在首次成功解析源后记录锁定身份：文件 Project 与文件 CXC 源携带 build-only 重开凭据（实际 carrier、原始载体路径、首次实际 entry），控制器把规范 locator `carrier:path|entry:entryPath` 存为会话身份。之后的 `Reload`/F5 只重开该 carrier 与该 entry 并重读字节，bootstrap 或配置路径变化不会改选其它 entry；首次解析后的 prepare 或设备接入失败不清除该身份。chart text、typed project、CXC memory 和候选 gameplay 载体没有文件凭据时保持原配置路径身份，显式 candidate entry 继续按 `|candidate:` 保留。该凭据入口不安装、不进入公共 SDK。

命令语义：

- `Load` 是显式替换。它建一个新的 `PlaybackSession`，按显式 mode 或默认 `ChartClock` 准备。准备阶段出现 `playback.mode.content_mismatch` 时**不重读来源、不二次 prepare、不推定 mode**，而是返回 `player.command.mode_required`；需要另一个时钟的内容必须在 `Load` 上自行命名 mode（CLI `--mode chart|host|audio`）。显式来源同样不能重读。这是切换有/无音轨内容的入口，也是 ADR 0042 `:210` 与 `:242` 拒绝"模式失败后自动重试"的直接落实。
  〔订正 2026-09-29：本行原写"遇到 `playback.mode.content_mismatch` 且来源是配置来源时重新读取并以 `CuexisAudio` 再准备一次"，描述的正是 ADR 0042 `:242` 明文拒绝的行为。该行为存在于 Stage 6 关闭基线 `eaaf375` 的 `app/player/src/player_control.cpp:403-421`，被独立复核登记为 `SPEC-18 [高 · 未声明]`，已由 R0-3 删除并代之以显式 mode。本行当时未随代码同步，因此长期与实现相反。〕
- `Retry` 复用已准备的活动内容，从零开始新一局。若有独立暂停请求则保持暂停。
- `Reload` 重新读取配置来源，成功后在零点静音暂停。已有活动内容时保持其 `PlaybackMode`。准备阶段出现 `playback.mode.content_mismatch` 时返回 `player.command.mode_change_requires_load`。
- `Rebuild` 需要已加载的内容。在正常状态下，它重建 renderer 和音频设备，按 `KeepChartTime` 重载来源。在 `Failed` 下，它只修复画面，保留内容和音频设备。纯画面故障前正在播放、已无暂停原因且没有实时判定时才自动续播。其他故障仍保留 `Failed`。没有已发布内容时，用已配置的来源执行 `Reload` 恢复。
- `Play` / `Pause` / `Stop` / `Seek` 在 CuexisAudio 下转给 transport，在 ChartClock 下改控制器持有的时间。ChartClock 的 `Pause` 冻结上一帧的 chart time，`Play` 从该时间恢复，`Stop` 回到 chart time 0，`Seek` 设置目标；每次都发布一个 discontinuity。暂停中的 `Seek` 合法并保持暂停状态。

`commitBundle` 是固定事务顺序，参数 `restartTimeline` 决定时间是否重来：

1. 校验 prepared 元数据、冻结 timing offset 与 `ResolvedSessionConfig`，并复制/重置 `RuntimeTimeline`。失败不接触任何活动对象。
2. `renderer.prepare` 取得候选，`prepareClip` 准备新 clip。同设备替换还会调用 `prepareReplacement`。失败时丢弃候选并清理新 clip，保留旧内容和旧资源。输出状态由发起命令和失败阶段决定。
3. 预检 `renderer.accepts`。owner、generation 或 token 过期时同样只丢弃候选。
4. 激活音频。设备变化时 `openAudio` 开新设备并把 seat 暂存；设备不变时 `activateReplacement`。这是最后一个允许失败的物理步骤；失败时应用进入 `Failed`，已发布的内容、identity、音频句柄和 GPU cache 都不改，但设备可能已经被切换，因此不声称可以回滚硬件。
5. 先调用 `PlaybackSession::commit`，再调用 `renderer.activate`。commit 失败时丢弃候选并进入 `Failed`。
6. 发布 bundle：替换 `session_`、`activeMode_`、`sessionConfig_`、`timingOffsetMs_`，装好新的 `ChartClock`，换掉 seat 和活动 clip，移除上一个 clip，并置位 `consumeBundleReplaced`。ChartClock 会话把 `pendingChartSeekMs_` 设成 0（重来）或事务前的 chart time（保留）；音频会话交给 transport，新设备按同一位置开流。帧记录 `lastFrame_` 保持不变：它表示 session 真正收到的上一帧，既是后续 reload 的目标，也是下一帧 discontinuity 的基准。

提交之后的失败（`submit` 或 `present` 返回错误）由 `markFailed` 发布 `Failed`。`presentation.renderer.surface.zero_size` 例外：它只跳过该帧，不进入故障状态。

`runPlayerFrameLoop` 每帧的顺序：

1. `PlayerSurface::pollInput`。返回 `quitRequested` 和本帧的动作列表。退出请求直接离开循环，其余动作逐个经 `playerCommandForInput` 翻成 `PlayerCommand` 再走 `apply`：被拒绝的动作只记 `player.command` 警告，不让播放器停止，成功则记 `player.input` 信息。
2. 有音频 seat 时，先跑 `beforeAudioService`，再 `service`、`recheckBoundDevice`、读取 snapshot，并把观察折进应用状态。配置里的输出校正非 0 时，只改送给 `RuntimeTimeline` 的位置副本，不改 transport snapshot。
3. 没有音频 seat 时，用 `ChartClock` 采样。先消费待处理的 seek target 并 rebase；`--smoke-test` 使用固定时刻 `0, 625, 1250, 1750, 1750, 625` 毫秒；普通播放使用从进程启动起的墙钟；非播放状态保持上一时刻。
4. `timeline.advance`。失败立即返回。
5. `afterTimelineAdvance`。hook 可以替换本帧的 `RuntimeFrame`。
6. 事务（输入或 hook 里的）若替换了 bundle，`consumeBundleReplaced` 为真，本帧用新 bundle 再采样、再 advance 一次。这一帧才是 session 收到的帧，所以当它的 discontinuity id 与上一次真正投递的 id 不同时，delta 归零，满足「新 discontinuity 的第一帧 delta 必须为 0」的合同。
7. `session.update`，查询 drawable 尺寸，`renderer.resize`，`extractFrame`。
8. 清空 `RenderScene`，追加 snapshot 调试轴，并在需要时记录 frame diagnostics。
9. `beforeSubmit`。
10. `renderer.submit(snapshot, &scene)`。错误码 `presentation.renderer.surface.zero_size` 时跳过本帧，不增加帧号，也不 present。
11. `renderer.present`。然后 `notePresented`，再 `validatePresented`。失败时 `markFailed` 并返回该错误。
12. 第 0 帧写 snapshot 对象数和 draw 计数。
13. `--smoke-test` 满 6 帧或 `--audio-smoke-test` 满 90 帧后请求退出。提前退出且帧数不足时返回对应的 incomplete 错误。

键盘绑定把窗口按键翻成后端无关的 `PlayerInputAction`，再翻成命令。`playerCommandForInput` 是纯函数，因此这套翻译在无 GPU 的测试里被完整覆盖：

| 按键 | 动作 | 命令 | 说明 |
| --- | --- | --- | --- |
| 空格 | `PlayPause` | `Pause` / `Play` | 播放中暂停，否则播放 |
| ← | `SeekBackward` | `Seek` | 目标为 `max(0, 当前 chart time - 5000ms)` |
| → | `SeekForward` | `Seek` | 目标为 `当前 chart time + 5000ms` |
| S | `Stop` | `Stop` | ChartClock 回到 chart time 0 |
| R | `Retry` | `Retry` | 复用已准备的内容，不重读来源 |
| F5 | `Reload` | `Reload` | 重新读取来源，成功后在零点暂停 |
| B | `Rebuild` | `Rebuild` | 需要已加载的内容，故障状态下只修复画面 |
| Esc | `Quit` | 无 | 请求退出循环，不经过命令表 |

实时游玩时左右键经同一命令表拒绝，返回 `player.command.seek_gameplay_unsupported`。显式测试模式的历史回放有独立的归档检查。

普通音频定位使用 `reverseSeekSourcePositionFromMs`，将目标与谱面偏移分别换算为整数微秒，正负半微秒都向远离零的方向取整，再加输出校正。无法表示为有符号 64 位微秒的输入在调用音频设备前返回 `player.command.seek_outside`。加法仍使用原有的溢出检查。

实时重开已切换新局、首帧显示前再次丢失可绘制窗口时，先确认暂停并停止采集。恢复时只为该局生成首帧；画面显示后等待显式继续。等待期间可退出，不重复重开、读取来源或结算上一局。等待暂停回执时继续处理窗口事件，退出时由关闭流程收束原请求。旧局排队的空格不能恢复新局。

实时恢复已激活音频、后续确认失败时，宿主立即向音频线程请求停止，保留最初的恢复错误。未确认的请求仍由关闭流程负责，宿主保持挂起。

暂停时按空格会恢复播放，播放时按空格暂停。空状态下按空格或 Seek 会被命令表拒绝，只记警告。SDL 只对持有键盘焦点的窗口上报按键，所以自动化验证需要先把窗口提到前台。

诊断内容和正式内容在同一次 `submit` 里：调试轴走 `snapshot_scene.cpp` 的后端无关 `RenderScene`，正式内容走同一 `FrameSnapshot`。正式提交使用 `IPresentationRenderer::submit` 和 `present`。启动时窗口外壳用 `presentStartupClear` 清屏并交换窗口；该入口不接收场景或快照，正式表现激活后拒绝调用。

### 3.6 `player_smoke.cpp`

`PlayerSmokeBinding` 只在两种 smoke 之一打开时构造。正式播放的 `PlayerHooks` 为空。两种 smoke 不能同时打开。

smoke 剧本不再自己调用 Session、renderer 或音频 seat 来完成内容生命周期，而是构造 `PlayerCommand` 交给 `controller_.apply`。剩下的直接调用只是不提交内容的负例探针和像素/digest 断言。

表现 smoke 安装 `afterTimelineAdvance`、`beforeSubmit`、`notePresented` 和 `validatePresented`：

| 帧 | 行为 |
| --- | --- |
| 0 | 校验不透明中心像素；最小化再恢复，比较 digest 和中心像素，并在最小化后 drawable 为 0 时验证零尺寸 `submit` 被拒绝 |
| 1 | 用 `beforeLaidOutSubmit` 借用同一布局帧，比较省略场景、空场景和正式提交的 debug summary，再校验透明纹理像素和 digest |
| 2 | 校验不可见帧没有 presentation draw，中心像素保持清屏色 |
| 3 | 非法来源的 `Reload` 必须失败并保留活动 GPU cache。随后拒绝不支持的 presentation 请求和 legacy candidate，且不 commit |
| 4 | 第二个 renderer candidate 必须因 outstanding candidate 被拒绝。然后 `Reload{RestartAtZero}` 提交并 activate，timeline 重置后从 chart time 0 再 advance |
| 5 | 再次校验透明帧 digest 和像素 |
| 每帧 | 用 OpenGL `lastPixelProbe` 做像素断言 |

音频 smoke 安装 `beforeAudioService` 和 `afterTimelineAdvance`：

| 帧 | 行为 |
| --- | --- |
| 15 | `Pause`，等待 2 秒，时钟状态、帧号、位置和 discontinuity 必须保持，然后 `Play` |
| 30 | `Seek{500}`。控制器用 `reverseSeekSourcePositionFromMs` 把 chart time 换回 source，再 `seekMs` |
| 45 | `Stop` |
| 46 | `Play` |
| 55 | 显式坏来源的 `Reload` 必须失败，活动内容和音频 snapshot 保持不变 |
| 60 | `Reload{KeepChartTime}`：准备替换内容、renderer candidate 和音频 replacement，激活音频后再 commit 和 activate。然后 reset timeline，替换 clip，再 advance 一次 |

像素探针读取正式帧的观测值。两次布局探针均不交换窗口，正式提交完成后再比较摘要。

## 4. 窄接口

控制循环不接收 `SdlWindow`、`OpenGlBackend` 或 `SdlAudioTransport`。

`PlayerSurface` 提供三件事：本帧的 `PlayerInput`（退出请求和动作列表），以及 drawable 的宽高。尺寸为负时控制循环把它夹到 0 再交给 `resize`。装配层的 `SdlPlayerSurface` 把 `WindowEvents` 里按下的命名键映射成动作；`PlayerInputAction`、`PlayerInput` 和这个窄接口都不含 SDL 类型。

`PlayerControlPorts` 是控制层无法自己实现的三件事：`makeSource` 产出配置来源，`prepareClip` 把 prepared 主音乐变成已注册 clip，`openAudio` 开设备。装配层提供它们，控制层只按事务顺序调用。

`PlayerAudioSeat` 暴露 `IAudioTransport`，另加四项不在该虚表上的操作：`recheckBoundDevice`、`prepareReplacement`、`activateReplacement`、`applyGain`，以及 `unload`。ChartClock 路径的 seat 指针为空。

`PlayerHooks` 的五个回调点按上面的帧顺序调用。回调返回错误时帧循环停止，并把该错误交给 `run`。

## 5. 关闭顺序

`runPlayerFrameLoop` 返回后，组合根依次：

1. 记录最终音频 snapshot 和 metrics。
2. 导出 frame diagnostics。
3. `OpenGlBackend::close`。这一步释放 GL 资源，不关闭窗口。
4. `PlayerController::shutdown`：`PlayerAudioSeat::unload` 并释放 seat，从 `AudioClipStore` 移除活动 clip，`PlaybackSession::unload`，最后把应用状态置回 `Empty`，使后续命令不再报告已经不存在的内容。

函数返回后，局部对象按声明的相反顺序析构：帧循环和 smoke binding 先于 backend，backend 先于窗口和 `PlayerSurface`，窗口先于 SDL runtime，音频 seat 先于 transport 和 subsystem，clip store 先于 Session。

## 6. 应用状态、故障状态与恢复

- `Failed` 记录事务故障。新内容提交前失败可保留已发布内容和相应句柄，设备状态可能已经改变。提交后才发生的判定初始化或表现终点故障以新内容为准。
- `Failed` 下 `Play`、`Pause`、`Stop`、普通 `Seek` 拒绝。`Retry` 需要已准备的活动内容，`Reload` 需要已配置的来源。`Load` 和 `Rebuild` 仍按各自条件检查。
- `Reload` 读取来源、解码或准备内容失败时，保留上次提交的内容，停止其输出并进入 `Failed`。模式不匹配直接拒绝。仅表现准备失败时保留原地恢复路径。退出取消按退出处理。
- 普通播放窗口按 `F5` 重载进入 `Failed` 后，帧循环停止推进和提交原谱面。在原窗口用空场景和 SDL 字体绘制错误原因、`F5` 重试及 `Esc` 关闭提示。窗口最小化时等待可绘制尺寸，恢复后重绘。连续重载无效包仍显示错误页。修复文件后再按 `F5`，成功时以零点静音暂停的内容画面替换错误页。
- 已有内容时 `Reload` 保持 `PlaybackMode`。切换有无音轨的模式须使用 `Load`。只有正常状态下的 `Rebuild` 才重建音频设备。
- 应用状态不强迫公共 `playback::SessionState` 扩张；设备观察经 `observeTransportState` 折进应用状态。

## 7. 架构检查

`cmake/VerifyArchitecture.cmake` 读取下列文件。任一文件出现 SDL、`platform_sdl`、`render_opengl`、`audio_sdl` 或 GLAD 头，配置期架构测试失败：

- `app/player/src/player_options.hpp`
- `app/player/src/player_options.cpp`
- `app/player/src/player_surface.hpp`
- `app/player/src/player_audio_seat.hpp`
- `app/player/src/player_control.hpp`
- `app/player/src/player_control.cpp`

`player_app.cpp`、`player_assembly.cpp` 和 `player_smoke.cpp` 可以包含这些平台头。`player_app.cpp` 只负责把具体对象交给窄接口和 smoke binding。

`cuexis_player_control_tests` 直接编译 `player_control.cpp`，用中立的 `TestPresentationRenderer` 和共享的 fake audio transport 驱动命令表和全部事务失败阶段，因此一般状态机测试不依赖 GPU、窗口或真实音频设备。
