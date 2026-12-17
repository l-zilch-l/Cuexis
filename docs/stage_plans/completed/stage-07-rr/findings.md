# Stage 7-RR 发现登记册

状态：completed；登记原始发现、核验与处置，不代替修复证据或实施授权

更新日期：2026-12-17

<!-- cuexis-meta
id: PLAN-active.stage-07-rr.findings
status: completed
authority: owns
-->

返回 [Stage 7-RR 计划](plan.md)；阶段报告入口见[Stage 7-RR 报告索引](../../../stage_reports/stages/stage-07-rr/README.md)；
当前进度唯一以 [CURRENT_STATUS](../../../CURRENT_STATUS.md) 为准。

## 阅读索引

本册按问题对象分三块，按此顺序阅读：

1. **现行问题（已实施）**：§1–§11，2026-11-17 全项目复核、假保证扫描、外部审查与工具审计的发现，以及修复清单与复核方法。
2. **候选设计与文档问题（未实施）**：§17–§21 为前轮设计层审查，§22 维护旧问题承接，§23 记录正式实施前检查，§24 记录统一实施前的设计裁定；历史待裁状态以随后具名处置为准。
3. **处置记录（按日期）**：§12–§16，历轮审查的处置过程，按当时时点成立，不改写结论。

编号规则：`RR-Fxxx` 按登记时点递增，不因重组重排；部分章节号因此不连续。严重度与证据状态见 §0。

## 0. 口径与证据状态

严重度只表达"对已接受合同的破坏程度"，不表达修复成本：

| 级别 | 含义 |
| --- | --- |
| P0 | 现行权威文档陈述与仓库事实直接冲突，会误导接手者或消费者做出错误判断 |
| P1 | 合同承诺与实现不一致，或互操作/接受集缺陷：按文档构造的输入被拒、按文档实现的外部工具不兼容、同一失败得到不同稳定码 |
| P2 | 未文档化的收紧/放宽、未登记的受限行为、死字段或死码、可观测性缺失 |
| P3 | 冗余、风格不一致、门禁过宽或过窄，不改变行为 |

核验状态固定为 **未复核 / 已核实**；已核实只表示有具名复核者和证据，不代表关闭。处置状态固定为 **开放 / 处理中 / 已修 / 已处置 / 延后 / 撤回**，不把核验与关闭混用。

真正定义表以 `<!-- cuexis-findings: definitions -->` 标记，并使用七列。原始发现、原始依据和旧 ID 受保护；修复清单、承接表和历史处置表只引用定义。原严重度、判定与旧处置文字保存在原字段内，不因当前状态变化覆盖。事实纠正追加具名订正，保留旧断言及替代关系。

当前处置依据使用可检查的 `依据：` 字段；已核实另写 `复核者：`、`复核证据：`。已修另写 `改动修订：`、`实际验证：`、`理由：`、`决定依据：`；已处置或撤回写核验、理由与决定/反证；延后写 `责任阶段：`、`恢复条件：`、`决定依据：`。字段存在只证明记录完整，证据是否充分及接受是否有效仍须人工判断。

### G02 首次迁移核对（2026-11-23）

本轮仅转换真正定义表，原章节、发现、位置及旧结论保留。冻结输入见仓内[原件快照](../../../stage_reports/stages/stage-07-rr/evidence/documentation-governance/inputs.zip)、[输入清单](../../../stage_reports/stages/stage-07-rr/evidence/documentation-governance/manifest.json)及[原工作树补丁](../../../stage_reports/stages/stage-07-rr/evidence/documentation-governance/working-tree.patch)；适用 Git 输入为 `ca5cbb9121b015ae0b3b5d681610ca94dac78184`。逐行按旧 ID 对照原表，七列中的原始发现与原始依据共同保存旧行各信息列；§23 的旧处置保存在原始依据，F547 从 §24 原议题行提取，原表继续保留引用。不是按新摘要哈希自行批准转换。

本轮按旧 ID 对照 §22 与 §23–§26，当前责任列采用其中仍有效的具名任务；T-18 承接本轮文档门禁，无法确认者由 T-09 核证。对 30 条旧修复说法逐条区分文档、工具/构建及混合问题：15 条文档订正在当前正文和 ca5 已提交对应段核对后恢复已核实/已修，3 条按已接受的文档收窄恢复已核实/已处置；F121、F209 的文档切片已核实但因实现残余保持开放。其余旧工具、构建或运行声明没有本单元完整关闭证据，保留原说法及缺口，不一律伪造验证或重新裁定设计。

本轮具名复核者为 Codex-G02（2026-11-23）：直接读取当前文档，并独立读取 Git ca5 对应段作定向断言；执行 `check_docs_facts.scan` 的三篇版本文档检查及 `limits_is_current()`、`player_options_are_current()`、`frame_digest_is_current()`，均成立。ca5 只作为包含既有订正的已提交快照，不把本轮未提交的转换当修复提交。原核验、原处置和原证据留在受保护字段；当前已修只涵盖该行写明的文档问题，不能外推产品运行、旧消费者或正式发行通过。未闭合产品项保持原已接受设计与任务，后续按真实证据更新处置。

`tools/verification/check_findings.py` 比较可信 Git 基线的旧表或七列表，不接受当前旧结构、删标记或删定义。默认基线取 `CUEXIS_DOCS_BASE_REF` 或 HEAD；CI 基准由集成入口提供，无法取得 Git 输入时报未检查并失败。

## 第一部分 现行问题（已实施）

本部分登记已实施、已发布或已交付对象的缺陷：现行文档与仓库事实冲突、实现与合同不一致、工具链与证据问题。编号按登记时点排列。

### 1. P0（状态文档与仓库事实冲突）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F001 | 自称日期版本 `26.11.14-1`（历史记录），实际 `cmake/CuexisVersion.cmake:1-4` 与 `vcpkg.json:3` 均为 `26.11.16-1`（2026-11-16 提升后未回写） | `docs/CURRENT_STATUS.md:5`、`:80`<br>原证据状态：已修（2026-11-22 复核：CURRENT_STATUS 已写 26.11.18-1，与版本文件一致） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[当前状态](../../../CURRENT_STATUS.md)（当前正文与 ca5 已提交对应段）；理由：当前摘要保留版本权威引用，未继续使用过期构建身份；只恢复文档订正状态；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 状态字段与版本权威引用定向断言通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F002 | 自称"执行分支 `codex/r4-closeout`；唯一集成 PR 为 #44，Ready for review"；实际分支 `stage-7.5`，PR #44（`564e0d90`，2026-11-14）与 #45（`aac83e5e`，2026-11-16）均已合并 | `docs/CURRENT_STATUS.md:26`<br>原证据状态：已修（2026-11-22 复核：现写分支 stage-7-rr、#44/#45 已合并） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[当前状态](../../../CURRENT_STATUS.md)（当前正文与 ca5 已提交对应段）；理由：已删除旧执行分支及 PR 就绪的当前断言；ca5 已有后继分支及合并历史说明；未据此授权发布；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 状态正文定向读取与旧错误断言缺席检查通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |

两条都与同文件 `:22` 的"当前为 Stage 7.5"自相矛盾，属"唯一状态权威失效"，因此列 P0。

### 2. P1

#### 2.1 状态与文档漂移

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F101 | 已修：AGENTS 精简后原句与 `:261` 均不存在；`ROADMAP.md:48`、`GAMEPLAY_V2_SPEC.md:2595` 仍称“AGENTS 写 Stage 12”，本轮同日订正 | `AGENTS.md`（2026-11-17 前版本）<br>原证据状态：已核实（已修） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[路线图](../../../ROADMAP.md)、[V2 Spec](../../../formats/GAMEPLAY_V2_SPEC.md)（当前正文与 ca5 已提交对应段）；理由：原 AGENTS Stage 12 说法已改为带日期的删除历史，未再冒充现行指令；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 两处订正与 AGENTS 定向断言通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F102 | 已修：AGENTS 精简后“Stage 7A 是当前实施准备线”“Stage 4-12 都是 future/deferred”均已删除 | `AGENTS.md`（2026-11-17 前版本）<br>原证据状态：已核实（已修） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[AGENTS](../../../../AGENTS.md)（当前正文与 ca5 已提交对应段）；理由：原 Stage 7A 当前线和 Stage 4–12 全 future/deferred 的断言均已移除；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 AGENTS 原错误短句缺席检查通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F103 | 仍写"当前分支 SDK API 为 `0.8.0`"；实际 `cmake/CuexisVersion.cmake:8` 为 `0.9.1`，同目录其他页已写 0.9.1 | `docs/api/diagnostics-identity-and-compatibility.md:22`、`:64`；`docs/api/GAMEPLAY_V2_ABI.md:69`<br>原证据状态：已修（2026-11-22 复核：两页现均写 0.9.1，`check_docs_facts` 无版本漂移） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[诊断身份合同](../../../api/diagnostics-identity-and-compatibility.md)、[V2 ABI](../../../api/GAMEPLAY_V2_ABI.md)（当前正文与 ca5 已提交对应段）；理由：只恢复当前 SDK 版本文字订正，不外推 SDK 发布或运行通过；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 版本段核对与 check_docs_facts.scan 定向版本扫描通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F104 | 仍写“当前分支为 0.7.5”，实际 `CuexisVersion.cmake:8` 为 0.9.1（`CURRENT_STATUS.md:115` 同） | `docs/formats/MATERIAL_SHADER.md:632`<br>原证据状态：已修（文档：改为 0.9.1） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[Shader 合同](../../../formats/MATERIAL_SHADER.md)（当前正文与 ca5 已提交对应段）；理由：历史类型基线与当前 SDK 已分开描述；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 当前版本段核对与 check_docs_facts.scan 定向扫描通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F105 | 权威矩阵把 Packed Chart v1 标为"未实现"；实际 Header/目录、字典/身份、ARCH/ENT0、TRN0/REN0/CAM0、REQ0/CNS0、语义 hash、Reader/Writer 与 40k 测试均已实现并接入 CMake | `docs/formats/README.md:40`<br>原证据状态：已修（2026-11-22 复核：README 已改 candidate 并写明 Reader/Writer 已实现；同行误引 RR-F201 已改为 RR-F105） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[格式索引](../../../formats/README.md)（当前正文与 ca5 已提交对应段）；理由：索引已写 candidate、Reader/Writer 已实现并引用 F105；本轮仅核文档订正，不重验 Reader/Writer 或规模测试；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 Packed 行状态及 F105 回指断言通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |

