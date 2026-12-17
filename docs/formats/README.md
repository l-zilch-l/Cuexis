# Cuexis Format Index

状态：现行格式索引

更新日期：2026-12-17

<!-- cuexis-meta
id: INDEX-formats
status: active
authority: index
-->

维护政策按 [ADR 0048](../adr/0048-latest-chart-gameplay-only.md)：只维护当前选定的 Chart 与 Gameplay 目标，具体组合见 [CURRENT_STATUS](../CURRENT_STATUS.md)。下表中的旧格式实现记录用于解释现存代码与历史文件，不再承诺持续兼容；当前目标已完成 RR 范围的候选验证，正式发行仍需 Stage 8 验收。

Chart 与 Gameplay 的旧版本组合和兼容矩阵记录在 [Gameplay V2 Spec §2](GAMEPLAY_V2_SPEC.md#2-版本层级与兼容)；它们不再定义新主线支持集。后续仅保留当前一份 Chart 与一份 Gameplay 的接受/拒绝边界，不新增跨代兼容矩阵。当前目标的源/成品一致性、能力、预算与构建配置仍按原要求验证。

## Artifact 分层

所有 Chart 格式都遵守
[音乐游戏玩法抽象模型](../architecture/GAMEPLAY_ABSTRACTION_MODEL.md)定义的语义边界：
格式版本可以改变字段合同和物理编码，但不得把某一种轨道、Note 或渲染方式误认为
音游的核心语义。同一谱面在代码中的表示与转换点见
[Chart 表示与转换点](../architecture/CHART_REPRESENTATIONS.md)。

```text
Source Project
  cuexis.project.json + Asset Index + Chart/CXT JSON + source/imported assets

CXT source
  作者层 Prototype/Slot/Binding/Pattern，经有限展开得到 Canonical Semantic Chart

Packed Chart
  对具体语义做字典、实体索引和字段差异编码；物理版本独立于 Chart 语义版本

CXC Exchange Package
  自包含、只读、可验证的交换和部署包；合同与实现已通过 CFU-F，CFU-G hosted 验证与 G6 封存已完成

Compiled Runtime
  ChartRuntime、AnimationProgram、World 和缓存，不是持久化交换格式
```

## 权威矩阵

| 内容 | 权威文档 | 状态 |
| --- | --- | --- |
| ProjectConfig v1 | [ADR 0025](../adr/0025-project-config-v1-and-path-security.md) | implemented |
| Asset Index v1/v2/v3 | [ADR 0026](../adr/0026-asset-index-and-source-resolution.md)、ADR 0031 与 [MATERIAL_SHADER.md](MATERIAL_SHADER.md) | implemented; v3 adds `shader` |
| Chart v1/v2/v3 | [CHART_FORMAT.md](CHART_FORMAT.md) | implemented |
| Chart v4 | [CHART_V4_FORMAT.md](CHART_V4_FORMAT.md) | accepted and implemented; C1–C4, CFU-D/E/F/G gates closed; Stage 4 animation runtime closed |
| Chart v5 | [Chart v5 工作包](../stage_plans/active/chart-format-update-for-v5/plan.md) | 当前维护目标；实现仍为 candidate，构建/测试及发行验收保持；旧路径实际退役后退出专属维护 |
| Packed Chart v1 | [PACKED_CHART_FORMAT.md](PACKED_CHART_FORMAT.md) | candidate；Reader/Writer 已实现并被 69 个 `[packed]` 测试用例覆盖，默认 Playback/Player 入口未消费（`CUEXIS_ENABLE_CHART_V5_CANDIDATE` 默认 OFF）；见 Stage 7-RR RR-F105 |
| Gameplay Capsule v2 | [GAMEPLAY_CAPSULE_V2_FORMAT.md](GAMEPLAY_CAPSULE_V2_FORMAT.md) | candidate；S7A-3 首次 Packed 消费物理合同唯一权威，设计已于 2026-10-04 闭合；Reader/Writer 已实现、E1 验收未完成；代码默认 `candidateRevision = 2`（Reader 接受 2/3/4），见 [Stage 7-RR 登记册](../stage_plans/completed/stage-07-rr/findings.md) §2.2 |
| Compiled Gameplay Graph JSON v1 | [GAMEPLAY_GRAPH_V1_FORMAT.md](GAMEPLAY_GRAPH_V1_FORMAT.md) | candidate；C78-05 / R78-08 首用物理合同，明确 typed SAX、完整静态 chart、整数与引用；实现和等价验收仍归现行状态 |
| CXC v1 | [CXC_FORMAT.md](CXC_FORMAT.md) | accepted and implemented internally; archive/tools and Playback source/prepare/identity gates closed; no public CXC package API |
| CXT v1 | [CXT_FORMAT.md](CXT_FORMAT.md) | accepted contract; Reader/Writer/lowering and prepare import/lookup implemented; CFU-F and G4 hosted gates closed; Stage 4 animation execution closed |
| CXT v2 | [CXT_V2_FORMAT.md](CXT_V2_FORMAT.md) | candidate；Foundation F2 integer/beat reader/expander 和候选动画导入已实现；Stage 8 负责正式验收；非生产 Schema，未接入默认 Playback |
| Chart v6 / Model v1 | [Stage 9 plan](../stage_plans/future/stage-09/plan.md)；[历史输入](../stage_plans/historical-inputs/chart-format-update-for-v6/plan.md) | future；静态 glTF 2.0、内置网格、默认扁平片、submesh 槽与二维渲染遮罩；无生产 Spec |
| Chart v7 | [Stage 11 plan](../stage_plans/future/stage-11/plan.md)；[历史输入](../stage_plans/historical-inputs/chart-format-update-for-v7/plan.md) | future；单轴曲线形变、line、`shader.json` 接口与独立的二维基础判定遮罩；后处理执行不在本阶段 |
| Chart v8 | [Stage 13 plan](../stage_plans/future/stage-13/plan.md)；[历史输入](../stage_plans/historical-inputs/chart-format-update-for-v8/plan.md) | future；双轴贝塞尔、模型基本动画、内置后处理与确定性粒子 |
| Animation Mixing | [ANIMATION_MIXING.md](ANIMATION_MIXING.md) | accepted contract; format-stage gates closed; Stage 4 runtime closed |
| Portable Presentation v1 | [PORTABLE_PRESENTATION.md](PORTABLE_PRESENTATION.md) | implemented |
| Material/Shader v1 | [MATERIAL_SHADER.md](MATERIAL_SHADER.md) | accepted contract; S5-A through S5-H completed; Stage 5 closed and merged into `master` 2026-08-28 |
| Stage 6 chart entry extension v1 | [CHART_ENTRY_V1_FORMAT.md](CHART_ENTRY_V1_FORMAT.md) | candidate contract recorded by A2; explicit Playback entry factories implemented (`fromFilesystemProjectEntry`/`fromCxcFileEntry`); candidate gameplay entry factories behind flag |
| Stage 6 configuration and media contract | [STAGE6_CONFIG_AND_MEDIA.md](STAGE6_CONFIG_AND_MEDIA.md) | candidate contract recorded by A2; media importer present behind default-OFF `CUEXIS_BUILD_MEDIA_TOOLS` |
| Gameplay Judgement | [GAMEPLAY_JUDGEMENT_SPEC.md](GAMEPLAY_JUDGEMENT_SPEC.md) | superseded；历史候选基线，现行字段与语义见 Gameplay V2 Spec 与 ADR 0044 |
| Gameplay V2 | [GAMEPLAY_V2_SPEC.md](GAMEPLAY_V2_SPEC.md) | candidate；Stage 7A 的 V2 字段与运行语义唯一权威 Spec；分批设计与部分实现不等于整批验收，现状只见 [CURRENT_STATUS](../CURRENT_STATUS.md)；与 [ADR 0044](../adr/0044-gameplay-v2-semantic-kernel.md)、[Gameplay V2 ABI](../api/GAMEPLAY_V2_ABI.md) 协同 |
| RPA execution/control supplement | [RPA补充Spec](rpa-execution-contract.md) | candidate；已选实施设计，facade、实时入口、execution host 与 `tests/rpa` 已有 candidate 实施；生产/设备验收与发行未完成 |
| Gameplay V2 execution / author profile | [execution](gameplay-v2-execution-profile.md)、[authoring](gameplay-v2-author-profile.md) | candidate；首批执行语义与作者 CLI 已实现；GP-03、Playback owning DTO 与 legacy 输入切换未做 |

ADR 记录选择理由，格式文档记录字段和语义。当前目标的作者入口可先阅读
[Chart v5 谱面编写指南](../guides/CHART_V5_AUTHORING.md)。CXC 不重新定义 Chart/CXT；CXT 不重新定义
ChartParameter、Template Binding 或 Animator；Animation Mixing 不重新定义序列化字段。

## 生产与实施边界

以下为已有实现及原验收事实，不构成 ADR 0048 之后的持续旧版本维护承诺。Playback 现存 `cuexis.chart` v1/v2/v3 路径，并已能 prepare 静态/参数化 v4 与求值非空合法
动画。S4-F 已把 animation capability 加入默认 Playback 集合；S4-G 已关闭本地安全、分配与性能门禁；
S4-H 已关闭 hosted 验收，Stage 4 已完成。CFU-C1/C2 已提供 CXC manifest、Chart v4 和 CXT 的生产 Schema、内部 typed
source Reader、Chart/CXT canonical Writer、参数解析/identity、CXT import 与 deterministic
lowering。CFU-C3 已提供内部 strict ZIP32 archive/package、owning file/memory loader、
package-backed Asset ContentProvider 和独立 project-document table；CFU-C4 已提供
developer pack/validate/unpack tools 和 round-trip gates。CFU-D1/D2 已关闭：显式
`migrateToV4` / `--target 4` JSON lift，默认 CLI 仍输出 v3。CFU-E 已关闭公共 API、source
factory、prepare/capability 与 `PreparedSemanticIdentity`。CFU-D3 已关闭 Playback
FrameSnapshot / FrameDigest v3 / seek-stop 等价。整包 CFU-D 已于 2026-08-14 经项目所有者
记录“未提供外部资产”并关闭；当时的兼容保留要求现已由 ADR 0048 替代。CFU-F 已关闭最终实现 SHA 的 hosted consumer、
确定性、安全与性能门禁；CFU-G hosted 验证、completion report 和 owner acceptance 已完成，格式阶段已封存。
该检查点仍不是完整 CXC 产品支持
或公共 package API。评审示例位于
[examples/chart_format_update](../examples/chart_format_update/README.md)。

Stage 7-RR 已验证 Chart v5 / Gameplay v3 的候选路径，包括 CXT v2 Core 调用和独立的动画导入。
按 ADR 0048，停止为旧谱持续兼容新增维护义务；现有构建、测试、阶段交接和 Stage 8 正式发行门禁保持。
实际默认 Writer、Playback 和构建选项切换仍须代码与完整适用测试证明，旧路径实际退役后才退出其专属检查。
当前目标的成品入口沿 [RR 成品合同](../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md)验证；Packed Chart 不是独立语义版本。
Chart v5 的 CXT v2 合同见 [CXT_V2_FORMAT.md](CXT_V2_FORMAT.md)，物理与容量细节见
[PACKED_CHART_FORMAT.md](PACKED_CHART_FORMAT.md)。40,000 个展开语义实体和 16 MiB
Packed entry 按明确的复杂度 profile 验收，decoded/峰值内存和资源闭包另有预算。
CXT 参数在编译时冻结，更换参数需要新的 Packed artifact，不在发行 Playback 重跑模板。
天空盒、模型和形变归入 Stage 9 Presentation 扩展，不作为普通 Chart Object。
Chart v6 / Model v1 由 Stage 9 负责；Chart v7 由 Stage 11 负责；Chart v8 与确定性粒子
由 Stage 13 负责。旧 deferred 文件仅保留为历史输入和兼容链接。

运行时脚本和逐帧脚本回调无限期延后，不是任何 Cuexis 格式的隐藏扩展点。

- [Execution Recovery revision3 wire](execution-recovery-wire-v3.md)：显式新执行profile的字段顺序、兼容拒绝与golden。
