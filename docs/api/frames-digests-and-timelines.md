# 帧、摘要与时间线

状态：active

更新日期：2026-12-17

适用版本：SDK API `0.10.0`

文档角色：公共 API 参考

<!-- cuexis-meta
id: API-frames-digests-and-timelines
status: active
authority: owns
-->

权威头文件：[playback_session.hpp](../../engine/playback/include/cuexis/playback/playback_session.hpp)、
[frame_digest.hpp](../../engine/playback/include/cuexis/playback/frame_digest.hpp)、
[runtime_timeline.hpp](../../engine/playback/include/cuexis/playback/runtime_timeline.hpp)

## 快速结论

| 合同 | 类型 | 用途 |
| --- | --- | --- |
| 时间输入 | `RuntimeFrame` | 驱动一次 Session 更新。 |
| 帧观察 | `FrameSnapshot` | 宿主和 renderer 读取可播放状态。 |
| 确定性摘要 | `FrameDigest` | 测试跨 source、平台和迁移 parity。 |
| 时钟转换 | `RuntimeTimeline`、`ChartClock` | 构造连续且可表达跳变的 `RuntimeFrame`。 |

这四类合同不可互换。identity 描述 prepared 内容，FrameDigest 描述指定输入下的帧观察结果。

实时解耦与宿主时钟的合同见[实时宿主边界](realtime-host-boundary.md)和
[ADR0046](../adr/0046-realtime-playback-coordination.md)。该边界是 candidate contract 且已有
candidate 实施；它不改变本页 active API，owning FrameSnapshot可独立存活不等于已具备跨线程
资源激活/代数校验协议，RuntimeFrame也不能反推判定Tick。

## `RuntimeFrame` 速查

| 字段 | 含义 |
| --- | --- |
| `chartTimeMs` | 当前 chart-local 时间。 |
| `simulationDeltaTimeMs` | 有限、非负的模拟增量，单位为毫秒。发生时间跳变时必须为零；它参与帧摘要，不能由采样间隔或音频回调间隔代替。 |
| `timeDiscontinuityId` | seek、stop、reset 或 clock jump 的单调标识。 |

时间发生非连续变化时必须提升 discontinuity ID，不能只修改 `chartTimeMs`。

## `FrameSnapshot` 速查

snapshot 是独立值，不包含 entity、World、GLM 或 GPU handle。

| 区域 | 主要内容 |
| --- | --- |
| `objects` | ID、world matrix、visibility、material、mesh/material resource ref、opacity、tint。 |
| `camera` | view/projection matrix、FOV、near/far、pitch/yaw/roll。 |
| clear color | RGBA。 |
| viewport | width 与 height。 |

需要减少分配时使用 `extractFrame(viewport, destination)` 复用 destination。比较两次播放结果时，必须使用
相同 viewport、时间序列和 capability 集合。

## `FrameDigest` 合同

`computeFrameDigest` 以 `RuntimeFrame` 与 `FrameSnapshot` 为输入，返回结果里的 `algorithmVersion` 标明所用 digest version；公开 API 不接受版本入参（可指定版本的入口只在内部实现，不安装）。FrameDigest v1-v3、
canonical bytes/order 和合法输入结果是兼容合同。

- 新实现不得改变已有 digest version 的结果。
- digest 用于确定性验证，不替代 snapshot 本身。
- 跨 source parity 应同时比较 semantic identity、关键帧 snapshot 和宿主可观察的默认版本 digest。
  默认版本入口是 `computeFrameDigest`：它不接受版本入参，只返回 `algorithmVersion` 与 `value`；
  当前默认版本为 3。内部定版本比较（v1、v2、v3 分别固定）由
  `playback::detail::computeFrameDigestVersion` 承担，声明在
  `engine/playback/src/frame_digest_internal.hpp`，不安装、不属于公开 API。
  `cuexis_playback_frame_helpers_object` 统一编译 `frame_digest_version.cpp` 和
  `presentation_extraction.cpp`。共享库构建中，访问私有入口的测试复用这些对象。

## 时间线速查