#### 2.2 格式互操作与接受集

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F111 | 原文规定完整 Header 置零计算，与 Reader/Writer 的前 92 字节算法不一致。owner 已接受按现行实现更正合同，Header 总长仍为 96 字节；兼容后果见 [D-25](architecture-design.md#d-25-兼容入口与格式合同收敛)。 | [Packed §5.1](../../../formats/PACKED_CHART_FORMAT.md#51-fixed-header96-bytes)；`packed_chart_tables_writer.cpp` / `packed_chart_tables_inspect.cpp`<br>原证据状态：合同更正已完成；实现未变；真实外部消费者及互操作情况未核实 | 已核实 | 已处置 | T-03 | 依据：§24 与 T-03；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：Packed 头长 96 字节，CRC 取前 92 字节，旧零填充算法值被拒绝。；决定依据：[阶段验收](acceptance.md) A-02，限已核对范围；核验边界：保留现役 Reader 与 Writer。一致性证据限仓内样本。 |
| RR-F112 | Writer 硬写 descriptor 0；Reader 把 TIME mode 1 判 `packed.time.invalid`、REQ0 判 `packed.requirements.codec`。`writeBeatDescriptor/readBeatDescriptor` 全仓 0 调用者；GridDelta codec 仅测试调用 | `packed_chart_tables_sections.cpp:55-57,489-490`；`decoder_tables.cpp:195-197`；`decoder_model.cpp:340-344`<br>原证据状态：已修（文档：删除 mode 1 与 Writer 选择段） | 已核实 | 已处置 | T-03 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[Packed 合同](../../../formats/PACKED_CHART_FORMAT.md)（当前正文与 ca5 已提交对应段）；理由：已按仅 mode 0 的已实现接受集收敛文档；不承诺实现 GridDelta 或 mode 1；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 mode 0 表与非 0 拒绝段核对通过 |
| RR-F113 | v1/v2/v3 生产 Reader 额外拒绝 `|分子| > 1e12`、`分母 > 1e9`（`chart.beat.limit_exceeded`）；`chart.beat.out_of_range` 来自 v4 reader 与 `rational_beat.cpp` 算术，不是这两个上限。两个上限已由 `guides/LIMITS.md:62-63` 生成登记，但未进格式合同 | `limits.hpp:58-59`；`canonical_chart_loader_primitives.cpp:325-330`；`CHART_FORMAT.md:159-167`<br>原证据状态：已修（2026-11-22 复核：已写入 CHART_FORMAT 的 Beat 上限段；改引具名常量归 T-03） | 已核实 | 已修 | T-03 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[Chart 格式](../../../formats/CHART_FORMAT.md)、[生成限额](../../../guides/LIMITS.md)（当前正文与 ca5 已提交对应段）；理由：原 Beat 上限及稳定码已进格式合同；T-03 的具名常量回指仍按任务执行；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 Beat 上限段断言和 check_docs_facts.limits_is_current() 通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F114 | 原合同对 candidate playback encoding 的范围不一致。owner 已接受按具名 profile 对齐：静态 profile 必须为 `packed-chart`，Behavior profile 必须为 `source-json`；普通 CXC v1 默认入口继续沿用原路径。 | [CXC](../../../formats/CXC_FORMAT.md)；[Chart Entry §7](../../../formats/CHART_ENTRY_V1_FORMAT.md#7-behavior-source-candidate-profile)；`cxc_candidate.cpp`<br>原证据状态：两份合同已对齐并移除冲突提示；实现未变；本轮未重跑候选播放验收 | 已核实 | 已处置 | T-03 | 依据：§24 与 T-03；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：静态条目用 packed-chart，Behavior 用 source-json。交换编码的拒绝与当前成品准入分开验证。；决定依据：[阶段验收](acceptance.md) A-02，限已核对范围；核验边界：不推断第三方旧包互操作。 |
| RR-F115 | `cxtImports`/`cxtInstances` 全仓 0 命中；§6 写成合同未标未实现；§12:690 的“Chart invocation”同样过度声明。展开只由工具显式传参触发 | `CXT_V2_FORMAT.md:317,323,326,690`<br>原证据状态：已修（文档：§6 移入 proposals，§12 收窄） | 已核实 | 已处置 | T-07（文档状态）；T-11/T-13（后继能力按原卡另验） | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[CXT v2](../../../formats/CXT_V2_FORMAT.md)（当前正文与 ca5 已提交对应段）；理由：当前 §6 及 Chart invocation 明确标为候选设计、未实现；原“移入 proposals”说法保留但不作为本次动作描述；后继能力按 T-11/T-13 验收；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 两处未实现状态断言通过 |
| RR-F116 | 文档声明 16 码中 2 个零产出（`resource_closure_invalid` 只有异命名空间的 `playback.candidate.*`）；实现另发 **12 个**未登记码（原文写 5 个，计数订正）。文档写“minimum stable set”，额外码本身不违约 | `CHART_ENTRY_V1_FORMAT.md:126-145`；`cxc_candidate.cpp`<br>原证据状态：已修（文档：删除 2 个零产出码） | 已核实 | 已修 | T-03（诊断合同）；T-09（核旧处置） | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[Chart Entry](../../../formats/CHART_ENTRY_V1_FORMAT.md)（当前正文与 ca5 已提交对应段）；理由：minimum stable set 已删无产出条目；本轮只恢复诊断表订正，不声称新互操作测试通过；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 表核对及当前 14 条最低诊断行计数通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |

#### 2.3 SDK 与表现合同

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F121 | 文档主句已改为“公开 API 不接受版本入参”；残留：同文件 `:67` 仍要求“指定版本 digest”的 parity，安装 API 不可达；测试把 `src/frame_digest_version.cpp` 编进测试目标 | `frames-digests-and-timelines.md:56,67`；`frame_digest.hpp:18-20`；`frame_digest_internal.hpp:9-12`<br>原证据状态：已修（2026-11-22 复核：文档主句已改，测试重复编译归 RR-F214/T-04） | 已核实 | 已修 | T-04/T-07 | 依据：§24 与 T-04/T-07；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：公开摘要由算法版本标识结果，定版本入口限非安装头。两个辅助源各编译一次，见构建回执。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：a5ddbe63；实际验证：FrameDigest fixed-version entry、FrameDigest preserves v1 |
| RR-F122 | `materializePresentation` 无 `#if CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` 门；production 构建的安装头暴露 RPA candidate 入口，错误码命名空间 `host.rpa.*` 也随之出现在 OFF 构建 | `include/cuexis/playback/playback_session.hpp:250-254`<br>原证据状态：已核实 | 已核实 | 已修 | T-08 | 依据：§24 与 T-08；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：默认安装面保留 materializePresentation 和既有 host.rpa 诊断。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；核验边界：由 T-08 所属接口维护者按 D-19 取得过渡发布、稳定替代、消费者和布局证据及批准后申请退役。；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-04），T-08 接口维护者保留默认安装头的 materializePresentation 和 host.rpa 诊断。P1 限制继续生效。稳定替代、过渡发布、独立采用、布局/符号验证和 owner 批准缺一不可。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：PreparedPlayback 已无对外构造表现入口。内部桥不安装，默认版无效上下文使用 playback.presentation.invalid_context。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |
| RR-F123 | `builtInRendererProfileVersion` 只有写入点与测试读取，无任何生产读取点；`requiredRendererProfile` 与 adapter profile 不匹配时不构成失败，合同项静默通过 | `docs/formats/MATERIAL_SHADER.md` §9；`engine/render_opengl/src/open_gl_presentation.cpp:105`<br>原证据状态：已核实 | 已核实 | 已处置 | T-09（核 profile 合同与实际读取，再确定实现责任） | 依据：§24 与 T-09（核 profile 合同与实际读取，再确定实现责任）；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：内置 ID 由解析器识别。F408 的版本字段仍受保护，headless 值 0 不拒绝，host 扩展缺失会拒绝。；决定依据：[阶段验收](acceptance.md) A-02，限已核对范围；核验边界：以运行合同 F310 与 MATERIAL_SHADER §9 为准。今后激活或移除需单独裁定。；本轮直接迁移复核：2026-12-16，内置标识识别保留；无生产读取的版本字段随 F408 删除。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F124 | 实现额外要求 host-extension profile 必须出现在 `requiredHostExtensions` 中（文档无此规则）；同时 profile ID 走 `isUserIdentifier`，禁止 `.` 与 `cuexis` 前缀，与 §9 带点 ID 风格、`profileByteCount [1,64]` 三处互相矛盾 | `docs/formats/MATERIAL_SHADER.md` §5；`engine/playback/src/presentation_parse.cpp:404-414`<br>原证据状态：已核实 | 已核实 | 已修 | T-09（核 shader profile 接受集与既有裁定） | 依据：§24 与 T-09（核 shader profile 接受集与既有裁定）；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：MATERIAL_SHADER §5 区分编码上限、内置字面量和用户 ID，非内置 ID 必须同时声明为 host extension。；决定依据：[阶段验收](acceptance.md) A-02，限已核对范围；改动修订：6ccb5d51；实际验证：Shader profiles require declared、Host extension IDs must be advertised |
| RR-F125 | 子集预检只覆盖大小/BOM-CR/`#version 450`/`#include`；geometry/tess/compute 等子集项落到 shaderc → `shader.compile.failed`。但 `playback.presentation.shader.subset_invalid` **并非零产出**：`shader_compiler_sources.cpp:128,133`、`presentation_reader.cpp:549,563`、`presentation_parse.cpp:198,204` | `MATERIAL_SHADER.md` §5、§12；`shader_compiler_sources.cpp:113-138`<br>原证据状态：部分修（文档不再承诺“完整预检”；实现仍只做部分预检） | 已核实 | 已处置 | T-09（核文档订正后的实现残余及具名处置） | 依据：§24 与 T-09（核文档订正后的实现残余及具名处置）；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：版本首行和 include 直接返回 subset_invalid。后端工具链检出的语法错误仍保留编译诊断。；决定依据：[阶段验收](acceptance.md) A-02，限已核对范围；核验边界：不宣称穷举 GLSL 语法或可选工具链实测。 |
| RR-F126 | `shaderHotReloadEnabled` 由四个 capability 标志（version==2 且三份源码）推导；`render_opengl` 只调 `prepareCandidate()`/`candidate()`，全目录 0 处 `activate()`/`active()`，candidate 永不换入 active | `MATERIAL_SHADER.md` §9；`playback_session_prepared.cpp:322-347`；`shader_pipeline_cache.cpp:148-153`<br>原证据状态：已修（文档：删除 warning/effective false 承诺） | 已核实 | 已处置 | T-07（文档边界）；T-09（确认未承诺热重载实现） | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[Shader 合同](../../../formats/MATERIAL_SHADER.md)（当前正文与 ca5 已提交对应段）；理由：合同已明确 capability 推导且没有 warning/生效保证；本项按文档收窄处置，热重载实现未被宣称完成；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 热重载边界说明断言通过 |

#### 2.4 运行时、判定与失败语义

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F131 | 同一 canonical 身份在同一 Tick 再次入场，Spec 要求 `judgement.input.same_tick_collision` / `invalid_relation`，实现返回 `late.duplicate_queue_entry` / `late_policy_incomplete`；同 Tick 不同身份又被报成 `same_tick_collision`。两个稳定码被互换，且被 `tests/judgement/execution_profile_tests.cpp:276-285` 固化 | `docs/formats/GAMEPLAY_V2_SPEC.md:467-473`；`engine/judgement/src/input.cpp:182-184,191-205`<br>原证据状态：首次登记；入口与首错判断已在 [§15](#astra-九项设计修订) 纠正 | 已核实 | 已处置 | T-03 | 依据：§24 与 T-03；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：普通规范化与旧执行 profile 分别按顺序、同 Tick 冲突与整批原子性对照。RPA 检查 occurrence 冲突及转发顺序。；决定依据：[阶段验收](acceptance.md) A-02，限已核对范围 |
| RR-F132 | 实现把 `;gameplay.fold.finite.v1` 追加到 `judgementSemanticRevision`、`;grade.signed-interval.v1` 追加到 `factSemanticRevision`；Spec 规定前者应进 ruleset/session identity，后者写作 `signed-interval/1`（拼写不同） | `gameplay-v2-execution-types.md:77-85`；`execution_kernel_prepare.cpp:61,77,92-93`<br>原证据状态：已核实（补充第一条位置偏差） | 已核实 | 已处置 | T-03 | 依据：§24 与 T-03；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[supplement](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/supplement.json)；理由：按 T-03 的 5dc55387 基线逐字节复算 graded 两种输入，见 supplement.json。；决定依据：[阶段验收](acceptance.md) A-02，限已核对范围；核验边界：不推断历史发行身份。ADR 0048 保留现役回归，不新增旧 Replay 跨代等价承诺。 |
| RR-F133 | 旧 `chartTimeMs` 重载 `beat` 保持 0，含 v3 event/step track 的程序经该重载求值会按 Beat 0 采样。仅当全部事件 `startBeat>0` 时才是“基准值”；`startBeat≤0` 的事件会在 Beat 0 返回其值。头文件无限制声明、测试不覆盖 track | `CHART_FORMAT.md:483,496-497`；`behavior_system.cpp:174-177,210-238`<br>原证据状态：已核实（“一律基准值”收窄） | 已核实 | 已处置 | T-07/T-12（旧采样限制说明与完整 sample 仓内迁移） | 依据：§24、T-07 卡与 T-12 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`docs/formats/CHART_FORMAT.md:525` 已补旧毫秒重载限制，`behavior_system.hpp:10-26`、`behavior_system.cpp:185-238`，`tests/behavior/behavior_system_tests.cpp:118-192`、`tests/runtime/behavior_runtime_tests.cpp:323-338`、`tests/chart/rr_timing_step_tests.cpp:31-44`，[T-12 覆盖记录](../../../stage_reports/stages/stage-07-rr/evidence/t-12/2026-12-03/card-coverage.txt) 记录旧重载与完整 sample 行为切片先前通过，生产调用检索只有 `engine/runtime/src/runtime_session.cpp:396` 且传完整 `BehaviorSample`；理由：限制已入格式合同，既有 T-12 sample/回归源码与仓内调用审计一致，未发现其他生产旧重载调用；决定依据：§24 F133 与 T-07/T-12 分工，保留旧重载行为且不把先前运行记录冒充本轮复跑；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F134 | `activateReplacement()` 只 close/open，不重置 `clockAnchorUs/presentedSampleUs/clockErrorUs`，也不推进 discontinuity；`presentedClockObservation()` 在 Playing 下直接返回旧样本，`min(*clockAnchorUs, observedAnchor)` 让旧锚持续胜出 | `execution-coordination.md:39-44`；`sdl_audio_transport.cpp:490-518`<br>原证据状态：已核实（补充未推进 discontinuity） | 已核实 | 已修 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[supplement](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/supplement.json)；理由：openLease 已推进 discontinuity。激活替换时清空前一段的锚点、已呈现样本和误差，等新回调后再发布。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：4f82cd23；实际验证：SDL playing replacement waits、SDL replacement activation；核验边界：见 supplement.json 旧段样本反例。 |
| RR-F135 | 三种互斥处置并存；`bad_alloc` 被冒充为 `host.rpa.capacity_exceeded`（与预留故障槽同码，仅 message 不同），或被吞成成功 | `frame_observation.cpp:72,96,124,288,420,524` 对比 `:335,426,447` 对比 `:550,598,613`<br>原证据状态：已核实（补 420/524；同码问题更严重） | 已核实 | 已修 | T-06 | 依据：§24 与 T-06；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：区分容量、分配失败与观测故障。核对持续 OOM、值复制、通道 poll 及 T-06 的注入路径。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：F135 interned Error move、F135 OwnerChannel poll；核验边界：跨 DLL 注入范围按 Static 实测。 |
| RR-F136 | candidate 执行路径在 `PlayerController` 之前分流，完全绕过 `PlayerCommand` 命令表与固定事务顺序；`PLAYER_APPLICATION.md:30,213` 的"所有控制面产生同一个 PlayerCommand"只对中立路径成立 | `app/player/src/player_app.cpp:177-179`<br>原证据状态：已核实 | 已核实 | 已处置 | T-15 | 依据：§24 与 T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[supplement](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/supplement.json)；理由：移除普通窗口方向键直调 gameplay seek。动作经 PlayerCommand 和 controller.apply，由实时游玩准入拒绝，五帧保持 H=25。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：显式 --execution-test-only 的回放与控制由候选 owner 承接，仍与普通入口分流。未批准为正式入口或永久例外。 |

#### 2.5 主机构建面与文档覆盖

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F141 | 源文件清单只列 3 个；实际另有 4 个基础 .cpp + 条件编译的 `player_execution.cpp` + 5 个 `execution_host*.cpp`。选项表 6 项 vs 19 个 flag。`:124` 的“重复都返回 `player.arguments.*`”不成立：4 个布尔选项无重复检查，`:53/:93/:125` 返回 `player.candidate.disabled` | `PLAYER_APPLICATION.md:83-89,115-122,124`<br>原证据状态：已修（文档：选项表 19 项、源文件 13 个） | 已核实 | 已修 | T-07 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[Player 应用](../../../architecture/PLAYER_APPLICATION.md)、[选项生成页](../../../guides/PLAYER_OPTIONS.md)（当前正文与 ca5 已提交对应段）；理由：基础与候选源文件分列，选项回链生成页；只恢复说明订正；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 文件与选项段断言及 check_docs_facts.player_options_are_current() 通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F142 | 该 `error()` 辅助的 9 类失败统一为 `player.execution.test_only`；文件另有 7 个 `player.execution.*` 码，`:632` 在 fault 自带码时透传 | `player_execution.cpp:36-38` 及 `:110,115,120,139,608,630,632,642`<br>原证据状态：已核实（“统一”限定为这 9 类） | 已核实 | 已处置 | T-15 | 依据：§24 与 T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：player_app 仅在 executionTestOnly 分支调用 runRealtimePlayer，后者再次核验。普通启动与正式拒绝有独立诊断。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：player.execution.test_only 仍限显式实验线。若晋升生产，按 D-04 重新核验逐类错误。 |
| RR-F143 | `check_docs.py` 在 docs 有 251 处引用，“零引用”不成立；真正零/极少引用的是 `check_pe_export_gate.py`（仅 findings）与 `gnu_asset_mirror.py`。worker 逐字节 `static_cast<wchar_t>`，任何非 ASCII narrow 路径都会 mojibake | `check_docs.py`、`check_pe_export_gate.py`、`gnu_asset_mirror.py`；`worker_process.cpp:22-31,49,76,83`<br>原证据状态：已核实（“零引用”收窄） | 已核实 | 已修 | T-16 | 依据：§24 与 T-16；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[supplement](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/supplement.json)；理由：Windows worker 真实子进程覆盖中文、空格、引号、尾反斜线和无效 UTF-8，见 supplement.json。；决定依据：[阶段验收](acceptance.md) A-09，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：Windows 中文空格路径 worker 进程和参数往返；核验边界：c35fe336 到受验提交的 worker 与原始测试无差异。未跑整套可选媒体工具。 |

### 3. P2（登记但不阻塞本阶段退出）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F201 | 属性求值顺序漏掉 `GameplayOverride`（代码在 Animation 与 HostOverride 之间插入该层；`ANIMATION_MIXING.md` 正确） | `docs/architecture/OVERVIEW.md:97-106`<br>原证据状态：已核实 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`docs/architecture/OVERVIEW.md:103-117`、`ANIMATION_MIXING.md:25-39`、`engine/runtime/src/runtime_session.cpp:413-472` 与提交 `c2511c30`；理由：OVERVIEW 已补 GameplayOverride 并链接权威合同，显式调用顺序一致；决定依据：§24 F201 归口与 T-07 只订正文档、不改枚举或行为的写域；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F202 | 文档 7 态机在代码中不存在；`RuntimeSession` 无 state 枚举，`onTimeDiscontinuity` 全仓 0 命中，`ResourceState::Reloading` 从未赋值。但 `timeDiscontinuityId` 存在并在 evaluation 比较；`PlaybackSession::SessionState` 只有 4 态且无 Preparing/Reloading/Closing 迁移 | `RUNTIME_SESSION.md:89-94`；`runtime_frame.hpp:10`；`runtime_session_evaluation.cpp:666`<br>原证据状态：已修（文档：删除 7 态机与回调描述） | 已核实 | 已修 | T-07 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[Runtime 会话](../../../architecture/RUNTIME_SESSION.md)（当前正文与 ca5 已提交对应段）；理由：状态段已明确无持久枚举，旧回调不存在；F203 后续已接受修订仍独立待实现；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 状态与 discontinuity 段断言通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F203 | `acquireOverride` 只校验线程/reentry/world/kind/空 writes/对象/mask，不校验 `PropertyValue` 值域；应用点在 `runtime_session.cpp:404-431`，失败即返回且 token 仍在 `evaluation_->hostOverrides`；只能靠 `releaseOverride` 恢复，错误不指出 token | `runtime_session_overrides.cpp:41-102`；`runtime_session.cpp:404-431`<br>原证据状态：已核实（改为“无自动回滚、错误不定位 token”） | 已核实 | 已修 | T-17 | 依据：§24 与 T-17；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：登记覆盖前验证整批值域，非法混合输入不能生成 token 或污染原覆盖。；决定依据：[阶段验收](acceptance.md) A-06，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_override_registration_validation |
| RR-F204 | 层域优先级是 Initial<Behavior<Animation<Gameplay<Host<Preview，枚举值只有 Gameplay 错位，不是“相反”；`seenLayers` 仅作同层重复写检测与 layerValue，不参与排序；实际顺序靠 `runtime_session.cpp:372-431` 显式调用序 | `property.hpp:63-70`；`GAMEPLAY_V2_SPEC.md:31`；`property_helpers.hpp:31-33`<br>原证据状态：已核实（“相反”改为“Gameplay 枚举值与优先级位置不符”） | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`property.hpp:63-74`、`property_helpers.hpp:29-37`、`property_resolver.cpp:289-330,638-671`、`runtime_session.cpp:413-472`、`GAMEPLAY_V2_SPEC.md:33-37` 与提交 `c2511c30`；理由：枚举值仍为位索引且不表示求值顺序，seenLayers 仅做同层重复检测，文档注释已明示显式调用序；决定依据：§24 F204 与 T-07 文档注释订正范围，枚举值和运行顺序不变；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F205 | `add/append` 返回 bool 但未标 `[[nodiscard]]`；engine+app 135 处调用中 88 处裸丢弃。但截断有兜底：达上限插入 limit diagnostic 且 `limitReached()` 公开（20 处调用）。CODE_POLICY 引用有误 | `diagnostic.hpp:63,66`；`diagnostic.cpp:56-60,104-106`<br>原证据状态：已核实（删“无从得知”；修正引用） | 已核实 | 已处置 | T-07 | 依据：§24、T-07 卡与按需调用审计（2026-12-14）；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`diagnostic.hpp:56-75`、`diagnostic.cpp:48-78,104-106`，有界封装使用 Error 级 limit diagnostic，`runtime_session.cpp:218,224,259,263`、`cxc_writer.cpp:174-212`、`playback_session_prepared.cpp:429-454`、`schema.cpp:50` 与 `CODE_POLICY.md:32-49`；理由：engine/app 静态扫描命中 157 行 Diagnostics add/append 调用、156 行未消费返回 bool，但有界对象均保留 limit diagnostic 与 limitReached，未发现需要完整 diagnostics 却丢失截断标记的调用，原“无兜底”不成立，bool 仍无 nodiscard 属接口易用性残余；决定依据：批量校验归 Diagnostics、Result 不得忽略的现有政策，未发现需补检查的按需调用，本轮不改 API；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F206 | 三处 `shared_ptr<X>{new X{...}}`，同文件已有 `make_shared<Data>`；但标准保证控制块分配失败会 delete 指针，不是“非异常安全”；真实问题是多一次控制块分配，且构造函数私有使 make_shared 不能直接替换 | `content_provider.cpp:144-145,213,241`、`:197`<br>原证据状态：已核实（改为“多一次分配”，删除异常安全断言） | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/content/src/content_provider.cpp:144-145,213,241` 及同文件 `:197`；理由：原异常安全缺陷不成立，三处确有多一次控制块分配，私有构造函数使 make_shared 不能直接替换；决定依据：§24 F206 分类与 T-07 合并核对保留现状，不把可选分配优化登记为修复；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F207 | `request()` 394 行；五类 acquire 分支 `:218-307` 与五段 fallback `:332-465` 除 handle 类型外近乎逐字重复；小组件 `requestMesh` 等只是薄包装 | `resource_scope.cpp:79-472`<br>原证据状态：已核实（补重复行数） | 已核实 | 已修 | T-06 | 依据：§50、ResourceScope 合同与 T-06 测试域补充；复核者：Kuhn（2026-12-02 独立验证，owner 回传）；复核证据：[受控动态复核](../../../stage_reports/stages/stage-07-rr/verification/2026-12-03-t-06-f207-controlled-dynamic.md)及[F207 controlled results](../../../stage_reports/stages/stage-07-rr/evidence/t-06/2026-12-02/f207-controlled-results.txt)；理由：五类共用实现与合同全路径已由普通、注入、Runtime/Portable 和局部守卫证据覆盖；决定依据：合同 §ResourceScope 实现去重、T-06 卡及 owner 委托的测试域裁定；改动修订：生产去重 fd48ab09981627dd9ca23e2a5616305c433a174c，测试域快照 HEAD ef9793d78f293b95f7ee0a681e3adcce898d5f22，代码集 SHA-256 673B9CC2C95DD77FB5408A29BC02D7E890ACD20462705AA776DDA6D14AE7D44F；实际验证：普通 28/357、注入 2/110、CTest 21/21、Runtime/Portable 4/4；五类 fallback 均走公开请求，三层 dependency_failed 到 dependency_cycle，状态回滚与恢复成立；限制：本地 Windows MSVC debug 与指定 Runtime/Portable 切片，不提升为阶段接受；先前状态：未复核 / 开放，历史见 §40、§49 |
| RR-F208 | capability 预检先于 chart 预算（compile 内 `chart_runtime.cpp:546-552`）与 presentation 预算；presentation 解析后还有第二次 capability 检查，文档阶段顺序未分列 | `playback_session_prepare.cpp:270-279,292-297,352-358`；`playback_session_prepare_stages.cpp:443-467`<br>原证据状态：已核实（位置与分列说明） | 已核实 | 已修 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：将解析、能力、预算和表现二次检查分列，固定源表与行为顺序。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：a5ddbe63；实际验证：rr_r1_playback_sources、PB-03 capability |
| RR-F209 | `sessionState` 只有 Running/Empty/Ready 写入点，无 Failed 赋值；文档赋予“不可继续”语义；参考宿主存在等待 Failed 的死分支 | `playback_session.hpp:170-175`；`playback_session.cpp:165,347`；`docs/api/playback-session.md:55-62`<br>原证据状态：已修（文档：Failed 标为从不进入；宿主死分支待代码修） | 已核实 | 已修 | T-07/T-08 | 依据：§24 与 T-07/T-08；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：参考宿主已移除等待 Failed 的死分支，Playback 会话仍不会写入该枚举。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；核验边界：T-07/T-08 保留已安装枚举。激活或退役时依 D-19 重验消费者及兼容性。；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-04），T-07/T-08 保留 SessionState::Failed。参考宿主已不依赖该状态。激活或退役前须重验旧消费者、错误语义与 D-19。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：移除无写入的 SessionState::Failed；宿主依操作结果处理失败。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |
| RR-F210 | `ShaderStage`、`shaderGlslEs300` 全仓仅声明处命中；`playback.presentation.shader.stage_unsupported` 在 C++ 0 命中，仅 `MATERIAL_SHADER.md:606` 说明未产出 | `presentation.hpp:41-44,208`<br>原证据状态：已核实 | 已核实 | 已修 | T-07/T-08 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`presentation.hpp:41-44,208`、`MATERIAL_SHADER.md:607`，C++ 检索无 `stage_unsupported` 生产点，T-08 final-matrix 摘要列为 G08 dormant-public-retention；理由：休眠公共类型与字段按保护保留，不能据零消费删除或启用；恢复条件：保持已装枚举与字段保护，待实际过渡发布、替代入口稳定、宿主与独立安装消费者正反例、受影响 ABI/布局门禁及 owner 批准后再按 D-19 申请退出，本轮不删不启用；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-04），T-07/T-08 保留 ShaderStage 和已有能力字段。预检的拒绝用例不授予启用或删除休眠值的权限。变更须经独立消费者与 ABI 复核和批准。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：移除 ShaderStage 与 shaderGlslEs300；保留实际 shader 构建及能力验证。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |
| RR-F211 | `snapshot()` 的 `for(;;)` 无尝试上限，同类实现用 8 次；但 `publish()` 为 noexcept 且奇偶 sequence 间无可抛调用，正常路径不会永久停在奇序号，风险限于发布线程被永久挂起 | `sdl_audio_transport.cpp:371-399`、`:425-426`；`audio_transport.cpp:70-71`<br>原证据状态：已核实（收窄自旋条件） | 已核实 | 已修 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：SDL 使用两个原子槽并在读取前后检查版本。写方停在备用槽时仍可读到上一次完整发布，竞争下读取至多八次。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：69d52b3f；实际验证：SDL published state remains complete、SDL effective settings remain a coherent |
| RR-F212 | validator 拒绝 Empty，但 transport unload 会发布 Empty 且 snapshot 原样返回；公共头未写清二者关系。`HostClock::snapshot` 的 thread_local 缓存以 `this` 为键，地址复用且 8 次全失败时返回旧对象 | `audio_transport.cpp:29-31,59-89`；`sdl_audio_transport.cpp:291,297,392-393`<br>原证据状态：已核实（收窄“接口声明不得 Empty”） | 已核实 | 已修 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：明确卸载后 Empty 快照与有效播放校验的边界。HostClock 的回退按同一发布校验，地址复用不继承旧样本。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：d41699d8、69d52b3f；实际验证：SDL empty-state errors、HostClock snapshot fallback |
| RR-F213 | 两者非 owner 线程析构都 `std::terminate()`；但窗口公共头 `sdl_window.hpp:66-75,100-105` 已明确记录该约束，audio 子系统头没有 | `sdl_window.cpp:281-287`；`sdl_audio.cpp:78-82`<br>原证据状态：已核实（按类型拆分：platform 已记录、audio 缺说明） | 已核实 | 已处置 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：安装头已写明音频子系统和 transport 的移动、释放与 owner 线程约束。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：非 owner 析构仍终止进程。核对合同和正常路径，没有执行异常析构。 |
| RR-F214 | 测试把 `frame_digest_version.cpp`、`presentation_extraction.cpp` 编进测试目标又链 playback；两文件本就在库源中，当前无宏差异故行为未分叉，属测试卫生问题 | `tests/playback/CMakeLists.txt:25-26,57,117`<br>原证据状态：已核实（补“当前无宏差异”） | 已核实 | 已修 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：frame_digest_version 与 presentation_extraction 共用一个 OBJECT 目标。逐配置检查编译命令和实际链接后的测试。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：a5ddbe63；实际验证：FrameDigest fixed-version entry、PD3a extraction |
| RR-F215 | 测试建窗并请求全屏，仅靠 `SDL_VIDEODRIVER=dummy` 缓解，无 CTest LABELS；规则出处是 `BUILDING.md:444`“算法单元测试不得依赖窗口”，平台适配器测试是否适用存疑 | `tests/platform/sdl_window_tests.cpp:39-167`；`tests/platform/CMakeLists.txt:12-14`；`BUILDING.md:444`<br>原证据状态：已核实（修正引用） | 已核实 | 已处置 | T-15 | 依据：§24 与 T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：建窗及全屏是 SDL 适配器直接受验行为，算法单测限制不适用于此项。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：T-15 在接入无显示环境时区分平台用例并验证驱动，当前不声称具备独立显示标签。 |
| RR-F216 | observer 门禁在 `CUEXIS_LIBRARY_TYPE` 定义前执行，全新 configure 未显式传参时必然 FATAL；已有 build dir 因 CMakeCache 有值可通过；官方 profile 脚本显式传参规避 | `CMakeLists.txt:92-97,155`；`CuexisLibraryType.cmake:1`<br>原证据状态：已核实（补“仅全新 configure 必败”） | 已核实 | 已处置 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)、§34 的新缓存记录；理由：库类型先于 observer 条件初始化。Windows 新缓存的默认与显式库型结果见登记册 §34。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：T-04 在非 Windows 适用主机补验对应分支。当前 Debug 运行未启用 observer。 |
| RR-F217 | 默认构建下 `cuexis_shader_cache` 无条件存在，而 shader 测试只在 `if(TARGET cuexis_shader)` 且 SHADER_TOOLS 时编入 → 默认构建遗留零测试 target | `engine/CMakeLists.txt:18-20`；`engine/shader/CMakeLists.txt:31-34`；`tests/CMakeLists.txt:30-31`<br>原证据状态：已核实 | 已核实 | 已处置 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：测试按 cache 目标存在性独立编译。§34 的六例与此次工具关闭配置相互印证。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：T-04 在启用 shader 工具时补 compiler 对照。 |
| RR-F218 | 只有 custom target / INTERFACE，均未 `add_subdirectory`，也不在 active 清单；一旦接入会触发 target allowlist FATAL | `app/studio/CMakeLists.txt:1-2`；`engine/particles/CMakeLists.txt:1-3`；`VerifyArchitecture.cmake:579-606`<br>原证据状态：已核实 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`app/studio/CMakeLists.txt:1-2`、`app/CMakeLists.txt:1-2`、`CMakeLists.txt:183`，且 `engine/particles` 不存在；理由：原 particles CMake 已不存在，Studio stub 仅有 custom target 且未接入，不启用新能力；决定依据：§24 F218 分类与 T-07 保留现状核对；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F219 | core 规则只匹配 `SDL|glad|GL/`，不覆盖 `<windows.h>/<intrin.h>/<cpuid.h>`；引用出处是 `MODULE_BOUNDARIES.md:19`（不是 AGENTS）；core 已有 intrin/cpuid 先例，当前无 windows.h | `VerifyArchitecture.cmake:117`；`MODULE_BOUNDARIES.md:19`；`sha256.cpp:11,13`<br>原证据状态：已核实（修正引用与“可漏入”） | 已核实 | 已处置 | T-10/T-12 | 依据：§24 与 T-10/T-12；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：现行 core 没有直接引入 windows.h。SHA 的 intrin 与 cpuid 是现有特定架构实现。通用 include 规则不区分这三类头。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：T-10/T-12 修改平台头白名单时补 Windows 头拒绝及 CPU intrinsic 正例。当前通用门禁不覆盖该阴性。 |
| RR-F220 | 两处 allowlist 条目宽于直接 LINK_LIBRARIES（shader→core、playback_tests→assets），但都在传递闭包内；门禁仍拒绝任何未预置的新依赖，属许可超集而非漏洞 | `CMakeLists.txt:1035-1044,1486-1497`<br>原证据状态：已核实（改“冗余但非漏洞”） | 已核实 | 已处置 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：按 §24 保留传递闭包许可。两条规则范围宽于直接链接，未预置的新增边仍会被拒绝。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：T-04 变更 shader 或 playback_tests 依赖时收窄对应许可，补目标单项阴性。 |

### 4. 源码拆分预算与超长文件
#### 4.1 预算事实

> **2026-11-17 owner 决定：取消文件拆分工作。** 本阶段转为架构减重重构（见
> [plan.md](plan.md)）；本节只作为事实记录保留，不再安排拆分批次。`.cpp ≤ 800`、`.hpp ≤ 500`
> 也不再作为门禁目标。

- 预算数值来自上一轮拆分（2026-11-03）的状态记录：`.cpp ≤ 800` 行、`.hpp ≤ 500` 行，当时"终检 0 个"。
  该表述现已不在任何现行文档中，只留在历史证据
  （`stage_reports/stages/stage-07/05-rpa-new/r4/2026-11-05-pre-o1-evidence/raw/baseline/tracked.patch`
  与 `source-split-audit/index.md` 的引用里）。
- **没有任何自动门禁**检查该预算（`cmake/**`、`.github/workflows/**` 均无），也从未写进
  `docs/guides/CODE_POLICY.md`。规则实际只存在于提交说明。
- 现状终检（2026-11-17，`engine/`、`app/`、`tools/`、`tests/`）：
  `.hpp` 全部合规（最大 `engine/playback/include/cuexis/playback/playback_session.hpp`，488 行）；
  `.cpp` 唯一越限 `tests/pd/execution_memory_observer.cpp` = **917 行**。

#### 4.2 唯一越限文件

| 文件 | 行数 | 现状 | 拆分方向 |
| --- | --- | --- | --- |
| `tests/pd/execution_memory_observer.cpp` | 917 | 单一 TU 同时承担：分配账本（`Header`/`Structure`/`Snapshot` 计数）、语义根与 census（`recordSemanticPhase`/`recordSemanticCensus`/`release`）、checkpoint 连接、以及全局 `operator new/delete` 替换。经根 `CMakeLists.txt:214` 同时链入 `cuexis_pd_host_probe` 与 `cuexis_execution_device_probe` | 抽内部头承载共享状态（`inline` 变量保持单一实例），拆为"分配账本 + 全局 operator 替换"与"语义根/ census"两个 TU；全局 `new/delete` 必须仍只定义一处 |

注意：这是测试专用 interposition 单元，拆分风险高于普通源文件（ODR、单一 `operator new` 定义、
匿名 namespace 状态）。RR-4 必须先给出等价性说明再动。

#### 4.3 700+ 行与 600+ 行的候选深拆清单（非本阶段强制）

若 owner 决定把阈值下调到 600/700，以下为各模块报告给出的可分离单元（行数为当次统计）：

- `judgement`：`timebase.cpp` 799（有理/积分内核 vs 公共契约 API）、`execution_kernel_restore.cpp` 635（快照生成 vs 恢复校验）。
- `chart`：`chart_writer.cpp` 779、`chart_runtime.cpp` 717、`packed_semantic_identity.cpp` 685、
  `packed_chart_tables_sections.cpp` 657、`chart_migrator.cpp` 614、`cxt_v2_loader_parse_nodes.cpp` 677。
- `playback`：`playback_session_execution.cpp` 719、`playback_session.cpp` 630、`playback_session_gameplay.cpp` 623。
- `cxc`：`zip32_envelope_internal.cpp` 733、`cxc_package.cpp` 687、`cxc_candidate.cpp` 683。
- `runtime/world/assets`：`runtime_session_evaluation.cpp` 731、`runtime_session.cpp` 699、
  `asset_database.cpp` 694、`property_resolver.cpp` 679（`build()` 单函数 330 行）、`resource_scope.cpp` 601。
- `shader/render`：`shader_cache.cpp` 778、`open_gl_backend.cpp` 715。
- `audio/animation`：`animation_mixer.cpp` 687、`audio_import.cpp` 656。
- `app`：`session_worker_dispatch.cpp` 677（一个 `std::visit` + ~50 个 `if constexpr` 分支）、
  `player_execution.cpp` 645、`frame_observation.cpp` 616。
- `tools/tests`：`check_docs.py` 881、`gameplay_author.cpp` 695、以及 `tests/` 下 11 个 700 行附近的用例文件。

### 5. 复核方法与已知边界

- 方法：10 个并行无上下文子代理按模块只读审查 + owner 抽查 8 处关键结论（本册"已核实"项）。
- 未覆盖：Release/候选预设构建、完整 CTest 矩阵、跨平台与外部消费者复验、GPU/设备路径实测。
  本册任何"实现如此"的判断都只对当次工作树文本成立。
- 已知偏差：不同计数方式对 `execution_memory_observer.cpp` 给出 910/917 两个数字；
  本册采用 `917`（`Get-Content .Count`、Python 行数、LF 计数三者一致），
  910 来自 `Measure-Object -Line` 对空行的处理。
- 本册不重复 `docs/stage_reports/stages/stage-07/90-shared/source-split-audit/` 已记录的
  五项安全网缺口；那是拆分门禁本身的审计，与本册的文档-实现审查互补。

### 6. 架构层发现（2026-11-17 研究）

8 个无上下文研究子代理的结论已整理为
[架构与实现研究](../../../stage_reports/stages/stage-07-rr/verification/2026-11-17-architecture-research.md)；
本节只登记条目，细节与证据见该报告对应小节。

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F301 | 候选支线默认 OFF，却按第二产品线全量编译与挂接（约 27k 行：engine 候选面 4.4k + execution host 9.6k + 相关测试大头） | 首次证据定位：未知；原证据状态：已核实（规模与宏计数抽查） | 已核实 | 已修 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：默认 OFF 的普通 Playback/Player 闭包已不再编译或链接候选 Playback、Chart codec/tools 与 execution_host，候选支持仅随 candidate、开发工具或测试条件创建。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：cuexis_rr_playback_isolation；补证依据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；核验边界：默认产品与有意启用的开发工具分开核对。未把 Windows Debug 结论外推到其他平台。 |
| RR-F302 | `cuexis_chart` 无条件编译 packed/cxt_v2/candidate，40.9% 默认不可达 | 首次证据定位：未知；原证据状态：已核实（`engine/chart/CMakeLists.txt:6-60`） | 已核实 | 已修 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：cuexis_chart 基础库只保留 Reader/CXT1/v4 Resolver，Packed codec 与 CXT2/candidate tools 已拆到条件创建的独立静态库。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_f302_chart_boundaries；补证依据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；核验边界：本轮核对五个 Debug 配置。独立 minimal 与 tools 的历史证据见 §34。 |
| RR-F303 | 模块 4,821 非空行 / 5,009 物理行，无条件编译；产品目标 0 条链接边；playback 边只在 candidate 块；默认开发者工具 `gameplay_author` 有 1 条 PUBLIC 边 | `engine/gameplay_packed`；`engine/CMakeLists.txt:25`；`engine/playback/CMakeLists.txt:47-54`<br>原证据状态：已核实（补注行数口径与“产品 0 边、默认工具 1 边”） | 已核实 | 已修 | T-10/T-12/T-13 | 依据：§24 与 T-10/T-12/T-13；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：gameplay_packed 已按支持条件创建，默认产品目标无边，Playback 只在 candidate 块链接，作者工具只在开发工具存在时消费。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_r1_playback_sources；核验边界：开发工具或测试配置可构建旧支持库，默认 SDK 不安装该库。 |
| RR-F304 | 只有 `CxtV2Loader::expand`、无 v2 Writer；playback 对 cxt_v2 0 引用；文档以 candidate 登记并自述 reader/expander、未接入默认 Playback——“冒充 active”不成立 | `cxt_v2_loader.hpp:49-52`；`docs/MAP.md:126`；`docs/formats/README.md:51`<br>原证据状态：已核实（改写“按合同登记”的暗示） | 已核实 | 已处置 | T-13 | 依据：§24 与 T-13；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：CXT v2 当前只提供 candidate Reader/有限展开器，Playback 不引用它，文档已明确 candidate、默认 Playback 未消费，不再暗示 active 或 v2 Writer。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：仍无 CXT v2 Writer，若后续要求 Writer，须另立责任和合同，不能从当前 candidate Reader 推断已实现。D-19 公共面不因该处置删除。 |
| RR-F305 | 三层各一份的只有 5 项（prepared、commit、active/candidate、诊断投影、线程守卫）；generation、matchingStep、token、presentation revision 仅两层重复（matchingStep 归一化后 IDENTICAL） | `prepared/commit/generation/token/presentation revision` 对照表见报告 §3.3<br>原证据状态：已核实（拆为 5 项三层 / 4 项两层） | 已核实 | 已修 | T-06/T-13 | 依据：§24 与 T-06/T-13；复核者：Lead（2026-12-16）；复核证据：[逐项核实](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)、[冻结矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)；理由：共享步骤匹配和软件退役的采集、音频证据。保留世界、会话、设备的独立生命周期及失效检查。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：`d2505761`，受验源码 `e98ea2b9`；实际验证：B4 commit fence rechecks generation and blocks mutation through device completion |
| RR-F306 | 公共类被一个宏切成两半：`PlaybackSession` 在同一安装头里按 `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` 提供两套类定义（OFF 39 条方法声明 / ON 90 条，其中 49 个方法名仅 ON 存在，两侧零重名），与 ADR 0042 S6-D01「开关不改变公开类定义或布局」直接冲突 | 首次证据定位：未知；原证据状态：已核实（`playback_session.hpp` 488 行；宏块 24-28/279-381/465-475；逐行计数） | 已核实 | 已修 | T-08/T-09 | 依据：§24 与 T-08/T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：兼容 facade 与 ExecutionHostAccess 已交付，但 PlaybackSession/PlaybackSource 安装头仍按 CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE 增删成员，公共类定义和布局仍随构建变化。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；补证依据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；核验边界：旧宏成员和符号受 D-19 保护，必须至少经历一个实际过渡发布版本、替代入口稳定、宿主与独立安装消费者正反例、受影响类布局/类型身份及符号精确门禁并获 owner 退出批准，SDK API 0.10.0、构建 26.12.12-1 下不得删除或假定退役。；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-04），T-08/T-09 按现有候选宏分别验证两套消费者。兼容回归不证明宏两侧定义一致，D-19 的过渡发布、替代、类型和布局门禁仍独立。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：安装的来源和会话类不再按候选宏分裂；候选调用采用 experimental 自由函数，宿主协调走内部访问器。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围；补证依据：`engine/playback/include/cuexis/playback/playback_session.hpp`、`playback_source.hpp` 及 `tests/external/playback_abi_consumer.cpp` 核对同一类定义和移除成员；`cuexis_shared_export_surface` 核对导出。 |
| RR-F307 | 非 RPA 扣两次（outputCorrection + `TimingMap.offsetMs`），RPA 只扣 A 与 inputCompensation；`offsetMs` 与 A 无等式校验。重合条件是 `offsetMs + consumedCorrection == A`，不是全为 0 | `player_control_frame_loop.cpp:95-103`；`runtime_timeline.cpp:43`；`player_execution.cpp:116`；`realtime_clock.cpp:161-171`<br>原证据状态：已核实（重合条件订正） | 已核实 | 已处置 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：运行合同时钟章节明确旧 Player 校正与 RealtimeClock 维持各自语义。新路径使用绑定的 PreparedClockMapping，按原始或已校正输入分别处理一次校正，再扣谱面 offset。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：不据此宣称旧 RPA 与非 RPA 公式可互换。迁移旧时钟时由 T-14 增补两路径同输入对照。 |
| RR-F308 | 4 个时间实现；Timebase 单列则为 5 个；两种舍入（llround vs half-even）；两份反向 seek；`simulationDeltaTimeMs` 生产侧只校验/哈希/CSV/置 0 | `player_control_frame_loop.cpp:32`；`realtime_clock.hpp:68`；`runtime_timeline.hpp:14`；`timing_map.hpp:41`；`timebase.hpp:97`<br>原证据状态：已核实（补“4 或 5 取决于是否单列 Timebase”） | 已核实 | 已处置 | T-10/T-12 | 依据：§24 与 T-10/T-12；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：新编译路径使用共享 TimingMap 与 half-even。旧时钟、反向 Seek 和步进口径仍并存。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；核验边界：T-10/T-12 按 R4 与 D-19 在迁移前补齐旧时钟、舍入和反向 Seek 的逐项对照。；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-07），T-10/T-12 保留时间域差异。普通音频 Seek 对目标和偏移分别 llround 至微秒，再检查相加和输出校正。实时映射以有理数反解源位置，拒绝负源，输入与显示投影以半偶舍入。共享 timing 和判定 Timebase 分别验半偶。RuntimeTimeline 计算连续播放差值，时间跳变后首帧增量必须为零。迁移前需对照旧接口、回放和舍入边界；本轮未消除时间域。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：普通 Seek 独立舍入目标和 offset，再受检反解；实时有理映射仍为半偶。simulationDeltaTimeMs 用于校验、摘要和结束判断。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |
| RR-F309 | legacy 渲染链只剩启动清屏一个调用点、零测试；`renderPresentationFrame` 绕过帧校验 | 首次证据定位：未知；原证据状态：已核实（`player_app.cpp:284`、`player_smoke.cpp:339,346`） | 已核实 | 已修 | T-06 | 依据：§24 与 T-06；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：普通 app 帧链已走 IPresentationRenderer/LaidOutFrame，剩余 legacy renderFrame 仅用于启动清屏，renderPresentationFrame 仍绕过帧校验且没有 CTest 覆盖。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；补证依据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；核验边界：旧入口属 D-19 受保护 SDK（当前 SDK API 0.10.0、构建 26.12.12-1），恢复需实际过渡发布、替代入口稳定、旧头安装消费者正反例及 owner 批准，期间不得删除或假定退役。；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-03），T-06 保留 OpenGL 兼容入口。renderPresentationFrame 仍转发到 renderPresentation；新帧桥测试只覆盖现役帧链。新链路不能替代旧接口的退役验证，实际退役仍需过渡发布、独立消费者与批准。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：移除旧 RenderBackend、RenderFrame 和未验证提交路径；启动清屏使用专用接口，正式帧提交和交换受校验。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围；补证依据：`app/player/src/player_app.cpp` 调用启动清屏；`tests/render/open_gl_config_tests.cpp` 拒绝已删路径，`rr_frame_layout_shared` 验证 Player 正常出帧。 |
| RR-F310 | 公共面 47/90 方法仅 candidate 构建存在；约 96 个类型无宿主消费者；`ShaderStage` 仅声明处命中 | 首次证据定位：未知；原证据状态：已核实（抽查 3 项） | 已核实 | 已处置 | T-08 | 依据：§24 与 T-08；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：安装声明全集已按默认能力、候选能力、仓内协调、共享身份和休眠项分类，候选方法仍受宏控制，休眠类型保留，不再以零引用删除。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；补证依据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；核验边界：分类与兼容动作已处置不等于公共退役，D-19 仍要求过渡发布、独立消费者、布局/类型/枚举门禁和 owner 批准，SDK API 0.10.0、构建 26.12.12-1 下不得删除。；本轮直接迁移复核：2026-12-16，重核默认、候选、内部和共享身份：删除休眠字段与旧成员，两个 renderer 共同使用的输入继续保留。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F311 | 70.3% 可复现（当前同口径 70.8%）；基线时 5/22 合同含错，样例已在本轮订正；22 篇清单未留存，当前非计划非 ADR 合同为 43 篇，不得再按 5/22 描述当前状态 | `2026-11-17-architecture-evidence.md:261-273`；`2026-11-17-documentation-refactor.md:43-49`<br>原证据状态：已核实（改为历史基线 + 已订正） | 已核实 | 已处置 | T-02/T-09 | 依据：§24 与 T-02/T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)；理由：70.3% 与 5/22 只保留为 2026-11-17 历史基线，当前文档改为状态/生成事实路由，不再把该比例描述当前合同错误率。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；核验边界：原 22 篇清单未留存，无法重建当时逐篇分母，后续引用必须保留历史限定，不能外推当前 43 篇合同。 |
| RR-F312 | 代码 banner 注释失真 33%（抽样 12 条推翻 4 条）；`world.hpp:3` "thread-safe" 与实现相反 | 首次证据定位：未知；原证据状态：已核实（`world` 内 mutex/atomic 命中 0） | 已核实 | 已修 | T-07 | 依据：§24 与 T-07；复核者：Lead（2026-12-16）；复核证据：[逐项核实](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)、[冻结矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)；理由：World 仅限所属线程使用。修正实现文件头，原 12 项抽样无法重建，不外推比例。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：`11254d88`，受验源码 `e98ea2b9`；实际验证：逐字核对 world.cpp、world.hpp 和析构线程断言，cuexis_architecture_tests；补证依据：[源码核对](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json) |
| RR-F313 | 架构门禁不查 `cuexis_internal` 越界、通用 `src/` include、安装集合本身；文档事实已有生成页新鲜度与版本漂移（仅警告），合同正文引用仍不校验 | `cmake/VerifyArchitecture.cmake:109-563`；`check_docs_facts.py:99-144`；`check_docs.py:531-560`<br>原证据状态：已核实（第四条限定到具体门禁） | 已核实 | 已处置 | T-08/T-14 | 依据：§24 与 T-08/T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-08/T-14 已覆盖 app 的 src 与 internal 边界、安装清单及 engine 反向边。check_docs 检查相对路径，仅对指定计划检查锚点。本次另查新增链接与章节。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：只验本轮应用分层和新增引用。全库任意活合同锚点没有通用门禁，T-18 扩展规则时补跨文档正反例。 |
| RR-F314 | chart_candidate 无条件链接 playback（用 PlaybackSession），但不直编 src；gameplay_author 的链接与直编 `engine/playback/src/gameplay_entry.cpp` 仅在 `CUEXIS_ENABLE_CHART_V5_CANDIDATE` 内 | `tools/chart/chart_candidate/CMakeLists.txt:4-6`；`tools/gameplay/gameplay_assembler/CMakeLists.txt:9-14`<br>原证据状态：已核实（拆分两件事并加开关限定） | 已核实 | 已修 | T-10/T-12 | 依据：§24 与 T-10/T-12；复核者：Lead（2026-12-16）；复核证据：[逐项核实](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)、[冻结矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)；理由：候选私有入口只由对象目标编译一次。三套候选旧构建均被新检查拒绝，新构建分别一次，两套默认均为零。chart_candidate 实际创建 PlaybackSession，保留链接。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：`2c1ed2f1`，受验源码 `e98ea2b9`；实际验证：cuexis_rr_playback_isolation |
| RR-F315 | 死重量成立：particles（无源码、未接入）、debug（仅测试链接）、gameplay（9 行 tags，runtime 仍 PRIVATE 依赖）、app/studio（仅 custom target）。不成立：content 是 canonical 公共模块（进 `CUEXIS_PUBLIC_EXPORT_TARGETS`），不是门面；player_support（1,215 行）只 app+tests 用，属职责错位而非死码 | 各模块 CMake 与消费者统计<br>原证据状态：已核实（删 content 表述；player_support 改为“应下沉 app”） | 已核实 | 已处置 | T-09（核原处置及缺失证据，按实际结果具名交接） | 依据：§24 与 T-09（核原处置及缺失证据，按实际结果具名交接）；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：particles 已不存在，gameplay 收敛为只依赖 core 的 INTERFACE，player_support 已移至 app，debug 仅测试链接，Studio 仅未接入 custom target。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：debug 与 Studio stub 仍保留但不在生产/安装闭包，启用 Studio 属后续计划，不将保留误记为已实现。 |
| RR-F316 | **应用层对 engine 无纪律（双向）**：① `app/` 直接 include `engine/playback/src/replay_identity.hpp` 6 处、`cuexis_internal/` 至少 11 处；② `cuexis_execution_host_support` 作为 app/ 库 PUBLIC 依赖 playback 并复制会话逻辑（app/execution_host 6,835 行 + app/player/src 7,794 行）；③ engine/ 内反向存放应用职责 `player_support`（唯一消费者是 app/player 与其测试）；④ 架构门禁对 app 只做 nlohmann/GL 全局扫描与 6 个 player 文件的 adapter 禁止，**不禁止** src/internal include | 首次证据定位：未知；原证据状态：已核实（include 命中与 CMakeLists 链接关系逐条查证） | 已核实 | 已修 | T-08/T-14 | 依据：§24 与 T-08/T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：app 不再直引 engine/*/src，replay_identity 已迁 internal 根，player_support 归 app，架构门禁对全 app、安装清单和 engine 到 app 的反向边做封闭检查。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：cuexis_architecture_tests；补证依据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；核验边界：仅许可具名内部入口。五配置验证依赖方向，受保护 SDK 仍按 D-19 处理。 |

已推翻的子代理结论（避免按错情报动手）：`ChartTick` **不是**死类型（34 处使用）；
`acquireHostOverride` 并非全仓 0 引用（5 个测试文件在用，但宿主消费者为 0）。

### 7. 假保证与假实现（2026-11-17 专班扫描）

7 个无上下文子代理按模块扫描「承诺 vs 实现」，合并去重后 48 条候选，其中 26 条越过 owner 复核。
完整证据、未复核清单与阴性对照见[扫描报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-17-false-guarantees-scan.md)。

#### 7.1 已复核（owner 亲自 grep/读码确认）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F401 | 保存把 `templates`/`timing.stops`/`tempoEvents` 写成空、`version` 恒 3，载入再保存丢数据 | `engine/chart/src/chart_writer.cpp:676-685`<br>原判定：假实现（丢数据） | 已核实 | 已修 | T-16 | 依据：§24 与 T-16；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：按输入版本核对模板、停顿、节奏与结构化损失。v3 非空必需扩展在读取阶段拒绝，不能成为已接受后静默丢弃的数据。；决定依据：[阶段验收](acceptance.md) A-09，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_chart_write、Canonical Writer orders timing stops |
| RR-F402 | `writeV4/writeCanonical(limits)` 的 `limits` 是死参数 | `engine/chart/src/chart_writer.cpp:693,699`<br>原判定：半实现 | 已核实 | 已处置 | T-16 | 依据：§24 与 T-16；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-16 现役 v3/v4 保存重载对输出实施 maxInputBytes 限额。旧 JSON 正规化辅助函数仍忽略 limits，不属于 typed 保存入口。；决定依据：[阶段验收](acceptance.md) A-09，限已核对范围；核验边界：按呈现与写回合同保留正规化字节。未声称两个内部函数有独立输出预算。T-16 修改辅助接口前应核对所有身份与正规化调用。 |
| RR-F403 | Chart 侧无 `min(requested, frozen)` 钳制，只有 Packed 有 | `engine/chart/include/cuexis/chart/limits.hpp:3-6`<br>原判定：假保证 | 已核实 | 已修 | T-16 | 依据：§24 与 T-16；复核者：Lead（2026-12-16）；复核证据：[逐项核实](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)、[冻结矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)；理由：普通 Chart 的 44 项限额按默认上限逐项钳制。回归覆盖深度、Beat、行为轨和受检写入，Packed 沿用原规则。；决定依据：[阶段验收](acceptance.md) A-09，限已核对范围；改动修订：`87915bbb`，受验源码 `e98ea2b9`；实际验证：F403 Chart checked write cannot relax the output parse ceiling |
| RR-F404 | `validateAgainstSchema` 诊断后恒返回 Ok | `engine/json_support/src/schema.cpp:50-51`<br>原判定：易误用（已自述） | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/json_support/include/cuexis/json/schema.hpp:3-21`、`engine/json_support/src/schema.cpp:39-56` 与提交 `c2511c30`；理由：schema 非法返回操作 Error，实例违规追加 Diagnostics，成功 Result 只表示验证操作执行，注释与实现一致，原“恒 Ok”不构成缺陷；决定依据：§24 F404 不成立分类与 CODE_POLICY Result 和批量 Diagnostics 分工；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F405 | `materializePresentation` 在 candidate 宏外声明并导出 `host.rpa.*`，与 ADR 0042 冲突（这是**反方向**泄漏：candidate 入口漏进 OFF 面；类级切分见 RR-F306） | `engine/playback/include/.../playback_session.hpp:250-254`<br>原判定：假保证 | 已核实 | 已修 | T-08/T-09 | 依据：§24 与 T-08 卡 2026-12-14 逐组静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`playback_session.hpp:256-260`、`playback_session_prepared.cpp:21-90`、`engine/playback/CMakeLists.txt:148-163`、`contracts/render-player-writer.md:161-165`、`contracts/runtime-timing.md:135` 与 T-08 最终矩阵报告；理由：materializePresentation 无条件声明和定义并在默认安装头集合内，实现可达 host.rpa.* 错误码，合同明确它不在 RR-4 窄迁移范围，T-08 不获授权删除；恢复条件：沿独立 R5 兼容窗口取得实际过渡发布、替代入口稳定、宿主与独立安装消费者正反验证、ABI与布局门禁及 owner 批准后才可迁入 ExecutionHostAccess 或退役，此前保持保护且不称泄漏已关闭；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未测试安装/导出/ABI、未提交；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-04），T-08/T-09 单列 materializePresentation 与 host.rpa 暴露，按 D-19 单独取证。不能由 F306 的宏边界测试推定旧符号可移除。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：内部 PreparedPresentationAccess::build 单独核对导出；默认诊断与候选 host.rpa 诊断分开。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |
| RR-F406 | `FeedbackStatus` 唯一写入恒 `created` | `engine/playback/src/playback_session_execution.cpp:484`<br>原判定：假实现 | 已核实 | 已处置 | T-07/T-14 | 依据：现场对照 T-14 卡职责矩阵（2026-12-14）；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`playback_session_execution.cpp:501-506` 只以 created 产生初始 membership，`execution_control.hpp:131-144` 定义状态，`app/execution_host/frame_observation.cpp:390-438,645-680,724-725` 实现 ledger ingest 与后续推进，`tasks/T-14.md:265` 为矩阵；理由：Playback 初始输出均为 created，宿主 ingest 对已落入丢失窗口的成员记 unknownEvidence，否则 created，随后推进 confirmedPresent、unknownEvidence、expiredUnconfirmed、canceledByControl，迟到确认写 laterConfirmed，与 T-14 矩阵一致；决定依据：§24 F406/T-14 分工，T-07 只核职责边界与代码，不代替 T-14 运行验收，T-14 卡 L271 的真实设备与未列参与方残余仍未由本卡关闭；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F407 | `executionStepEffects()` 只填 4/9 字段 | `engine/playback/src/playback_session_execution.cpp:542-548`<br>原判定：半实现 | 已核实 | 已处置 | T-07/T-14 | 依据：现场对照 T-14 卡职责矩阵（2026-12-14）；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`execution_control.hpp:85-93` 九个字段，capture `capture_route.cpp:209-213,380-382,449-451`，software query `playback_session_execution.cpp:566-595`，software commit/retire `host_candidate.cpp:218,303-305` 与 `session_worker_owner.cpp:327-329`，audio `audio_owner.cpp:204,237-238,261-277`，renderer `renderer_owner.hpp:342-363`，`tasks/T-14.md:265`；理由：九个字段按参与方与阶段分别填写，software owner 查询只填适用的 4 字段，capture cut/resume/close、audio、renderer 及 software commit/retire 的赋值与矩阵逐项一致，原“只填 4/9 是半实现”不成立；决定依据：§24 F407/T-14 分工，矩阵外字段默认空/false合法，T-14 卡 L271 的真实设备与未列参与方残余保持其责任；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F408 | `shaderGlslEs300`/`builtInRendererProfileVersion` 零消费 | `engine/playback/include/.../presentation.hpp:203,208`<br>原判定：死字段 | 已核实 | 已修 | T-07/T-08 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`presentation.hpp:202-208`、`open_gl_presentation.cpp:105`、`tests/render/open_gl_config_tests.cpp:172`、`tests/playback/presentation_shader_tests.cpp:602,618`，T-08 final-matrix 摘要 G08 分类；理由：builtInRendererProfileVersion 已有 renderer 写入与测试消费，shaderGlslEs300 仍休眠保留；恢复条件：保持两个已装字段保护，待实际过渡发布、替代入口稳定、宿主与独立安装消费者正反例、ABI/布局门禁及 owner 批准后再按 T-08/D-19 申请退出，本轮不据零消费删除；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-04），T-07/T-08 保持能力字段和布局。builtInRendererProfileVersion 有预检边界，shaderGlslEs300 保留休眠，未获正式支持。变更前补独立安装消费者和布局兼容批准。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：删除 shaderGlslEs300 和 builtInRendererProfileVersion；保留有实际用途的能力要求。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |
| RR-F409 | 每条记录 `make_shared<RuntimeState>(*active)` 深拷贝，与 O(1) 注释相反 | `engine/judgement/src/execution_kernel_archive.cpp:332`<br>原判定：假保证 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/judgement/src/execution_kernel_archive.cpp:326-340` 与提交 `c2511c30`；理由：注释已改为复制 active RuntimeState 一次且非 O(1)，代码仍为 `make_shared<RuntimeState>(*active)`，说明与实现一致；决定依据：§24 F409 与 T-07 注释订正范围，深拷贝行为未改；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F410 | `KernelSessionState::Created/Configured` 无写入/读取 | `engine/judgement/include/.../kernel_types.hpp:202`<br>原判定：死实现 | 已核实 | 已修 | T-10/T-12 | 依据：§24 与 T-10/T-12；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)；理由：KernelSessionState 的 Created 和 Configured 保留，内核投影实际从 Prepared 起可查询，失败进入 Faulted。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；核验边界：旧宿主的 configure 和 prepare 与内部投影分开。T-10/T-12 核对可观察状态和枚举兼容门槛，未据休眠值增加生命周期。；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-07），T-10/T-12 核对两种状态表达。JudgementSession 以 configured/prepared 表达配置及准备成功，准备前 query 拒绝，reset 清两项。ExecutionKernel 准备成功后才建立投影，可观察 Prepared 和 Faulted。Created/Configured 枚举仍无投影写入，保留数值和 ABI。激活、删改前须重验宿主生命周期、存档和枚举兼容。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：移除 Created/Configured；保留 Prepared=2、Faulted=3 并验证投影。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |
| RR-F411 | 注释“永远 false”，实际 `prepared=true` 已写 | `engine/judgement/include/.../judgement_session.hpp:143-147`<br>原判定：过期陈述 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`judgement_session_runtime.hpp:197-202`、`session.cpp:354-366,420-458,724-760,1180-1183` 与提交 `c2511c30`；理由：注释已改为 prepared flag 语义并保留 owner-thread 与 Release 边界，typed prepare/recover 成功后置位且 reset 清零，原“永远 false”已订正；决定依据：§24 F411 与 T-07 对照 typed prepare 和 hasPreparedState 的文档写域；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F412 | `SessionState::Failed` 全模块无写入 | `engine/playback/include/.../playback_session.hpp:170-175`<br>原判定：死实现 | 已核实 | 已处置 | T-07/T-08 | 依据：§24 与 T-07/T-08；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：SessionState::Failed 仍未写入，reference host 已改为在操作 Result 错误处停止，不再等待该状态，故按 T-08 记录为受保护枚举的已处置保留项。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；核验边界：Failed 仍是受保护 installed enum，不是生产失败通道，删除或改布局须等 D-19 实际过渡发布、稳定替代、宿主与独立消费者、ABI/枚举值门禁及 owner 批准。；本轮直接迁移复核：2026-12-16，随 F209 删除未写入状态；宿主仍须检查具体操作结果。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F413 | “thread-safe”与 0 mutex/atomic 矛盾 | `engine/world/include/cuexis/world/world.hpp:3`<br>原判定：假保证 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/world/include/cuexis/world/world.hpp:3-7`、`engine/core/src/thread_checker.cpp:16-20` 与提交 `c2511c30`；理由：已删除无条件 thread-safe 承诺并写明 owner-thread、Debug assert 与不支持并发，ThreadChecker 仍只在非 NDEBUG 断言；决定依据：§24 F413 与 T-07 删除错误线程安全承诺的注释订正范围；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F414 | `transformCacheValid_` 由调用方维护，World 层机制缺失 | `engine/runtime/include/.../runtime_session.hpp:274`<br>原判定：假保证 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`world.hpp:125-128`、`runtime_session.hpp:250-286`、`transform_system.cpp:145-158,465-475` 与提交 `c2511c30`；理由：注释已说明 transformCacheValid_ 由调用方维护、RuntimeSession 在可变 withWorld 边界失效且 updateWorldTransforms 校验拓扑；决定依据：§24 F414 与 T-07 对照 World 和 RuntimeSession 的文档订正范围，缓存行为未改；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F415 | `mutationEpoch` 只写不读 | `engine/core/internal/.../presentation_revision.hpp:15`<br>原判定：半实现 | 已核实 | 已处置 | T-06 | 依据：§24 与 T-06；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：mutationEpoch 副本仍供 PD 寿命探针对照，未满足 T-06 仅清理无读者副本的条件。生产借用失效另行校验。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：T-06 修改探针或底层时钟时重查寿命和读取方，不能按零生产引用直接删除。 |
| RR-F416 | `commit/rollback` 生产零调用、`rollback` 空转 | `engine/world/src/property_resolver.cpp:494,531`<br>原判定：死实现 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/world/src/property_resolver.cpp:525-581`、`tests/world/property_tests.cpp:138-157,445-469`；理由：commit 记录 transformPrevious 并置 committed_，rollback 恢复 Transform 后清标志，既有测试覆盖恢复，仅 withRegistry 失败时 terminate，原“空转”不成立；决定依据：§24 F416 分类与 T-07 不把内部事务接口强行接入生产；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F417 | 析构排空是无终止条件的重试循环 | `app/player/src/execution_host.cpp:71-78`<br>原判定：假保证 | 已核实 | 已修 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：ExecutionHostLifetime 限制重试 64 次，之后释放宿主，析构作最后一次尝试。故障注入核对总计 65 次及回调先后。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：22444667；实际验证：R1 lifetime bounds、R1 application lifetime；核验边界：上限约束尝试次数，不保证驱动调用的墙钟耗时。 |
| RR-F418 | `--frame-stats` 在执行线被静默忽略 | `app/player/src/player_app.cpp:177-180`<br>原判定：半实现 | 已核实 | 已修 | T-15 | 依据：§24 与 T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：--frame-stats 与 --execution-test-only 组合在参数解析阶段被 player.arguments.unknown 拒绝，普通播放仍保留该选项，静默忽略缺陷已消除。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_player_startup_execution_frame_stats_rejected；核验边界：本修复只关闭执行测试线静默忽略，正常播放仍走既有 FrameDiagnostics 导出路径，相关用例受 CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE 门控。责任 T-15。 |
| RR-F419 | 首帧 `render_us` 恒 0（钩子早于赋值） | `app/player/src/player_control_frame_loop.cpp:374,384`<br>原判定：假实现 | 已核实 | 已修 | T-06 | 依据：§24 与 T-06；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：renderMicroseconds 在构造 PlayerPresentedFrame 时用 steady_clock 计算，随后才调用 notePresented 与 validatePresented，首帧固定为 0 的时序缺陷已修复。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_frame_diagnostics；核验边界：0 仍表示低于微秒分辨率的真实测量，不是未赋值哨兵，确定性 2 ms renderer 只证明赋值顺序与正耗时，不替代生产性能回执。责任 T-06/T-15。 |
| RR-F420 | `exactLossCount` 是字面量 `false`。owner 2026-11-22 说明设计意图：新会话如实报告帧观测记录的缺失，并标明缺失计数是否精确，避免把不完整观测当成完整证据；按 D 并入新设计，归 T-14。旧路径恒 false 只是保守下界 | `app/execution_host/frame_observation.cpp:240`<br>原判定：成立（未实现，归 T-14） | 已核实 | 已修 | T-14 | 依据：当前合同[时序与帧观测缺失报告](contracts/runtime-timing.md#prepared-与当次推进)（工作树第 262 行）与 T-14 卡 2026-12-13 B6 决定记录；复核者：Codex（2026-12-14）；复核证据：[机器摘要](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-rr-resume-evidence-summary.json)，app/execution_host/frame_observation.cpp:203-267,308-365,477-579、app/execution_host/frame_observation.hpp:232-241,290-316、tests/rpa/rr_frame_observation_errors_tests.cpp:257-640、tests/rpa/rr_session_control_tests.cpp:95-134，以及 current-candidate-debug-01-ctest.log、shared-ctest.log 中两个具名用例 Passed；理由：当前 coverage() 以 unknownCount_==0 且 knownLosses_!=UINT64_MAX 计算 exactLossCount，不再是字面量 false，合同第 262 行与代码的缺失记录、tombstone 延后计数、未知 coverageLost 下界及可靠帧范围规则一致；未决条件：2026-12-15 [T-14 卡](tasks/T-14.md) 与 T-09 已按现行合同同步，Shared 定向复验通过。其余缺失源的 worker 查询组合与最终处置仍待核对；F420 仅证明观测缺失报告，不证明画面未丢帧、所有运行时失败路径、Release/平台矩阵或阶段接受；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff）及既有日志，未构建、未重跑测试、未提交，不代替签署<br>2026-12-15 独立复核（Averroes、Lead）：`rememberLoss` 只扩展最后区间的右端，`maintain` 按槽号遍历，回绕后按 4、5、3 顺序过期可能漏报第 3 帧。已知计数正确仍须保证 `incomplete` 覆盖实际缺失范围。待补乱序、相邻区间与受限容量回归。<br>改动修订：`2ceb4934`。复核者：Averroes、Lead（2026-12-15）<br>复核证据：[T-14 定向复验](tasks/T-14.md#2026-12-15-f420-候选-static-debug-定向复验)与回绕回归记录。<br>理由：按顺序维护缺失区间，逆序、桥接和回绕不漏报已知范围。未知来源和饱和保守报告，仍可查的 tombstone 不计缺失。<br>实际验证：四条新增区间断言在修复前失败，修复后帧观测 366 条、查询 30 条断言均通过，候选 Static 和 Shared Debug 分别复验通过。<br>决定依据：2026-12-15 owner 接受现行语义及 Lead 分项技术验收。非零缺失与饱和由底层直接测试和查询逐字段转交复核支持，未直接注入到 Host 查询。 |
| RR-F421 | `capabilities()` 非主线程返回默认零能力集 | `engine/render_opengl/src/open_gl_presentation_frame.cpp:226-241`<br>原判定：假保证 | 已核实 | 已修 | T-06 | 依据：§24 与 T-06；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：owner 首次查询在活 context 下初始化并发布 capabilities_，已初始化缓存可被任意线程直接读取，未初始化非 owner 查询返回未初始化集而非伪造零能力。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_frame_capabilities_initialization；核验边界：首次 owner 初始化前查询仍返回默认未初始化集且没有错误返回，调用方不得把它解释为设备无能力。责任 T-06，现有真实 GL 证据不覆盖所有宿主上下文。 |
| RR-F422 | “worker 线程编译”实为 `thread` + 立即 `join()` | `engine/shader/src/shader_pipeline_cache.cpp:32-39`<br>原判定：假保证 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/shader/include/cuexis/shader/shader_cache.hpp:88-91`、`engine/shader/src/shader_pipeline_cache.cpp:29-41` 与提交 `c2511c30`；理由：注释已写明 prepareCandidate 使用专用 std::thread 并在返回前 join，编译同步且无后台 worker，与实现一致；决定依据：§24 F422 与 T-07 注释订正范围；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |
| RR-F423 | 文档写三参 digest，公开 API 两参 | `docs/api/frames-digests-and-timelines.md:62`<br>原判定：假保证（已修） | 已核实 | 已修 | T-07 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[帧与摘要](../../../api/frames-digests-and-timelines.md)（当前正文与 ca5 已提交对应段）；理由：公开双输入与内部版本选择已区分；不把 F121 重复编译残余一并关闭；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 digest 段断言及 check_docs_facts.frame_digest_is_current() 通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F424 | 写当前 SDK 0.8.0，实际 0.9.1 | `docs/api/diagnostics-identity-and-compatibility.md:28,70`、`GAMEPLAY_V2_ABI.md:75`<br>原判定：过期陈述（已修） | 已核实 | 已修 | T-02 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[诊断身份合同](../../../api/diagnostics-identity-and-compatibility.md)、[V2 ABI](../../../api/GAMEPLAY_V2_ABI.md)（当前正文与 ca5 已提交对应段）；理由：当前 SDK 文字订正同 F103；没有另造产品证据；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 版本段核对与 check_docs_facts.scan 定向扫描通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F425 | `startRecording/loadReplay` 全仓 0 命中却被写成现行入口 | `docs/formats/TIMING_MODEL.md:52`<br>原判定：过期陈述（已修） | 已核实 | 已修 | T-07 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[时间模型](../../../formats/TIMING_MODEL.md)（当前正文与 ca5 已提交对应段）；理由：startRecording/loadReplay 已标旧概念名并明确无同名入口，不宣称新 API 已实现；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 旧概念与实际入口说明断言通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F426 | 只匹配 `std::size_t`，漏两个 `std::int64_t` Beat 上限 | `docs/guides/LIMITS.md` 生成器<br>原判定：生成缺陷（已修） | 已核实 | 已修 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：gen_docs_limits.py 的 MEMBER 正则已包含 std::int64_t，生成文档同时列出 maxBeatNumeratorMagnitude 与 maxBeatDenominator，原漏生成缺陷已修复。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：gen_docs_limits.py --check；核验边界：仅核对两项 Beat 上限生成和现有产物新鲜度。 |

#### 7.2 未复核（子代理声称已读码，动代码前必须复核）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F427 | `detachCandidate` 是唯一没有 owner 校验的实现；唯一入站路径是公开值类型 `PreparedPresentation` 的析构/move-assign，跨线程时静默改 `pending/outstanding`，而 `activate/discard` 同场景会 terminate | `presentation_renderer.cpp:521-536`<br>原证据状态：已核实（潜在，非已发生） | 已核实 | 已修 | T-06/T-14 | 依据：§49 与 T-06 卡 RR-F427 验收；复核者：owner 回传的两个 F427 实施代理运行；复核证据：[T-06 验收专项复核](../../../stage_reports/stages/stage-07-rr/verification/2026-12-02-t-06-acceptance-review.md)及[F427 results](../../../stage_reports/stages/stage-07-rr/evidence/t-06/2026-12-02/f427-results.txt)；理由：detach 在任何 pending/outstanding 修改前执行 owner 守卫并 terminate；决定依据：T-06 卡要求错线程 detach 不改变状态且 owner 路径继续工作；改动修订：fd48ab09981627dd9ca23e2a5616305c433a174c；实际验证：Windows MSVC debug/真实 GL 两后端各 6 assertions，析构与 move-assign 错线程均 exit=91 且完整 marker，owner 控制 exit=0，相邻生命周期 4/4；限制：仅本次本地运行，不表示跨平台或阶段级接受 |
| RR-F428 | `rebuild()` 无 closed 守卫并置 `closed=false`；OpenGL 后端 close 后 context/window 已销毁，rebuild 仍返回成功，下一次 present 报 `render.opengl.backend_unavailable`；测试把该行为编码为预期 | `presentation_renderer.cpp:464-480`；`open_gl_presentation_frame.cpp:417-454`；`open_gl_backend.cpp:680,706-711`<br>原证据状态：已核实（两处假成功） | 已核实 | 已修 | T-06/T-14 | 依据：§24 与 T-06/T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：测试渲染器及 GL 适配器关闭后拒绝 rebuild，拒绝路径不推进 generation。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_frame_lifecycle_after_close、Test renderer transactions reject failure |
| RR-F429 | 注释承诺“非主线程泄漏日志”，实现两处静默 return；真正带告警的是 `:691-695`；两个入口都先做线程检查，故静默分支当前不可达，实质后果是错误线程 close 只返错、GPU 资源泄漏且无告警 | `open_gl_backend.cpp:663-670`；文件头 `:6`<br>原证据状态：已核实（注释与实现不符） | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/render_opengl/src/open_gl_backend.cpp:3-7,664-705` 与提交 `c2511c30`；理由：已删除无条件的泄漏日志承诺，错误线程或空 context 直接返回且无日志，make-current 失败仅告警并释放 presentation，debug GPU 句柄不删，本轮未添加日志或改变行为；决定依据：§24 F429 日志承诺须与安全路径一致及 T-07 不补造析构日志的决定；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交；本轮直接迁移复核：2026-12-16，上下文不可用时放弃 GPU 名称、撤销记账、释放 CPU 引用；错误线程拒绝，正常 owner 关闭只删除一次。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F430 | 8 次重试全失败时返回 thread-local 上次成功样本（陈旧）；首次调用返回 `Stopped/0` 的默认样本，不是 Empty；头文件只说“不分配不抛”，未声明 stale 回退 | `audio_transport.cpp:59-89`；`audio_transport.hpp:62-64`<br>原证据状态：已核实 | 已核实 | 已修 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：8 次读取均失败时，只复用读取线程与入口时刻该时钟最后完整发布匹配的缓存。无匹配返回 Stopped、0 ms、段 0。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：d41699d8；实际验证：HostClock snapshot fallback、HostClock snapshot does not inherit；核验边界：API 布局不变，完整样本不保证新鲜度。 |
| RR-F431 | 动画条数预算超限只记 `chart.animation.generated_limit` 诊断、继续解析全部 clip，直到 `:185-188` 才整体拒绝；预算不约束工作量。行号订正为 132-155 | `chart_v4_loader.cpp:132-155`<br>原证据状态：已核实（行号订正） | 已核实 | 已修 | T-13 | 依据：T-13 卡 L54 与 findings 原始缺陷；复核者：check-a、check-b（独立复核）；复核证据：check-a、check-b 独立复核结论（2026-12-05，结论由 lead 转达；复核目录未随本工作树提供），本单证据：out/review/stage-07-rr/rr-findings-fix-20261205T013000/SUMMARY.md；理由：v4 loader 预算守卫与测试已在 c4610d6a 落地，本单在 `cuexis_rr_compiled_capsule_contract` 补 v5 源入口段：1/2 个 Clip2 接受，第 3 个重复坏 tail 在 maxAnimationClips=2 下报 chart.animation.generated_limit 且无 clip_invalid，limit=3 时同一 tail 报 clip_invalid；决定依据：T-13 验收卡与登记册原始缺陷定义；改动修订：未提交（工作树改动，基于 8cb43801，见证据目录 changes.diff）；实际验证：chart 43,466/238、contract 2,506/1、source 2,934/14；限制：未改产品代码 |
| RR-F432 | assembler 用未钳制的 `maxPackedEntities` 前检，先全量插入，再由 `encode` 的 `min(requested, frozen)` 在 `:60-63` 拒绝；`effectiveLimits` 已存在但未调用；风险是放宽上限时内存/工作量不受 40,000 约束 | `candidate_assembler.cpp:32-38`；`packed_limits_internal.hpp:23-34`<br>原证据状态：已核实 | 已核实 | 已修 | T-13 | 依据：T-13 卡 L68 与 findings 原始缺陷；复核者：check-a、check-b（独立复核）；复核证据：check-a、check-b 独立复核结论（2026-12-05，结论由 lead 转达；复核目录未随本工作树提供），本单证据：out/review/stage-07-rr/rr-findings-fix-20261205T013000/SUMMARY.md；理由：candidate_assembler 前检与 encode/decode 统一改用 packed::limits_detail::effectiveLimits(limits)；新增测试以请求 50,000、fragment 40,001 实体断言 candidate.assembly.budget（不是 packed.budget.entities），证明前检先于插入；决定依据：T-13 验收卡与登记册原始缺陷定义；改动修订：未提交（工作树改动，基于 8cb43801，见证据目录 changes.diff）；实际验证：chart 43,466/238、contract 2,506/1、source 2,934/14；限制：无 |
| RR-F433 | `discardedFields = {}` 是全仓唯一写点，从无 push_back/非空赋值；迁移报告恒为空数组，与 writer 丢 templates 互相印证 | `chart_migrator.cpp:216`；`chart_migrator.hpp:43`<br>原证据状态：已核实 | 已核实 | 已修 | T-16 | 依据：§24 与 T-16；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：迁移器保留可表达字段，不可表达的模板信息进入转换损失报告并阻止无声丢失。；决定依据：[阶段验收](acceptance.md) A-09，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：ChartMigrator reports a conversion data loss、ChartMigrator golden output |
| RR-F434 | v1/v2 仅测试可达；`version_unsupported` 连测试都不覆盖、全仓无调用方可触发，是纯防御死分支 | `frame_digest.cpp:8-15`；`frame_digest_version.cpp:77-82`<br>原证据状态：部分成立（比“仅测试可达”更弱） | 已核实 | 已修 | T-04/T-07 | 依据：§24 与 T-04/T-07；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：私有定版本入口拒绝不支持版本，保留 v1、v2 历史定义与 v3 公开默认值。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：FrameDigest fixed-version entry、FrameDigest preserves v1 |
| RR-F435 | `:422` 无条件置 Ready；只有 GameplayOnly 候选路径能造出“Ready 且无 World”；RuntimeFrame 管线的 update/extractFrame/chartInfo/presentationManifest 全被 `playback.session.empty` 拒绝，但 gameplay tick 仍可用并把状态推进到 Running | `playback_session_prepare.cpp:422`；`playback_session_gameplay.cpp:180-185,318-322`<br>原证据状态：部分成立（“逐帧操作全被拒”限定为 World 帧管线） | 已核实 | 已处置 | T-17 | 依据：§24 与 T-17；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：GameplayOnly 允许 Ready 且没有 World。表现访问、update 和 extractFrame 拒绝，玩法推进仍有效。；决定依据：[阶段验收](acceptance.md) A-06，限已核对范围 |
| RR-F436 | read 本身有 `weak_ptr+epoch` 校验，但 `metadata()`/`fact()` 交出的借用（`PreparedIdentity&`、`core::Error*`、`RequirementIdentity*`）无任何类型/运行时强制，只能靠注释 | `publication.hpp:45-47`；`publication.cpp:14-38`<br>原证据状态：已核实（限定：只保护 read 本身） | 已核实 | 已处置 | T-10/T-12 | 依据：§24 与 T-10/T-12；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：非安装 PublicationRead 禁止临时对象借出，校验 mutation、epoch、owner 及 lifetime。消费方同步复制所需值。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；核验边界：左值借用仍须在当前读操作内消费。未来新增消费者必须复核裸指针未逃逸，未承诺由类型系统全面阻止。 |
| RR-F437 | 恰好 5 个 const 观察函数仅 `assertCurrent()`，Release 下 assert 被 NDEBUG 编译掉 → 跨线程静默 UB | `runtime_session_overrides.cpp:243,375,380,385,390`；`thread_checker.cpp:19-22`<br>原证据状态：已核实 | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`runtime_session.hpp:230-234`、`runtime_session_overrides.cpp:250-253,383-401`、`thread_checker.cpp:16-20` 与提交 `c2511c30`；理由：五个 const 观察入口仍只调用 assertCurrent，Release 下不检测跨线程误用，头注释已明示该边界且不承诺安全返回空值；决定依据：§24 F437 与 T-07 按现有线程政策订正说明，不改实现；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交；本轮直接迁移复核：2026-12-16，五个可变状态观察入口在 Release 拒绝错误线程；测试使用非零资源和版本对照。异常清理先判线程。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F438 | `noexcept` 函数内构造带堆存储的 `Error`，OOM 时 terminate；这是 math.hpp 全部 Result 入口的共同约定，不是单点 | `math.hpp:57,65-66,70,71-72,75`；`math.cpp:111-135`<br>原证据状态：已核实（面扩大到全部 Result 入口） | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07 卡 2026-12-14 静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`engine/core/include/cuexis/core/math.hpp:52-89`、`docs/guides/CODE_POLICY.md:43`；理由：math.hpp 全部 Result 入口共享 noexcept 约定，CODE_POLICY 已规定无法构造 Error 的 OOM 为进程级 Fatal，原判断按既有政策不成立，也不外推 F135 无分配报告保证；决定依据：§24 F438 不成立分类与 CODE_POLICY OOM Fatal 规则；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未提交 |

### 8. 外部审查交叉核对（2026-11-17）

来源：[外部审查报告（59 条）](../../../stage_reports/stages/stage-07-rr/verification/2026-11-17-external-findings-review.md)，
基线 `aac83e5e`（与本阶段一致），只读审阅，未运行构建。下表只登记**本轮独立核对过证据**的条目；
外部报告里未核对的条目保留原文，不得据其直接改代码。

#### 8.1 已有对应（外部 → 本登记册）

| 外部 | 本登记册 | 核对结果 |
| --- | --- | --- |
| C-02 | RR-F412、RR-F209 | 一致：`SessionState::Failed` 全模块无写入点 |
| C-03 | RR-F401 | 一致：`ChartWriter::write` 丢 timing/templates |
| D-02 | RR-F419 | 一致：`render_us` 恒 0 |
| D-03 | RR-F417 | 一致：close 超预算后析构自旋 |
| S-01 | RR-F305 | 部分：F305 记三层重复，外部补充三份手工字段清单的具体漏项（见 F508） |
| S-02 | RR-F306、RR-F405 | 一致 |
| S-03 | RR-F316 | 一致：应用层无纪律 |
| D-10 | RR-F313、RR-F316 | 一致：门禁 app 侧只覆盖 6 个文件 |
| DOC-01 | RR-F105 | 部分：`formats/README.md` 行已改，`PACKED_CHART_FORMAT.md:3` 仍写“未实现” |
| DOC-05 | RR-F103、RR-F424 | 已修 |
| DOC-06 | RR-F121、RR-F423 | 已修 |
| DOC-08 | 文档治理批次 | 部分处置（MAP/元数据/证据头） |
| DOC-09 / A-09 | **本轮已处置** | ADR 0027「依赖方向」已登记 Judgement 边界 |

#### 8.2 本轮新核实并补登记

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F501 | GameplayOnly 分支不建 RuntimeSession，`valid()` 恒 false；`commit()` 不校验，测试只测 commit | `playback_session_prepared.cpp:109-111`；`playback_session_prepare.cpp:337-342`<br>原结论：已核实（S1） | 已核实 | 已修 | T-17 | 依据：§24 与 T-17；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：分别验证空、移后、错线程、内容和音频。所有者不符、过期和有效内容被 fence 拒绝各有对照，解除后原内容可提交。；决定依据：[阶段验收](acceptance.md) A-06，限已核对范围；改动修订：91e3bbd1；实际验证：rr_gameplay_only_accept、F501 active fence |
| RR-F502 | `componentMask()` 的 bit2 由 `requirements.empty()` 反推，检查条件恒假，双向校验不存在 | `packed_chart_tables_decoder_model.cpp:436`；`canonical_semantic_chart.hpp:156-157`<br>原结论：已核实（S2） | 已核实 | 已修 | T-13 | 依据：PACKED_CHART_FORMAT §7.1/REQ0 关系与 findings 原始缺陷；复核者：check-a、check-b（独立复核）；复核证据：check-a、check-b 独立复核结论（2026-12-05，结论由 lead 转达；复核目录未随本工作树提供），本单证据：out/review/stage-07-rr/rr-findings-fix-20261205T013000/SUMMARY.md；理由：Reader 改为用 wire ARCH mask 与 REQ0 双向比对（bit 缺/多均报 packed.requirements.component，且不落到 identity.mismatch）；gameplay 静态 chart 的 REQ0 为空、presence 由 GPR0 owner 掩码承担，故该路径保持既有 owner 校验；gameplay 静态 chart 的非空 REQ0 由 header counter gate 以 packed.header.invalid 拒绝，decoder 侧防御正常 decode 不可达（已补拒绝负例）；新增 bit 缺/多与零 REQ0 接受段；决定依据：T-13 验收卡与登记册原始缺陷定义；改动修订：未提交（工作树改动，基于 8cb43801，见证据目录 changes.diff）；实际验证：chart 43,466/238、contract 2,506/1、source 2,934/14；限制：无 wire/identity 改动 |
| RR-F503 | `normalizePresentationFrame` 仅测试调用；生产 renderer 另写一套，量化常量两份 | `presentation_extraction.cpp:163`；`presentation_renderer/src/draw_command.cpp:24,480`<br>原结论：已核实（S2） | 已核实 | 已处置 | T-06（既有合同范围内归一化；其余差异交 T-09 登记） | 依据：§24 与 T-06（既有合同范围内归一化；其余差异交 T-09 登记）；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-06 已在其现行合同边界内验证 normalizePresentationFrame 的 canonical opaque/transparent ordering 与失败清空，生产 renderer 仍保留独立 draw builder 和 depthQuantization=4096，登记为 T-09/Stage 8 残余。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：现行 active 合同只覆盖 snapshot/digest 范围内的归一化提取，生产 renderer 的独立 builder、depthQuantization=4096 与两份量化常量未获合同授权合并。责任 T-09/Stage 8，恢复需新合同或 owner 裁定并以实际 renderer pass/digest 对照证明，不扩大 T-06 延期。 |
| RR-F504 | `ConstructionBudget` 在节点循环内构造，预算是每节点而非整次调用 | `pattern_dfa_node.hpp:49-52`<br>原结论：已核实（S2） | 已核实 | 已修 | T-10/T-12 | 依据：§24 与 T-10/T-12；复核者：Lead（2026-12-16）；复核证据：[逐项核实](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)、[冻结矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)；理由：DFA 构造测量跨节点累计预算。超限只报告测量缺口，执行构造保持原语义。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；改动修订：`f62ef582`，受验源码 `e98ea2b9`；实际验证：F504 one DFA construction shares its budget across nodes |
| RR-F505 | `mapBeatToTick` 仅头文件与测试引用，生产零调用 | `timebase.cpp:707`<br>原结论：已核实（S2） | 已核实 | 已处置 | T-12 | 依据：§24 与 T-12；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)；理由：生产调用普查仍为零，mapBeatToTick 仅出现在头文件、定义与测试，T-12 明确将该旧入口保留并移交 R4，故按受控保留处置。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；核验边界：没有生产 consumer，去留属于 R4 的迁移与 ABI 条件，本轮不删除。恢复门槛是实际生产切换、消费者证据及 R4/owner 的退役批准，不能把零调用外推为可立即移除。；本轮直接迁移复核：2026-12-16，旧区间 Stop 与新单拍 Stop 语义不同；旧映射已移出运行库，仅由非安装的编译侧入口提供，保留 TT-04 等边界对照。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F506 | candidate 分支在 `content` 被使用前返回，`openConfiguredPlaybackSource` 二次调用，首次结果丢弃 | `player_app.cpp:171`、`:177-180` 对比 `:164-169`<br>原结论：已核实（S1） | 已核实 | 已修 | T-15 | 依据：RR-F506 的首次来源复用要求及 2026-12-15 owner 采纳的 2C。<br>复核者：Averroes 独立复核，Lead 技术验收（2026-12-15）。<br>复核证据：[T-15 进程复验](tasks/T-15.md#证据)与 `lead-f506-confirm-20261215-172459-612-*`。<br>理由：换包并核对 A/B 后才准许注入 R，首次载入与 Retry 均使用 A，F5 读取 B 后保持暂停。<br>决定依据：2C 的四项行为均有实测，5B 授权逐项技术验收。<br>改动修订：`9b438110` 的生成器及合法 B，配合当日工作树的单快照 CXC 解析、Host 身份观测和按键就绪握手。<br>实际验证：候选 Shared Debug 17/17、Static Debug 16/16。脚本收尾后各连续三次通过，完整身份 A/A/B，逻辑读取 1/1/2。Lead 从提交读回 B，确认与受验文件一致。适用范围限于具名载体与换包顺序。<br>历史复核记录（截至本次验收前）：依据：T-15 2026-12-14 R-08 当前解析单快照实现与 RR-F506 原始问题；复核者：Codex（2026-12-14）；复核证据：[机器摘要](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-rr-resume-evidence-summary.json)，f506-b/result.json、f506-b/cc.txt、f506-b/ld.txt、f506-b/packed.log、f506-b/detached.log、f506-b/no-packed.log、f506-check.py，以及 resume-target-01.log 中 8 个 rr_f506_* 具名用例 Passed；理由：f506-b/probe.exe 由当前 candidate-debug Player 对象与探针化 engine/cxc/src/cxc_package.cpp 链接，三例均带 --candidate-entry，带/不带 --gameplay-packed（含 absent 目标）均 rc=0、无 player.failure、probe.carrier.read 恰为 1；detached/no-packed 在首个 filesystem::readBoundedFile 后立即移走载体仍完成，说明首读快照被继续使用；未决条件：计数仅覆盖 cxc_package.cpp 的该逻辑读盘调用，不是 OS 打开数，未覆盖其它加载器、跨接口复用、并发 TOCTOU、Reload/Retry 计数、Release/平台与全矩阵，f506-a 的缺 assets schema 无效探针另保留，RR-F506 保持开放待 T-15/T-09 处置签署；核验边界：静态核对当前工作树（HEAD 17a3318a 加既有 diff）及既有日志，未构建、未重跑、未提交，不代替签署 |
| RR-F507 | 两个 `find_if` 结果未判 `end()` 即解引用；当前不可达 | `execution_kernel_impl_phases.cpp:80-86`<br>原结论：已核实（S1） | 已核实 | 已修 | T-10 | 依据：§24 与 T-10；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：资源投影、声明、租约与 contact 在解引用前检查。恢复缺失资源或所有者的快照失败，原会话可继续推进。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；改动修订：25b3d4e8；实际验证：Snapshot rejects a missing resource、Held leases cannot be preempted |
| RR-F508 | `unload()` 未清 `hostFence`、`acceptedHostControl`、`confirmedHostContext`、`executionMapping`、`tailTransition` | `playback_session.cpp:319-348`；`playback_session_internal.hpp:217,218,221,245,246`<br>原结论：已核实（S1） | 已核实 | 已修 | T-17 | 依据：§24 与 T-17；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：卸载清空内容状态，待完成的宿主控制身份保留至终态。Close 有无正常 fence 分别取证。；决定依据：[阶段验收](acceptance.md) A-06，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_session_unload_lifecycle、B5 suspended Close directs；核验边界：私有 framings 与 token 断言按 Static 范围记账。 |
| RR-F509 | `PreparedPlayback::State::owner` 为裸指针并在 materialize 时解引用，Session 先销毁即 UAF | `playback_session_internal.hpp:268`；`playback_session_prepared.cpp:36`<br>原结论：已核实（S1） | 已核实 | 已修 | T-17 | 依据：§24 与 T-17；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：准备对象先查所有者租约与身份。覆盖会话先销毁、租约提前失效和反序释放。；决定依据：[阶段验收](acceptance.md) A-06，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：rr_session_prepared_owner |
| RR-F510 | Judgement seek 有实现（`playback_session.hpp:348,352`，仅在 `CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE` 下编译），权威合同是 candidate：RPA 合同第 4 节、V2 Spec 的 Fact Ledger 重建段、V2 ABI 域 9。三份 historical 文档已于 2026-11-17 补路标、2026-11-22 订正语义指向；§3.19 只覆盖延迟承诺 | `docs/MAP.md` 路由表；ADR 0043、`api/GAMEPLAY_JUDGEMENT_ABI.md`、`formats/GAMEPLAY_JUDGEMENT_SPEC.md`<br>原结论：部分成立（无 active 合同属候选状态，路标已订正） | 已核实 | 已处置 | T-08/T-09 | 依据：§24 与 T-08 卡 2026-12-14 逐组静态复核；复核者：Codex（2026-12-14）；复核证据：[回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-t07-t08-static-review.md)，`playback_session.hpp:287,356-362,389`、`playback_session_gameplay_seek.cpp:13-29,254-269`、`experimental/gameplay_replay.hpp:36-44`、`engine/playback/CMakeLists.txt:99-142`、`contracts/runtime-timing.md:542,616`、`plan.md:322`、`acceptance.md:45`、`cmake/CuexisVersion.cmake:6-8` 与历史路由提交 `ce5b5588`；理由：Judgement seek 仍有候选实现与实验 facade，历史文档已指向候选权威，默认 SDK 未晋升，合同明确新 seek 延期且本阶段不发布，SDK API 0.10.0 与日期版本无实际过渡发布证据；恢复条件：实际过渡发布、替代入口稳定、宿主与独立安装消费者正反例、owner 对 D-19/D-24 晋升或退出的明确接受，恢复前保留新 seek 延期及获准后在 seekable source 范围完整映射反解、不可达报错、钳位平台取最早源位置的边界，不更改旧普通 seek 或 D-15 EOF/Stop；核验边界：仅静态核对当前工作树（HEAD 17a3318a 加既有 diff），未构建、未运行测试、未测试安装/导出/ABI、未提交；冻结复核：[e98ea2b9 复核记录](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)（A-07），T-08/T-09 保留候选 Judgment Seek 与现行普通 Seek 的分别处置。候选反解和旧回放拒绝用例不证明新实时 Seek 已获准入，按原合同恢复条件复核。；直接迁移复核：2026-12-16；复核者：Lead；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)；改动修订：`947ff704` 后工作树，文件 SHA-256 见验证矩阵；实际验证：五配置适用用例通过，范围见本页直接迁移复验进展；理由：按现有决定保留候选实验回放 Seek；普通实时玩法继续拒绝，未把自动化通过解释成正式准入。；决定依据：[直接迁移规则](acceptance.md#发布与迁移门禁)与已批准的产品范围 |

#### 8.3 外部条目核查覆盖

外部报告 59 条已全部核查：D/DOC 类 13 条见 8.4 的 D1，P/T/A 类 20 条见 8.4 的 D2；
其余 C/S 类与既有登记册的对应关系见 8.1/8.2。8.4 中的“部分成立”已按核查结果改写断言，
不得再按外部原文引用。

#### 8.4 分批核查结果（2026-11-17）

##### D1 批次：外部报告 D/DOC 类（13 条）

| 外部 | 判定 | 校正与证据 |
| --- | --- | --- |
| D-06 | 成立 | `player_app.cpp:91` 无保护使用 `getenv_s`；engine 侧同款均带 `_MSC_VER` + `std::getenv` 回退；Player 只在 windows preset 编译 |
| D-07 | 成立 | `capture_route.cpp:467-470` 按值返回整份 `pending_`；`execution_host_frame.cpp:130` 每帧 `take()`；积压放大仅在 `take()` 抛错中断 flush 时成立 |
| D-08 | 部分成立 | 文件 677 行、单函数 667 行（`session_worker_dispatch.cpp:9-675`）；`if constexpr` 41 个正确；`prepared.reset()` 是 **4 处**（429/491/606/647），不是 3 处 |
| D-09 | 成立 | 函数实际 `execution_kernel_restore.cpp:14-60`；`flattenLog` 仅 rpa 分支；118.64 MiB 出处是 R4 交接 `:100-101`，不在 CURRENT_STATUS |
| D-14 | 成立 | 第二份在 `gameplay_graph_render.cpp:292-297`，7 个字段逐项一致 |
| D-20 | 成立 | `activeChartJson` 全仓仅声明/写/清三处、`parameters` 无读；candidate 来源时 `chartJson` 为空 |
| D-24 | 成立 | `canonical_chart_loader.cpp:216` 校验编译后丢弃；`playback_session_prepare.cpp:294` 再编；migrator 216/430/534 三次均为校验后丢弃 |
| D-25 | **部分成立（关键修正）** | O(n²) 成立，位置 `cxt_v2_loader.cpp:240-249`（另 220-237 有第二处线性扫描）；但“40k 探针未覆盖 CXT 展开”**不成立**：`chart_capacity_probe.cpp:426-454` 的 `high-reuse-v1` 已是 `cxt-v2-source` + `groups=10000`；真实缺口是 `expand()` 耗时未计入 `measureProfile`（268-329） |
| D-26 | 成立 | 行号 124-127；`canonicalBytesIdentity` 裸 sha256、无域分隔与长度框 |
| DOC-02 | 部分成立 | 选项表实际 **6 行**（`PLAYER_APPLICATION.md:115-122`），不是 7；解析器 19 个 flag、缺 13 个两个数字正确 |
| DOC-03 | 成立 | 文档 `:104`（另 36 行需同改）；实际链是 `preparePlayerLoadBundle` → `adoptStartupLoad` |
| DOC-04 | 成立 | 文档 `:207` 写 `KeepChartTime`，代码是 `RestartAtZero`（`player_control.cpp:151-154`） |
| DOC-07 | 成立 | `MODULE_BOUNDARIES.md:5` 日期 2026-10-28；全文无 `execution_host` |

统计：成立 10 / 部分成立 3 / 不成立 0 / 无法核实 0。D1 的净产出是三条校正：D-25 的探针结论、
D-08 的计数、DOC-02 的表格行数。

##### D2 批次：外部报告 P/T/A 类（20 条）

| 外部 | 判定 | 校正与证据 |
| --- | --- | --- |
| P-01 | 成立 | `capture_route.cpp:467-470` 按值返回整份 `pending_`；`execution_host_frame.cpp:130` 每帧 `flush()`；判定侧 `input.cpp:264-265` 追加、仅 `input_mapping.cpp:195-197` 清空，积压随会话保活 |
| P-02 | 成立 | `execution_kernel_restore.cpp:14-57` 全量复制并 `flattenLog`；`NativeRecoveryPoint` 保活；118.64 MiB 是对照实验值，不是生产实测 |
| P-03 | **部分成立（与 D1 冲突，按 D1）** | O(n²) 成立（`cxt_v2_loader.cpp:220-237,238-250`）；但“40k 探针不含 CXT 展开”**不成立**——D2 只搜了 `tests/pd` 与 `tools/verification/execution_acceptance`，漏了 `tests/chart/chart_capacity_probe.cpp:426-454`（`high-reuse-v1` = `cxt-v2-source` + `groups=10000`）。真实缺口同 D-25：`expand()` 未计入 `measureProfile` |
| P-04 | 成立 | v4 路径 `chart_v4_loader.cpp:255-258` → `canonical_chart_loader.cpp:216` 编译后丢弃、prepare 再编；v1–v3 migrator 三次（216/430/534）。需区分 v4 不重复 |
| P-05 | 成立 | 冷 seek `execution_kernel_archive.cpp:215-280` 逐 record 重放，`recovery.cpp:63-82` 全量比较 → O(records×projection) |
| T-01 | 部分成立 | “0 个独立 case”不实：`tests/pd` 直接 include execution_host 头、至少 37 个 Catch2 case；`rg session_worker_dispatch tests` 为 0，677 行 dispatch 与 close 仍只有 `tests/rpa` 集成覆盖 |
| T-02 | **部分成立** | 只有 allocation observer 与 ETW 是 Windows 专用；`tests/pd` 门只要求 candidate+STATIC，Linux CI 的 `candidate-headless-debug` 也构建 baseline pd。外部“只在 Windows 跑”不成立 |
| T-03 | 成立 | `player_execution.cpp` 643 行，`runExecutionPlayer` 约 536 行，tests 0 命中 |
| T-04 | 成立 | GameplayOnly 无访问器用例；但“测试只验证 commit()”措辞不精确，还有 advance/query |
| T-05 | 部分成立 | `check_docs.py` 有窄口径契约检查（如 SDK API 只比对 BUILDING 的 find_package），但没有通用的选项/签名/启动流程一致性门禁 |
| A-01 | 成立 | 候选 47 / 公共 81 = 58.0%；测试是共用 `tests/playback` 按 tag 而非独立目录 |
| A-02 | 成立 | 5 条格式线均在树（Chart v1–v4 + v5 candidate、CXT v1/v2、Packed、CXC v1、Capsule/Graph） |
| A-03 | 成立 | 五个核心模块 >30,000 B 恰 14 个；前三 42,092 / 38,261 / 35,561 B。全仓口径不同（22 个），报告未写口径 |
| A-04 | 部分成立 | 81 个公共方法正确；`PlaybackSession::State` 是 44 个字段（25 生产 + 19 候选），不是“30 多个” |
| A-05 | 部分成立 | 计数精确（717 篇 127,323 行；代码 108,626 行）；“维护文档时间超过写代码”无仓库证据，属判断 |
| A-06 | 成立 | observer/ETW 平台限制、24 个 preset、hosted/本地差异均有据 |
| A-07 | 部分成立 | 版本门禁对全部 PR 生效、无 paths 过滤；但引用版本已过期，当前为 `26.11.16-1`（历史记录） |
| A-08 | 部分成立 | `OVERVIEW.md`（136 行）已是现成总览，“缺架构快照”过强；缺的是按阶段刷新（更新日期 2026-10-28） |
| A-09 | 不成立（已处置） | `MODULE_BOUNDARIES.md:18` 已有约束；ADR 0027 本轮已补 Judgement 边界句；`judgement/CMakeLists.txt:63-66` 仅链 core |
| A-10 | 无法核实 | 数字均可核（10.8 万/12.7 万/24 preset/4 workflow）；“单人产能配平台级验收”属人力判断，仓库无数据 |

统计：成立 11 / 部分成立 7 / 不成立 1 / 无法核实 1。净产出是四条校正：T-02 的平台范围、T-01 的用例数、
P-03 的探针覆盖（按 D1 裁定）、A-04/A-07/A-08 的计数与现状。

### 9. 修复清单（2026-11-17 核查后）

排序依据：后果是否不可逆或静默 → 触发条件是否可达 → 修复成本 → 能否不构建验证。
“需构建”指必须跑 CTest/构建才能确认修复；其余可先做静态审查与单测设计。

#### 9.1 第一批：数据正确性与挂死（P0，需构建）

| ID | 缺陷 | 触发 | 修复动作 | 验证 |
| --- | --- | --- | --- | --- |
| RR-F401 | `ChartWriter::write` 恒写 v3，丢 timing/templates | 任意保存 | 改名 `writeV3Projection` 或加目标版本参数；v4 显式报错 | v4 round-trip 测试 |
| RR-F501 | GameplayOnly 被 `valid()` 判无效 | `prepareGameplayLoad` 后读访问器 | `valid()` 增加 `gameplayContent` 条件 | GameplayOnly 访问器测试 |
| RR-F506 | `openConfiguredPlaybackSource` 调两次 | candidate 执行路径 | 复用第 171 行已解析的 `content` | 读盘计数测试 |
| RR-F508 | `unload()` 漏清 5 个候选字段 | unload → commit | 引入 `CandidateState::reset()`，三处共用 | 跨 unload 状态泄漏测试 |
| RR-F509 | `PreparedPlayback::State::owner` 裸指针 | Session 先于 Prepared 销毁 | 改 `weak_ptr`/generation 校验 | 生命周期测试 |
| RR-F507 | `find_if` 未判 `end()` | 资源表不同步（当前不可达） | 两处补 `end()` 检查 | 单元测试（构造缺失资源） |
| RR-F417 | Close 超预算后析构自旋 | Close 首次超预算 | 析构加上限与放弃策略 | 假时钟 close 测试 |

#### 9.2 第二批：假保证与死分支（P1，部分需构建）

| ID | 缺陷 | 修复动作 | 验证 |
| --- | --- | --- | --- |
| RR-F428 | close 后 `rebuild()` 假成功 | `rebuild`/`resize` 统一拒绝 closed；OpenGL 后端在 context 已销毁时返回错误 | renderer 单测 + 假后端 |
| RR-F427 | `detachCandidate` 无 owner 校验 | 首行 `if (!owner.isCurrent()) return/terminate`，与 `activate/discard` 一致 | 跨线程析构测试（debug） |
| RR-F429 | 注释承诺泄漏日志，实现静默 | 在 close 的 not-main-thread 分支补 `logWarning`，或删注释 | 日志断言 |
| RR-F430 | `HostClock::snapshot` 返回陈旧样本 | 注释写明 stale 语义，或返回带版本/optional | 并发失败注入测试 |
| RR-F434 | `version_unsupported` 不可达 | 删除分支或补越界版本测试 | 单测 |
| RR-F435 | 无 World 会话仍置 `Ready` | `:422` 区分 gameplay-only 状态；文档说明 World 帧管线限制 | feasibility 单测 |
| RR-F432 | assembler 不用 `effectiveLimits` | `:32` 改用 `packed::limits_detail::effectiveLimits(limits)` | 放宽上限测试 |
| RR-F431 | 预算超限继续解析 | 超限立即返回或截断循环 | 生成 40k+ clip fixture |
| RR-F433 | `discardedFields` 恒空 | 至少记录 v3 `templates` 的丢弃 | migrator 报告测试 |
| RR-F436 | 借出指针无生命周期强制 | 改按值返回或带租约 token | 借用逃逸测试 |
| RR-F437 | 5 个 const 观察函数仅 Debug 断言 | Release 下返回错误/空值，或写入契约 | Release 构建测试 |
| RR-F438 | `noexcept` + 分配型 `Error` | 契约写明 OOM=terminate，或改不分配错误码 | 契约评审（无需构建） |

#### 9.3 第三批：文档与契约（P2）

DOC-02、DOC-03、DOC-04、DOC-07 已于 2026-11-17 本轮修复（选项表补到 19 项、启动链改为
`preparePlayerLoadBundle` → `adoptStartupLoad`、R 键改为 `RestartAtZero`、模块边界补
`cuexis_execution_host` 行与依赖原则）。剩余 P2 项：RR-F104（MATERIAL_SHADER 已修）、
35 条版本字面量漂移、RR-F510（Judgement seek 无 active 权威入口，待契约决策）。

### 10. 工具链审计（2026-11-17）

覆盖 `tools/` 120 个脚本（5 个无上下文子代理）。核心结论：**不能按“目录搬迁”整理**。
R4 / PD-5 套件的相对路径已进入验收哈希账本（`binding.py:73`、六处 `prepare_*` 的 glob、
`etw_safety` 封包按文件哈希），搬目录会让历史验收记录永久失配。整理改为
“**原位冻结 + 修门禁 + 登记报告来源**”。

#### 10.1 新发现（已核实）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F511 | `execution_acceptance` 的 22 个测试注册为 CTest，但整块被默认 OFF 的 `CUEXIS_ENABLE_CHART_V5_CANDIDATE` 包住；CI 的 `debug`/`release` 不打开，预推送只跑 `debug`/`release` → 实际生效数为 **0**；而 `tools/README.md` 又把它标为“冻结证据工具，不进 CI” | `tests/pd/CMakeLists.txt:54-58`；`CMakeLists.txt:44-45`；`CMakePresets.json`<br>原结论：已修（owner 2026-11-17 决定移除注册；复现改用人工 `unittest discover`） | 已核实 | 已处置 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：已按 owner 决定移除 execution_acceptance 的零生效 CTest 注册，保留原位证据套件并改用 unittest discover 人工复现。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；核验边界：旧注册退出，保留人工发现入口。未执行正式容量探针。 |
| RR-F512 | candidate preset 的测试过滤为 `[Cc]andidate\|reference_host`，`cuexis_gameplay_assembler_cli` 与 `cuexis_gameplay_installed_consumer` 的名字不匹配 → 候选构建里也不跑 | `CMakePresets.json:527-555`<br>原结论：已修（三个 candidate preset 的过滤加入 `assembler_cli\|installed_consumer`） | 已核实 | 已修 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：三个 candidate 测试预设的过滤已补 assembler_cli 与 installed_consumer，两个游戏化候选用例可被选中。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：cuexis_gameplay_assembler_cli；核验边界：本轮候选全量未加过滤。预设筛选单独核对。 |
| RR-F513 | `cuexis_asset_importer_tool_tests` 需要 `DEVELOPER_TOOLS` + `SHADER_TOOLS`，但 hosted shader-tools preset 显式 `DEVELOPER_TOOLS=OFF` → 仅本地可达；BUILDING 漏写该前提 | `tools/CMakeLists.txt`；`CMakeLists.txt:173`；shader-tools presets；`BUILDING.md:139-140`<br>原结论：已修（顶层与 `tools/CMakeLists.txt` 改为 `SHADER_TOOLS` 单独可进；importer 测试随 preset 可达） | 已核实 | 已处置 | T-04 | 依据：§24 与 T-04；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)；理由：顶层和 tools 子目录已改为 SHADER_TOOLS 单独可达，shader-tools 配置会构建 importer 并注册其 CTest。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；核验边界：历史工具审查已记录接线修订。本轮五配置均未开启 shader tools，T-04 在工具链启用车道复验 importer，不计为本轮实跑。 |
| RR-F514 | 生成 `schemas/candidate/*.schema.json` 合同产物，但无生成器新鲜度检查 | `tools/gameplay/gameplay_assembler/generate_author_schema.py`<br>原结论：已修（新增 `--check` 并接入预推送） | 已核实 | 已修 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：生成器新增 --check 逐字节比较两份候选 schema，并已接入预推送 Quick Checks。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：generate_author_schema.py --check；核验边界：检查两份生成产物的当前字节。 |
| RR-F515 | README 只登记 Python 门禁；C++ 门禁 target（cxc/chart/media/gameplay）未登记，`cuexis_gameplay_assemble` 也不在 BUILDING 的 target 清单 | `tools/README.md`；`BUILDING.md:52-59`<br>原结论：已修（README 重写并补 C++ target） | 已核实 | 已修 | T-18 | 依据：原字段与 §22 历史处置；复核者：Codex-G02（2026-11-23）；复核证据：[工具职责](../../../../tools/README.md)、[构建指南](../../../guides/BUILDING.md)（当前正文与 ca5 已提交对应段）；理由：C++ 门禁 target 和候选 assembler 已登记；只恢复工具文档遗漏的订正；决定依据：§22 既有文档处置与原字段记录；实际验证：当前/ca5 工具 target 登记与 BUILDING 候选前提断言通过；改动修订：ca5cbb9121b015ae0b3b5d681610ca94dac78184（包含原文档订正的已提交快照） |
| RR-F516 | 无测试、无 `docs/` 引用、只服务已关闭的 C2 候选 → 唯一 archive 候选 | `tools/verification/playback_performance/compare_read_candidates.py`<br>原结论：已归档到 `tools/archive/verification/playback_performance/`（2026-11-17） | 已核实 | 已处置 | T-09（核原处置及缺失证据，按实际结果具名交接） | 依据：§24 与 T-09（核原处置及缺失证据，按实际结果具名交接）；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)；理由：compare_read_candidates.py 已迁入 tools/archive，归档索引记录原路径与 C2 关闭理由，现行工具、CMake 与 CTest 无调用。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；核验边界：历史 manifest 仍保留原路径，归档脚本不恢复执行，责任 T-09，恢复门槛：仅在新立项、owner 授权且提供可复现输入时恢复调用。 |
| RR-F517 | 文件头无“复现哪份报告”；两处硬编码本机 VS/vcpkg 路径，违反 `tools/README.md` 自有规则 | R4 套件 14 个归档文件；`audit_layout.py`、`build.py`<br>原结论：已修（14 个文件加复现映射头；`--vcvars/--vcpkg` 改为参数或环境变量） | 已核实 | 已修 | T-09（核原处置及缺失证据，按实际结果具名交接） | 依据：§24 与 T-09（核原处置及缺失证据，按实际结果具名交接）；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：14 个 R4 维护脚本均有 Reproduction mapping 头，build.py 的 vcvars/vcpkg 与 audit_layout.py 的 vcvars 已改为参数或环境变量。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：14 个复现头、构建路径来源与 R4 自测 124 项；核验边界：保留原位工具，本轮未重放正式工作负载。 |
| RR-F518 | CI 的 `documentation-contracts` 只跑 `check_docs.py`、`update_version.py --check`、`gnu_asset_mirror_tests.py`，**不跑** `check_docs_facts.py`；生成块却写“`--check` 会在 CI/预推送校验” | `linux-quality.yml:279-282`；`gen_docs_map.py:208`<br>原结论：已修（CI 加跑 `check_docs_facts.py`；生成文案改为“由 `check_docs_facts.py` 在预推送校验”） | 已核实 | 已处置 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)；理由：Linux documentation-contracts 已执行 check_docs_facts.py，生成块文案改为由 check_docs_facts.py 在预推送校验。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；核验边界：静态核对 linux-quality.yml，并在本机运行文档事实检查。没有触发远端任务。 |
| RR-F519 | 三个活门禁的回归测试没有任何 CI/CTest/预推送入口，只能人工运行；其中 section 测试已因 stage-07 迁移漂移出 11 个失败 | `check_docs_{status,target,section}_contract_tests.py`<br>原结论：已修（接入预推送 Quick；section 测试路径同步 `completed/stage-07`） | 已核实 | 已修 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：三项契约回归已同时接入预推送 Quick 与 Linux 文档 CI，section 固定路径已改为 completed/stage-07。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：状态、目标和章节三套文档合同自测 8、2、19 项；核验边界：本地实跑，CI 只核对接线。 |
| RR-F520 | 生成器把 `executionProfile` 写成单个 `const`，但已提交 schema 与合同允许 `gameplay.execution.t4-k4.rpa.v1`；直接重新生成会删掉该 enum（真实漂移，被新加的 `--check` 首次运行抓到） | `generate_author_schema.py:91`；`schemas/candidate/*.schema.json`；`execution-coordination.md:12`<br>原结论：已修（生成器改为两项 enum；`--check` 进预推送） | 已核实 | 已修 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：生成器 executionProfile 已改为 t4-k4.v1/rpa.v1 两项 enum，两份生成 schema 与 execution-coordination 合同一致。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：generate_author_schema.py --check；核验边界：只验证在役生成器和产物。 |

