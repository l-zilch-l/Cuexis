# T-07 20 个 ID 与 T-08 F306/F405/F510 静态复核

状态：evidence

更新日期：2026-12-14

<!-- cuexis-meta
id: REPORT-stage-07-rr.t07-t08-findings-2026-12-14
status: evidence
authority: none
date: 2026-12-14
-->

## 结论

- T-07 20 个具名 ID 的当前事实静态复核：**成立**；18 项记 `已核实 / 已处置`，2 项（F210、F408）保留 `已核实 / 开放` 并列明 D-19 保护与恢复门槛。结论不代替 T-09 核实、运行验证或 owner 签署。
- T-08 RR-F306：**成立**。兼容新增与消费者证据已存在，旧公共类宏成员与符号仍在，D-19 退出条件未满足，保持开放与兼容保留。
- T-08 RR-F405：**成立**。`PreparedPlayback::materializePresentation` 仍在默认安装头与实现中可达 `host.rpa.*`；合同明确它不属于 RR-4 窄迁移，沿独立 R5 窗口保护，保持开放。
- T-08 RR-F510：**部分成立**。候选 Judgement seek、实验 facade 与候选 CMake 已存在，历史路由已订正；默认 SDK 未晋升，新 seek 的既定延期与恢复条件继续有效，保持开放。
- T-07 原处置清单取证：**无法核实/缺失**。卡面与提交 `c2511c30` 指向的 `out/review/stage-07-rr/T-07/T-07-dispositions.md` 在 `E:\Cuexis-latest`、`E:\Cuexis-worktree`、`E:\cx13-evidence` 均不存在。

## 范围与方法

- 基线：`stage-7-rr`，HEAD `17a3318aed37dc0a34946fff8a6945623e0eb70e`，tree `086c3f501b87150bd147cdf0aff321c9bbf47ca5`，相对 `origin/stage-7-rr` 为 ahead 30 / behind 0。
- 工作树存在他人既有未提交修改与未跟踪文件；本轮未清理、未回滚、未改实现或测试；按追加授权更新 `docs/formats/CHART_FORMAT.md`，只读核对 `T-14.md` 且未修改 T-14 卡。行号引用对应当前工作树（HEAD 加既有 diff）。
- 依据：当前源码与合同、`T-07.md`、`T-08.md`、`T-09.md`、`T-14.md`、`T-12.md`、`acceptance.md`、`plan.md`，以及 git 提交 `c2511c30`、`77157702`、`fd48ab09`、`74c39baf`、`aab5c7dd`、`616b5be4`、`0063dfb9`、`9e2880f1`、`ce5b5588`。
- 未构建、未运行产品测试或安装/导出/ABI 门禁、未提交；未运行会改写生成物的生成器。

## 执行记录

```text
git rev-parse HEAD -> 17a3318aed37dc0a34946fff8a6945623e0eb70e
git rev-list --left-right --count origin/stage-7-rr...HEAD -> 0 30
Test-Path out/review/stage-07-rr/T-07/T-07-dispositions.md -> False
Test-Path E:\Cuexis-worktree\out\review\stage-07-rr\T-07\T-07-dispositions.md -> False
Test-Path E:\cx13-evidence\stage-7-rr\T-07\T-07-dispositions.md -> False
git show c2511c30 --stat -> 16 files，提交信息称 20 项 RR-F 处置并引用 out/review/stage-07-rr/T-07/
静态核对：当前工作树源码与合同、提交 diff、文本检索
F133：CHART_FORMAT.md:525 新增旧重载限制；T-12 card-coverage.txt:33；生产调用仅 runtime_session.cpp:396 传完整 sample
F205：Diagnostics add/append 静态扫描 157 行，156 行未消费 bool；逐项检查有界结果与 append 目标
F406/F407：按 T-14.md:265 矩阵逐 producer/状态核对；T-14.md:271 残余保留
python -B tools/verification/check_findings.py --base-ref 17a3318aed37dc0a34946fff8a6945623e0eb70e -> 153 definitions，exit 0
python -B tools/check_docs.py -> 825 Markdown、20 candidate JSON/CXT，exit 0
python -B tools/verification/check_docs_facts.py --list -> version-drift 0，SDK 0.10.0，build 26.12.12-1，exit 0
git diff --check -- CHART_FORMAT.md findings.md T-07.md T-08.md 复核回执 -> exit 0
```

## 结果与证据

### T-07 20 个 ID

T-07 卡与提交 `c2511c30`（2026-12-05）均称 20 项处置，但原清单缺失。本轮按卡面核心范围复核 20 个 ID；卡面另列的 F143 归 T-16，F135/F207 归 T-06，不计入这 20 项，也不改其登记处置。

