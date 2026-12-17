# Cuexis Module Boundaries

状态：现行模块边界摘要

更新日期：2026-12-17

<!-- cuexis-meta
id: ARCH-MODULE_BOUNDARIES
status: active
authority: owns
-->

本文总结稳定依赖方向。构建时的精确 allowlist 和 architecture tests 仍由根 CMake 配置拥有。

## 主要模块

| 模块 | 职责 | 不应依赖或暴露 |
| --- | --- | --- |
| `cuexis_core` | Result、Error、Diagnostics、数学和基础值 | SDL、OpenGL、平台头 |
| `cuexis_json_support` | JSON DOM 隔离和 typed reader 支持 | 向其他公共 API 泄漏 JSON 类型 |
| `cuexis_project` | ProjectConfig、路径和项目准备 | World、Render、Audio backend |
| `cuexis_assets` | AssetDatabase、ResourceManager、Handle/Lease/Scope | OpenGL、Chart JSON |
| `cuexis_chart` | Chart/CXT typed model、校验、迁移和编译 | EnTT、World、SDL、OpenGL |
| `cuexis_judgement` | 内部 typed graph prepare、单一执行 kernel / Fold、恢复与发布 | 仅依赖 Core；不安装 Judgement 头，不依赖 World、Runtime、JSON、平台、音频或渲染 |
| `cuexis_animation` | typed `AnimationProgramInput` compile、绝对局部 Beat 采样与 Layer 混合 | JSON、CXC、CXT 解析、SDL、OpenGL、Playback 公共头 |
| `cuexis_behavior` | Behavior 数据和采样 | SDL、OpenGL、JSON |
| `cuexis_world` | EnTT World、Entity、统一 PropertyResolver 与 OverrideToken | Chart 文档、SDL、OpenGL |
| `cuexis_runtime` | RuntimeSession、Behavior/Animation 编排、Override 与 BasePropertyCommand | SDL、OpenGL、Audio backend |
| `cuexis_render` | 后端无关表现值和提取 | OpenGL calls |
| `cuexis_render_opengl` | OpenGL adapter | Playback 公共门面反向依赖 |
| `cuexis_audio` | 后端无关 Transport/Clock | SDL |
| `cuexis_audio_sdl` | SDL Audio adapter | Runtime/Chart 反向依赖 |
| `cuexis_playback` | 宿主公共门面和 Prepared transaction | 暴露 World、RuntimeSession、EnTT、shaderc、SPIRV-Cross |
| `cuexis_shader` | 可选 GLSL 450 → SPIR-V 编译、反射与目标代码生成 | Playback 公共头、SDL、OpenGL、JSON DOM、minizip；不是安装 component |
| `cuexis_execution_host`（app） | 执行 worker/owner 通道、命令分发、录制与观测 | SDL、GL、窗口；`engine/*/src/` 与 `cuexis_internal/` 私有头；不得成为第二套播放事务实现 |

## 依赖原则

```text
Chart -> typed data only
World -> runtime entity state only
Animation -> consumes AnimationProgramInput after Chart resolve
Runtime -> composes Chart + World + front-end systems
Playback -> public facade over internal Runtime and resources
Adapters -> consume public/portable values
Player and Studio -> compose Playback and optional adapters
```

Platform、AudioSDL 和 OpenGL adapter 都是可选叶子模块。Headless Playback 不要求 SDL、OpenGL、
窗口、物理音频设备或 Shader 编译器。`cuexis_shader` 仅在 `CUEXIS_BUILD_SHADER_TOOLS` 与 vcpkg
feature `shader-tools` 同时打开时构建；Playback 链接闭包不得包含 shaderc、glslang、SPIRV-Tools
或 SPIRV-Cross。

Stage 6 的新增依赖方向已在
[ADR 0042](../adr/0042-stage-6-productization-boundaries.md) 冻结。内部
`cuexis_presentation_renderer` 已位于 Playback/render 之上。测试 renderer 与
OpenGL adapter 都实现 `IPresentationRenderer`；Player 正式帧调用 `submit`/`present`。Playback、Runtime 和底层 render 不反向依赖它，也不安装其
头文件为公共 SDK。内部 `cuexis_player_support` 已提供偏好、音频 profile 匹配和 session config identity，
仍不进入 Playback 依赖。该支持库与 `cuexis_execution_host_support` 位于应用层 `app/player_support`
与 `app/execution_host`，由根 CMake 按 Player/测试条件创建，引擎不创建也不链接这两个目标。
参考播放器的源文件边界见
[Player 应用结构](PLAYER_APPLICATION.md)。离线 `cuexis_media_import` 已位于 `tools/media/`，
由媒体工具选项控制，不进入 Runtime 实时路径。

当前 candidate 的分页状态、prepare / 自然锚点复用、来源身份和缓存实现见
[执行状态、恢复与准备路径](execution-state-and-recovery.md)。Packed prepare 仍复用
Judgement 的 typed 准备和验证，不建立另一套 kernel；内部辅助头不成为安装版 SDK 类型。

应用层（`app/`）不属于安装 SDK。`cuexis_execution_host` 只提供 worker/owner 通道、命令分发与观测，
播放事务仍由 `cuexis_playback` 拥有；它不得依赖 SDL/GL/窗口，也不得直接 include
`engine/*/src/` 或 `cuexis_internal/`。应用层已移除对 `engine/*/src/` 的直接引用，
架构测试检查应用层依赖和引擎到应用层的反向依赖。
`app/player` 是组合根：SDL/OpenGL 类型只出现在装配与 smoke 源文件。`app/player_support`
只提供纯值配置与命令表，不依赖 Playback、SDL 或 GL，头与跨目标签名不泄漏 JSON DOM。

## JSON 和第三方类型

nlohmann JSON 类型只能存在于 `engine/json_support/`。GLM 不得出现在安装公共头。除
`tl::expected` 通过 `cuexis::core::Result` 暴露外，第三方实现类型不能进入 Cuexis 公共 API。

## 格式阶段边界

Stage Chart Format Update 可以在 Chart/Playback prepare 边界解析和 lowering Chart v4/CXT，但：

```text
engine/animation does not parse JSON/CXC/CXT
engine/animation consumes AnimationProgramInput, not ChartV4SourceDocument
CXC archive library types do not enter public Playback headers
format handlers do not create World/EnTT entities
pack and prepare do not execute scripts
```

ADR 0038 已把 CXC archive/manifest/closure 放入内部 target `cuexis_cxc`；CFU-C3 已创建该 target
和 owning package/content-domain 基线，并遵守：

```text
cuexis_cxc may depend on core/content/filesystem/project/chart/json support and an archive library
cuexis_cxc does not depend on playback/runtime/world/render/audio
playback may privately depend on cuexis_cxc
cxc tools reuse cuexis_cxc directly
cuexis_cxc is not an installed package component
archive library types never enter Cuexis public headers
```

入口 Chart/CXT 属于 PlaybackSource 的 project-document table；AssetId bytes 继续通过
`IContentProvider`。两种内容域不得通过保留 root ID 或伪 AssetId 混用。

## 线程和所有权

- PlaybackSession 由 owner thread 控制。
- Prepared candidate 绑定创建它的 Session/generation，跨 Session 或 stale commit 失败。
- Worker 只生成 CPU/Prepared 数据，不访问 EnTT、图形 Context、SDL Window 或实时音频流。
- Render/Audio 实时路径不读取可变 ChartDocument，也不执行文件 I/O 或格式化日志。

精确编码和线程规则见 [CODE_POLICY.md](../guides/CODE_POLICY.md)。