#### 10.2 分类统计

| 套件 | keep-gate | keep-maintainer | archive | delete-candidate |
| --- | --- | --- | --- | --- |
| `execution_acceptance`（50） | 22 | 14 | 14 | 0 |
| `playback_performance`（37 py） | 19 | 17 | 1 | 0 |
| `cxc`/`chart`/`gameplay`/`shader`/`media`（54） | 51 | 3 | 0 | 0 |

“delete-candidate”为 0 的直接原因：每个脚本都至少被一份证据报告按路径引用；但引用不等于需要，
真正可退役的是 `compare_read_candidates.py`（RR-F516）。

### 11. S-06 / S-07 独立核查（2026-11-17）

两个无上下文子代理只读核查外部报告的两条架构断言。结论均为**部分成立**。

#### 11.1 S-06 “Chart 有五种表示”

- 被点名的 5 个类型全部存在，定义集中在 `engine/chart/include/cuexis/chart/`；`ChartRuntime`
  是编译结果、`CanonicalSemanticChart` 是另一输入族的语义图，职责对得上。
- “五种”是低估：实际 **7 个内容型表示**（另有 `ResolvedChartDocument`、`CandidateRuntimeArtifact`）、
  **6 个载体**（`PrepareArtifact` 同时持有 ChartDocument/v4 源/v4 解析产物）、**3 类物理编码**。