| ID | 当前核验 | 当前代码/合同/历史依据 | 处置与残余 |
| --- | --- | --- | --- |
| F133 | 部分成立（限制已补文） | `CHART_FORMAT.md:525` 已补旧毫秒重载限制；`behavior_system.hpp:10-26`、`behavior_system.cpp:185-238`；`tests/behavior/behavior_system_tests.cpp:118-192`、`tests/runtime/behavior_runtime_tests.cpp:323-338`、`tests/chart/rr_timing_step_tests.cpp:31-44`；T-12 `card-coverage.txt:33` 记录先前行为切片通过，生产调用检索仅 `runtime_session.cpp:396` 传完整 sample | 已核实/已处置；保留旧重载，未重跑测试 |
| F201 | 不成立（缺口已订正） | `OVERVIEW.md:103-117` 已补 `GameplayOverride` 并链接 `ANIMATION_MIXING.md`；`runtime_session.cpp:413-472` 显式调用序一致；`c2511c30` | 已核实/已处置；仅文档订正，无行为改变 |
| F204 | 部分成立 | `property.hpp:63-74` 明示枚举值不作顺序，`property_helpers.hpp:29-37`、`property_resolver.cpp:289-330,638-671` 表明 `seenLayers` 只做同层检测；`runtime_session.cpp:413-472`、`GAMEPLAY_V2_SPEC.md:33-37` 明确实际顺序；`c2511c30` | 已核实/已处置；枚举值和运行顺序保留 |
| F205 | 部分成立（协议分工已核实） | `diagnostic.hpp:56-75`、`diagnostic.cpp:48-78,104-106`；有界工厂均为 Error 级 limit diagnostic，`runtime_session.cpp:218,224,259,263`、`cxc_writer.cpp:174-212`、`playback_session_prepared.cpp:429-454`、`schema.cpp:50`；engine/app 扫描 157 行 add/append 调用、156 行忽略 bool | 已核实/已处置；未发现需补检查却丢失截断标记的调用，bool 仍无 nodiscard |
| F206 | 部分成立 | `content_provider.cpp:144-145,213,241` 仍有 `shared_ptr{new ...}`，同文件 `:197` 使用 `make_shared`；原异常安全缺陷不成立，私有 ctor 阻碍直接替换 | 已核实/已处置；保留现状，不把可选优化写成修复 |
| F210 | 成立（休眠公开面保留） | `presentation.hpp:41-44,208` 仍有 `ShaderStage` 与 `shaderGlslEs300`；C++ 检索无 `stage_unsupported` 生产点；`MATERIAL_SHADER.md:607` 明示尚未产出；T-08 final-matrix 摘要 G08 dormant | 已核实/开放；不删除、不启用，退出沿 T-08/D-19 |
| F218 | 部分成立 | `app/studio/CMakeLists.txt:1-2` 只有 custom target；`app/CMakeLists.txt:1-2` 未接入 Studio；`engine/particles` 不存在 | 已核实/已处置；保持未启用，不新增能力 |
| F404 | 不成立（职责已明示） | `schema.hpp:3-21` 与 `schema.cpp:39-56`：非法 schema 返 Error，实例违规入 Diagnostics，成功 Result 表示操作成功；`c2511c30` | 已核实/已处置；合同解释订正，不改实现 |
| F406 | 不成立（原“恒 created”过宽） | `playback_session_execution.cpp:501-506` 只产初始 created；`execution_control.hpp:131-144`；`frame_observation.cpp:390-438,645-680,724-725`；`T-14.md:265` | 已核实/已处置；职责矩阵一致，T-14 设备与未列参与方残余仍归 T-14 |
| F407 | 不成立（原“半实现”过宽） | `execution_control.hpp:85-93`；capture `capture_route.cpp:209-213,380-382,449-451`；software query `playback_session_execution.cpp:566-595`；commit/retire `host_candidate.cpp:218,303-305`；audio `audio_owner.cpp:204,237-238,261-277`；renderer `renderer_owner.hpp:342-363`；`T-14.md:265` | 已核实/已处置；9 字段按参与方与阶段分配，T-14 设备与未列参与方残余仍归 T-14 |
| F408 | 部分成立 | `presentation.hpp:202-208` 两字段仍在；`open_gl_presentation.cpp:105`、`tests/render/open_gl_config_tests.cpp:172`、`tests/playback/presentation_shader_tests.cpp:602,618` 消费 `builtInRendererProfileVersion`；`shaderGlslEs300` 仍休眠；G08 分类 | 已核实/开放；D-19 保留保护与恢复门槛，不据零消费删除 |
| F409 | 成立（注释原不实，已订正） | `execution_kernel_archive.cpp:326-340` 改为复制 active RuntimeState 一次且非 O(1)，代码仍深拷贝；`c2511c30` | 已核实/已处置；仅注释订正，深拷贝保留 |
| F411 | 成立（旧注释已订正） | `judgement_session_runtime.hpp:197-202` 写 prepared flag 与 owner/Release 边界；`session.cpp:420-458,724-760` 成功后置位，`:354-366` reset 清零，`:1180-1183` 读取；`c2511c30` | 已核实/已处置；不改生命周期与观察约束 |
| F413 | 成立（原承诺已删） | `world.hpp:3-7` 写明 owner-thread、Debug assert、不支持并发；`thread_checker.cpp:16-20` 仅非 NDEBUG 断言；`c2511c30` | 已核实/已处置；仅文档订正，无并发安全修复声明 |
| F414 | 部分成立 | `world.hpp:125-128` 说明 caller-maintained flag；`runtime_session.hpp:250-286` 在 mutable `withWorld()` 边界失效；`transform_system.cpp:145-158,465-475` 校验拓扑；`c2511c30` | 已核实/已处置；注释与职责边界订正，缓存行为未改 |
| F416 | 不成立（空转判断错误） | `property_resolver.cpp:525-581` 保存 previous 并在 rollback 恢复、清 `committed_`；`tests/world/property_tests.cpp:138-157,445-469` 覆盖 | 已核实/已处置；实际恢复成立，不强行接入生产 |
| F422 | 成立（旧注释误导，已订正） | `shader_cache.hpp:88-91` 写明专用 `std::thread` 返回前 join、无后台 worker；`shader_pipeline_cache.cpp:29-41` 一致；`c2511c30` | 已核实/已处置；仅注释，不声称异步能力 |
| F429 | 部分成立 | `open_gl_backend.cpp:3-7` 已改；`:664-705` 错误线程/空 context 无日志返回，make-current 失败才 warning 并释放 presentation，debug GPU 句柄不删；`c2511c30` | 已核实/已处置；只订正日志承诺，未补日志、未声称资源泄漏已修 |
| F437 | 部分成立 | `runtime_session.hpp:230-234` 写明 owner-thread 与 Release 无跨线程安全；`runtime_session_overrides.cpp:250-253,383-401` 五个 const 入口仅 `assertCurrent`；`thread_checker.cpp:16-20` Debug only；`c2511c30` | 已核实/已处置；按现有政策记录限制，不改行为 |
| F438 | 不成立（符合既有政策） | `math.hpp:52-89` 的 Result 入口为 `noexcept`；`CODE_POLICY.md:43` 规定无法构造 Error 的 OOM 为进程级 Fatal | 已核实/已处置；不外推 F135 局部无分配保证，无代码修复 |