| 类型 | 输入 | 输出/行为 |
| --- | --- | --- |
| `RuntimeTimeline` | audio source-clock sample | 生成 `RuntimeFrame`，维护 timing offset 和 discontinuity ID。 |
| `ChartClock` | chart time 与 simulation delta | 生成 chart-clock frame；`markDiscontinuity` 标记跳变。 |

`PlaybackMode::ChartClock`、`HostClock` 和 `CuexisAudio` 选择 Session 的时钟模式。具体 SDL audio backend
不是 Playback 的传递依赖。

`audio::HostClock` 仅允许一个写入者。`snapshot()` 可并发读取，最多尝试 8 次，不分配、不抛异常。
若每次都遇到写入，只有读取线程缓存的样本与本次调用开始时该时钟最后一次完整发布匹配，才返回该缓存。
首次读取、切换对象或错过发布等情况下若没有匹配缓存，返回默认样本 `Stopped`、0 ms、`discontinuityId = 0`。
调用方不能据此推断采样新鲜度或设备刚刚停止。

SDL 音频传输的 `snapshot()` 和 `effectiveSettings()` 可并发读取。发布者写完备用槽后切换，
若写入停在中途，读取方仍可取得前一份完整结果。每次读取最多尝试 8 次，不分配、不等待、不抛异常。
若每次都遇到覆盖，返回空时钟观察或空设备设置。`PlaybackState::Empty` 也可表示尚未装载或已卸载，
不能作为源时钟样本提交给 `HostClock`。SDL 音频子系统和传输的非空对象须在创建线程移动和析构，
违反该约束会调用 `std::terminate()`。上述并发读取要求对象一直存活。

## 失败与边界

- NaN、无穷值、负 viewport 或无效 timing offset 必须通过 Result/diagnostics 拒绝。
- seek/stop 后必须显式表达 discontinuity。
- 两类逆向映射使用不同输入。普通 Player 音频定位把目标和谱面偏移分别从毫秒舍入到整数微秒，恰好一半时远离零，再检查加法和输出校正。实时映射按时钟段和有理数比例反解源位置；输入和显示投影采用半偶舍入。不能把两次舍入改成相加后一次舍入。
- 同一连续运行段内，位置回退必须先声明跳变。跳变后的首帧和从暂停恢复的首帧，模拟增量均为零。
- snapshot 对象顺序和 digest canonical order 不得依赖 unordered traversal。
- 帧 API 不暴露 renderer backend 或内部 World 生命周期。

相关内容：[PlaybackSession 生命周期](playback-session.md)、[Timing Model](../formats/TIMING_MODEL.md)、
[诊断与兼容性](diagnostics-identity-and-compatibility.md)。

## 已提交画面来源（0.8.1）

`PlaybackSession::presentationSource()` 返回 owning `PresentationSourceInfo`，只读当前已提交
描述；不 update、Fold、求值、构帧或消费 lifetime。查询和 Snapshot 物化遵守原 owner/reentry
边界；Empty/GameplayOnly 没有 World 时返回既有 `playback.session.empty`。

`sessionScope/resultVersion/contentRevision/layoutRevision/worldRevision/updateOrdinal` 命名
软件来源；`source` 为 Prepared、RuntimeUpdate、Restore 或 Mutation。可选 `frame`、
`presentationTick/workTick`、`factCursor/controlCursor/activationRevision` 保留实际缺省，
`hasFold` 表示该来源是否包含 Fold。激活身份独立于 hasFold：普通 Runtime 更新仍保留已有
activationRevision。初始 Prepared 没有 RuntimeFrame/Fold；不得用零值代替。
Runtime-only 更新有实际 frame，但不伪造 Gameplay cursor。该描述不是控制许可或资源激活证明。

读取结果独立存活；它不锁定随后另一次查询的修订。需要配对时，宿主在同一不重入 owner
操作中读取来源和 Snapshot。Pause/Resume 控制完成及纯 clock 换段不更新来源；其后真正
sample 才发布新描述。保留重绘继续携带原描述，不从当前 session 的较新 drain 前缀补字段。
新 API 消费者应 `find_package(Cuexis 0.10.0 CONFIG REQUIRED COMPONENTS Playback)`。