- 五者不是一条流水线：**三条输入族**（v1–v3 JSON / v4 JSON / Packed-CXT-candidate）共用
  `ChartDocument` 与 `ChartRuntime` 两个节点。
- “容易漏转”有实证：v4→v3 投影逻辑写了两份（`chart_v4_loader_projection.cpp:197-201` 与
  `chart_v4_resolver_patching.cpp:256-260`）；`ChartWriter::write` 丢 timing/templates/behavior tracks
  （RR-F401）。
- 文档缺口：**没有**“表示与转换点”表；`CHART_V4_FORMAT.md:36-49` 用占位名
  `SourceChartDocument`；`PACKED_CHART_FORMAT.md:68-80` 列出的 `semanticVersion` /
  `behaviorDefinitions` 等字段在 `canonical_semantic_chart.hpp:180-188` 不存在。
- 处置：新增“Chart 表示与转换点”表（文档）；F401 仍按 §9 P0 修代码。

#### 11.2 S-07 “只加不减”

- 四个对象都还在：`cuexis_render`、Chart v1/v2/v3 wire、Packed（CXPk5 rev1）、旧 loader。
- “Stage 7 没有删除任何模块”**成立**：模块级 0 删除/合并，反而新增 3 个
  （judgement、gameplay_packed、execution_host）。
- 但“只有加”不准确：代码路径删除 19 个文件（6 个真删、13 个拆分替换），另有 15 个文件跨模块
  搬到 `app/execution_host`。