### 2026-12-14 追加核验（F133/F205/F406/F407）

- **F133 旧毫秒重载限制与 T-12 样本/回归：成立。** `docs/formats/CHART_FORMAT.md` 已在 v3 Behavior 段补入旧 `BehaviorSystem::evaluate(program, chartTimeMs, writes)` 的限制：内部 Beat 固定为 0，v1 Keyframe 仍读 `chartTimeMs`，v3 Event 与 Step 均按 Beat 0 采样（`startBeat <= 0` 返回该事件值，`startBeat > 0` 保持初始 baseline，Step 取 Beat 0 及之前最后一条，否则保持初始 baseline）；含 Beat 0 之后 Event/Step 的内容必须使用完整 `BehaviorSample`，不得由 `chartTimeMs` 反推 Beat。现有回归源码：`tests/behavior/behavior_system_tests.cpp:118-192` 对照旧重载与完整 sample 的 Event/Step（含正、零、负拍与边界）；`tests/runtime/behavior_runtime_tests.cpp:323-338` 验证 RuntimeSession 按真实 Beat 采样 Event；`tests/chart/rr_timing_step_tests.cpp:31-44` 用 `TimingMap::timeToBeat` 构造完整 sample 校验 Step 边界。T-12 卡 L27/L39/L57 明确该写域与预期，`evidence/t-12/2026-12-03/card-coverage.txt:33` 记录先前 behavior 5/39、runtime 56/10924、时间库 11/176 的行为切片通过；本轮未复跑。生产调用静态检索只有 `engine/runtime/src/runtime_session.cpp:396`，传入完整 `BehaviorSample`；其余命中为声明与测试，未发现需要拍位却走旧毫秒重载的生产调用。
- **F205 按需调用审计：成立（按有界协议）。** `Diagnostics` 有界构造将容量 0 规范为 1 并保留 limit diagnostic（`diagnostic.cpp:48-60`），`add` 到限时以 limit diagnostic 替换末项并置 `limitReached()`（`:51-66,104-106`），`append` 逐项经 `add` 传播到目标容量（`:68-78`）。各模块有界工厂均使用 Error 级 limit diagnostic：`chart/src/diagnostic_limit.hpp:11-19`、`assets/src/asset_database.cpp:33-37`、`assets/src/resource_manager_resource_detail.hpp:87-91`、`cxc/src/cxc_package_helpers.hpp:64-68`、`project/src/project_loader_read_helpers.hpp:53-57`、`playback_session_prepare_capabilities.cpp:113-119`、`shader_cache.cpp:669-674`。engine/app 静态扫描命中 157 行 Diagnostics 的 add/append 调用，其中 156 行未消费返回 bool；逐项检查忽略返回值的 append 目标和有界结果：目标均为返回/移出的结果、调用方传入的 Diagnostics 或随后检查 `hasErrors() || limitReached()` 的累积器（`runtime_session.cpp:218,224,259,263`、`cxc_writer.cpp:174-212`、`playback_session_prepared.cpp:429-454`、`schema.cpp:39-56`）。未发现需要完整 diagnostics 却丢失截断标记的按需调用；`add/append` 的 bool 仍无 `[[nodiscard]]`，保留为接口易用性残余，不改代码。
- **F406 对照 T-14 职责矩阵：成立。** Playback 初始 membership 在 `playback_session_execution.cpp:501-506` 恒填 `FeedbackStatus::created`；宿主 ledger `frame_observation.cpp:390-438` 接收该成员时，若 ID 已落入记录的丢失窗口则直接记 `unknownEvidence`，否则记 `created`。此后 `frame_observation.cpp:645-647` 在提交成功时置 `confirmedPresent`，`:648-649` 对非 created/已确认观测记录 `laterConfirmed`，`:650-652` 在呈现 unknown 时将 created 置 `unknownEvidence`，覆盖/回执丢失路径 `:217-218,240-241,292-293,336-337,363-364` 同样置 `unknownEvidence`，`:664-680` 到期时按证据置 `expiredUnconfirmed` 或 `unknownEvidence`，`:724-725` 控制上下文替换时置 `canceledByControl`。这与 `T-14.md:265` 的职责矩阵一致；T-14 卡 L267-L270 记录的运行结果不是本轮执行，L271 的真实设备与未列参与方残余继续归 T-14。
- **F407 对照 T-14 职责矩阵：成立。** `StepEffects` 共九字段（`execution_control.hpp:85-93`：generation、position、cut、pauseEpoch、callbackIsolated、referencesReleased、sealedFactCursor、foldedFactCursor、payloadIdentity）。逐 producer 核对：capture cut 填 position/cut/pauseEpoch（`capture_route.cpp:380-382`），resumeRoute 填 cut/payloadIdentity/pauseEpoch（`:449-451`），close 填 generation/callbackIsolated/referencesReleased/cut/pauseEpoch（`:209-213`）；software owner 查询填 generation/position/sealedFactCursor/foldedFactCursor（`playback_session_execution.cpp:566-595`，即 4/9），commit 仅填 generation（`host_candidate.cpp:218`），retire 填 generation/callbackIsolated/referencesReleased（`host_candidate.cpp:303-305`，worker retire 同见 `session_worker_owner.cpp:327-329`）；audio 填 generation/position/callbackIsolated/referencesReleased（`audio_owner.cpp:204,237-238,261-277`）；renderer 填 generation/callbackIsolated/referencesReleased（`renderer_owner.hpp:342-363`）。与 `T-14.md:265` 逐项一致，未发现矩阵外生产者或把 4/9 当半实现的问题；T-14 卡 L271 的设备与未列参与方残余继续由 T-14 承接。

