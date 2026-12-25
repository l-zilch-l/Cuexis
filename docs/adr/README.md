# ADR Index

状态：现行 ADR 索引

更新日期：2026-12-21

<!-- cuexis-meta
id: INDEX-adr
status: active
authority: index
-->

ADR 是决策理由的权威来源。字段级合同和实施证据分别见 [格式索引](../formats/README.md)
与 [阶段报告索引](../stage_reports/README.md)。

| ADR | 主题 | 状态 |
| --- | --- | --- |
| [0001](0001-project-name-cuexis.md) | 项目命名 | 已接受 |
| [0002](0002-use-vcpkg.md) | vcpkg manifest mode | 已接受 |
| [0003](0003-use-cmake-presets.md) | CMake Presets | 已接受 |
| [0004](0004-version-format-yy-mm-dd-hh.md) | 带小时的历史时间型版本号 | 已取代 |
| [0005](0005-use-entt.md) | EnTT Runtime Entity | 已接受 |
| [0006](0006-render-backend-abstraction.md) | 渲染前后端分离 | 已接受 |
| [0007](0007-chart-runtime-world-boundary.md) | Chart、Runtime、World 边界 | 已接受 |
| [0008](0008-coordinate-transform-hierarchy.md) | 坐标和父子层级 | 已接受 |
| [0009](0009-property-evaluation-and-conflicts.md) | 属性求值与冲突 | 已接受 |
| [0010](0010-canonical-and-simple-chart-formats.md) | 规范/简易格式历史决策 | 历史 |
| [0011](0011-use-catch2-and-ctest.md) | Catch2 和 CTest | 已接受 |
| [0012](0012-use-sdl3-audio-backend.md) | SDL3 音频后端 | 已接受 |
| [0013](0013-resource-handle-lease-and-scope.md) | 资源 Handle、Lease、Scope | 已接受 |
| [0014](0014-unified-chart-object-schema.md) | 统一 Chart Object Schema | 已接受 |
| [0015](0015-simple-chart-format.md) | Simple Chart 历史决策 | 已取代 |
| [0016](0016-use-apache-2-license.md) | Apache 2.0 许可 | 已接受 |
| [0017](0017-transactional-runtime-session.md) | RuntimeSession 事务生命周期 | 已接受 |
| [0018](0018-timing-map-semantics.md) | TimingMap 语义 | 已接受 |
| [0019](0019-animation-layers-and-runtime-overrides.md) | Animation Layer 和 Override | 已接受 |
| [0020](0020-deterministic-particle-timeline.md) | 确定性粒子时间轴 | 已接受，阶段 8 |
| [0021](0021-spirv-centered-shader-pipeline.md) | SPIR-V Shader 管线 | 已接受，阶段 5；字段合同见 ADR 0040 |
| [0022](0022-android-resource-and-input-strategy.md) | Android 资源与输入 | 已接受，阶段 9B |
| [0023](0023-code-error-and-thread-policy.md) | 编码、错误、线程政策 | 已接受 |
| [0024](0024-configuration-ownership-and-staged-formats.md) | 配置所有权和分阶段格式 | 已接受 |
| [0025](0025-project-config-v1-and-path-security.md) | ProjectConfig v1 和路径安全 | 已接受 |
| [0026](0026-asset-index-and-source-resolution.md) | Asset Index 和来源解析 | 已接受 |
| [0027](0027-playback-sdk-product-boundary.md) | Playback SDK 产品边界 | 已接受 |
| [0028](0028-camera-projection-and-events.md) | 相机与 FrameSnapshot | 已接受 |
| [0029](0029-behavior-keyframe-and-runtime-frame.md) | Behavior Keyframe 和 RuntimeFrame | 已接受 |
| [0030](0030-playback-preview-api-version-and-result.md) | Playback Preview API | 已接受 |
| [0031](0031-main-music-content-format-v2.md) | 主音乐内容 v2 | 已接受 |
| [0032](0032-playback-clock-and-prepared-audio-transaction.md) | Clock 与 Prepared Audio | 已接受 |
| [0033](0033-cpp-shared-library-preview-boundary.md) | C++ Shared Preview | 已接受 |
| [0034](0034-chart-v3-tempo-and-behavior-events.md) | Chart v3 Tempo/Behavior Event | 已接受并实现 |
| [0035](0035-retire-simple-chart-format.md) | 退役 Simple Chart | 已接受并实现 |
| [0036](0036-stage-2-runtime-contracts.md) | Stage 2 Runtime 合同 | 已接受 |
| [0037](0037-stage-3-portable-presentation-contracts.md) | Stage 3 Portable Presentation | 已接受 |
| [0038](0038-cxc-v1-and-chart-v4-boundary.md) | CXC、Chart v4、CXT 边界 | 已接受并实现；CXC/Chart v4 门禁已关闭（见[格式索引](../formats/README.md)）；维护范围部分由 [ADR 0048](0048-latest-chart-gameplay-only.md) 取代 |
| [0039](0039-remove-hour-from-build-version.md) | 构建版本移除小时字段 | 已接受 |
| [0040](0040-stage-5-material-shader-contracts.md) | Stage 5 Material/Shader 合同 | 已接受，阶段 5；S5-A 已冻结 |
| [0041](0041-legacy-format-exit-policy.md) | Legacy 格式和兼容路径退出政策 | 已接受；Full Review 整改；维护范围部分由 [ADR 0048](0048-latest-chart-gameplay-only.md) 取代 |
| [0042](0042-stage-6-productization-boundaries.md) | Stage 6 显式 candidate、身份、渲染分层、事务、媒体与发行边界 | 已接受；设计冻结，**实施状态订正于 2026-09-29**：D02/D04–D07 已实现，D01/D03/D08 部分实现（详见该 ADR 状态行与[复核交付报告](../stage_reports/reviews/stage-06-review-2026-09/2026-09-28-delivery-report.md) §10）；维护范围部分由 [ADR 0048](0048-latest-chart-gameplay-only.md) 取代 |
| [0043](0043-gameplay-judgement-ruleset-convergence.md) | Gameplay Judgement / Ruleset I 收敛边界 | superseded；已由 ADR 0044 取代，保留为历史候选基线 |
| [0044](0044-gameplay-v2-semantic-kernel.md) | Gameplay V2 语义内核与冻结边界 | 决策已接受；V2 文档组仍为 candidate；后续分批实施与接受状态见 CURRENT_STATUS；维护范围部分由 [ADR 0048](0048-latest-chart-gameplay-only.md) 取代 |
| [0045](0045-gameplay-v2-execution-profile.md) | S7A-3/4 完整 execution profile | candidate；保留原设计/授权，后续分批实施与 RPA 增量见当前状态及补充合同，不冒充阶段验收 |
| [0046](0046-realtime-playback-coordination.md) | 实时播放的时间、执行与发布边界 | accepted design；当前分支已有 candidate 实施，未发行；接受状态见 CURRENT_STATUS |
| [0047](0047-pd-feedback-lifetime-and-delivery-retirement.md) | PD 显式反馈寿命、交付许可与回收边界 | accepted design；2026-10-19 owner 接受三项决定，SDK 0.9.0；PD-4 内部实施/适用本地门禁完成，设备/正式性能未验收 |
| [0048](0048-latest-chart-gameplay-only.md) | 只维护当前 Chart 与 Gameplay 目标 | 已接受；仅一份 Chart 与一份 Gameplay，不维护跨代兼容矩阵；实现切换待验收 |
| [0049](0049-cpp-gameplay-authoring.md) | C++ 离线玩法构建与播放边界 | 已接受首版路线；独立原生语言前端暂缓，产品实施与验收另计 |