- 把 `render` 当遗留物是误判：它是生产 ECS 数据面（runtime/playback/opengl/player 都链接）；
  真正零生产消费者的是 `engine/particles`（空壳）与 `cuexis_debug`（仅测试）。
- “没有删除清单”成立；但限制不是散注释，而是 **ADR 0041** 的明确决策（Chart v1–v3 保留、
  `RenderFrame` 标 legacy 暂不删）。
- 处置：阶段收尾把“删除/合并清单”列为交付物（文档政策）；空壳与测试专用模块登记为清理候选。

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F521 | 空 INTERFACE 库，`engine/CMakeLists.txt` 从不 `add_subdirectory` | `engine/particles/`（仅 `CMakeLists.txt:1-3`）<br>原结论：已修（2026-11-17 删除目录；无构建引用） | 已核实 | 已修 | T-07 | 依据：§24 与 T-07；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：engine/particles 已删除，当前引擎子目录接线和活动目标表均无 particles/cuexis_particles。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：源码目录、引擎子目录声明及当前目标表核对；核验边界：按 T-07 已执行的空目标清理核对。 |
| RR-F522 | 唯一链接方是 `cuexis_debug_tests`；`DebugDraw` 生产 0 引用 | `engine/debug/`（87 行）<br>原结论：已处置（保留并标 test-only；模块删除不在 D-05 的 R1/R5/R6 范围，另行评估） | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：cuexis_debug 保留为测试专用库，CMake 与 BUILDING 明确仅 cuexis_debug_tests 链接，生产目标不消费。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：生产零引用但模块仍保留，责任 T-07 与后续清理评估，恢复门槛：owner 明确批准删除并迁移或退役两个 DebugDraw 用例，否则维持 test-only。 |

## 第二部分 候选设计与文档问题（未实施）

本部分登记尚未实施的新设计、候选合同、任务卡与文档描述问题。任何条目都不表示产品已完成、已发布或已获派单授权。

## 17. 候选设计缺陷（未实施）

本节登记尚未实施的新设计与候选合同缺陷。输入为四组只读诊断（主干计划、三份候选合同、任务卡与验收、索引与交叉引用）与主代理原文复核。缺陷清单见 §17.1，逐条方案见 §17.2；口径与定义冲突（RR-F530–RR-F532）见 §18，方案层与门禁覆盖（RR-F533–RR-F538）见 §19，文档描述层待办见 §20，本轮撤回与核对见 §21。本节各项由主代理读原文核对，owner 复核另行记录。本节不是修复声明，不改变 D-05、合同语义、任务图或实施授权；每条处置须 owner 裁定。