### T-08 F306/F405/F510 逐组

- **RR-F306（成立，保持开放）**：`playback_session.hpp:24-28,287-389,476-486` 与 `playback_source.hpp:10-12,109-145` 仍有候选宏分支和私有 helper 分支。`fd48ab09` 交付实验 facade、逐符号转发、`detail::ExecutionHostAccess`、hooks 拆分与精确导出门禁，`74c39baf` 归档到[2026-11-24 T-08 交付报告](../../implementation/2026-11-24-t-08-rr4-surface.md)，但兼容新增未移除旧宏成员。恢复条件：至少一个实际过渡发布版本、替代入口稳定、宿主与独立安装消费者正反例、受影响类布局/类型身份/符号精确门禁、owner 退出批准；此前保留旧声明和符号。
- **RR-F405（成立，保持开放并受保护）**：`playback_session.hpp:256-260` 无条件声明 `PreparedPlayback::materializePresentation`；`playback_session_prepared.cpp:21-90` 无条件定义并返回 `host.rpa.*`；默认安装 `FILE_SET` 仍包含该头（`engine/playback/CMakeLists.txt:148-163`）。`render-player-writer.md:161-165` 与 `runtime-timing.md:135` 明确它不属于 RR-4 窄迁移，T-08 无删除授权。恢复条件：独立 R5 窗口内实际过渡发布、替代入口稳定、独立宿主与安装消费者正反验证、ABI/布局门禁及 owner 批准后，才可迁入 `ExecutionHostAccess` 或退役。
- **RR-F510（部分成立，保持开放）**：两个 `seekGameplay` 仍位于候选宏块（`playback_session.hpp:287,356-362,389`），实现 TU 和实验 facade 均受候选条件（`playback_session_gameplay_seek.cpp:13-29,254-269`、`experimental/gameplay_replay.hpp:36-44`），候选 `CMakeLists.txt:99-142` 编译并安装；`execution_host_access.hpp:82-87` 提供仓内候选访问。历史提交 `ce5b5588` 已把 historical 文档与 ADR 0043 指向 RPA 合同 §4、V2 Spec Fact Ledger 重建段和 V2 ABI 域 9；`runtime-timing.md:542,616` 仍延期新 seek，`plan.md:322` 明示本阶段不发布，`CuexisVersion.cmake:6-8` 为 SDK API 0.10.0 与日期版本，无实际过渡发布或默认晋升证据。恢复条件：实际过渡发布、替代入口稳定、宿主与独立安装消费者正反例、owner 对 D-19/D-24 晋升或退出的接受；获准后在 seekable source 范围求完整映射反解，不可达报错，钳位平台取最早源位置，不更改旧普通 seek 或 D-15 EOF/Stop。

仓库内历史证据：[2026-12-03 T-08 最终矩阵验收](../../verification/2026-12-03-t-08-final-matrix-acceptance.md)与[最终矩阵摘要](../t-08/2026-12-03/final-matrix-summary.txt)记录冻结 head `ef9793d78f293b95f7ee0a681e3adcce898d5f22` 的 Windows MSVC Debug 四配置：5,106 项、5,092 通过、14 跳过、0 失败。该报告证明执行层、安装/导出与 F310 分类/兼容保留，不关闭 F306/F405/F510，也不外推到当前 dirty tree 或代替发布/owner 接受。原始 `out/review/stage-07-rr/T-08/` 日志不在独立 checkout 内，历史结论只按仓库内报告与摘要引用。

## 限制与未做

- 本轮仅做文档与静态代码/合同核对；未构建、未运行测试或安装/导出/ABI/设备门禁，也未重跑历史报告。
- 未核对或改写 F143、F135、F207 的登记处置；它们分别归 T-16、T-06。
- 原始 `out/review/stage-07-rr/T-07/T-07-dispositions.md` 缺失，无法复核原 20 项清单的逐项对应；本报告按实际 diff、当前代码和合同重建证据。
- F133 的 T-12 行为切片与 F406/F407 的矩阵只核对源码与既有 T-12/T-14 记录，未重跑对应测试；F406/F407 的真实设备、未列参与方与 T-14 运行验收仍归 T-14，F205 的 157/156 调用统计为文本扫描，未作编译期语义分析。
- 未改实现/测试、未清理既有未跟踪文件、未提交；未写报告索引、CURRENT_STATUS、HANDOFF、T-09。工作树行号可能随后续他人提交移动。

## 对登记册与合同的影响

- `findings.md` 只更新 20 个 T-07 ID 与 F306/F405/F510 的核验状态、处置状态和当前处置依据；原始发现、原始依据与责任列保留。
- 18 个 T-07 ID 记 `已核实 / 已处置`；F210、F408 与 T-08 的 F306、F405、F510 记 `已核实 / 开放` 并各列恢复条件。
- 合同/文档变更仅限 `docs/formats/CHART_FORMAT.md` 补入旧毫秒重载限制；未改实现、测试、枚举、公共头、版本、T-14 卡、报告索引、CURRENT_STATUS、HANDOFF 或 T-09，不构成退役、SDK 晋升、阶段接受或 owner 签核。