### 17.1 缺陷清单（RR-F523–RR-F529）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F523 | 原严重度：P1<br>保存丢数据（RR-F401）在 §9.1 有修法，两个常量诊断字段（RR-F419/F420）只在 §7.1 登记；三项在 T-01–T-16 中均无明文承接。计划自述"未开始修复"，阶段目标第 3 条只能靠"显式登记"兜底。P0 数据丢失因此不在本阶段任何验收口径内<br>原结论：成立 | 本节 §9.1、[计划](plan.md) §6 任务索引、[计划](plan.md#历史进展快照2026-11-17) | 已核实 | 已处置 | T-06/T-14/T-16/T-09 | 依据：§24 与 T-06/T-14/T-16/T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：F401 由 T-16 负责，F419 由 T-06 核验，F420 由 T-14 按已接受方案核对来源与计数。；决定依据：[阶段验收](acceptance.md) A-05，限已核对范围 |
| RR-F524 | 原严重度：P1<br>旧渲染入口退出要求"历史安装面"证据、仓外宿主验证与至少一个实际发布的过渡版本，而附页自述历史安装面尚未核实、计划明确本阶段不发布。三条合起来使 `RenderFrame`／`renderFrame` 在可预见路径上无法退出，"逐项替代并按门禁退出"退化为永久保留<br>原结论：成立 | [附页](architecture-design.md) §6 D-25、[验收](acceptance.md) §发布与迁移门禁、[计划](plan.md) §13 | 已核实 | 已处置 | T-08/T-09 | 依据：§24 与 T-08/T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：本轮核验安装面、替代接线与在役消费。受保护渲染接口尚未获准退出。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；核验边界：退役由接口维护者按 D-19 分组补实际发布、稳定替代、消费与 ABI 证据并申请批准。；本轮直接迁移复核：2026-12-16，启动清屏已迁移；旧渲染入口在本轮移除，历史兼容期不再作为个人工程前置。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F525 | 原严重度：P1<br>三处等待型规则（必要参与方确认、安全续局"最终"判定、设备就绪）都只写"条件成立才继续"，全文无"超时/放弃"表述；唯一时间界是向量 P4-03 的"位置未知 500 ms 内零推进"。规则只能从测试反推，实现会各写魔数<br>原结论：部分成立 | [计划](plan.md) §4 D-09、[附页](architecture-design.md) §6 D-12／D-13、[呈现合同](contracts/render-player-writer.md) 向量 P4-03 | 已核实 | 已处置 | T-14/T-15 | 依据：§24 与 T-14/T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：等待期限属于 Player。短、长、无限等待下分别核对退出与 Retry，另核对冻结恢复和 ACK 失败的已封存前缀。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围 |
| RR-F526 | 原严重度：P1<br>误差定义为 `observationTick − target`，而输入补偿、设备校正与谱面 offset 在会话换算链上应用，尾段分支还写明"输入和显示偏移各在分支转换时应用一次"；正文未说 `observationTick` 是校正前还是校正后。补偿方向一变，Early／Exact／Late 的分布整体平移<br>原结论：成立 | [运行合同](contracts/runtime-timing.md) §事件与成绩、[附页](architecture-design.md) §6 D-21、[呈现合同](contracts/render-player-writer.md) 尾段分支 | 已核实 | 已处置 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：以校正后的 observationTick 减去目标 Tick，时钟映射承担输入校正与谱面 offset。独立复核有符号等级与时间换算。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围 |
| RR-F527 | 原严重度：P2<br>D-06／D-09／D-10 把普通播放与实机游玩收进一条执行线，D-14 自动续播、D-15 双事实结束、D-22／D-24 判定接入又按"用途"分叉，共四处；设计没有显式的"判定活跃"状态，合并后用途成为隐式条件<br>原结论：部分成立 | [附页](architecture-design.md) §2、§6 D-14／D-15、[运行合同](contracts/runtime-timing.md) 判定接入 | 已核实 | 已处置 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：普通控制器从已装配的 gameplay_ 取得本局判定状态。候选宿主仅在显式配置通过后接入实时输入，按本局结清和交付状态封口。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：D-09 按会话绑定判定，未要求新增同义布尔量。T-14 的显式测试循环仍限 S2 已准范围。 |
| RR-F528 | 原严重度：P2<br>跨局保留当前内容与健康音频，Reload 要求 A、B 并存且明令"禁止提前卸载 A 来腾空间"。owner 接受该开销但无上界，计划又明确不做预算测量，验收矩阵无内存项，只剩"资源不足即失败"兜底<br>原结论：成立 | [附页](architecture-design.md) §6 D-13／D-15（续议）、本文 §4 | 已核实 | 已处置 | T-15 | 依据：§24 与 T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)、[已接受范围](acceptance.md#延后记录)；理由：A 与 B 切换期间的峰值只作观察。资源不足不提前释放 A，未设正式峰值预算。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；核验边界：3C 的正式容量范围由 Stage 7.5 GE-R 标定 A/B 并存峰值，Stage 8 在准入前验证。换包用例不测容量。 |
| RR-F529 | 原严重度：P2<br>附页写"不裁定无音轨自然终点"，同一合同已给出完整计算规则（连续行为取末点、无限绑定须显式 Stop、空内容尾为零）。两页对同一问题给出相反状态，读者无法判断是否已定<br>原结论：成立 | [附页](architecture-design.md) §6 候选规则参考、[呈现合同](contracts/render-player-writer.md) 无音轨终点 | 已核实 | 已修 | T-14 | 依据：§24 与 T-14；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：无音轨按有效绑定的有限表现尾与本局判定结清收尾。空、静态和无穷内容按呈现合同区分。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围；改动修订：3bdf70fd、8fc82e91、c97f656d、8b1d8a39；实际验证：t14_realtime_owner_silent_end_waits、rr_player_realtime_positive_silent_natural |

### 17.2 候选完善方案（待审）

方案按最小改动与独立采用边界给出，互斥项各自列出；推荐只表示派单顺序建议，不代表已接受。

**RR-F523（P0 无卡承接）**

- **方案 A**：并入 T-03。修法与合同/诊断收敛同批，代价是代码修复落进文档批次，正反证据不可分离。
- **方案 B**：新增 T-17「P0 数据保留修复」，写域为 `engine/chart/src/chart_writer.cpp` 与对应图表测试，排在 T-03 之后、T-07 之前。代价是任务图与调度变更，须按 §4 范围变更登记。
- **方案 C**：延后至 Stage 7.5，A-05 登记归属、恢复门槛与 owner 接受记录，阶段目标第 3 条改为"静默失败已显式登记"。
- 推荐 B；owner 不扩任务图时选 C。A 不建议，因为代码修复与合同裁定共用一批会让 A-02／A-03 的判定互相牵连。

**RR-F524（退役门禁不可满足）**

- **方案 A**：把判据换成源码消费裁定，由 owner 认定该入口历史发布仅支持源码消费，安装宿主门禁记"不适用"，保留版本目标与迁移说明后按 ADR 0041 退出。风险是以裁定替代证据。
- **方案 B**：本阶段不裁定退出。A-04 只核兼容新增、迁移与过渡发布计划，删去"核验旧声明与符号退出"，退出移交 Stage 14 与稳定 C ABI 一并处理。风险是该入口长期保留。
- **方案 C**：先做一次仓外宿主取证尝试，不可得时由 owner 按 D-04 例外程序裁定。
- 推荐 B 作为阶段口径、A 作为后续裁定路径；C 只在确需本阶段退出时启用，因为取证本身依赖发布。

**RR-F525（等待态活性）**

- **方案 A**：统一无时限，只允许用户显式退出或故障报告，向量 P4-03 的 500 ms 改为"不设界限"。
- **方案 B**：统一 observation deadline，把 500 ms 上升为规则，超时转为独立暂停原因并给出可重试诊断。
- **方案 C**：分层。设备接入有界且可重试，运行期设备事实无界但必须可退出。
- 推荐 C。设备接入失败有明确重试动作，运行期事实超时无法自动推断安全，强行设界会改变计分责任。无论选哪条，界限或"不设界限"都要写进 D-12／D-13 正文并与向量对齐。

**RR-F526（误差与输入补偿）**

- **方案 A**：`observationTick` 定义为会话换算后、含输入补偿的观测 tick，显示提前不参与判定；误差、Exact 与方向在同一域比较。
- **方案 B**：观测保持原始，把补偿加到目标侧，效果等价但换算分散在两处。
- **方案 C**：引入独立"判定时间域"，所有窗口与误差在编译成品域计算，设备补偿只影响播放时刻。
- 推荐 A，它与 D-21"会话校正不改逻辑谱面时刻"一致，且只需一句定义加一处向量。该条影响成绩可观测值，须 owner 确认后写入合同。

**RR-F527（按用途分叉）**

- **方案 A**：会话状态机引入显式 `judgementActive`，由启动显式请求与内容能力共同决定，四处规则都以该状态为条件。
- **方案 B**：保留用途参数，在合同里列出启动、暂停恢复、结束、交付四处的分叉条件表，作为合并前的过渡。
- **方案 C**：不建模，靠向量覆盖两条路径，待 D-10 合并时再收敛。
- 推荐 A，B 可作为 A 落地前的过渡；C 会把隐式条件留到合并当天。

**RR-F528（跨局内存峰值）**

- **方案 A**：设预算上限（按内容规模倍数），超限先释放 A 的可重解码音频。代价是要改"禁止提前卸载"，触碰已接受边界。
- **方案 B**：不设预算，验收增加峰值观测（只记录不设阈），数据交给 Stage 7.5 的 GE-R 统一定预算。
- **方案 C**：允许在 B 资源已分配、切换前释放 A 的可重建资源，保留不可变内容。
- 推荐 B，A 留给 GE-R；C 会改变 D-13 的失败原子性，不建议在本阶段做。

**RR-F529（无音轨终点状态相反）**

- **方案 A**：附页改为"已由合同裁定"并链到合同小节。
- **方案 B**：合同标注"代理技术推荐、未获 owner 逐字接受"，附页保留未决。
- **方案 C**：把它提为 D-26，取得 owner 接受后两页同步。
- 推荐 C；至少执行 A，否则读者会把已定规则当成未决项。

### 17.3 处置（2026-11-22）

本轮按最小改法落地，只改文档与卡片措辞，未改实现、wire、接受集或诊断码。事实订正一处：§9.1 只为 RR-F401 写了修法，RR-F419/F420 只在 §7.1 登记；F420 与 PD-4 的既定语义冲突，不按假实现排修。

| ID | 采用改法 | 落点 | 状态 |
| --- | --- | --- | --- |
| RR-F523 | RR-F419 排入 T-06 验收（首帧非零、后续帧非负，并说明 0 的含义变化）；RR-F401 由 T-16 承接并在 T-09 记具名延后；RR-F420 语义待定（计数精度读法 vs 保守恒 false），待 owner 裁定 | `tasks/T-06`、`T-16`、`T-09` | F419 已排，F401 待 T-16 采用，F420 待裁 |
| RR-F524 | A-04 限定为兼容新增、迁移计划与目标版本；退役核验随稳定 C ABI 归 Stage 14 | `acceptance.md` 发布与迁移门禁 | 已落地 |
| RR-F525 | 附页 D-09 补等待态无自动超时，点名 D-12、D-13 与 P4-03；呈现合同 P4-03 加观测窗口说明 | `architecture-design.md` D-09、`render-player-writer.md` P4-03 | 待 owner 复核 |
| RR-F526 | 误差定义处回指 Playback 时钟的 observationTick 换算 | `runtime-timing.md` 事件与成绩 | 已落地 |
| RR-F527 | D-09 命名显式判定活跃状态，四处分支只读它 | `architecture-design.md` D-09 | 已落地 |
| RR-F528 | 峰值内存只在 T-15 P4-02 记观测（只记录不设阈，预算归 Stage 7.5 GE-R）；D-13 正文不改 | `tasks/T-15` | 已落地，预算待 Stage 7.5 |
| RR-F529 | 附页改为候选规则见合同、本段不另作裁定 | `architecture-design.md` §6 | 已落地 |

待 owner 追认的三处：等待态不设超时（F525）、判定活跃命名（F527）、峰值只观测不设阈（F528）。其余为回指或状态订正，不改语义。

承接点名（2026-11-22）：T-04 点名 RR-F208/F214，T-06 点名 RR-F135/F508/F420，T-12 点名 RR-F505，T-13 点名 RR-F432/F502，T-15 点名 RR-F418/F506/F142，T-16 点名 RR-F401/F433/F402；T-17 单独立项承接 RR-F501/F508/F509（未启动实施）；RR-F001/F002/F103/F105/F113/F121 已在本轮复核后标为已修，RR-F522 的"留待 RR-3"改为按 D-05 范围另行评估。

## 18. 口径与定义冲突（未实施设计）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F530 | 原严重度：P1<br>计划写"候选表示未实施、未发布"，ADR 写"已有 candidate 实施、未发行"，代码里 `app/player/src/execution_host_frame.cpp`、`engine/playback/src/playback_session_realtime.cpp` 即该批实施；16 张卡又用同一词表示"不进本阶段派单"<br>原结论：成立 | [计划](plan.md) §4 排期与实施状态、[ADR 0046](../../../adr/0046-realtime-playback-coordination.md) | 已核实 | 已处置 | T-07 | 依据：§24 与 T-07；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：候选已在显式配置实施，尚未发行。正式支持表为空时，正式入口须拒绝未准内容。；决定依据：[阶段验收](acceptance.md) A-05，限已核对范围 |
| RR-F531 | 原严重度：P1<br>旧 API 分组迁移规则在六处各写一遍，作用范围不同：计划只限 T-06／T-08，验收与运行合同推广到全部旧 API 组；且都与"本阶段不发布"并存<br>原结论：成立 | [附页](architecture-design.md) D-19、[计划](plan.md) §4 兼容窗口、[验收](acceptance.md) 发布与迁移门禁、[运行合同](contracts/runtime-timing.md)、[呈现合同](contracts/render-player-writer.md)、[方案导读](simplification-proposal.md) | 已核实 | 已处置 | T-08/T-09 | 依据：§24 与 T-08/T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：所有公共组采用 D-19 分组退出，当前构建、安装与实际退役的门槛分开。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；核验边界：T-08 所属维护者于实际发布后补齐证据，保留 F210、F408 等原始开放项。；本轮直接迁移复核：2026-12-16，D-19 采用仓内消费者直接迁移；安装验证与 SDK 发布决定分别记录。见[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。 |
| RR-F532 | 原严重度：P2<br>合同已写基线"当前 R 是 Reload"并闭合 D-13 的目标 R=Retry，但未说明这属已发布输入契约变更、需同步哪几页；现行为文档与源码仍是 R=Reload<br>原结论：部分成立 | [呈现合同](contracts/render-player-writer.md) 命令与启动、`docs/architecture/PLAYER_APPLICATION.md` | 已核实 | 已处置 | T-07/T-15 | 依据：§24 与 T-07/T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：普通命令表和架构页统一 R 重开、F5 重载，来源替换后分别使用 A 和 B。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围 |

处置建议：RR-F530 与 RR-F531 待 owner 定口径后统一改写并回填本节；RR-F532 由 owner 决定是否按契约变更排入 T-15 并同步应用文档。

## 19. 方案层与门禁覆盖（未实施设计）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F533 | 原严重度：P2<br>约定禁表内写状态、计划称候选波次不占排期、检查器强制四列，三者叠在一起使 active 的 1–8 波与 candidate 的 9–15 波混排且无法标注，读者会按表派候选卡<br>原结论：成立 | [HANDOFF](../../../HANDOFF.md) Plan 拆分约定、[计划](plan.md) §4、[调度](schedule.md)、`tools/verification/check_plan_schedule.py` | 已核实 | 已处置 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：任务表区分现行、候选和已完成卡。检查器验证跨状态依赖和波次。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；核验边界：schedule.md 与 test_check_plan_schedule.py |
| RR-F534 | 原严重度：P2<br>同一页既写 `out/` 不能作为唯一可取得的通过证据，又把四组审查的"最终封存"指向 `out/review/stage-07-rr/T-01/final-20261122/`；独立 checkout 或清理构建目录后 A-01 证据不可取得<br>原结论：成立 | [验收](acceptance.md) 证据清单 | 已核实 | 已处置 | T-01/T-09 | 依据：§24 与 T-01/T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[设计审查清单](acceptance.md#证据清单)；理由：验收清单改指随仓设计审查、修订报告和限范围回执。；决定依据：[阶段验收](acceptance.md) A-01，限已核对范围；核验边界：T-01 的四组原始封存目录在本工作区缺失。保留证据边界，未重建原件。 |
| RR-F535 | 原严重度：P2<br>A-02–A-05 的接受者列写"CI 验证可机械项"，但矩阵与 T-09 都没有机械项清单；A-N 明确不证明产品完成、不允许开工，实际不裁定任何对象<br>原结论：成立 | [验收](acceptance.md) 阶段验收矩阵 | 已核实 | 已处置 | T-09 | 依据：§24 与 T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：验收清单列明 Writer、迁移器和 worker 的命令、期望及范围，结果按 A-09 索引。；决定依据：[阶段验收](acceptance.md) A-09，限已核对范围 |
| RR-F536 | 原严重度：P3<br>长期文档结构约定写在滚动交接页，而规则已落地为 `tasks/`、`schedule.md` 与检查器；下一次交接改写时无人维护该规则<br>原结论：成立 | [HANDOFF](../../../HANDOFF.md) Plan 文档拆分 | 已核实 | 已处置 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：文档结构、卡目录和调度规则由文档政策及检查器维护。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；核验边界：docs/DOCUMENTATION_POLICY.md、schedule.md、test_check_docs_governance.py |
| RR-F537 | 原严重度：P2<br>合同 id 三种写法、运行合同缺"更新日期"、附页 11 处代码行号锚，均违反政策条目，而 `check_docs.py` 仍 exit 0；门禁未覆盖政策实际要求<br>原结论：成立 | 三份候选合同的 `cuexis-meta` 与附页行号锚、`docs/DOCUMENTATION_POLICY.md` | 已核实 | 已处置 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：核对候选合同元数据，附页的活代码引用改为路径和符号。保留外部定版参考资料。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；核验边界：T-18 本项人工复核，通用检查器不保证识别所有活行号。 |
| RR-F538 | 原严重度：P2<br>调度检查器经 `tools/check_docs.py` 随预推送与 CI 运行，但其回归测试只在 `tools/README.md` 与 T-01 手工运行，同类 `check_docs_*_contract_tests.py` 均已入门禁<br>原结论：成立 | `tools/verification/test_check_plan_schedule.py` | 已核实 | 已修 | T-18 | 依据：§24 与 T-18；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：调度回归已接入预推送脚本和 linux-quality，五组自测含调度 27 项。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；改动修订：9f8fffd0；实际验证：调度自测 27 项及预推送脚本解析；核验边界：仅实跑本地自测，未新增 hosted 执行。 |

## 20. 文档描述层待办（本轮，不新登记 ID）

本轮描述层审查共 58 条：45 条属写法订正（P 类），14 条需 owner 定口径（O 类）。P 类不逐条入册，它们在同一批"单一权威落点"改写里完成，改完以 diff 与门禁回执复核，逐条入册只会淹没问题清单。O 类如下，裁定后回填处置并同步到对应文档；原第 15 项（按键契约）已并入 RR-F532。

2026-11-22 收尾：P 类由两组评审按当前文本重新提取并应用 42 条；O1–O14 按 owner 决定落地。其中 O2 用四类标记图例与标题映射、O6 用术语定义、O12 用计划文字说明波次类型，未改附页逐节状态行与调度表结构。

| 编号 | 待裁定项 | 位置 | 建议 |
| --- | --- | --- | --- |
| O1 | 三份候选合同头部不同形：更新日期、实现状态、标题与 `cuexis-meta` id、authority 各异 | 三份合同、`docs/DOCUMENTATION_POLICY.md` | 统一头部与 id 形状，并裁定运行合同是否改 `owns` |
| O2 | 状态标注无统一词表：附页 §4 有六种标记、§6 各节十余种写法，D-16–D-20 无状态词 | 附页 §4、§6 | 收敛为现状／owner 已接受／候选／延期四类，每节首句标注 |
| O3 | 减重选项 R1–R6 与工作项 RR-0–RR-6 同页并排 | 计划 §2、§4 | 选项写"选项 R5"，工作项写"RR-5" |
| O4 | "采用"与"接受"未定义且混用 | 全册 | 定义：接受＝owner 裁定，采用＝派单时绑定 |
| O5 | "候选"与"实验"交替指同一构建，preset 名与头命名空间不一致 | 计划、T-04、T-08、合同 | 正文统一"候选构建"，`experimental` 只作标识符 |
| O6 | "成品"兼指旧 Packed 产物与后继拥有型准备内容 | 附页 §6、合同 | 定为"编译成品"与"准备内容" |
| O7 | 附页与合同对同一规则各写一遍（Retry/Reload 顺序、量化、计分、Stop 与 ACK、GP-01 fixture） | 附页 §6、三份合同 | 附页留意图与链接，可测规则归合同 |
| O8 | 计划 §12 变更表无状态列，历史与现行混排 | 计划 §12 | 加"现行／已取代／仅记录"列 |
| O9 | 可实施性索引 P6.x 与 §5.x 共 11 行重复计划与验收矩阵 | design-readiness | 收成两行，追溯留本文 §13 |
| O10 | 方案导读把附页结论再压缩一遍，无路标作用 | simplification-proposal | 改成"基线索引"两列，或改名 |
| O11 | 附页缺 D-06／D-07／D-08 小节，计划 §4 十行只链整页 | 附页 §6、计划 §4 | 补三节并加锚点 |
| O12 | 调度表无法区分 active 与 candidate 波次 | schedule.md | 与 RR-F533 一并裁定 |
| O13 | 登记册的处置状态与修复声明口径未定义 | 本文 §0 | 本轮已补阅读索引与新旧分离说明，口径仍待定 |
| O14 | `NEXT` 既作范围词又作执行主体，任务卡头无范围码栏 | 合同、任务卡 | 卡头加范围码，正文写"T-13（NEXT）" |

## 21. 本轮撤回与核对记录

- D-15 的 Stop 截止"缺输入全序"一项撤回：合同以串行 owner 事务加 `acceptedIngressThrough` 给出真实上界，规则闭合，不足只在附页摘要未写。
- 27 篇阶段文档的 761 条相对链接与全部标题锚经两例独立脚本核对，0 失效、0 锚点缺失；引用问题仅剩代码行号锚与重复定义。
- 判分与时钟向量（GP-01、CLK-02／03、P4-05）的算术抽查自洽；D-13 源码基线与 `player_assembly.cpp` 一致。
- `check_docs.py`、`check_docs_facts.py`、`check_plan_schedule.py` 在本轮工作树上均 exit 0；调度检查器经 `tools/check_docs.py` 接入预推送与 `linux-quality.yml`，先前"未接门禁"的判断有误，已撤回。
- 本节的候选方案与口径建议均为待审材料，不构成决定、修复声明或派单授权。

## 22. 旧问题承接（2026-11-22）

本节把第一部分仍开放的问题按承接方归组，供 T-09 退出时引用；逐条结论仍以各节原文为准，编号不重排。标"延后"的条目要由 T-09 写成具名延后，写明责任阶段与恢复条件。

| 组 | 承接方 | 范围与例外 |
| --- | --- | --- |
| 已修已关 | — | F001、F002、F103、F105、F113、F121 于本轮关闭；F101、F102、F104、F112、F115、F116、F126、F141、F202、F311、F522 早前已处置 |
| 评审合同 | T-03 | F111、F112、F114、F131；F113 的具名常量归 T-03，F121 的测试重复编译归 T-04 |
| 文档事实 | T-02 | §2.1 的版本与状态漂移按 T-02 写域核对；§3 的 F201／F204 文档说明随 T-07，其余未被卡面覆盖的 P2 项由 T-09 逐条登记处置，不视为 T-02 已承接 |
| 构建隔离 | T-04 | F208、F214、F301 的默认/候选闭包；F121 的测试重复编译按 F214 同一验收核对 |
| 帧链路 | T-06 | F135、F419；F305 只核本卡同次帧提取与交付切片，F309 只替换仓内具名旧调用，F503 核对采用的归一化规则与旧摘要；未覆盖部分交 T-09 具名登记 |
| 文档与注释 | T-07 | F409、F411、F413、F414、F422；F201／F204 的链与枚举 |
| 公共面 | T-08／T-09 | T-08 只承担逐符号兼容新增、具名仓内协调入口与 F122/F405 的窗口记录；F306 的宏类定义统一、F310 的全面公共面清理、F316 的应用分层残余及 F406/F407 的诊断行为不由窄迁移自动完成，T-09 须分别提交具名处置并取得接受 |
| 内核与时间 | T-10／T-12 | F303、F314、F410、F436、F504、F507、F219；F308 的时间统一与 F505 的旧入口随 R4 |
| 成品 | T-13 | F432、F502、F303、F304、F305 的残余；F431 明确覆盖旧 loader 与后继源入口的超限停止验证 |
| 会话与观察 | T-14 | F417、F420、F307、F430、F134、F211–F213、D-07 |
| Player | T-15 | F136、F142、F418、F506、F215 |
| Writer | T-16 | F401、F402、F433、F403 |
| 会话正确性 | T-17 | F501、F508、F509 |
| 无卡，T-09 具名延后 | T-09 | F302、F313、F404、F408、F412、F415、F416、F421、F427、F428、F429、F434、F435、F437、F438、F143、F203、F205–F207、F209、F210、F216–F218、F220、F132、F133 |
| 后继阶段 | Stage 14／R2／R4／7.5 | 退役核验（F405、F408、F412 的删除）、R2 公共面、R4 时间统一、Stage 7.5 预算；F510 为候选能力，待 T-10／T-14 采用时定是否晋升 |

2026-11-23 续议：上表保留当日承接快照；无卡、后继及晋升的当前处置由[§24](#24-统一实施前设计裁定2026-11-23)取代，不再自动延期。

## 23. 正式实施前计划检查（2026-11-22）

输入为 `db6042b6`；方法、逐项落点与实际门禁见[检查报告](../../../stage_reports/stages/stage-07-rr/readiness/2026-11-22-pre-implementation-plan-check.md)。本轮只订正文档承接和验收，不启动生产实现。下表的“成立”指所列基线缺口存在；文档补齐不代表对应产品缺陷已修。既有 RR-F 与 D 项编号保持原样。

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F539 | 原严重度：P2<br>[调度](schedule.md)中 T-17 没有进入 T-09 的前置闭包，但 A-05 要求 A-06 证据<br>原结论：成立 | 原处置与剩余条件：已核实；补 T-09 对 T-17 的直接前置，波次不变。修订后闭包覆盖其余全部现行卡 | 已核实 | 已处置 | T-09 | 依据：§24 与 T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[checks](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)；理由：T-09 保留波次 16，前置含 T-07 和 T-17。；决定依据：[阶段验收](acceptance.md) A-10，限已核对范围；核验边界：schedule.md 和调度正反例 |
| RR-F540 | 原严重度：P2<br>[T-06](tasks/T-06.md)与[T-17](tasks/T-17.md)重复承接 F508；T-17 使用默认关闭候选功能的 headless 配置验证候选字段<br>原结论：成立 | 原处置与剩余条件：已核实；五字段卸载清理唯一归 T-17，T-06 保留本卡画幅清理；T-17 按候选配置核验注册、构建和执行 | 已核实 | 已处置 | T-06/T-17 | 依据：§24 与 T-06/T-17；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-06 交付呈现状态。卸载时清理会话和控制状态由 T-17 承接。；决定依据：[阶段验收](acceptance.md) A-06，限已核对范围 |
| RR-F541 | 原严重度：P2<br>T-06 的 F419 测试未进入执行命令，首帧必非零与合法零耗时冲突；F135 缺具名故障注入与预期<br>原结论：成立 | 原处置与剩余条件：已核实；在现有测试目标补执行入口和可控时间对照，F135 的稳定码修订已于 2026-11-23 按 D-04 接受，当前处置见下文。历史报告不按新读法改写 | 已核实 | 已处置 | T-06 | 依据：§24 与 T-06；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：F419 覆盖非负测量和可控正耗时，允许合法零值。F135 分开核对分配失败与容量。；决定依据：[阶段验收](acceptance.md) A-03，限已核对范围；核验边界：故障注入按 Static 实际执行范围记账。 |
| RR-F542 | 原严重度：P2<br>§22 把 F306/F310/F316/F405–F407 全归 T-08，但卡只做兼容新增；其他卡也有 ID 归口宽于实际步骤、验收的问题<br>原结论：成立 | 原处置与剩余条件：已核实；§22 明确各卡切片与残余，现有范围内补追踪；T-09 对未覆盖项逐条提交具名处置，不能以窄迁移或候选替代自动关闭旧问题。D-20 发行语料单列交接 | 已核实 | 已处置 | T-08/T-09 | 依据：§24 与 T-08/T-09；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-08 负责兼容、安装与内部入口，T-14/T-15 承接应用分层。F306、F310、F316、F405 至 F407 分行核对。；决定依据：[阶段验收](acceptance.md) A-04，限已核对范围；核验边界：各接口维护者按 D-19 单独核对过渡发布、稳定替代、独立采用与退役批准。 |
| RR-F543 | 原严重度：P2<br>[T-11](tasks/T-11.md)在[T-12](tasks/T-12.md)创建共享时间实现前要求量化后几何及运行结果验收；表 ID 唯一性与源/成品规范顺序分工未完整写入验收<br>原结论：成立 | 原处置与剩余条件：已核实；原始字段与几何归 T-11，共享量化、关系校验和实际输出归 T-12，成品规范顺序拒绝归 T-13；不提前创建或复制时间换算 | 已核实 | 已处置 | T-11/T-12/T-13 | 依据：§24 与 T-11/T-12/T-13；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-11 验源字段与几何，T-12 验共享量化及关系，T-13 验成品规范顺序与拒绝。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围 |
| RR-F544 | 原严重度：P2<br>[T-10](tasks/T-10.md)未逐项验收合同的预检优先级、状态/槽不变及封定后结果交付不分配保证<br>原结论：成立 | 原处置与剩余条件：已核实；复用已有推进用例补拒绝矩阵、交付段分配观察与拥有型结果寿命。内部 Fold 等已有分配边界保持原合同 | 已核实 | 已处置 | T-10 | 依据：§24 与 T-10；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-10 分别核对预检优先级、槽和前缀不变及封定后结果投影的分配。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围 |
| RR-F545 | 原严重度：P2<br>F431 在 §22 分给 T-11/T-13，但两卡缺少原动画解析超限后停止后续工作的验收<br>原结论：成立 | 原处置与剩余条件：已核实；T-13 点名原问题路径及预算边界用例。新成品的限额检查不能替代原路径的修复证据 | 已核实 | 已处置 | T-13 | 依据：§24 与 T-13；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：T-13 已列明动画预算用例。旧加载器在 N+1 处保留超限诊断并停止解析后续坏项。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围 |
| RR-F546 | 原严重度：P2<br>[T-14](tasks/T-14.md)仅点名 F420，未执行已有精确计数/保守下界规则；D-12 音频对齐负例、D-13 Retry 各入口、D-14 双用途恢复亦缺明确卡级断言<br>原结论：成立 | 原处置与剩余条件：已核实；在 T-14/T-15 既有用例内补齐，不新建观察系统、时间阈值或结果队列 | 已核实 | 已处置 | T-14/T-15 | 依据：§24 与 T-14/T-15；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：F420 单列精确和保守计数。冻结位置、Retry 及画面修复按时钟与用途分别验证。；决定依据：[阶段验收](acceptance.md) A-08，限已核对范围 |

文字订正不另分配 ID：计划的当前任务、目录路由、变更表缺列、T-09 对 F420 的过期待裁陈述和交接的当前 HEAD 均按现行事实订正。O2 改为区分接受状态与实现进度；O6 的现有定义和 O12 的计划说明足以用于本轮追踪，未增加术语表或调度列。

RR-F525 的当前决定以 2026-11-23 owner 续议为准：设备操作的等待计时、超时判断和超时后的处置由各平台 Player 实现并决定；SDK 提供操作状态与实际结果，不实现设备等待超时机制、策略或默认期限。Player 可选择无期限或适合本平台的期限，系统或驱动已返回的错误仍按实际失败处理。该决定取代 2026-11-22 的“不新增统一超时、保留设备原有规则”；附页 D-09 与呈现合同已同步。T-14 验无期限和两种不同 Player 期限下的同一设备响应，T-15 验等待及超时后的窗口操作；500ms 只作无期限对照的观测窗口，测试期限不成为发布默认。窗口复用既有通道非阻塞查询，owner 可先接收重开或退出意图；超时及用户请求均不能证明取消完成、设备回滚或安全恢复，仍须按原事务确认、清理和 ACK 收束。§17.3 的待复核记录保留原时点状态，以本条为当前处置。其余 `NEXT` 技术细化保留原采用门槛。F501 与 F135 的后续裁定见下文。

2026-11-23 owner 接受 F501 推荐：`valid()` 按实际内容类别识别合法候选，GameplayOnly 无需占位 Runtime；内容信息、语义身份及适用音频访问器可用，依赖表现的操作另验能力。空、移后及错线程对象仍无效。当前代码的 `commit()` 独立检查会话归属、generation、生命周期和 fence，因此早期“commit 不校验”只适用于它没有调用 `valid()`，不能理解为没有提交门禁。早期 §9.1 路径简称 `prepareGameplayLoad` 亦不作为本轮复现入口；T-17 使用 typed Packed factory 的 GameplayOnly 意图后调用 `prepareLoad`。有效对象不保证提交成功，验收须区分对象有效性与提交资格。权威语义见[有效性合同](../../../api/playback-session.md#preparedplayback-有效性修订f501已接受未实现)，落实归 T-17/A-06；缺陷尚待实现与运行验证。

同日 owner 接受 F135 推荐：观测桥操作因实际分配失败而未完成时使用 `host.rpa.allocation_failed`，真正预算/容量拒绝保留 `host.rpa.capacity_exceeded`；复用预留故障槽，包含错误交付在内的报告路径不得再次分配。§2.4 的“三种互斥处置”和“吞成成功”需按职责区分：单纯观测丢失允许原执行继续，但须留下不完整/Unknown 标记；它不能证明提交或呈现成功，实际失败操作仍须报告失败。catch-all 也不等于已确认的分配失败。权威语义见[错误合同](../../../api/realtime-host-boundary.md#f135-观测桥错误分类修订已接受未实现)，T-03 绑定映射、T-06 实施和注入验收；范围限于观测桥，缺陷尚待实现与运行验证。两项已满足本次 D-04 设计接受条件，不再等待相同裁定；其他合同变更继续按 D-04 办理。

## 24. 统一实施前设计裁定（2026-11-23）

owner 要求先解决影响 T-01–T-17 一同实施的未裁定事项，再安排实施顺序与实施安排。本节登记这一步的决定及必要事实条件；本轮裁定完成后已重排调度，生产实施与发布均未启动。既有 §23 的设计修订继续有效。 本轮核验记录见[裁定与任务安排报告](../../../stage_reports/stages/stage-07-rr/decisions/2026-11-23-design-decisions-and-schedule.md)。

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F547 | owner 明确沿用原 [Chart v5 设计](../../active/chart-format-update-for-v5/plan.md)，判定新候选的旧语法特许为错误；[成品合同](contracts/prepared-artifact.md#源输入与-lowering)、T-11/T-13 与夹具须统一为 CXT v2、Clip v2、Behavior Event v2 和 render.alpha，旧格式独立兼容 | 原议题：v5 作者表现语法（RR-F547）<br>原状态：2026-11-23 已裁定，合同与任务已订正；产品未实施 | 已核实 | 已修 | T-11/T-13 | 依据：§24 与 T-11/T-13；复核者：Lead（2026-12-16）；复核证据：[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)、[matrix](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)；理由：候选 v5 loader 以 v5 语法读取本地 Clip2 与 Behavior Event2，动画属性使用 render.alpha，CXT2 adapter 强制 version 2，旧 Clip1/Event1/keyframe/opacity 语法分别被拒绝。；决定依据：[阶段验收](acceptance.md) A-07，限已核对范围；改动修订：受验源码 `9f8fffd0`；实际验证：V5 Behavior alpha uses integers、cuexis_rr_compiled_capsule_contract；核验边界：仅证明 candidate v5 路径与 CXT2/Clip2 接受集，旧 v4/CXT1/keyframe 的原支持入口仍保留，不能据此宣称 Stage 8 正式 v3 成品收敛、默认 SDK 晋升或删除旧兼容项。责任 T-11/T-13/T-09。 |

| 议题 | 当前依据与处理 | 状态 |
| --- | --- | --- |
| 新旧玩法与发行范围 | owner 在后续路线续议中接受 v3 为 Stage 8 正式主线，替代先前 A 方案的 v2 正式目标；RR 仍完整实现并实验验证 v3，Stage 8 完成正式化，已承诺旧内容兼容保留。详见下文及[运行合同](contracts/runtime-timing.md#范围与授权) | 2026-11-23 续议已接受；实现与正式验收未完成 |
| v5 作者表现语法（RR-F547） | owner 明确沿用原 [Chart v5 设计](../../active/chart-format-update-for-v5/plan.md)，判定新候选的旧语法特许为错误；[成品合同](contracts/prepared-artifact.md#源输入与-lowering)、T-11/T-13 与夹具须统一为 CXT v2、Clip v2、Behavior Event v2 和 render.alpha，旧格式独立兼容 | 2026-12-05 部分关闭：合同级参数/mask exact 位与负例已补，本地 Clip2 prefix 归 T-11；证据见 rr-findings-fix 20261205T013000 |
| SDK 公开与旧 API 退役 | 沿用 [D-19](architecture-design.md#d-19-sdk-示例与宿主试用)已接受的实验入口、逐组兼容新增、实际过渡发布与稳定后退出规则；未发布、未取得消费者证据时不能宣布满足退出条件 | 既有设计已决；具体版本与退出证据在实际发布时核定 |
| 临时覆盖失败语义（F203） | owner 选择登记前整批验证；失败不发布 token、不改变已有覆盖，合法 token 生命周期保持原规则，落实归 T-17 | 2026-11-23 已接受、未实现 |
| 旧问题与兼容语料 | D-20 绑定 T-01/T-10/T-13；owner 选择方案 5，F302、F310、F313/F316、F207 的全面结构清理全部纳入本轮，补齐设计、任务与验收；旧公共 API 仍按既有兼容窗口退出 | 2026-11-23 范围已接受，技术细化与任务验收已纳入；未实施 |

v5 作者语法以 owner 原设计及本次明确裁定为准，Gameplay v3 不增设旧动画特许。新候选中接受 CXT v1、Clip v1、Behavior Event v1/Keyframe 与旧 opacity 作者写法的条款属于设计错误；旧 v4 及更早版本仍走各自兼容路径。当前 CXT v2 Core 展开器和 schema 尚未提供完整 Animation 导入与绑定，不能把旧 CXT v1 helper 冒充此能力；缺失的有界源适配、模块/导出绑定和拒绝向量在 T-13 设计内明确，T-11 负责基础 v5 接受集。既有内部动画求值与混合机制继续复用，不新增另一套动画运行时。

D-20 沿既定旧谱兼容原则落实最小责任，不新增支持组合或语料框架：T-01 绑定旧交付文件、规则、输入和独立预期；T-10 验旧内核结果与结算；T-13 直读旧成品，证明不依赖源工程或重编译；T-09 核对证据，不再整体延期。尚未找到的历史发布资料属于具体证据缺口；不能以当前输出代替预期，不能把候选夹具升级为正式发行承诺。发现原规则与历史预期实质冲突时，按 D-20 对该具名条目提交新旧行为裁定。

SDK 的接口组和替代签名已由[逐符号迁移合同](contracts/runtime-timing.md#rr-4-逐符号兼容迁移)给定。实验实现、默认 SDK 晋升、旧接口删除分别取得对应证据；具体发行版本由实际发布基线按[版本规则](../../../guides/VERSIONING.md#sdk-版本递增规范)确定，不能在本轮无发布证据时预先认定通过。仓内私有接口在迁移与验证完成后可清理，已安装公共类、符号或布局继续遵守原兼容边界。

### Stage 8 正式主线续议（2026-11-23）

owner 在后续计划调整后明确接受推荐方案：Stage 8 以 **Chart v5＋Gameplay v3** 为正式发行主线，
新创作默认输出及经过验证的播放组合围绕 v3 收敛。此决定取代先前 A 方案中“Stage 8 保留 v2 正式目标”的部分；
RR 实现与实验验证、旧内容兼容和公共 API 发布过渡条件继续有效，历史报告保留当时结论。

RR 交付实验实现和证据，Stage 7.5 以 v3 扩展高级能力，Stage 8 完成正式规范、默认 Writer、成品编码、
容量/平台/安装消费者与发行组合验收。正式编码以 RR 实际接受的后继成品为收敛输入，不再为完整 v2 新发行
重复实现另一套动画/成品链路；ANM0 等旧编码只按实际兼容范围承担保留与回归，不因此批准删除旧 Reader。
原 v5 的 CXT2、Clip2、Behavior Event2 和 alpha 作者规则继续适用，CXC 容器保持 v1。

已承诺支持的旧内容沿原版本、规则、时间映射与身份运行，并使用旧交付文件及独立预期核验；
旧候选 fixture 不因此获得新的正式支持承诺。迁移须显式执行，无法保持原判定/计分语义时不能称为无损转换，
不能通过自动重编译旧内容满足兼容。Stage 8 正式目标获接受不代表实际发行通过，也不自动公开全部实验接口、
删除旧 API 或解除延期的新实时 seek；需要的正式 SDK 入口按 D-19 取得实际消费者与成熟度证据。

### 残余问题的实际承接

本次静态复核覆盖 §22 的全部无卡 ID 及公共面残余。下表订正原问题的适用边界，不改写原始记录；“成立 / 部分成立 / 不成立”指所述问题判断，任务补齐不等于实现修复。T-09 按实际证据逐项关闭或保留，不能把所有残余统一记为延期。

| ID | 复核结论与边界 | 任务与验收落点 |
| --- | --- | --- |
| F132、F133 | 部分成立 / 成立：身份构造已有 ruleset/session 配置，算法标记归属仍需说明；旧毫秒采样入口确实缺拍位上下文 | T-03 核身份算法与配置归属，T-10 保留旧字节/回放对照；T-07 明示旧采样限制，T-12 让需要拍位的仓内调用使用已有完整 sample，并验旧 event/step。禁止凭缺省值反推拍位 |
| F143、F216、F217、F220 | 部分成立 / 成立 / 部分成立 / 不成立：Windows 路径编码问题仍需修复；配置初始化与 shader cache 测试接线需补；依赖许可超集不等于门禁失效 | T-16 验非 ASCII、空格与参数往返；T-04 验全新缓存配置和 cache 独立测试，并在相关目标变更时收窄具名许可，不启用不需要的 shader 编译器 |
| F203 | 成立：非法值可留在临时覆盖记录中，导致后续更新失败 | owner 于 2026-11-23 接受登记前按既有类型/值域整批验证；失败不发布 token、不改变既有覆盖。T-17 补 Runtime 写域与原子登记正反例；不新增值域、接口或回滚框架 |
| F415、F421、F427、F428 | 部分成立 / 部分成立 / 成立 / 成立：内部 epoch 副本、GL 缓存初始化前提、detach 线程守卫与无真实设备资源却报告恢复成功分别核对 | T-06 仅清理确认无读者的内部副本，保留底层失效机制；验 owner 初始化、错线程、失效 context/window；T-14 验失败不会发布恢复成功。完整 epoch 影响在实施中核对，不预先批准整套删除 |
| F406、F407 | 部分成立：Playback 初始 membership 不是完整宿主账本；九个回执字段有不同参与方，不能要求每一方都填满 | T-07 订正职责说明；T-14 对照 membership、账本、查询及 participant/phase，仅补适用字段的缺失，不再建状态机或用默认成功值填空 |
| F412、F209、F408、F210 | 部分成立：参考宿主死分支与未生效字段/类型不能由窄公共迁移自动关闭，也不据零消费直接删除 | T-07 明示实际生效边界；T-08 验参考宿主错误路径，并为公共项登记所属迁移组。功能扩展不在此修复中；已装枚举、字段与符号退出沿 D-19 |
| F404、F416、F205 | 不成立 / 部分成立 / 部分成立：Schema 的 Ok 与实例 diagnostics 分工已有合同；rollback 有恢复实现和测试；诊断追加的 bool 与截断标记须按协议理解 | T-07 核对接口用法、事务测试及截断说明；仅在实际需要完整 diagnostics 的调用补检查。T-09 按事实订正分类，不强行把内部事务接口接入生产 |
| F429、F434、F437、F438 | 部分成立 / 部分成立 / 部分成立 / 不成立：日志承诺须与安全路径一致；历史摘要分支不自动构成缺陷；现有线程政策不承诺所有 Release 误用都受检；无法构造 Error 的 OOM 仍按既有 Fatal 政策 | T-07 核注释、五个观察入口前提及政策引用；T-04 顺相关摘要测试验越界拒绝，保留历史算法。不把 F135 的无分配报告保证扩大到全部 Result |
| F435 | 不成立：合法 GameplayOnly 可以 Ready，表现能力另验 | T-17 复用 F501 的有效性、内容与表现拒绝验收，不新增状态或占位 World |
| F206、F218 | 不成立 / 部分成立：额外分配不等于异常安全缺陷；particles 构建文件已不存在，Studio stub 未接入不等于应启用 | T-07 核实现并订正事实；保持现有构造与未启用功能，T-09 记录保留理由。日后有实际分配瓶颈证据或 Studio 首次接入时由对应维护任务处理，不列为本轮必修功能 |
| F306、F405、F510 | 成立 / 成立 / 部分成立：兼容新增不等于旧宏成员退出、默认安装泄漏关闭或默认 SDK 晋升 | T-08 交逐组替代和消费者证据；T-09 列清实际发布、替代稳定性、独立安装消费者及退出/晋升接受条件。责任为对应 SDK 接口组维护者；新 seek 仍按运行合同的既有延期处理，无须预先虚构版本或发布证据 |
| F302、F310、F313、F316、F207 | 成立 / 部分成立 / 部分成立 / 成立 / 成立：完整旧 Chart 构建隔离、表外公共面、全应用分层和资源加载去重未被现有窄写域全部覆盖 | owner 选择方案 5 全部纳入：F302 归 T-04，F310 归 T-08，F313/F316 由 T-08 的内部入口与门禁、T-14 的完整应用分层共同承接，F207 归 T-06。完整写域与验收见各卡，已统一排期；公共接口删除仍受 D-19 实际发布窗口约束 |

owner 已于 2026-11-23 选择全部纳入本轮；该决定取代上述结构清理仅作后继维护的推荐，未批准新的延期。完整实施安排须包含结构清理与 T-10–T-16，不再沿用 §22 的无卡自动延期或候选阶段外移交。旧公共接口受实际发布窗口限制的退出动作继续单列，不以结构清理授权提前删除。

## 25. 实施接手复查（2026-11-23）

owner 要求再次检查 plan 与 task 中会阻碍 agent 执行的决策、待定项或不确定内容，确认后编写接手文档。本轮实读全部任务卡及对应合同，按输入、创建责任、依赖、正反验收、兼容与停止条件核对；报告和独立复核回执见[实施可执行性复查](../../../stage_reports/stages/stage-07-rr/handoffs/2026-11-23-execution-readiness-handoff.md)。

本次修订沿用既有裁定：清除 API 统一退役阶段、重复审批和候选另行移交的残留；补 T-01 的工作树原文交付及旧兼容资料处置；纠正任务验收与合同不一致的范围，并明确新用例的创建、构建、注册和执行。局部实现选择由 agent 决定；新事实确需改变产品规则、范围或兼容承诺时，只暂停受影响切片。

最终核验结果见报告及 [HANDOFF](../../../HANDOFF.md)。任务卡完整不代表产品运行通过，旧交付资料与实际发布门禁不能预认证。历史待审记录保留当时时点，由 §23/§24 的后续裁定及本节指向的当前任务承接，不作为重复询问的理由。

## 26. 文档治理归属与当前状态整理（2026-11-23）

owner 明确文档管理与整理应归入 RR。方案现作为[文档治理分册](documentation-governance.md)收录，由 RR 总计划和阶段目录提供入口；G-01–G-05 仅是待审分册的拟议步骤，治理规则接受、任务卡/统一调度接入与实际实施仍待后续明确安排。

本轮精简 CURRENT_STATUS 和计划总索引中的历史过程，保留仍有效的受限退出、性能、计时、内存/GPU/P8、P7 与 F3 限制，并链接原始责任及证据。状态合同此前要求 CURRENT_STATUS 保留 Stage 7A/S7A-3 的旧短句，本轮仅将该页对应检查项改为阶段/工作项/登记册元数据键和当前任务、阶段状态、遗留边界章节，避免重新硬锁具体阶段或“未启动”等临时状态；这些局部结构检查不证明值或行为正确，其余状态合同和通用检查器补强仍按待审分册处理。

本项只记录文档归属、摘要与检查配置的局部订正，不声明治理检查器、报告迁移或产品修复完成；验证状态见 [HANDOFF](../../../HANDOFF.md#验证状态)。

## 27. 文档治理实施（2026-11-23）

owner 已接受文档治理推荐方案并要求独立完成，执行归 T-18；实际范围、原始输入、检查器回执、迁移对照与限制见[交付报告](../../../stage_reports/stages/stage-07-rr/implementation/2026-11-23-documentation-governance.md)。本轮只执行文档治理，产品任务另按既有调度采用。

登记结构迁移保留原字段、旧处置说法和冻结输入。当前责任按已接受承接归口；可通过当前文档及已提交快照核实的文档订正恢复对应核验与处置，需产品运行或缺原始证据的项保持开放，不把原说法删除或补造验证。具体状态见定义行，交付报告解释本轮证明边界。

## 28. T-01 基线与派单（2026-11-23）

T-01 按[采用入口](plan.md#唯一派单授权入口)绑定实施基线 `a22e255f6716b22f96ad8a183136eae4fb04ac2f`（tree `7869115460b0c17a1f833f30700cd06f34e8e3c3`，工作树干净），交付派单清单、调度正反例、独立冷启动与 D-20 旧内容清单。证据、命令与口径见[基线与派单报告](../../../stage_reports/stages/stage-07-rr/readiness/2026-11-23-t-01-dispatch-baseline.md)。

- **派单口径成立**：规范哈希取基线提交的 blob 字节，191 个唯一输入、17 张卡、缺失 0；Windows `core.autocrlf` 造成的工作树行尾差异不影响该值，`manifest.json` 同时保留两种哈希。
- **D-20 部分成立**：仓库内具名正式发行判定组合为 0；唯一存储态旧判定成品是 S7A-7/8 证据包中的 `main.cxc`（内部交付身份），L2–L4 的输入与预期内嵌在测试源码，F1/F2 无判定内容且字节 golden 由 production Writer 生成，R1 已被现行 Reader 拒绝。历史发行资料是否存在无法核实；正式发行回归就现有证据不适用，具名缺口交 T-09，内部候选不得升级为正式支持承诺。核对见[旧谱兼容语料清单](../../../stage_reports/stages/stage-07-rr/readiness/2026-11-23-legacy-corpus-inventory.md)。
- **T-13 冷启动缺口已补注**：shared 导出白名单未进写域、独立消费者工程未标创建责任、RR-F431 用例未标新增、D-20 清单无指针四项，均按卡内规则改卡；同一冷启动代理的复验回执随修订提交登记。不改产品规则、wire、接受集或兼容窗口。T-10 的 D-20 条目同步补指针。
- **边界**：本节的“已绑定”只表示输入可定位，不表示任何产品行为已验证；构建、CTest、安装消费者与设备证据随各责任任务取得。

## 29. 命名硬规则（2026-11-23）

owner 要求生产源码、安装头与构建系统文件不使用阶段名或任务名，测试与工具可以；“全部都改掉，然后加上硬规则”。

- 规则写入 [CODE_POLICY](../../../guides/CODE_POLICY.md#文件与命名)，检查器 `tools/verification/check_source_naming.py` 随 `python -B tools/check_docs.py` 运行。扫描 `engine/`、`app/`、`cmake/` 的路径段，禁止 token 为 `rr*`、`s<数字><字母>`、`stage<N>`、`task<N>`、`t<两位数字>`、`f<2–3 位数字>`、`cfu`、`pd<N>`；`tests/`、`tools/` 不扫描。
- 两张计划中的门禁脚本改为领域名：T-04 的 `VerifyPlaybackCandidateIsolation.cmake`、T-08 的 `VerifySdkFacadeCompat.cmake`，任务卡已同步；对应测试目标名不变。
- 四个既有 `cmake/Verify{S4GPerformance,S5HPerformance,CfuF3Determinism,CfuF4Performance}.cmake` 保留：约 107 处冻结验收清单按路径与内容 SHA-256 绑定，改名或改内容会让历史记录永久失配。它们按路径登记在 [source_naming_exceptions](../../../governance_rules.json)，不构成新文件的命名依据。
- 本规则不改产品行为、wire 或兼容窗口，只约束新文件与后续重命名。

## 30. T-03 合同与诊断（2026-11-23）

T-03（scope `RR2`）完成既有合同对照与回归取证，见[交付报告](../../../stage_reports/stages/stage-07-rr/implementation/2026-11-23-t-03-contracts-and-diagnostics.md)。本轮只订正文档、追加对照测试，未改 `engine/`、`app/` 生产源码。

- 合同订正 8 篇：packed Header CRC 只覆盖前 92 字节且旧算法值必须被拒；TIME/REQ0 非 0 mode 的稳定拒绝与 GridDelta 仅测试地位；Chart Beat 上限改用 `ChartLimits::maxBeatNumeratorMagnitude`/`maxBeatDenominator` 并写明约分后判定与分子符号两侧；帧摘要拆成宿主可观察默认版本与内部定版本；candidate chart entry 的 playback encoding 接受集。
- 回归：新增 `rr2_contract_packed`、`rr2_contract_entry`、`rr2_contract_beat`、`rr2_contract_input`，在 candidate-debug 实测通过（CTest #121/#170/#326/#488，四次单测与两条 RPA B3 对照均退出 0）；既有旧 profile 断言未改。
- **RR-F131 分层纠正（保留原记录）**：普通规范化只生成有序观测；旧执行 profile 按其 §8 在路由前拒绝同原 tick 的不同 subject；RPA 按 occurrence 槽与 T2 规则接纳。原登记把两个稳定码判作互换，来自入口混用后的错误归并；三个入口各自的稳定码与首错次序不变，生产输入逻辑不改。
- 移交：F135 的生产修复与五类故障注入归 T-06；F132 的旧身份字节由 T-10 在改动前 dump 并比对；RR-4 安装/宏头 diff 与逐符号迁移归 T-08；RR-F142 归 T-15；RR-F121 的测试重复编译归 T-04。
- 未执行：F135 故障注入、安装消费者、F132 旧回放字节对照；“通过”只覆盖上述四个用例与两条 RPA 对照。

## 31. 外部旧设备验收包与 D-20 口径（2026-11-23）

owner 提供两套仓库外设备验收包，清点见[外部旧设备验收包清点](../../../stage_reports/stages/stage-07-rr/readiness/2026-11-23-external-legacy-corpus.md)。

- 包 A（2026-11-14，SDK `0.9.1`，源码 `d1951326`）与包 B（2026-10-19，SDK `0.9.0`，`d3440882` 加 81 项未提交输入）都不是正式发行：无 tag、发行说明、发布清单或对外交付记录，包内分别自记 `formal_acceptance: false` 与“不预先记为验收通过”。
- 两包齐备 Chart/Gameplay 成品、配置、tick 输入序列与聚合期望：A dense 为 778/387/0、−387/0/387、768/385/2，B 为 46/21/0、−21/0/21、36/19/2，均可由 `scoreRules` 推出；但没有逐音符期望、replay 字节与设备输入时间戳。
- D-20 的“正式发行判定语料”仍为空集且无法核实；可执行回归输入与聚合期望部分成立，作为 T-09/T-10/T-13 的外部输入，不写成发行通过。
- F132 的历史身份字节不能从两包取得（无 `judgementIdentity` 记录，只有 Player 会话配置身份 `ff578f4f…`）。本机旧副本与 11-14 存档的身份代码与当前 HEAD 逐字节相同，改用 `rr_f132_identity_baseline` 在 T-10 改动前后各取一次字节。
- 仓库记录的原 P7 DFJK `40/19/2` 在两包中不存在；包内有完整末态的 DFJK 为 34/15/0、43/20/1、46/21/0。差异登记，不据此改写历史报告。
- 口径：D-20 按“无正式发行身份、内部候选语料可回归”记录；Stage 8 正式化前的兼容承诺仍需复核。

## 32. 候选 hooks 拆分移交 T-08（2026-11-23）

T-04a 实施 R1 构建隔离时发现，`playback_session_gameplay.cpp` 与 `playback_session_prepare_gameplay.cpp` 的候选 hook 入口要独立成文件，必须让默认闭包不看见候选 hook 声明并访问私有 State，需要动内部头或公共头边界；T-04 卡面禁止本轮改公共头。

owner 2026-11-23 裁定：移交 T-08，与 RR-F122 的候选宏、安装面和逐符号迁移同批处理。T-04 保持现状并在证据登记，T-08 卡已加入对应条目：拆分后默认闭包不含候选 hook 声明，实验闭包每个 hook 仍只有一个定义，用 `cuexis_rr_playback_isolation` 与安装消费者同一套证据核验。

## 33. D-20 旧语料双侧重放（2026-11-24）

两套外部包的判定语料在旧实现（`d1951326`）与当前实现（`3943fb13`，Debug）上分别重放，结果见[当前实现重放](../../../stage_reports/stages/stage-07-rr/evidence/external-corpus/replay-current/replay-current.md)与 `out/review/stage-07-rr/T-01/legacy-corpus-external/replay-old/report.md`。

- 包 A `keyboard-dense-v5`：两侧都输出 778/387/0、−387/0/387、768/385/2，`replay=equal`；三行拼接 166 字节，SHA-256 `3c6723af…901c`，与包内 `verification.log` 逐字节相同。
- 包 B `keyboard` 与 `keyboard-release`（同一课程两个入口）：当前实现输出 46/21/0、−21/0/21、36/19/2；CRLF 归一后 157 字节，SHA-256 `a124c5fd…51ab`，与包内 `verification.json.logicalCases` 相同；用 `d1951326` 补跑同一输入，stdout 与当前逐字节相同。
- 两侧驱动源码是同一 blob `35af0a91…`；`d1951326..3943fb13` 的 65 个提交里 `engine/judgement` 与 `engine/gameplay` 无文件差异，差异集中在 `engine/playback` 准备路径与 chart/cxc 读取。
- 原样完整 R4 用例文件（160,354 字节）仍超过工具内 128 KiB 解析预算，两侧都 exit 2、同一条 `json.parse.size_limit`；单例拆分路径成立，完整文件路径记为不成立。
- 这批语料可以充当当前实现的内部回归输入，但聚合值相同只证明 score/hits/misses 与同构建 replay 自洽；逐音符判定窗口、跨实现 replay 字节与设备输入仍无法核实。

## 34. T-04 构建闭包拆分与隔离门禁（2026-11-24）

T-04 交付见[构建闭包拆分与隔离门禁](../../../stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-04-build-isolation.md)。

- RR-F302 处置：**已关闭**。`cuexis_chart` 只保留基础 Reader/CXT1/v4 Resolver 源表与 include 根；codec 与 tools 拆成独立内部静态库，各自只含其消费合同内的源与 include 根；每个 Chart TU 只归属一个库，门禁在四个预设与 `rr-f302-minimal`/`rr-f302-tools` 两个独立配置按实际配置通过。
- RR-F216 处置：**在 Windows 可核实范围关闭**。启用 observer 且不显式传库类型时默认 STATIC 配置通过；显式 SHARED 在 Windows 被拒绝，首错 `PD allocation observer requires Windows STATIC`。非 Windows 分支需要非 Windows 主机，未核实。
- RR-F217 处置：**已关闭**。GL ON/shader tools OFF 下 `cuexis_shader_tests` 构建成功，6 个 cache 用例注册并全部通过；codemodel 显示该目标不含 shader compiler 源与 shaderc 链接边。本机无 tools ON + tests ON + GL ON 配置，compiler/cache 对照未做，记为遗留。
- RR-F434 处置：**已关闭**。摘要版本 0 与 4 被 `playback.frame_digest.version_unsupported` 拒绝；默认 v3 与历史 v1/v2 的摘要值未变。
- 新发现（门禁自身）：`cuexis_target_dependency_names()` 把 File API `dependencies` 元素当字符串读取，导致基础 Chart 的链接边检查恒为空，A2 阴性在候选配置假通过；修复为读取 `id` 成员（`92539ad4`），修复后 A2 按预期失败。该缺陷由阴性对照发现，说明拆分门禁需要定期用反对照自检。
- 遗留：候选 hook 文件拆分按 §32 移交 T-08；安装消费者的 `find_package` 接线由本卡脚本直接指向前缀，`VerifyGameplayInstalledConsumer` 只做前缀侧断言；全部运行是 Windows Debug，Release 与非 Windows 未覆盖；设备与实体输入不在本卡。

## 35. 波次 5：T-02、T-05、T-17（2026-11-24）

三张卡按唯一调度并行完成，交付报告分别是[T-02 状态事实对齐](../../../stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-02-state-facts.md)、[T-05 像素几何与 GL 边界](../../../stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-05-frame-layout.md)与[T-17 会话层正确性修复](../../../stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-17-session-correctness.md)。

- RR-F001/F002/F101/F102/F103/F104/F424：**已修**。CURRENT_STATUS 版本与分支摘要、AGENTS 与 ROADMAP/V2 Spec 旧阶段叙述、SDK API `0.8.0`→`0.9.1`、MATERIAL_SHADER 当前与历史版本分离，四项文档门禁退出 0，负例注入按预期失败。
- RR-F105：**部分成立**。Packed Reader/Writer 已实现、默认 Playback/Player 入口未消费；`[packed]` 69 例全过。真实外部 Packed 消费者与 Writer 互操作仍归 T-09。
- 新发现（T-04 拆分遗漏）：`SPEC-02` 在 T-04b 后变红，原因是 guard 移入新单元 `packed_chart_tables_common.cpp`，`packed_budget_tests.cpp` 的源单元列表未同步。波次 5 集成时补入第五个单元，`[packed]` 恢复 69/69。以后移动源文件时要搜测试里的按文件读取列表。
- RR-F203/F501/F508/F509：**已修**。Prepared owner 生命周期由 lease 守卫（失效 `host.rpa.context_stale`）；unload 清零五个宿主导出与授权字段；Presentation 有效性按实际 prepared 内容判断；临时覆盖在发布 token 前整批校验（失败 `world.property.value_invalid` 等，无部分覆盖）。新增 4 个用例，候选预设下新用例与既有 override 集全过，默认闭包未回退。
- T-05 的 R5 几何与 GL：**部分成立**。几何/选择、Q/R/Pout 与完整逆算、借用 FBO 的 clear/draw/区域外 sentinel/状态归还、五类附件负例、draw failure 恢复与两 flavor 导出成立；`framebuffer_incomplete` 在本机驱动不可构造（驱动对 draw/read buffer 指向缺失附件仍返回 COMPLETE），记为无法核实，留 T-06 或设备/驱动 lane。
- 集成验证：合并树上 `candidate-headless-debug` 的 T-17 三例、override 集与 `[packed]` 69/69 通过；`debug` 的 `rr_frame_layout` 4/4、`[packed]` 69/69、隔离门禁与 T-03/T-04 七项测试通过。
- 遗留：T-04 卡预期的两个候选 hook 文件仍未拆分，维持 §32 移交 T-08；T-17 未跑 shared 与设备；T-05 的 `framebuffer_incomplete` 需要合同补可达条件或由 T-06 覆盖。

## 36. 波次 6：T-06 部分成立、F508 冲突与 GL 边界缺口（2026-11-24）

T-06 按卡实施，交付范围只到 Playback 帧对象与 GL 实验桥，宿主/Player 接线不在本轮结果内，按四档记**部分成立**。

- RR-F135 场景 1/2/3/5：**成立**。分配失败分类、实测预算容量、非致命丢失与 submit/present 真实性在 `rr_frame_observation_errors` 通过；固化 reason/stage 的故障槽读取 0 次分配。
- RR-F135 场景 4：**不成立**。持续 OOM 下失败交付仍抛 `std::bad_alloc`，根因是 owning `core::Error` 的拷贝会分配。固定 `FaultSlot` 可用，但现有 owning 错误类型不是不分配表示；需要 D-04 先裁定错误表示，再谈闭环。
- 帧对象与提帧：**成立**。`LaidOutFrame`、`preparedFramings`、`extractLaidOutFrame`、`relayoutRetainedFrame` 的同 owner 布局/快照/来源/token、Pout/fovY/viewport 与 retained 重排不重读 Runtime 均有 `rr_laid_out_frame` 覆盖；非法画幅在 validate 与物化前都拒绝。
- GL 实验桥：**部分成立**。缺能力/非法表拒绝、target/token/画幅成员校验、借用 FBO 绘制与状态归还在 `rr_frame_layout_gl_bridge` 通过；窗口路径只编译，未做真实提交对照。
- 实验安装面与共享导出：**成立**。仅实验 flavor 安装 Playback 实验头，默认不含；两个 `cuexis_shared_export_surface` 通过，dumpbin 实测 11 个新符号。
- 未实施：ExecutionHost/Player 帧链（`FramePayload` variant、worker owner、`frame_delivery`、deadline、target-changed 弃帧）、`rr_frame_layout_shared`、`rr_frame_diagnostics`、F207 资源去重与 F419/F427/F428/F421/F415。这些仍是 T-06 卡内后续步骤，不能按通过计。
- 集成更正：T-06 报告的 B4/R0“基线缺陷”不成立。实测在 T-17 提交之前两例通过，之后 7 个 worker 用例（B4、R0、B5×2、C10、C4、R1）一起变红，根因是 `PlaybackSession::unload` 清零 `hostFence`/`acceptedHostControl` 后，定向 Close 与 retire 幂等重放失去依据。回退该清零后 7 例全部恢复，其余 T-17 修复（F501/F509/F203）不受影响。
- RR-F508 因此**保持开放**。清零与幂等重放需要同一个 replay ledger：保留已应用的 retire/close 回执（含 effects 与 generation），让重复步骤在不再持有 live control 时返回原记录。没有这层设计时，清零会破坏 R1 的关闭与重放合同；这是本合同冲突，不是测试问题。
- GL 边界缺口：T-05 与 T-06 的渲染测试直接 `#include <glad/glad.h>` 并调用 `gl*`，违反 `VerifyArchitecture.cmake` 的“GL 头与调用只在 render_opengl”规则，`cuexis_architecture_tests` 变红。修复中（见 task-25）。

复核更正见 §42。原记的“七个 worker 用例”以复核为准为六条可独立复现的用例，R0 因观测宏在预设中关闭不能独立核实；逐字段隔离还表明只有 `hostFence`、`acceptedHostControl`/`acceptedHostDecision` 与关闭路径冲突。

## 37. CI 红灯与文档基线冲突（2026-11-24）

- MinGW 与 GCC 构建：`open_gl_frame_layout_bridge.cpp` 的聚合初始化缺 `DrawSummary` 初值，`-Werror=missing-field-initializers` 直接失败。已补默认成员初值（`12d60eab`），MSVC 不报但 GCC/Clang 会报。
- 覆盖率与 Release 构建：`cuexis_rr_playback_isolation` 在 clean configure 下没有 File API codemodel，测试固定失败。门禁改为仅当构建目录已有 codemodel 回执时注册测试，并在状态行说明启用方式（`6510d7c7`）；T-04 的专用 harness 配置仍跑门禁，普通预设不再误报。CI 侧的 codemodel 车道仍缺失，属后续补强项，不能按“CI 已覆盖隔离门禁”计。
- `Documentation contracts` 的 PR 事件运行失败：PR 47 的基线是 `master` 的 `aac83e5e`，该提交还没有 `docs/MAP.md`、`docs/governance_rules.json` 与登记册；历史保护检查要求受保护文件与 legacy 豁免在可信基线中已存在，因此整个治理树在同一个 PR 中首次落地时必然失败。push 事件的运行以 `event.before` 为基线，能通过。这不是代码缺陷，不能用放宽门禁的方式绕过；需要 owner 决定治理树的合入顺序（例如先单独落入基线）或调整该 PR 的检查基线。

## 38. T-06 第二轮：宿主/Player 帧链（2026-11-24）

- `FramePayload` 变体、envelope 视图与 `payloadBytes`/`frameByteBound`：**成立**。`FramePayload` 尺寸由 328 B 增至 904 B（MSVC x64 debug），PD-5 的元素尺寸与容量基线需要按新口径重生成，本轮未做。
- worker 布局提取/重排、同 target 别名、空目标 `skippedEmptyLayout`、模式不符 `noRetainedFrame`：**部分成立**。两向 retained 模式与请求选择差异没有独立用例。
- `FrameRequest` 的 `target`/`framing`、指纹与准入忽略旧 viewport：**成立**。
- Player binding 到同一 `OpenGlBackend`、普通循环与 ExecutionHost 装配、宿主 `prepareLaidOutOwned` 与画幅表私有传递：**成立**。
- 宿主 deadline 弃帧与 target-changed 弃帧：**成立**。边界内一次 submit+present，到点零提交且保 retained；target 逐字段比较 extent/host/rotation，变化即弃帧，不挂起。
- 非满区 host/旋转的嵌入来源、`resize` 触发弃帧、非空作者画幅表端到端：**部分成立**。只测了 `setFrameTarget`；正式 source 目前只产生空表，依赖 T-11/T-13。
- `rr_frame_layout_shared`：**部分成立**。两个 shared 预设的真实 Player smoke 与仓内消费者通过（消费者 digest 一致，`Completed frames: 6`）；安装消费者 opt-in 与导出表负向变异未做。
- RR-F419/`rr_frame_diagnostics`、F207、F427/F428、F421/F415：**不成立**（未实施）。`renderMicroseconds` 赋值先于 `notePresented` 的修复单独成立。
- 验证：`cuexis_execution_host_tests` 68/68、candidate-headless `rpa` 182/182、`cuexis_playback_tests` debug 137 例、candidate 193 例、debug 布局 6/6、shared 两预设各 2/2、架构与隔离门禁 3/3。
- 全局格式门禁：本轮改动的源码里 17 个文件未按 clang-format 输出，已统一格式化（`a977e01a`），`cuexis_format_check` 恢复通过。

## 39. T-08 独立 RR-4 公共面（2026-11-24）

- 候选实验 facade（`gameplay`、`gameplay_realtime`、`gameplay_replay`）与逐符号转发、候选 `FILE_SET` 与默认安装拒绝：**成立**。默认前缀编译实验头必须失败、未 opt in 的 `find_package` 必须被拒，两条负例都实际命中。
- `detail::ExecutionHostAccess` build-only 入口、`CUEXIS_PLAYBACK_API` 逐函数导出、三处 friend 与 `host_candidate.cpp` 消费同步：**成立**。`rr_sdk_execution_host_shared` 证明 Player 与测试只 import 同一个候选 `cuexis_playback` DLL，bridge 21 条、真实 host Pause/Resume/Seek/Close 68 条断言通过。
- 候选 hooks 拆分：**成立**。默认闭包不含候选 hook 声明，实验闭包每个 hook 只有一个定义，`cuexis_rr_playback_isolation` 与安装消费者同一套证据核验。
- replay identity 与 frame layout 的窄内部入口迁移、F313/F316 具名 include 封闭：**成立**。全应用反向依赖与目录搬迁按卡面留 T-14。
- RR-F209/F412：**成立**。reference host 改为 Result 驱动，不再等待未进入的 Playback `SessionState::Failed`；公开枚举保留，删除仍走所属接口组退出条件。
- 共享导出对照：候选 219→275（新增 56，移除 0，其中 39 个实验符号、17 个内部符号，各含一个两重载）；默认 109→109（0 增 0 减）。候选门禁正例退出 0，两个负例分别以缺符号与默认拒绝候选 detail 符号退出 1。
- 四配置安装消费者、facade 兼容消费者、reference-host staging：**成立**（复用既有构建目录，未做 `--fresh` 与全量 CTest）。`--fresh` 四配置与全量 CTest 连同符号移除变异负例列为 T-09 补证项，不能按已通过计。
- 风险面：实验 shared 新增 56 个导出符号，是限定策略变更；候选 facade 尚未获准发布，保留候选面，不预填退役版本。

## 40. T-06 第三轮：诊断、资源去重与 retained 用例（2026-11-24）

- RR-F419/`rr_frame_diagnostics`：**成立**。注册在既有 `cuexis_player_control_tests`，常规路径断言 `renderMicroseconds` 有限非负，受控 2 ms renderer 首帧即报 ≥1000 µs，`notePresented` 与 `validatePresented` 看到同一值，证明赋值先于钩子。`0` 的语义按“低于微秒分辨率的一次真实测量”表述，不再承诺恰好为零。
- F207 五类资源去重：**成立**。`resource_scope.cpp` 的五段 typed load 与五段 fallback 合并为两个按 Tag 分派的模板，Entry/Lease variant、索引、回滚边界与诊断 severity/code/context/cause 排序全部保留；新增五类共用路径与 depth/type/fallback 用例，资源用例 14/14 通过。`fallback_failed` 与 scope 级 `dependency_cycle` 在当前构造下不可达，记无法核实并附原因。
- RR-F428：**成立**。假后端 close 后 `rebuild()`/`resize()` 返回 `presentation.renderer.closed` 且 generation 不前进；真实 GL 释放后返回 `render.opengl.backend_unavailable`，后续 submit/present 仍失败。原用例把“close 后 rebuild 成功”编码成预期，已按合同改正。
- RR-F421：**成立**。能力缓存改为已发布缓存任意线程直读、首次初始化只允许 owner 主线程且活 context、非 owner 未初始化查询返回未初始化集，真实 GL 前后两次跨线程取证。
- RR-F427：**部分成立**。owner 路径（析构、move-assign 入站、discard）用例成立；跨线程 detach 实现为改状态前 `std::terminate()`，进程内无断言可测，未做子进程死亡探针。
- RR-F415：**部分成立**。读者普查显示 `mutationEpoch` 生产 0 读者，唯一读者是 PD 寿命探针的等值断言；按卡面“仅清理确认无用途的副本”条件未满足，保留字段并逐条引用证据。
- retained 两向模式与请求选择差异：**成立**。legacy handle+有 target、layout handle+`nullopt` 两向都在帧 ID/attempt/reservation 前记终态 `noRetainedFrame`（新增 `FrameDelivery::refuse`），重复请求同终态，随后匹配模式复用原 handle/serial；Default handle 时 BestFit 请求被拒、同选择复用。
- CI 适配：`rr_frame_layout_shared` 在无 OpenGL 上下文的宿主上把真实 Player smoke 记为 NOT CHECKED 而不是产品失败；本地 NVIDIA 上下文仍真实执行。`cuexis_rr_sdk_facade_compat` 需要 vcvars 环境，未加载 MSVC 环境时嵌套 configure 会因缺库失败并误报，运行说明需写明这一点。

## 41. T-10 前三轮：值层、计分与编译目标骨架（2026-11-24）

- 值层：**成立**。四个 Prepared 身份声明与 `StableDeclarationId`/`PhaseKind`/`Outcome`/`FactCategory`/`RequirementIdentity` 移到独立头，旧作者头改为转引；四个自包含 TU 单独编译，include trace 不含作者/图/编译根。
- RR-F132 旧身份字节：**成立（仅旧字节）**。改动前保存 `graded=0` 3425 B、`graded=1` 3592 B 基线，搬迁与格式化后逐字节相同；新身份分层未实现。
- 计分与释放域：**成立**。`normalized_score` 的整数舍入、模式/表/单元校验、奖励段与 `deriveScoreBasis` 在 GP-04 向量上通过；局部 release 域 `(850,1000,4)={846,1000}`、`(1000,1020,4)={996,1020}` 与钳位有独立断言；整数 Fold 尚未接到当次推进。
- 作者 CLI 拆分：**成立**。`cuexis_gameplay_author_cli` 独立目标，author 只剩纯作者源；codemodel 证明 author 无 Playback/CXC 边，`cuexis_gameplay_assemble` 与 `cuexis_chart_candidate` 改链 CLI，tools OFF 时不创建。
- 运行 records 与 Prepared 存储：**成立**。v3 DTO 放在 `cuexis::judgement::runtime`，旧 `PreparedRequirement`(192 B) 与 `element_sizes.cpp` 基线零改动；`runtime::PreparedGameplay` 复制共享存储，源向量销毁后 records/身份/字典仍可读，字典顺序、basis 篡改与超限拒绝都有用例。
- `cuexis_judgement_compile`：**部分成立**。目标已真实创建（STATIC，PUBLIC 链 Judgement/Core），有 legacy→runtime 视图桥、默认启测与 RPA 私有边、架构方向检查；但运行内核仍消费旧 `PreparedGameplay`，作者/图/timebase 源仍在 `cuexis_judgement`（44 个源），消费者作者头阴性仍编译成功。
- 运行内核 `advance`、`receiveCanonicalBatch`、编号先分配、`advanceStopCut`、`acceptedIngressThrough`、Resume 编号共用、Playback owning 结算投影、容量码与 shared 精确导出：**不成立**（未实施）。
- 裁定：`PreparedRequirement` 同名冲突采用独立 `runtime` 命名空间，不改旧类型名与 element-size 基线。`cuexis_rr_advance_contract` 已注册并通过，覆盖值层、GP-02 域、GP-04 基数与存储寿命；GP-02 完整推进、GP-03、CLK-02 与 Stop 回放仍未覆盖。

## 42. F508 与 F135 复核裁定（2026-11-24）

外部复核结论按两部分采纳。

- RR-F508 按“内容卸载”和“控制生命周期终结”分开处理。内容卸载清 Runtime、Gameplay、时钟映射、tail 转移、frame 布局与 committed presentation token；`hostFence`、accepted control/decision、`confirmedHostContext` 保留到 Close 终态确认，再由 `releaseExecutionFence`、`completeExecutionClose` 或无 fence 终态分支清理。PlaybackSession 不新增四槽终态回执，重放由宿主步骤账本按完整身份匹配负责，命中已完成记录直接返回旧结果，新内容提交后未命中旧回执的 proof 必须拒绝。无 fence Close 只在 accepted 身份匹配且账本证明参与者已清理时成立；未接纳归 stale，Suspended 或效果未知保留清理状态。
- 复核更正：六条可独立复现的 worker 用例（B4、C10、C4、B5 两处、R1 两处），不是七条；R0 的观测宏在预设中关闭，不能独立核实。逐字段隔离表明只有 `hostFence`、`acceptedHostControl`/`acceptedHostDecision` 必须跨内容卸载保留，其余三个字段清零不冲突。T-17 删除的 `rr_session_unload_state` 直接写槽、绕过真实 fence 守卫，只证明清理代码会执行。`unload()` 目前也未清 `framings` 与 `committedPresentationToken`，归 T-06 内容卸载补验。
- RR-F135 保留 interned Error 方向。实施前用尺寸探针比较“每字段 `variant<string, InternedText>`”与“`variant<OwnedTextPair, InternedTextPair>`”两种形状，按各工具链的 sizeof/alignof 选择；`InternedText` 必须静态存储期，保留 owning 构造与 nothrow move；OOM 路径不得调用 `withContext`、`withCause` 或 cause 深拷贝；失败阶段用固定枚举随故障回执传递。持续 OOM 测试要求连续三次交付的码与阶段一致、`optional<Result>` 复制零分配，并覆盖 MSVC、GCC、Clang。公开布局变化按 0.10.0 处理，重生成 element-size 基线，最终候选需 owner 的版本审批评论。

T-10 第九轮（GP-04 多单元、最小 ReplayRecord/replay）与 T-12（timing 库、编译闭包、chart 时间适配、beat-us 消费者）已随 `662b03e7` 推送。

## 43. F508 生命周期拆分落地与 PR 47 CI 修复（2026-11-24）

- RR-F508 内容卸载与控制生命周期拆分：**成立**。内容卸载清 Runtime、Gameplay、调度器、时钟映射、`executionMapping`、`tailTransition`、`framings` 与 committed presentation token，保留 `hostFence`、accepted control/decision 与 `confirmedHostContext`；Session 变 Empty 且 generation 递增，Empty 再卸载不 bump。Close 终态由 `releaseExecutionFence`、`completeExecutionClose` 与无 fence 分支清理；`retireExecutionStep` 改走内容卸载，Close 前重放仍走完整 proof；新内容提交后旧 proof 归 `host.rpa.context_stale`。`rr_session_unload_lifecycle` 六个 SECTION 通过；`-L rpa` 186/186、`-L execution-host` 71/71；候选 playback 195 用例 / 35794 断言；默认闭包 137 用例 / 17556 断言；架构与格式门禁通过。证据在 `out/review/stage-07-rr/T-17/lifecycle-split/`。未做：shared 导出、设备、无 fence 独立 worker 用例。
- 隔离门禁 Chart 源表漂移：**成立并已修复**。T-11/T-12 新增的 `chart_v5_loader.cpp`、`chart_v5_timing.cpp`、`compiled_chart_timing.cpp`、`timing_source_adapter.cpp` 未同步进 `cmake/VerifyPlaybackCandidateIsolation.cmake` 的三张源表，候选预设退出 8；补齐后 `candidate-debug` 与 `debug` 的 `cuexis_rr_playback_isolation` 退出 0（`f00439c3`）。
- PR 47 远端编译红灯：**成立并已修复**。`advance_kernel.cpp` 缺 `<limits>` 被 GCC/Clang 拒绝；`legacy_prepared_view.cpp` 六个转换记录默认初始化触发 MSVC Release maybe-uninitialized；`chart_v5_loader.cpp` 的 82 KiB schema 字面量触发 Clang `-Woverlength-strings`。分别补 include、值初始化、按 TU 关闭该可移植性告警（`80c121b4`）；本地 GCC 全量构建、MSVC Release `cuexis_judgement_compile`、`candidate-debug` 的 `cuexis_chart_tools` 与格式检查退出 0。以上修复已随 `662b03e7` 推送；远端复跑后编译项转绿，GCC/MinGW 的新失败落在 F135 探针，见 §45。
- F135 形状探针：**成立**。形状 2 在 MSVC/Clang/GCC 上 `Error` 104→112 B，会话槽位增量约为形状 1 的一半；零分配构造与复制、三次持续 OOM、nothrow move 与静态存储期负例通过，采用形状 2（task-34 实施中）。证据在 `out/review/stage-07-rr/investigations/f135-shape/`。
- PR 48 治理树引导：**成立（已合并）**。docs 快照加入 master 目标事实、四个旧命名豁免、检查脚本与日期版本后，`Documentation contracts` 与 `Version advancement (pre-merge)` 通过，PR 达 40 项通过、4 项跳过、0 失败；owner 合并为 `43eb0c94`，PR 47 的 PR 事件自此有含治理树的可信 base。
- 本轮本地提交 `c85cfa61`（F508 拆分）、`80c121b4`（编译修复）、`f00439c3`（隔离源表），均已随 `662b03e7` 推送。

## 44. F135 interned Error 实施（2026-11-24）

- Error 形状 2：**成立**。`core::Error` 改为单个 `std::variant<OwnedTextPair, InternedTextPair>`；MSVC Release `/MD /O2` 实测 `sizeof(Error)` 104→112、`optional<Error>` 112→120、`FaultSlot` 保持 56 B。`context` 改为惰性 `shared_ptr` 写时复制，避免 MSVC Debug STL 的 vector proxy 破坏零分配；move 构造/赋值 `noexcept` 并有 `static_assert`，旧 owning 构造语义保留。Debug 布局为 Error 128、optional 136，`presentation_materializer` 的断言按 Debug/Release 分列 144/280 与 128/264。
- 零分配与静态存储期：**成立**。MSVC 重载全局 new 计数下，interned 构造/复制、`optional<Error>` 复制、`optional<Result<int>>` 错误态复制均为 0 次；GCC 16.1 与 Clang 22.1.8 独立探针一致且不抛。`InternedText` 只开放私有数组构造与 `consteval intern()`；string_view/std::string/c_str/自动数组/constexpr 局部数组/直接构造六类负例在三编译器均非零退出，字面量正例通过。
- 持续 OOM 交付：**成立**。观测桥连续三次 query 故障注入在 fail-all 下每次 0 分配、不抛，三次 code 均为 `host.rpa.allocation_failed`、stage 均为 `query`、均为 interned；`frameObservationInjectedFaultAttempts` 增 3，Unknown/retained 计数不变，FaultSlot reason=allocation、stage=query。OwnerChannel::poll 对 interned 回复三次 fail-all 复制零分配，ack 后返回 `context_stale`。
- 26 处预构建 `unexpected(allocationFailure_)`：**成立**。观测桥 5 处改为 `host.rpa.allocation_failed` 加固定 `ErrorStage`；其余 21 处（host_protocol 10、host_protocol_ledger 9、renderer_owner 2）按合同限定保留 `host.rpa.capacity_exceeded`，只改 interned 交付与阶段表达，未改稳定码；OOM 路径不调用 `withContext`/`withCause`。`presentOwnedFrame` 的 bad_alloc cause、`create`/`copyPresentReceipt` 与 OwnerChannel 三个 catch 同步改 interned。
- element-size 基线：**成立**。按 `audit_layout.py` 在 MSVC Release 全量重生成，F135 行与探针一致（SessionChannelSlot 40000、ControlReceiptSlot 37240、JournalFrameSlot 464、optional_PresentReceipt 240 等）；同时带出与 F135 无关的既有 HEAD 漂移（FramePayload 304→880、HistorySlot 208→240、ConsumerSlot 1192→1224、DeliveryFingerprint 160→192、DispatchToken 1→16，基线自 `739b6f34` 后未更新），派生期望常量 163842128→163842704，预算乘数未改。
- 验证：**成立（候选与默认闭包）**。lead 在 `candidate-debug` 重跑 `F135` 七例全过；子代理记录 `candidate-debug`/`candidate-headless-debug` 各 `-L rpa` 187/187、`debug` 70/70 与 core 42/2651、`mingw-headless-debug` 71/71、MinGW candidate 观测/通道两例通过，`cuexis_architecture_tests` 通过，格式门禁在修复既有 `beat_us_compile.cpp` 断行后通过。证据在 `out/review/stage-07-rr/F135/`。
- 独立复核：**成立（部分项无法核实）**。独立代理按复核报告（`out/review/stage-07-rr/F135/verify/report.md`，本地证据，不入库）重做尺寸、零分配、OOM、负编译与基线重跑，12 项检查通过，未发现高中严重度缺陷；MSVC Release `Error` 112、`optional<Error>` 120、`FaultSlot` 56，旧头 104/112 对照成立；`audit_layout.py` 全量重跑的 42 个 sizes 键与提交 JSON 一致，frame bound +576 只来自 `FramePayload`。观测桥 `.cpp` 实际有 7 个 `allocation_failed` 交付点（5 个预构建加 `create`/`copyPresentReceipt`），运行覆盖 `configure`/`query`/`create`，`observe`/`expire`/`activate` 只做代码核对；shared、Release 全量构建与 Clang 项目内 ctest 未做。子代理报告中“格式门禁仍失败”与“未改 docs/版本号”两处陈述不成立，已完成版本扫齐。
- 版本推进：`cmake/CuexisVersion.cmake` 的 SDK API 升到 0.10.0，日期构建随后因 master 合入推进到 26.11.24-2；文档当前声明、参考宿主默认值与外部消费者门禁同步；`2c4cc392`、`ecc40759` 覆盖文档与代码两侧，owner 审批评论已按授权代发，绑定 `662b03e7` 与 UTC 2026-11-24。
- 未做：Release 全量构建/ctest、shared/candidate-shared、Clang 的项目内 ctest 入口（只有独立探针与编译负例）；MSVC Debug `tl::expected` 下 owning Error 的异常拷贝会在未构造成员上析构，OOM 可复制保证限定 interned 错误态；26 处之外的 `rematerializeRetainedSnapshot`、audio_owner/capture_route 的 catch 仍为 owning 错误，不在持续 OOM 保证内。SDK API 按 0.10.0 推进，owner 审批评论已代发。

## 45. PR 47 推送后的 CI 失败与修复（2026-11-24）

PR 47 以 `662b03e7` 推送后，PR 事件与 push 事件共 7 类 job 变红。逐条核对完整 workflow 日志后归为三类，均已在本地修复，尚未推送。

- Documentation contracts：`docs/api/realtime-host-boundary.md` 两处、`docs/stage_plans/completed/stage-07-rr/findings.md` 一处用相对链接指向未入库的 `out/` 证据。改为纯文本路径后，带 git 历史的完整检查通过，不含 `out/` 的 HEAD 归档也不再报断链（只报无 `.git` 时保护检查不可用）。
- GCC Release、GCC Shared Release、MinGW release：同一用例 `F135 allocation probe fails every allocation and counts attempts`。用例里的 `new int(7); delete` 在 -O2 被整段优化，`threw` 与 `attempts` 都落空；MinGW release 的 job 日志被截断，看起来像测试中断，完整日志显示 1263 个用例都跑完，仅第 36 个失败。改用直接 `::operator new` 调用（`3af70852`）。
- Clang ASan + UBSan（含 shader-tools、media-tools）：`Diagnostics sort by stable machine-readable fields` 触发 alloc-dealloc mismatch。探针只替换了 plain new/delete，而 libstdc++ 的 `stable_sort` 临时缓冲走 nothrow new、再经 sized delete 释放。把 nothrow new/delete 与 sized delete 一并替换后，分配与释放成对（同提交）。

本地验证：MinGW g++ `-O2` 独立驱动上，旧写法 `threw=0`、`attempts=0`，新写法 `threw=1`、`attempts=1`；`std::stable_sort` 的临时缓冲经替换后的 nothrow new 计数 1，说明释放路径已配对。`debug` 的 F135 与 Diagnostics 11 例、MSVC Release 同类 11 例、格式与文档门禁通过；整套 GCC/Clang/MinGW 结果仍待推送后 CI 复跑。

同批补了本机构建入口：`build.ps1` 与 `tools/msvc-env.ps1` 用 vswhere 定位 VS，在当前进程导入 VsDevCmd 并保留 `VCPKG_ROOT`，标准预设不再需要手写 vcvars 路径；`mingw-*` 预设跳过导入。提交为 `ae503315`、`6ed02400`、`c7327d11`、`433817a8`。

## 46. T-10 GP-03 内核面关闭（2026-11-25）

GP-03 内核面经实现与两轮独立复核关闭，提交 `a0575ae9`。方向改为按选中 grade table 的 Exact 带推导、无表无方向；普通推进的 timer 落封用 `horizon − windowCloseThreshold`；F4 故障分级由真实异常产生（`bad_alloc`→resource、`overflow_error`→arithmetic、其余→invariant）；补齐 C 键 advance 的 `/run` 互拒、StopCut run mismatch、seal 前分配失败注入；`judgement.advance.output_capacity_insufficient` 注册并替换旧的 `capability.budget_insufficient`，逆行统一 `judgement.timebase.time_reversal`。

验证：`cuexis_rr_timing_contract` 6900 assertions、`cuexis_rr_advance_contract` 629、judgement 241 cases/63265 assertions、playback 195 cases/36078 assertions，architecture、diagnostics codes、格式与文档门禁通过。T-12 的 GP-01/02/04 轨迹与 F302 安装隔离一并落地。

未关闭：D2 同局恢复（无 restore）、Playback owning DTO/摘要投影、`AdvanceOutcome` 边界（采用方案 B：`AdvanceSummary` 留内核，session/Playback 边界 `toAdvanceOutcome`）、A1 平凡性与 I2 非空终局断言缺口、`frontier` 与 `processedThrough` 口径待钉死。`arithmetic` 分支目前只有注入可达；完全相同的 `(scope,epoch)` 没有实例 token，无法区分。

## 47. T-10 Playback owning DTO 与投影（2026-11-25）

Playback owning DTO 与投影落地，提交 `30cf935d`。实验头新增 `GameplayRunKey`、`GameplayAdvanceOutcome`、`GameplaySettlementBuffer` 等值类型与 `prepareGameplaySettlementBuffer`、新 `advanceGameplay(session, horizon, run, buffer)` 重载；buffer 只导出析构、move、`at`、`dictionary`，seal 后 `project` 为 `noexcept` 且只复制定长字段。内核 `AdvanceSummary` 布局不变，`toAdvanceOutcome(summary, run)` 在边界补 `run` 与 `score` 命名。

验证：static 定向 556 assertions、全量 196 cases/36634 assertions；shared 定向 531、全量 187 cases/29971 assertions；分配窗口单 section 25 assertions，对照段证明探针生效且窗口内零分配；候选 shared 只新增 7 个允许符号，默认库 0；MinGW Itanium 符号名已用 g++ 探针核对。两轮独立复核均判四项修复成立。

未关闭：安装消费者真实构造 buffer 依赖 T-13 的 v3 prepared；legacy 内核输入切换与 v3 运行归 `JudgementSession` 未做；同局恢复（D2）仍缺 restore；T-14 需要的 `run()/preparedIdentity()/capacity()` 访问器与合同导出面待同卡扩展；短 Hold 的 `break/Early/−151` 字面场景由内核 GP-02 覆盖，Playback 测试当前用无选表场景验证 −151 的 error 与空 grade/direction。

## 48. 当前目标单版本维护（2026-11-29）

owner 在本次对话明确选择路线五：“只维护最新的谱面格式以及gameplay”。接受范围与原因见 [ADR 0048](../../../adr/0048-latest-chart-gameplay-only.md)。当前目标见 [CURRENT_STATUS](../../../CURRENT_STATUS.md)。

此前 §24 及后续记录中的旧谱直读、旧规则/Replay 等价、兼容窗口及通用跨代迁移要求，在当前与后继开发线的持续维护范围内由本决定替代。owner 随后明确“测试和构建约束不能松，省下的只能是旧代码和维护负担”。D-20 正式旧谱语料缺口、F132 旧身份对照及旧 Writer 专属验收保留原未核实状态；相关旧代码实际退役并验证调用关系后才能改记不适用，不能凭本决定直接关闭。仍服务当前目标的共享路径、身份、损失检查与原子输出继续按修订任务卡验证，原有构建和测试强度保持。

本次是范围调整，未执行旧代码删除或默认入口切换，不把原发现改为已修，不把未复核改为已核实，也不改写旧报告及原始断言。新版本自身的正确性、失败行为和不支持版本拒绝仍须实际取证。

## 49. T-06 验收专项复核（2026-12-02）

本节保留初轮静态复核，并追加同日 owner 回传与产品运行证据；不改写 §36、§38、§40 的历史结论。T-06 总体仍为**部分成立**，非空作者画幅表跨 T-11/T-13 保留。

- RR-F207 受验切片：**成立（仅正常资源路径）**。headless-debug 的 7 个选定 ResourceScope 用例 7/7、128 assertions 通过，覆盖 key index、五类共享加载、传递闭包、缓存 fallback、depth/type、部分失败回滚与 Required 不复用 fallback。`fallback_failed` 的 owner guard 与 scope 级 `dependency_cycle` 的建库拒环仍静态不可达，动态命中证据仍缺失；原有检查和测试保留，不新增破坏不变量的探针。整体 finding 维持原“未复核 / 开放”，不升级为已修，也不代 owner 接受例外。
- RR-F427：**成立（局部验收）**。Windows MSVC debug/真实 GL 下，presentation renderer 与 OpenGL 后端各 6 assertions 通过；析构和 move-assign 两个错线程场景均 `exit=91` 且完整 marker 匹配，owner 控制路径 `exit=0`，相邻生命周期 4/4。只覆盖本次本地环境，不提升为跨平台或阶段接受。
- 真实 Player smoke：修复前 shared-debug 重建复现成功 reload 发布 Paused 后 Frame 5 未到 625 ms，失败为 `player.smoke_test.transparent_frame_invalid`。修复只在 smoke reload 后显式 Play；shared-debug、candidate-shared-debug、static debug 均完成 6 帧，Frame 5 摘要 `18316288860163381829`，消费者摘要 `ea6dc57b97c837da`。
- 格式门禁：中途曾在 21:19 因 `player_smoke.cpp` 未格式化失败；格式化后整仓 `cuexis_format_check` 于 21:29 退出 0，最终工作树格式状态通过。

关键 out 回执已压缩为 `docs/stage_reports/stages/stage-07-rr/evidence/t-06/2026-12-02/` 下的简短结果摘要，最终格式回执另保留为脱敏摘要；来源与 SHA-256 见[证据清单](../../../stage_reports/stages/stage-07-rr/evidence/t-06/2026-12-02/manifest.txt)。独立 checkout 不依赖原始 `out/` 路径。完整说明见 [T-06 验收专项复核](../../../stage_reports/stages/stage-07-rr/verification/2026-12-02-t-06-acceptance-review.md)。

## 50. RR-F207 受控动态测试域（2026-12-03 补录）

本节保留 §40、§49 与原报告的时点结论，只追加最终测试域闭环。F207 专用对象位于 `tests/assets`：专用 target `cuexis_assets_scope_injected_tests` 编译从产品 `resource_scope.cpp` 生成的输入副本，生成器要求恰好一个 fallback 注入点和两个记录查找点；测试头以 scoped input replacement 与旁路错误观察触发完整公开 scope `request()` 事务。普通 `cuexis_assets_tests` 仍链接产品库，生产源、安装头、合同、产品范围与旧门禁均未改变；根 active-target 与依赖 allowlist 均登记最终 target。

Kuhn 于 2026-12-02 完成最终独立验证：普通套件 28/357、注入套件 2/110、ResourceScope/ResourceManager CTest 21/21、Runtime/Portable 4/4。五类 fallback 65 assertions 均从公开请求触发并检查诊断、回滚与恢复；cycle 45 assertions 验证三层 `assets.resource.dependency_failed` 完整指向 `assets.resource.dependency_cycle`，同时核对既有 lease、manager metrics 和后续恢复。owner guard 14、真实 `AssetDatabase::create` 建库拒环 6、manager expiration 9 与 manager fallback failure 46 assertions 同时成立。

F207 因此记 `已核实 / 已修`；该处置只关闭本 finding，不把 T-06 或阶段矩阵提升为完成。完整来源与代码哈希见[F207 controlled results](../../../stage_reports/stages/stage-07-rr/evidence/t-06/2026-12-02/f207-controlled-results.txt)。

## 51. D-20 旧语料与旧成品直读登记（2026-12-05）

本节按 [ADR 0048](../../../adr/0048-latest-chart-gameplay-only.md) 登记 D-20 旧兼容义务的当前适用范围，只做范围与证据口径登记，不新增开发任务、不改任何 finding 状态、不把历史缺证改成通过。D-20 原决定与 2026-11-29 修订继续有效；ADR 0048 撤销的是未来持续旧兼容承诺，现役旧代码的质量门禁不撤销。

- **正式发行判定语料**：仍为空集且无法核实。两套外部设备包都不是正式发行（无 tag、发行说明、发布清单或对外交付记录），清点与哈希见[外部旧设备验收包清点](../../../stage_reports/stages/stage-07-rr/readiness/2026-11-23-external-legacy-corpus.md)与登记册 §31；可执行内部候选语料（包 A/B）在旧、当前实现的聚合重放结果一致，见 §33，但这只证明内部候选与同构建 replay 自洽，不能升级为正式发行回归，也不能替代逐音符窗口、跨实现 replay 字节或设备输入证据。
- **旧成品无源直读、旧规则/旧 Replay/成绩等价**：按 ADR 0048 不再作为未来开发与发行的必交项。保留的旧组合、hash、L1–L4 输入、F1/F2 夹具、现役测试和原始失败继续保留；D-20/F132 未核实项不因本节登记关闭。
- **退役条件**：只有相关旧代码实际从所有受支持构建路径退役、且调用方清理有证据后，才能把对应专属测试按退役证据标不适用；此前旧代码仍编译或被调用时，其缺证、拒绝反例与失败继续登记并阻塞退出。不能以 ADR 0048 或本节登记直接删除测试、豁免失败或把未运行项写成通过。
- **T-13 范围**：T-13 不为 D-20 新增旧支持组合；当前 Chart v5＋Gameplay v3 使用自身源、成品、显式版本和不支持版本拒绝 fixture 验收，验收口径见 [T-13 任务级验收](tasks/T-13.md#任务级验收)及卡面“D-20 旧官方语料…不再作为未来开发必交”段。旧公共 API/安装面仍按各自现行合同执行。
- **登记结论**：D-20 后续按“正式旧语料不适用、内部候选语料可回归、现役旧路径保留原门禁”记录；这不是开发项，也不是阶段级完成声明。历史报告与登记册原文不改写。

## 52. T-13 普通源入口的 profile 准入（2026-12-10）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F548 | 原严重度：P1<br>普通源入口经 CXC 内存、CXC 文件或 Project 加载时，宿主 normalization 或 execution profile 与谱面不匹配仍获准。源编译把宿主声明写入 GPH0，随后选中条目的准入检查用同一宿主值与写入值作比较。 | 2026-12-10，`e095b49dfa86fc8f6973ddc677a18c787a6019fc`，Windows MSVC `candidate-headless-debug` 全量无筛选 CTest（退出码 8）。[rr_cxc_gameplay_normal_entry_tokens](../../../../tests/cxc/gameplay_package_playback_tests.cpp) 的 normalization/execution × CXC 内存/文件/Project 共六个源入口分支在 `REQUIRE_FALSE(rejected)` 失败，Packed/Graph 对应的十二个拒绝断言均通过。日志 `E:\cx13-evidence\headless-frozen\full-ctest.log`。 | 已核实 | 已修 | T-13 | 依据：[执行与归一化 profile](contracts/prepared-artifact.md#执行与归一化-profile)及[身份终结](contracts/prepared-artifact.md#身份终结)。<br>复核者：Avicenna、Banach、本轮 lead（本轮关闭核证）、Tesla、Plato、Galileo（历史复现）。<br>复核证据：2026-12-10 `4bfcbce1`，Headless 通过、Shared 通过。见[方案一双 Debug 回执](../../../stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-option1-frozen-debug.md)。历史复现见下。<br>改动修订：`7ea75012`、`a0d7316de05129b0c60ca77e1dec2a7236c0f153`，在 `4bfcbce12ba7604c45aee76617ad8992cbf9f201`（tree `ad5a3622879ffe719813454802966e0f5c4924bf`）复验。<br>实际验证：`rr_cxc_gameplay_normal_entry_tokens`，2026-12-10 `4bfcbce1`，Headless 通过、Shared 通过。见[方案一双 Debug 回执](../../../stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-option1-frozen-debug.md)。<br>理由：Banach 独立复核两套全量，本轮 lead 核对三入口匹配与失配诊断。普通入口用例在 Headless 和 Shared 各通过 436 条断言。<br>决定依据：2026-12-10 owner 在 `7ea75012` 记录的方案一裁定，及[方案一双 Debug 回执](../../../stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-option1-frozen-debug.md)。<br>原复现历史：依据：[源输入与 lowering](contracts/prepared-artifact.md#源输入与-lowering)规定 Chart 决定最终值、CXT 同字段须与 Chart 一致，[身份终结](contracts/prepared-artifact.md#身份终结)规定宿主声明须匹配 GPH0，且不得改写 payload。普通作者源到 GPH0 的 execution profile 精确映射待 owner 裁定。 复核者：Tesla（独立运行结果复核）、Plato、Galileo（源码与合同复核）。 复核证据：`e095b49d` 的 [compiled_source.cpp](../../../../engine/gameplay_packed/src/compiled_source.cpp) 第 347–353 行在生成 GPH0 前以宿主声明覆盖两个 profile，[gameplay_selected_entry_internal.hpp](../../../../engine/playback/src/gameplay_selected_entry_internal.hpp) 读取 GPH0 后比较相同值。`255715fc` 的 headless 全量与 shared 定向 CTest 均复现六处失败，见 `E:\cx13-evidence\headless\full-ctest.log` 和 `E:\cx13-evidence\shared\18-followup-ctest.log`（shared 使用本地测试链接调整，见 `E:\cx13-evidence\shared\19-local-test-wiring.diff`）。 |

## 53. T-13 成品准备预算首错（2026-12-10）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F549 | 原严重度：P2<br>同一成品既超出 `PrepareGameplayLimits.maxRequirements`，又有关系、摘要或宿主 execution 失配时，Capsule5 和 Graph2 会先返回后者。仅有该预算失败时，错误缺合同表 2a 规定的 `reason`、`budgetId`、`limit` 和 `requiredAtLeast`。 | 2026-12-10，Lorentz 在 Windows MSVC `candidate-headless-debug` 的独立复核树，用与 `4bfcbce1` 一致的 Reader、Judgement 和金样执行八种用例。以一条 GPR0、`maxRequirements=1` 为各分支对照，只把限额改为 0 后，两载体共六条预期先报预算的断言失败。Catch2 退出 42，668 条断言中 662 条通过。原始日志 `E:\cx13-evidence\option1-takeover\budget-probe-test.log`，源码绑定、对照和重跑入口见同目录 `budget-probe-seek-proof.md`。 | 已核实 | 已修 | T-13 | 依据：[稳定拒绝顺序](contracts/prepared-artifact.md#限额与稳定拒绝)把预算 2a 排在关系 3 与摘要 4 之前。该复现只核实 `maxRequirements` 一项。<br>复核者：Lorentz（独立实跑）、本轮 lead（日志与源码核对）。<br>复核证据：`935a075f` 的 Reader 已在最终准备预算前检查 TIM1/TIME 关系与成品摘要；`7ea75012` 在最终准备前加入宿主 execution 校验。冻结修订 `4bfcbce1` 的组合探针实际返回 `timing_source_mismatch`、`compiled_digest_mismatch` 或 `token_mismatch`，两种载体的单独限额对照均返回 `capability.budget_insufficient` 并缺上述字段。<br>历史处置：开放<br>改动修订：`2f885957`、`949d724c`、`af13577b`、`1c40d785`、`336d8532`，最终产品检查点 `336d85323d139a6d10ed29a372a6970417f1922c`（tree `875afb6c4d6dc833319cb58abe53122af87a1771`）。<br>实际验证：2026-12-11 由 wave11 验收会话在 `336d8532` 上执行 Shared 1,689 与 Headless 1,541 注册的双 Debug 全量矩阵，两套均 0 失败、退出 0，两套构建后 Reader 定向各 9 例、各 6,411 条断言（合计 18 例/12,822 条）通过，F549 定向 CTest 12/12 通过，红绿向量见 `E:/cx13-evidence/wave11-closeout/f549-worker/`。见[波次 11 验收报告](../../../stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-acceptance.md)。<br>理由：合同把实测预算 2a 排在关系 3 与摘要 4 之前，修复让两种直接 Reader 与共享校验层按结构、实测 `maxRequirements`、TIM1/TIME 关系、摘要与宿主镜像的顺序返回，并补齐单独限额对照缺的 `reason`、`budgetId`、`limit`、`requiredAtLeast` 字段。<br>决定依据：[稳定拒绝顺序](contracts/prepared-artifact.md#限额与稳定拒绝)与 T-13 任务级验收对 PA-04/TT-06 首错的要求，实际运行与独立复核回执见 `E:/cx13-evidence/wave11-closeout/pause-review-receipt.txt`。 |

## 54. T-13 成品结构诊断上下文（2026-12-10）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F550 | 原严重度：P3<br>直接 Capsule5 和 Graph2 Reader 的部分结构错误没有 `encoding`、`severity`、`faulted`。 | 2026-12-10，Lorentz 在 Windows MSVC `candidate-headless-debug` 独立复核树用与 `4bfcbce1` 一致的 Reader 源码和临时观察探针运行两例。两载体的 GPH0 空 profile `scalar_invalid` 和 BHV1 版本 `invalid_enum` 均缺三项上下文。原日志 `E:/cx13-evidence/option1-takeover/diagnostic-context-probe-test.log`。 | 已核实 | 已修 | T-13 | 依据：[限额与稳定拒绝](contracts/prepared-artifact.md#限额与稳定拒绝)规定两种成品的错误上下文。<br>复核者：Avicenna（基线与转交链审查）、Lorentz（复现）、本轮 lead（原始日志核对）。<br>复核证据：`935a075f` 的共享 `wireError` 已缺三项；现行 Graph2 映射和 Playback 选中成品入口转交已有字段。冻结后复现保留两载体各自 code、`reason`、`fieldPath`。后续需在公共 Reader 边界统一验证结构诊断上下文。<br>历史处置：开放<br>改动修订：`0139dc2c`、`270572a2`，最终产品检查点 `336d85323d139a6d10ed29a372a6970417f1922c`（tree `875afb6c4d6dc833319cb58abe53122af87a1771`）。<br>实际验证：2026-12-11 由 wave11 验收会话在 `336d8532` 上执行 Shared 1,689 与 Headless 1,541 注册的双 Debug 全量矩阵，两套均 0 失败、退出 0，两套构建后 Reader 定向 9 例/6,411 断言通过；两载体错误上下文红绿探针与 Debug/Retail STL 分配注入见 `E:/cx13-evidence/wave11-closeout/f550-worker/`。见[波次 11 验收报告](../../../stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-acceptance.md)。<br>理由：两种直接 Reader 的结构错误现在补 `encoding`、`severity`、`faulted`，保留既有字段、Graph2 错误映射与 Playback 转交行为，并让 Debug STL 的 Core 上下文追加在分配失败时保留原错误。<br>决定依据：[限额与稳定拒绝](contracts/prepared-artifact.md#限额与稳定拒绝)要求两种成品错误带上下文，交叉复核（Herschel、Mill）回执见 `E:/cx13-evidence/wave11-closeout/pause-review-receipt.txt`。 |

## 55. T-15 暂停重载首帧前混入非零音频（2026-12-11）

<!-- cuexis-findings: definitions -->
| ID | 原始发现 | 原始依据 | 核验状态 | 处置状态 | 责任/任务 | 当前处置依据 |
| --- | --- | --- | --- | --- | --- | --- |
| RR-F551 | 原严重度：P2<br>候选 Player 在暂停后最小化窗口，经 F5 重载并恢复窗口时，新音频流在首帧前混入非零样本。重载最终暂停。 | 2026-12-11，Wegener 在 `c36d01d4f77e3a2e932535c5e9a97b1dd12cb9fc` 的 Windows MSVC Candidate Debug 隔离树加临时探针，经真实 SDL 按键和窗口事件在 Senary Audio WASAPI 端点运行三次。零 target 等待期间无替代开流。恢复后首个非零 postmix 早于首次正式 present 调用 6.349–8.536 ms，三次运行退出 0。证据 `E:/cx13-evidence/wave11-closeout/paused-reload/`。 | 已核实 | 已修 | T-15 | 依据：[P4-02](contracts/render-player-writer.md#所有权暂停与收尾)要求静音暂停重载。<br>复核者：Averroes 独立复核，Lead 技术验收（2026-12-15）。<br>复核证据：[T-15 WASAPI 时序表](tasks/T-15.md#证据)、`lead-f551-timing-20261215-151401.json` 和 `lead-audio-static-20261215-150250-396.log`。<br>理由：两次记录的替代流在首次呈现确认和显式播放请求之后才出现非零样本。<br>决定依据：owner 批准 2C 复用既有听测并核对自动时序，5B 授权逐项技术验收。<br>改动修订：2026-12-14 受验 Debug 探针程序 SHA-256 `30a2ea36fbf6692d271fade788bca211c030b621df9e50fc37a406fda2f35024`，对应暂停加载和首帧恢复路径。<br>实际验证：`after-07` 与 `after-07-playing` 在首帧后 111.239、111.247 ms 首次出现非零样本，均退出 0。静音首帧和 Reload 暂停两例通过。`after-06` 退出 1，保留为历史失败。普通入口听测仅佐证整体听感，范围限于具名设备及 Debug 观测点。<br>历史复核记录（截至本次验收前）：依据：[P4-02](contracts/render-player-writer.md#所有权暂停与收尾)要求 F5 重载以静音 Paused@0 收尾。<br>复核者：Wegener（独立设备实跑）、本轮 lead（原始日志、时间线及归档哈希复核）。<br>复核证据：[设备观测](../../../stage_reports/stages/stage-07-rr/verification/2026-12-11-paused-reload-wasapi.md#暂停-f5-重载的设备观测)记录测试专用 Capsule5、实际窗口恢复及 postmix 测点。正式入口、磁盘 A/B、端点回录和失败恢复仍待各自实测。<br>2026-12-14 续核：复核者追加 Codex（2026-12-14）；复核证据追加：[机器摘要](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-findings/2026-12-14-rr-resume-evidence-summary.json)，f551/pause-cut.log（[f551] 1 case/36 assertions 通过）、resume-target-01.log #1316 同名用例 Passed、device1（Debug 26.12.12-1-dev，SHA-256 C57F151B9E5984B4AA7E270260BBE8CFFE3B3520B60903F336CB9AE378077E6C，AMD Radeon 780M，48000 Hz 2ch/480 frames/10 ms，暂停保时钟、失败重载保留 A、F5 恢复静音 Paused@0、Play 接受、90/90 行、dropped=0/underrun=0、exit 0）、play1（30 s/7996 行、30000 ms ended、dropped=0/underrun=0、exit 0）；早先 ctest-f551.log #534 与 ctest-f551-debug-info.log #595 的 host.rpa.clock_invalid 失败和原 2026-12-11 证据均保留；人工听测：整体听感正常，第二次仅重复部分操作，严格逐项顺序未核实（该证据根无原始听测日志）；剩余条件：正式入口、磁盘 A/B、端点回录、失败恢复、多设备/Release/全矩阵证据与 owner/T-09 对 RR-F551 的处置和阶段接受仍未给出，单机单端点 Debug 证据不能替代签署，保持开放 |

## 附录 处置记录（按日期保留，§12–§16）

本附录保留各轮审查的处置记录，按当时时点成立，不改写结论；编号沿用历史顺序，故排在 §17 之后阅读。

### 12. 提案复核记录（2026-11-21）

本节保留上一轮文档处置的原有结论；本轮收敛与验收状态见 §13。

本轮以 `ed1537fd` 为文档修订依据，核对本地 `Cuexis-Stage-7-RR-PR47-审查报告-2026-11-21.md` 与源码、台账和 owner 已接受共识。该外部报告是待验材料；P1–P6 是提案编号，与本册严重度编号无关。按 owner 本轮补设计授权，P1–P5 五项设计缺口均已有待审推荐；下表只记录核对判断，详细设计见链接。

| 项 | 结论 | 核对与文档处置 | 证据与详细设计 |
| --- | --- | --- | --- |
| P1 | 部分成立 | 作者类型、头链、target 分离与成品装载校验确有边界缺口；“必须至少四个 target”未获证明，仅链接依赖也不足以满足已接受目标。D-06/D-10 已订正为拆出的运行内核在头文件与链接上仅依赖 `core`；类型、构建与安装、装载、当次输出及旧 SDK 迁移已补待审方案。 | [当前头链](../../../../engine/judgement/include/cuexis/judgement/kernel_types.hpp)、[装载校验](../../../../engine/gameplay_packed/src/gameplay_capsule_read.cpp)；[D-21](architecture-design.md#d-21-谱面表现与判定共用拍位换算)、[P1](simplification-proposal.md#p1-数据与-sdk) |
| P2 | 部分成立 | 原 D-23 的约数示例未冻结整数取整；把约数与 P2 待审 floor 规则判为已接受合同的硬冲突不成立。具体矩形、帧布局与整数用例已补待审方案，不在台账预先选定。 | [D-23](architecture-design.md#d-23-谱面画面比例与宿主尺寸)、[P2](simplification-proposal.md#p2-渲染与兼容迁移) |
| P3 | 部分成立 | 报告混用 Chart 的定拍位停顿与 Judgement 的拍位区间冻结/终点跳变两种模型；不能直接用旧区间 fixture 推断新模型必然改变同一接受集。新 Chart 的量化退化、碰撞、负拍/零拍边界及 clamp/seek 已补待审方案；旧零拍相邻区间样例保留，单区间跨零沿旧规则。 | [Chart 表示](../../../../engine/chart/include/cuexis/chart/timing_map.hpp)、[Judgement 表示](../../../../engine/judgement/include/cuexis/judgement/timebase_profile.hpp)；[D-21](architecture-design.md#d-21-谱面表现与判定共用拍位换算)、[P3](simplification-proposal.md#p3-时间与会话时钟) |
| P4 | 部分成立 | 台账确有漂移；owner 已接受目标 `R=Retry`、Reload 另键，F5 仍为推荐。源码 `R=Reload` 是未迁移现状；“Retry 键未定”的判断已不适用。Failed 装载恢复、设备状态矩阵、旧 Rebuild 职责迁移及无音轨与启动交互已补待审方案；Empty 仍只走首次 Load。 | [当前按键接线](../../../../app/player/src/player_assembly.cpp)；[D-13](architecture-design.md)、[P4](simplification-proposal.md#p4-player-与旧控制权) |
| P5 | 部分成立 | 损失接口、首批目标版本、旧签名同批退出，以及输入到转换模型的损失记录与 Writer 损失合并，均已补待审方案；写入前报告具体已知损失、覆盖由 Studio／第三方决定的原则已获接受，不再列为未决归属。 | [当前 Writer](../../../../engine/chart/include/cuexis/chart/chart_writer.hpp)；[P5](simplification-proposal.md#p5-写回与诊断)、[D-19 保存职责](architecture-design.md#d-19-sdk-示例与宿主试用) |
| P6 | 部分成立 | plan 漏登 D-23–D-25、D-15 局间保留漏同步成立，本轮作摘要订正并标明历史替代。D-05 仅限定 RR-3；RR-4 独立前置和实施授权边界已明列。历史基线与当前文档依据须分别绑定，不能据相差提交数推断全部源码事实失效。 | [台账与实施状态](plan.md#4-已确认方向与决策台账)、[D-15](architecture-design.md)、[P6](simplification-proposal.md#p6-迁移与验收) |

历史研究继续绑定 `aac83e5e`。本轮实跑 `git diff --name-status aac83e5e..ed1537fd -- engine app tests CMakeLists.txt CMakePresets.json cmake/CuexisVersion.cmake vcpkg.json`，列出变化仅为根 CMake、Presets、版本、`engine/debug/CMakeLists.txt`、删除 `engine/particles/CMakeLists.txt`、`tests/pd/CMakeLists.txt` 与 `vcpkg.json`；该范围内 `engine/chart`、`engine/judgement`、`engine/playback` 及 `app/player` 实现源码无差异。这是有限差异核对，未重跑历史证据命令，不证明当前构建、安装面或运行验收通过。

本轮修正状态为文档订正与待审设计补齐，实现未验；详细提案由[附页](architecture-design.md)和[提案](simplification-proposal.md)维护，新增 P1–P6 技术推荐仍待审。本轮统一文档校验状态与结果以 [HANDOFF](../../../HANDOFF.md) 为准。

### 13. 可实施性审查处置（2026-11-21）

输入为本地 `pr47-stage-07-rr-plan-review-2026-11-21.md`（PR #47，`9623efa321fe488e9c6b8549f7059283020c1861`）。报告指出合同缺口及拆分未落地，**成立**；对照落点逐项登记在[可实施性索引](design-readiness.md#缺口追踪)。本轮推荐已具体化为候选合同，拆分已落盘；owner 已接受方向继续由[附页](architecture-design.md)维护。采用和实施证据分别见[计划](plan.md#唯一派单授权入口)、[验收](acceptance.md)。不改写 §12 的历史裁定。

历史研究绑定 `aac83e5e`；`ed1537fd` 是上一轮文档对照。当前设计核对使用 `9623efa3`。本轮静态比较 `git diff --name-status aac83e5e..9623efa3 -- engine app tests CMakeLists.txt CMakePresets.json cmake tools vcpkg.json`，可见根 CMake、候选 preset、版本及清单、debug CMake、`engine/particles/CMakeLists.txt` 删除、PD 测试 CMake、`tools/CMakeLists.txt` 与验证工具变化；其中工具构建登记含 `cuexis_asset_importer`。该范围内 Chart/Judgement/Playback/Player 实现源码无差异。此核对不沿用旧安装、运行或构建证据。实施核验按 [T-01](tasks/T-01.md) 记录实际 SHA、变化对象及需重跑用例。

本轮验证以 [HANDOFF](../../../HANDOFF.md#验证状态) 为准。新增技术实现、安装和运行验收未开始；延期与范围不随设计补齐而变化。

### 14. 自主技术收敛与任务对齐（2026-11-22）

本轮承接 §13 的审查基线，在 owner 已授权自主细化设计的范围内收敛合同、对齐任务并开展独立冷启动审查。已有共识由[架构附页](architecture-design.md)保留；本轮补充的技术细节由代理按该边界形成，不记为 owner 逐字接受，不改变历史审查及受限退出结论。

架构附页已接入运行、时间与判定，画幅、Player 与写回，以及后继成品和 CXC 源包的候选合同。任务与证据要求见[架构附页](architecture-design.md#6-已接受的行为边界与候选合同入口)、[可实施性索引](design-readiness.md)及[验收](acceptance.md)。

三合同与 16 卡已对齐；四组无父上下文首轮审查发现、作者补全及原审查者最终复验记录在[本轮可实施性报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-design-readiness-review.md)。设计判断为**成立**：Huygens、Epicurus、Bacon、Nash 全部成立，无本轮未决合同项。Epicurus 三处 fixture 与原六项规则均闭合；Bacon 定义体 typed span／stable merge 及关联 fixture 阻断关闭。报告转录四组 tool 回执作为耐久记录，并列出每卡首改、测试、正反例和停止条件的冷启动定位证据。

Einstein 独立调度阴性与集成路由核对在其快照内成立；主代理 18 项独立 Fraction/整数算例成立，位宽为 160/128 位。主代理本批链接／标题锚、尾空白与保护段检查成立，证据路径、哈希与限制见报告。主代理已生成 MAP／AGENTS 并完成最终组合文档检查，文档、正式事实检查、16 卡调度、17 项检查器测试及 diff 全部 exit 0；实际日志位于 `out/review/stage-07-rr/T-01/main-final-20261122/`。本次唯一补录已完成，设计收敛及本单元文档工作收尾并停止修改。Einstein 随后 `--capture` 封存最终文件及独立再验，固定证据目录 `out/review/stage-07-rr/T-01/final-20261122/` 的读取口径见报告，不再回写本批文件。本轮生产实现未开始，文档门禁、算术复算和设计审查不替代运行验收或阶段采用；D-05 与 NEXT 采用规则不变。验证路由见 [HANDOFF](../../../HANDOFF.md#验证状态)。

### 15. Astra 执行者复审（2026-11-22）

首次复审时，合并结论为**部分成立**。[当期报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-astra-executor-review.md#结果与证据)列出逐项证据、触发、最小修正和两项撤回记录。以下九项在首次登记时均待收敛。

- P1：AX-01 默认 shared 帧调用；AX-02 裸 Reader 身份参照；AX-03 RPA 作者测试依赖；AX-04 Retry 生产命令前置。
- P2：AX-05 同 tick 接纳与提交；AX-06 成功窗阶段序号；AX-07 Graph 相机键；AX-08 迁移 CLI 验收配置；AX-09 其他打包工具帮助归属。

#### Astra 九项设计修订

AX-01 至 AX-09 均已写入候选合同或任务卡；逐项落点、实施时的正反例及交叉复验回执见[修订报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-astra-review-resolution.md)。生产未实施。

AX-05 / RR-F131：首次登记把两个入口的稳定码判作互换；首次复审又误以为同一原 tick 的不同 subject 能在旧 submit 触发 dispatch collision。普通规范化 (`false`) 与旧执行 (`true`) 各有既定首错；后者在路由前已拒绝同原 tick 的不同 subject。用原 tick 900/901 汇到 901 才触发本例的 dispatch collision。保留旧 profile §8 与既有生产输入逻辑，RPA occurrence 分开验收。见 [T-03](tasks/T-03.md#任务级验收)和[纠正依据](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-astra-review-resolution.md#结果与证据)。

### 16. 独立 checkout 复审处置（2026-11-22）

owner 转交对 `8599c83a` 的复审，按 IR-01–IR-20 分开核对类型与构建、数据生产、渲染接线、宿主控制、任务与证据。逐项裁定、修订及实际验证见[本轮报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-checkout-review-resolution.md)。§14/15 保留原时点判断，旧九项通过不代表本轮新发现已经覆盖。

主代理已复现七段卡结构的漏检并补检查器、对应反例及 active/candidate 区分；T-01 改为跨平台哈希和显式采用基线。候选 schema、诊断码与目标尚待任务交付的事实，按创建责任及前置是否完整判断，不把尚未实施本身登记为设计失败。A-N 仍只移交候选设计；本次核实不扩大 D-05 或后继采用范围。

### 2026-12-16 直接迁移复核

按[当前验收范围](acceptance.md#发布与迁移门禁)复核 F122、F209、F210、F306、F308、F309、F405、F408、F410、F510 和既有处置。T-15 核对重开获准后至首帧前再次失去可绘制窗口的失败路径及关闭时序；T-16 核对 F402 正规化辅助函数的限制参数。原始发现和历史证据按当时范围保留。

### 直接迁移复验进展（2026-12-16）

本轮复核迁移前登记为开放的 10 项及 75 项既有处置。原“10 项开放”仅表示迁移前状态，不代表当前仍有 10 项开放；这 10 项均已逐项复核，现行状态以各定义行末的“直接迁移复核”处置为准。历史证据只对应各自基线。[逐项复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。

| 发现 | 现行行为与复核范围 |
| --- | --- |
| F122 | 移除 PreparedPlayback 的公共构造方法，渲染器经不安装的 PreparedPresentationAccess 访问。PresentationCandidateInput 仍为两个渲染适配器所需的数据。 |
| F123 | 保留解析器按内置 ID 识别的行为；与 F408 一并移除无读者的版本字段，原版本字段保护说明只对应迁移前。 |
| F209 | 删除不可达的 SessionState::Failed。参考宿主按操作错误处理失败，Gameplay 与 Player 自己的故障状态保留。 |
| F210 | 删除 ShaderStage 和 shaderGlslEs300。能力验证和实际 GLSL ES 300 生成仍执行。 |
| F306 | 候选调用移到 experimental 自由函数与内部宿主入口，PlaybackSession 和 PlaybackSource 不随候选宏增删成员。 |
| F308 | 普通音频定位合并到 reverseSeekSourcePositionFromMs，分别舍入并检查范围。实时映射仍按有理数求逆；模拟增量参与摘要、运行时和自然结束判断。 |
| F309 | 删除旧 RenderFrame、RenderBackend、renderPresentationFrame 路径，启动清屏改用 presentStartupClear。正式提交及交换仍走 submit 和 present。 |
| F310 | 原分类中休眠字段与候选成员已变化。以 F209、F210、F306、F408、F410 及安装消费者复验为准。 |
| F405 | 构造能力移入内部桥接；默认和候选的上下文错误码分开验证。 |
| F408 | 删除 shaderGlslEs300 和 builtInRendererProfileVersion，保留实际能力预检与着色器输出。 |
| F410 | 删除无投影的 Created、Configured，保留 Prepared=2 和 Faulted=3；内核投影测试已检查数值。 |
| F412 | 未写入的 Failed 已随 F209 删除，参考宿主继续检查每次操作的结果。 |
| F429 | 上下文不可用时放弃 GL 名称和对应记账，释放表现资源的 CPU 所有权。控制失败、跨线程关闭拒绝及重复关闭在候选 Static 定向 9/9 中通过（`134338591-rr-focused-test.log`）。 |
| F437 | 五个查询在 Release 下遇到非创建线程时返回空值，不读取可变会话数据；单参数 reload 在读取上一帧前拒绝错误线程。会话类型为构造期常量。独立 Release 66 例、11,884 条断言通过（`134142788-runtime-only-release-test.log`），另跑线程用例 3 例、22 条断言。 |
| F510 | 实验判定 Seek 使用独立的实验入口，普通 Seek 的准入条件独立，未改变候选资格。 |
| F524 | 启动清屏的最后一个消费者已迁移，旧渲染入口随 F309 删除。 |

候选 Static Debug 中间验证：桥接与内核等 9/9，Player 控制与准备 112/112，Playback 283 例、42,253 条断言。候选 Shared 重建后定向验证 8/8，包含无效桥接上下文及音频定位的半微秒、非有限数和范围拒绝（本机 `133020789-shared-focused-test.log`）。具体范围见[交接页](../../../HANDOFF.md#验证状态)。

直接迁移同源基线（Windows MSVC，选定用例）：`debug` 272/272、`candidate-debug` 454/454、`shared-debug` 12/12、`candidate-shared-debug` 18/18、`candidate-headless-debug` 9/9。默认与候选均验证安装消费者和运行/编译库符号，两套 Shared 验证导出。F505 的旧区间 Stop 映射由编译库独占，运行库无此符号。F510 只接受实验范围内的实现和拒绝路径。

后续候选 Player 定向复验：`candidate-debug` 32/32、`candidate-shared-debug` 31/31、`candidate-headless-debug` 22/22。恢复激活后失败先请求停音，首帧暂停等待可处理退出。测试音轨准备失败及复验见验证矩阵 `player_followup`。

### 2026-12-17 RR-F506 当前 HEAD 复核

在 `22fe33f339a9b8599a709180afabda19baea13ab` 上执行 Candidate Static Player 增量构建（运行前后程序哈希一致），并将 `rr_player_realtime_positive_f506_retry_reload_source_swap` 连续执行 50 次，50/50 通过。每次均核对 A→Retry 保持 A、F5 读取 B 后暂停及逻辑读取数 1/1/2。旧版首轮失败后，同一程序单独复验前 43 次通过，第 44 次在 Retry 成功后、确认 Reload 前再次失败。旧日志未证实是关闭失败，根因未知，保留原判。当前 50 次通过确认修正路径在此用例的当前 HEAD 行为，不证明旧故障根因，也不覆盖 Release、并发 TOCTOU 或物理设备。二进制身份、测试脚本与日志哈希见[T-09 当前 HEAD 回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-17-current-head/t09-a05-review.json)。
