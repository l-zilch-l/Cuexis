# Stage 7-RR 退出与交接（证据索引与当前收口状态）

状态：evidence

更新日期：2026-12-17

<!-- cuexis-meta
id: REPORT-stage-07-rr.exit-and-handoff-20261214
status: evidence
authority: none
date: 2026-12-14
-->

## 结论

### 2026-12-17 当前状态与收口顺序

当前代码快照为 `stage-7-rr` / `22fe33f339a9b8599a709180afabda19baea13ab`。直接迁移后，五配置选定自动回归 765/765，候选 Player 后续定向复验 85/85；详细范围与文件身份见[矩阵](../evidence/2026-12-16-direct-migration/matrix.json)和[逐项复核](../evidence/2026-12-16-direct-migration/review.json)。这不是完整 Release、跨平台或发行认证。

当前阶段仍为 active。`22fe33f3` 的 T-09/A-05 非设备证据复核已另见[2026-12-17 当前 HEAD 技术核对](2026-12-17-exit-and-handoff.md)；该报告记录当前复核范围；A-05 仍待 owner 实机结果与最终接受。迁移前列出的 10 项开放记录已在直接迁移中逐项复核，当前逐项状态以[登记册](../../../../stage_plans/completed/stage-07-rr/findings.md)为准。

F506 旧程序在单独复测第 44 次于 Retry 成功后、Reload 确认前再次失败，原因未知。当前版本的复验见上方报告。

owner 的六项真实设备与主观体验复核仍属 Stage 7-RR，**可留到最后完成**，按[验收清单](../../../../stage_plans/completed/stage-07-rr/acceptance.md#真实设备与主观体验复核)回填；设备异常仍由 RR 处理。T-13 candidate Release 延至 Stage 8、S3 容量由 Stage 7.5 GE-R 测量且 Stage 8 正式准入前复核，是已有 owner 接受的具名延期。最终阶段接受由 owner 决定；Stage 7.5 前置在接受前保持有效。

### 历史快照（2026-12-16 登记册修复与 Player 复验，`e98ea2b9`）

2026-12-16，受验源码 `e98ea2b9355d99e5e55c0411957d137eb40b35a1`。F305、F312、F314、F403、F504 已按新源码核对。登记册保留 10 项开放，涉及原有保护边界的决定沿用原范围。F506 已补关闭诊断并隔离换包准备时间，旧版关闭失败的首因未证实。阶段仍 active，待 owner 最终裁定。 旧版 `9f8fffd0` 的结果与当时待办见下方历史记录。受验 tree `ee9b246399d134bf52243dca12f3b141463f8cd0`，五套构建前后输入清单 SHA-256 `CB349EF07AE646BE3AF73843C7D85999A985B241F7145CE0138FB85256BD969A`。原始日志在 `E:\cx13-evidence\stage7rr-resume-20261214\closure-final`，按[矩阵](../evidence/2026-12-16-closure/matrix.json)中的 tag 复核。[分项索引](../evidence/2026-12-16-closure/trace.json)关联 T-01、合同修订、任务卡、测试日志和回滚基线。

| Windows Debug 配置 | 范围 | 通过 | 跳过 | 失败 |
| --- | --- | ---: | ---: | ---: |
| `candidate-debug` | 全量 | 1850 | 1 | 0 |
| `candidate-shared-debug` | 全量 | 1827 | 6 | 0 |
| `candidate-headless-debug` | 定向 | 121 | 0 | 0 |
| `shared-debug` | 定向 | 164 | 1 | 0 |
| `debug` | 定向 | 164 | 0 | 0 |

[F506 旧版失败和对照](../evidence/2026-12-16-closure/f506-recheck.json)记录 `dd910547` 的候选 Static 首轮结果，1847 项通过、1 项跳过、1 项失败。同一二进制独立复测第 44 次在 Retry 成功后再次报错，复测随即停止。旧日志缺失首次关闭错误，无法确认是先前运行失败还是关闭清理失败。两项既有环境波动裁定不覆盖本次故障。

诊断版另见延迟换包导致提前结算。用相同的 3.5 秒延迟对照，旧版产生一次结算，新版等就绪标记后再推进无音轨测试时钟，A、A、B 的累计逻辑读取为 1、1、2，F5 后暂停且无结算。注入关闭失败后，F5 记录首次错误，重试清理成功仍退出 1，未发布替换运行。新版候选 Static 的原换包用例另行连续通过 50 次，已逐次核对内容身份、读取次数、运行 epoch 和暂停状态。两套新候选全量通过换包、延迟换包、重载关闭失败三项。上述结果只确认这三项行为。旧版自发关闭失败的首因尚无直接证据，若再次出现，保留 `reason`、`firstClose`、`closeAttempts`、`elapsedUs`、`rendererCloseUs` 及关闭前运行状态，按 A-08 复核。

[用例逐项对照](../evidence/2026-12-16-closure/coverage.json)按名称和执行次数核对基线，重复名称单独计数。目录符号链接受环境限制，未计通过。Shared 跳过的私有解析和跨 DLL 故障注入在候选 Static 复核同名通过，见 `cross_check_skips`。不将候选 Debug 结果外推至 Release、发行设备或正式支持表。

| 门禁 | 结论与证据 |
| --- | --- |
| A-01 | 成立，限[基线和派单](../evidence/2026-12-14-exit/a01-limited-acceptance.json)。早期封存原件缺失的范围沿用原记录。 |
| A-02 | 成立，限现役合同。[身份复核](../evidence/2026-12-16-closure/checks.json)在两候选逐字节核对 T-03 的 3425 和 3592 字节，另有格式及版本拒绝回归。 |
| A-03 | 成立，限现行闭包。F305 统一回执匹配与退役证明，保留资源、会话和设备所有权。F312 复核线程约束。F314 三候选各编一次、两默认均未编译。见[逐项证据](../evidence/2026-12-16-closure/review.json)及矩阵构建清单。 |
| A-04 | 成立，限当前安装、外部消费者和 Shared 导出边界，见 `consumer_checks` 和[安装目录复核](../evidence/2026-12-16-closure/installed.json)。D-19 退役和 SDK 批准仍需单独裁定。 |
| A-05 | 不成立。缺日志、缺 Release 延期及缺 S3 范围记录的[隔离负例](../evidence/2026-12-16-closure/isolation.json)须分别拒绝；恢复材料后仍待 owner 最终接受。 |
| A-06 | 成立。控制证明跨会话和操作拒绝、fence 期间拒绝提交、解除后可提交，以及卸载、过期所有者与整批登记回归均见候选全量矩阵。 |
| A-07 | 部分成立。候选编译、时钟及 F504 跨节点预算在 Debug 验证。超出测量上限只记测量缺口。T-13 candidate Release 沿用 Stage 8 延期。 |
| A-08 | 部分成立。无音轨收尾、故障回滚和准入拒绝按候选 Debug 核对。[两组 50 次记录](../evidence/2026-12-15-verification/window-50.json)按原决定保留。[F506 新旧版本对照](../evidence/2026-12-16-closure/f506-recheck.json)单列旧版复发与新测范围，不新增豁免。S2 显式循环仅供测试。F551 第二轮只重复部分操作。 |
| A-09 | 部分成立。F403 普通限额、checked 保存、写入及迁移器回归见矩阵。沿用[特殊路径 worker](../evidence/2026-12-16-verification/supplement.json)原范围，未跑整套可选媒体工具。 |
| A-10 | 成立，限本地治理。[工具检查](../evidence/2026-12-16-closure/checks.json)覆盖 289 项及版本、格式、schema 和生成新鲜度。未新增 hosted 执行。 |

登记册 153 项，已修 68 项、已处置 75 项、开放 10 项。保留 P0/P1 共 53 行的原严重度和责任。开放项为 RR-F122、RR-F209、RR-F210、RR-F306、RR-F308、RR-F309、RR-F405、RR-F408、RR-F410、RR-F510。F122 为 P1，默认安装面的兼容限制继续保留。F308 分开核对普通音频 Seek、实时有理数映射和时间跳变。F410 区分宿主配置与内核投影。各项责任、恢复条件和同名通过记录见逐项复核的 `retained` 字段。正式支持行为空时拒绝，S3 正式容量和 A/B 并存峰值由 GE-R 标定，Stage 8 在正式准入前验证。阶段退出不成立。

### 历史快照（2026-12-16 技术复核）

阶段退出不成立。A-05 不成立，阶段仍 active。T-09 在此提交技术复核结果，最终接受由 owner 决定。A-01 只接受基线和派单。T-13、T-14、T-15 沿用部分成立的卡级范围。Stage 7.5 入场前置仍然有效。

Windows MSVC Debug 冻结源码 `9f8fffd0`。候选 Static 1841/1842（跳过 1）、候选 Shared 1818/1824（跳过 6）、候选 Headless 112/112、默认 Shared 156/157（跳过 1）、默认 Static 156/156。五套均无失败。两个候选桌面配置执行全量，其他三套执行定向检查。分母包含跳过项。

受验提交 `9f8fffd02cd5807ea8133f0583bfd996d082416a`，tree `d882be8e02290027ce7e6970efdda25c9627ffc0`。前后构建输入清单 SHA-256 为 `CA452DEF68875347880D85AA11740DBA047AD5DA9F8CA73F6161513DEDA2B869`。五次校验的源码、构建输入与提交身份一致。后续只提交文档和回执。命令、筛选、产物清单摘要、JUnit、用例名及旧运行的排除记录见[矩阵](../evidence/2026-12-16-verification/matrix.json)。原始记录在 `E:\cx13-evidence\stage7rr-resume-20261214`，以每个 `tag` 定位。重复用例按配置分别计数。

| Windows Debug 配置 | 范围 | 通过 | 跳过 | 失败 |
| --- | --- | ---: | ---: | ---: |
| `candidate-debug` | 全量 | 1841 | 1 | 0 |
| `candidate-shared-debug` | 全量 | 1818 | 6 | 0 |
| `candidate-headless-debug` | 定向 | 112 | 0 | 0 |
| `shared-debug` | 定向 | 156 | 1 | 0 |
| `debug` | 定向 | 156 | 0 | 0 |

目录符号链接受环境限制，两个候选桌面配置均未执行该用例。Shared 跳过的私有解析与跨 DLL 分配故障注入用例，在候选 Static 上逐个核对同名通过结果。矩阵的 `cross_check_skips` 只记录其他配置实际通过的同名用例。旧 C6 失败、Seek 反例和提前结束的轮次均保留原结果。[补充验证](../evidence/2026-12-16-verification/supplement.json)记录 F132 身份、F143 进程、修复前后日志与两次坏库重新链接。链接异常根因无法核实。

| 门禁 | 结论与复核范围 | 证据入口 |
| --- | --- | --- |
| A-01 | 成立，限基线与派单。早期四组设计审查的原始目录在本 checkout 缺失，范围按随仓审查与回执核实。 | [限范围接受](../evidence/2026-12-14-exit/a01-limited-acceptance.json)、[验收清单](../../../../stage_plans/completed/stage-07-rr/acceptance.md#证据清单) |
| A-02 | 成立，限现役格式与目标合同。两套候选核对 packed、entry、输入排序、版本拒绝和 F132 两种身份。3425 与 3592 字节均与 T-03 留存值一致。 | `rr2_contract_*`、`rr_f132_identity_baseline`、补充验证 |
| A-03 | 部分成立。闭包隔离、F207 资源、帧布局、F135 故障分类与唯一辅助对象通过。F305 的其他状态层与 F314 的工具依赖仍须处置。 | `rr_r1_playback_sources`、`rr_f302_chart_boundaries`、`rr_frame_observation_errors`、[构建检查](../evidence/2026-12-16-verification/checks.json) |
| A-04 | 成立，限当前安装、兼容新增和 Shared 导出。SDK 退役或晋升仍须符合 D-19。 | `consumer_checks`、[T-08](../../../../stage_plans/completed/stage-07-rr/tasks/T-08.md#证据) |
| A-05 | 不成立。三组缺证负例均能阻止相应检查，恢复后仍缺最终接受。未自行增加例外。 | [隔离复核](../evidence/2026-12-16-verification/isolation.json)、[发现索引](../evidence/2026-12-16-verification/review.json) |
| A-06 | 成立。F501 有效内容在 fence 下拒绝提交，解除后可提交。F508、F509 验卸载和所有者寿命，F203 验整批登记原子性。 | `F501 active fence`、`rr_session_unload_lifecycle`、`rr_session_prepared_owner`、`rr_override_registration_validation` |
| A-07 | 部分成立。v5/v3 源和成品、时钟、拒绝用例与旧路径回归通过。保留 F504 预算粒度问题和 T-13 candidate Release 具名延期。 | `cuexis_rr_compiled_capsule_contract`、`cuexis_rr_compiled_clock_contract`、`rr_settlement_buffer`、[T-13](../../../../stage_plans/completed/stage-07-rr/tasks/T-13.md#证据) |
| A-08 | 部分成立。实际窗口、时序、失败回滚、无音轨结清、迟到输入拒绝、换包和正式准入拒绝均有 Debug 证据。显式测试控制循环仍限 S2 范围。 | [增量回归](../evidence/2026-12-16-verification/player-tail.json)、[两组 50 次记录](../evidence/2026-12-15-verification/window-50.json)、[设备和换包](../evidence/2026-12-15-verification/f506-f551.json) |
| A-09 | 部分成立。checked 保存的输出预算、损失报告、迁移器原子恢复和 Windows 特殊路径 worker 已验。普通 Chart 仍缺 F403 限额对照，未运行整套可选媒体工具。 | `rr_chart_write`、`rr_chart_migrator_cli`、补充验证 `windows_worker` |
| A-10 | 成立，限本地治理。治理 136 项、文档合同 29 项、R4 工具 124 项通过，版本、格式、工具清单及 schema 新鲜度通过。F538 已接入本地和 CI，未触发 hosted 重跑。 | [自测记录](../evidence/2026-12-16-verification/checks.json)、[T-18](../../../../stage_plans/completed/stage-07-rr/tasks/T-18.md) |

**尚需处置。** [登记册](../../../../stage_plans/completed/stage-07-rr/findings.md)的 153 项中，63 项已修，75 项已处置，15 项开放。原表明确标注 P0/P1 的 53 项均保留原责任和逐项依据。未标注严重度的项目不补造分级。旧的 31 项待核清单只对应当时的审查范围。

- F305 的同帧布局证据只覆盖单帧持有。准备、活动和诊断状态仍需按所有者逐字段核对。F314 仍有候选作者工具与 Playback 分别编译 `gameplay_entry.cpp` 的情况。现有 CLI 回归只证明运行行为。
- F312 的 `world.cpp` 文件头与安装头线程约束不一致。遵循 `world.hpp` 的 owner 线程要求。F403 须验证普通 Chart 放宽限额不会改变格式语义。F504 按节点重置预算，现有测试不能证明整次构造有累计上限。以上各项未获新增延期。
- F122、F209、F210、F306、F309、F405、F408、F510 的受保护入口和休眠字段，F308 的旧时间实现及 F410 的枚举可观察性，按对应接口组分别复核。D-19 要求实际过渡发布、稳定替代、消费者、布局及批准。F136 的普通方向键已统一经命令表拒绝实时 Seek。显式 `--execution-test-only` 的独立循环没有永久例外或正式发行授权。
- 两项原窗口偶发故障各 50/50，依 12 月 15 日裁定按环境波动接受。F551 的第二轮听测只重复部分操作，不能推断全端点或严格逐项通过。S3 容量实测和 A/B 并存峰值归 Stage 7.5 GE-R，Stage 8 负责正式支持行启用前验证与 T-13 candidate Release。正式支持行保持为空。见[具名延期](../../../../stage_plans/completed/stage-07-rr/acceptance.md#延后记录)。

### 2026-12-15 及此前取证快照

2026-12-15 追加复核。A-05 不成立，阶段仍 active。下方原取证快照保留当时的失败和缺口。RR-F420、RR-F506 和 RR-F551 已通过独立复核及 Lead 技术验收。RR-F420 的区间修复见 `2ceb4934`，两个合法载体的生成与复现见 `9b438110`，换包与音频探针见[复核摘要](../evidence/2026-12-15-verification/f506-f551.json)。`b0eb834a` 收录三份必需负例，按[原索引](../evidence/2026-12-14-exit/exit-gate-index.json)的 `required_negative_evidence[].path` 从索引所在目录读取，三份原始文件的哈希、预期诊断或退出码均匹配。普通窗口设备事务和修订后的全量矩阵仍待验收。正式准入与设备标定按[验收范围](../../../../stage_plans/completed/stage-07-rr/acceptance.md#延后记录)处理。

- **阶段正式退出：不成立（A-05 不成立，阶段仍 active）**。本报告只是当前工作树的证据索引与退出报告草案，不是 owner/Lead 的阶段接受记录。没有最终阶段接受，也不把 T-09、T-13、T-14、T-15 或任何产品能力写成 completed。
- **A-01 基线与派单范围：成立（限范围接受）**。Lead 于 2026-12-15 依据授权接受该范围，核实 `a22e255f6716b22f96ad8a183136eae4fb04ac2f` 是当前 HEAD 的祖先，并复核基线报告、独立冷启动与复验；隔离派单审计为正例 0、反向依赖 1、缺少停止条件 1、恢复 0。D-20 历史内容限制保留，本接受不覆盖阶段、产品、发布或 A-05。证据见 [A-01 限范围接受](../evidence/2026-12-14-exit/a01-limited-acceptance.json) 与 `E:\cx13-evidence\stage7rr-resume-20261214\dispatch\audit.json`。
- **运行中 Retry 的具名路径成立**。早先的 R 失败保留为修复前证据。编译内容复用已准备的 A，重新开始运行并推进 runEpoch 和 clockSegment。真实窗口验证了 Retry 后 Stop、Reload 和省略 `--gameplay-packed` 的 CXC 条目。音频 Playing 和 Ended 的回归使用受控设备。
- **RR-F551 已补设备与自动定向证据，阶段仍开放**。`after-06-playing` 是修复前 RC=1 红据；`after-07`、`after-07-playing` 均 RC=0，首个非零音频分别晚于显式 Play 请求 8,753/5,962 µs。两轮人工听测分别为 8,106/8,888 条、用户主观整体正常，第一轮 30 s 到 ended 且约 200 ms 处 `underrunCount 0→1`，第二轮 `underrun=0` 且重复部分操作；不能写成严格逐项听测全通过。2026-12-15 Lead 重验补入 `f551/pause-cut.log`（`E:\cx13-evidence\stage7rr-resume-20261214\f551\pause-cut.log`）：修正后 36 断言/1 用例，真实 `host.pause` 且 `cut0` 通过；交办时最终矩阵仍在运行，落盘前只读观察到 `default-ctest-02.log` 终态无失败，owner 对发现和阶段的接受仍未取得。
- **负例隔离复核已执行**：从隔离副本拿掉一项必需负例后，复核判为“A-05 不成立（缺必要负例证据）”；拿掉 candidate Release 的具名延后接受后，判为“A-05 不成立（延期未接受）”；恢复后仍因缺少最终阶段接受与现行开放项保持 active，Stage 7.5 入口仍被阻断。精简回执见 [negative-review-receipt.json](../evidence/2026-12-14-exit/negative-review-receipt.json)。
- **当前验证部分成立**。默认 Debug 1,364 项中 1,363 通过、1 跳过。候选 Shared 首轮定向 29/31，修正两个测试前置条件后 13/13、47/47 通过。随后全套发现 `cuexis_shared_export_surface` 拒绝新增的 `ExecutionHostAccess::captureSettlement`。下方分开记录各轮证据。

## 范围与方法

本次核对 `AGENTS.md`、[T-09](../../../../stage_plans/completed/stage-07-rr/tasks/T-09.md)、[阶段验收](../../../../stage_plans/completed/stage-07-rr/acceptance.md)、[报告模板](../../../../templates/report.md)、当前 [CURRENT_STATUS](../../../../CURRENT_STATUS.md)、[HANDOFF](../../../../HANDOFF.md)、阶段报告目录约定、T-07/T-13/T-14/T-15、登记册 §24 与 RR-F551，以及 `E:\cx13-evidence\t09-exit-prep-20261213\`、`E:\cx13-evidence\stage7rr-lead-20261214\` 和 `E:\cx13-evidence\stage7rr-resume-20261214\` 中可取得的回执。

初次索引快照为 2026-12-15 00:40 +08：分支 `stage-7-rr`，HEAD `17a3318aed37dc0a34946fff8a6945623e0eb70e`（tree `086c3f501b87150bd147cdf0aff321c9bbf47ca5`），相对 `origin/stage-7-rr`（`97707f8eb041665de3a687aab18cf7e7bc0c5b4e`）ahead 30 / behind 0。工作树在复核期间因并行改动从 T-09 卡记录的 35 个 tracked 修改变化到 00:34 清点的 41 个 tracked/148 个未跟踪条目，未冻结；本报告只按具名时点记录，不覆盖、不归并、不回滚这些改动。

证据标签：**H** 为绑定旧 SHA/旧构建的历史证据；**M** 为在具名快照上实测（含 Lead 提供的 2026-12-15 定向复验回执）；**U** 为未核实或本轮未执行；**E** 为有具名接受记录的例外。本报告作者只读整理并重跑文档门禁与隔离复核，未构建、未运行产品测试、未改源码/登记册/状态、未提交；报告日期按 2026-12-14 准备工作开始日保留，更新日期按上海当地 2026-12-15 记录。

## 执行记录

```text
只读身份与 ancestry：
  git rev-parse HEAD                                  -> 17a3318aed37dc0a34946fff8a6945623e0eb70e
  git rev-parse HEAD^{tree}                           -> 086c3f501b87150bd147cdf0aff321c9bbf47ca5
  git rev-list --left-right --count HEAD...origin/stage-7-rr -> 30 / 0
  git merge-base --is-ancestor a22e255f6716... HEAD   -> exit 0

状态清点：
  2026-12-15T00:16:20+08:00                        -> 36 tracked modified / 146 untracked
  2026-12-15T00:34:12+08:00                        -> 41 tracked modified / 148 untracked（含并行新增与本报告/README）
  早期 T-09 卡快照                                 -> 35 tracked modified / 146 untracked

关键回执读取（Lead 证据根 E:\cx13-evidence\stage7rr-resume-20261214\）：
  dispatch\{audit,baseline,reverse-wave,missing-stop,restored}.log
  device1\{exit.txt,identity.txt,audio.meta.json,audio.stdout,audio.audio.csv,audio.frames.csv,gl.stdout}
  play1\{exit.txt,identity.txt,play.meta.json,play.stdout,play.audio.csv,play.frames.csv}
  f551\{pause-cut.log,build-pause-cut.log}
  shared-host.log、default-fix-ctest.log、default-ctest-02.log
  device-evidence-check.json 与早先 default-ctest.log
  locator-red.log、locator-green.log、f506-b/result.json、resume-target-01.log
  resume-p412-02-ctest.log、resume-shared-03-ctest.log、resume-shared-full-04-ctest.log

负例隔离复核：
  见 ../evidence/2026-12-14-exit/negative-review-receipt.json
  三个隔离副本分别执行完整、缺必需负例、缺具名延后接受；恢复副本重新判读

文档短门禁（报告移入 handoffs/ 后只读复跑）：
  python -B tools/check_docs.py                                      -> exit 0
  python -B tools/verification/check_docs_facts.py --list            -> exit 0
  python -B tools/verification/gen_docs_map.py --check               -> exit 0
  python -B tools/verification/check_plan_schedule.py --stage-dir ... -> exit 0
  git diff --check                                                   -> exit 0
  完整原文见 ../evidence/2026-12-14-exit/doc-gates-20261215.txt
```

## 结果与证据

### 基线与首次清点

| 项 | 事实 | 证据 |
| --- | --- | --- |
| 分支/HEAD | `stage-7-rr` / `17a3318a`，本地 ahead 30、behind 0，未推送 | `git` 只读清点；本表为报告采集时的历史快照 |
| 工作树 | 00:34:12 清点 41 tracked modified、148 untracked（含并行新增与本报告/README）；T-09 卡早期为 35 tracked modified | [T-09](../../../../stage_plans/completed/stage-07-rr/tasks/T-09.md#L15-L20)、本次只读清点；未冻结，并发文件不得覆盖 |
| 阶段状态 | Stage 7-RR active；T-09 不成立/active；T-13/T-14/T-15 active/部分成立 | [T-09](../../../../stage_plans/completed/stage-07-rr/tasks/T-09.md)、[T-14](../../../../stage_plans/completed/stage-07-rr/tasks/T-14.md#L422-L428)、[T-15](../../../../stage_plans/completed/stage-07-rr/tasks/T-15.md#L162-L179) |
| 阶段 7.5 | 仍要求 Stage 7-RR 当前计划范围完成并取得 owner 接受；本报告未提供该接受 | [Stage 7.5 计划](../../../../stage_plans/active/stage-07-5/plan.md#L54-L60) |
| 阶段 8 | 只承接已接受的 candidate Release 延后；不等于 Stage 7-RR 阶段接受 | [Stage 8 计划](../../../../stage_plans/future/stage-08/plan.md#L23-L40) |

### 2026-12-15 定向复验（Lead 证据根）

| 回执 | 类别/范围 | 实测结果 | 结论边界 |
| --- | --- | --- | --- |
| `device1/` | **M**，默认 Debug 构建 `26.12.12-1-dev`；二进制 SHA-256 `C57F151B9E5984B4AA7E270260BBE8CFFE3B3520B60903F336CB9AE378077E6C`；AMD Radeon 780M | OpenGL smoke 6 frames、exit 0；WASAPI audio smoke 90 frames/90 audio rows、`dropped=0`、`truncated=false`、`underrunCount=0`、exit 0 | 证明默认入口在 AMD 与 WASAPI 的定向 smoke；不外推到 Release、其他端点或全矩阵 |
| `play1/` | **M**，默认入口，`gain=0.002` 低音量真实播放 | exit 0；30 秒自然播至 `positionMs=30000.000000`、最终 `ended/queue=0`；音频与帧各 7,996 条、无丢行、无截断、`underrunCount=0` | 证明该次 30 秒低音量真实完整播放；不等同 Release、其它设备或全矩阵 |
| `f551/pause-cut.log` | **M**，修正后重建的 `cuexis_playback_tests` 定向过滤 `[f551]` | `All tests passed (36 assertions in 1 test case)`；覆盖真实 `host.pause` 与 `cut0` | 修正自动测试定向缺口；仍需 owner 对 RR-F551 及最终退出范围的接受 |
| `shared-host.log` | **M**，候选 shared host 测试 | `All tests passed (52157 assertions in 92 test cases)` | 定向 host 套件通过；不等同完整 CTest/Release |
| `default-fix-ctest.log` | **M**，默认入口 4 项修正复跑 | 4/4 通过：3 项 `t15_explicit_entry_*` 与 `cuexis_contract_version_gate`，exit 0 | 修正早先默认入口该 4 项的失败；不替代完整 Debug CTest、Release 或阶段接受 |
| `default-ctest-02.log` | **M（已结束）**，默认 Debug 完整 CTest | `100% tests passed, 0 tests failed out of 1364`；#85 skipped；日志 SHA-256 `1B2FB838F29364B92333F0A30140CE07922D71336C34234D949A1EE8ED863DFA` | 默认 Debug CTest 无失败；不外推到 Release、安装 ABI/全平台或阶段接受 |

### A-01–A-10 当前工作树索引

| 判据 | 当前结论 | 可追溯证据 | 未核实/具名例外 |
| --- | --- | --- | --- |
| A-01 可派单 | **成立（限范围接受）** | Lead 2026-12-15 依据授权接受基线与派单范围；`a22e255f6716...` 是 HEAD 祖先；`dispatch/audit.json` 为 `0/1/1/0`；[基线报告](../readiness/2026-11-23-t-01-dispatch-baseline.md)、[调度正反例](../verification/2026-11-23-t-01-schedule-controls.md)、[冷启动](../verification/2026-11-23-t-01-cold-start.md)、[复验](../verification/2026-11-23-t-01-cold-start-recheck.md)；[接受回执](../evidence/2026-12-14-exit/a01-limited-acceptance.json) | D-20 历史内容限制保留；该接受不覆盖产品、发布、A-05 或阶段接受 |
| A-02 事实与合同 | **部分成立** | T-02/T-03 历史报告可追。以本次 `runtime-timing.md` 的缺失记录口径核对 F420 | 旧合同摘要只对应原始修订。严格事实检查须绑定生成的 CMake 目标清单 |
| A-03 RR-3 | **部分成立** | [T-07](../../../../stage_plans/completed/stage-07-rr/tasks/T-07.md) 当前 20 ID 逐项核对，18 项已有处置，F210、F408 开放 | 原 `T-07-dispositions.md` 缺失。两项受保护的公共面保留至 D-19 逐组退出 |
| A-04 RR-4 | **部分成立** | [T-08 原矩阵](../verification/2026-12-03-t-08-final-matrix-acceptance.md) 为历史证据。当前候选 Shared 首次完整复跑发现内部跨 DLL 函数未纳入导出检查 | 以精确导出和现役安装消费者复验判本轮兼容新增。F306、F405、F510 逐组保留未来过渡发布、替代稳定和退出批准条件，单缺未来发布不判本轮失败 |
| A-05 RR-6 | **不成立** | [隔离负例原回执](../evidence/2026-12-14-exit/negative-review-receipt.json)、[A-01 限范围接受](../evidence/2026-12-14-exit/a01-limited-acceptance.json)及本报告 | 现役门禁和产品余项见下文，缺 owner 最终阶段接受 |
| A-06 会话与覆盖 | **部分成立** | T-17 历史报告记录 F501/F203/F508/F509 的正反例与已接受修订 | **U** 当前工作树未形成同源生命周期/覆盖/提交矩阵；不能以历史 T-17 替代当前退出快照 |
| A-07 实验内核、时间与成品 | **部分成立** | T-10/T-11/T-12/T-16 历史卡级 completed；T-13 的 candidate Debug/设备回填部分成立；candidate Release 由 owner 2026-12-13 具名延后至 Stage 8（**E**） | **U** 当前 HEAD 的完整 A/B/C、安装/ABI/导出与设备矩阵；历史 T-10/T-11/T-12 结果不外推 |
| A-08 会话、Player 与应用分层 | **部分成立** | [T-14](../../../../stage_plans/completed/stage-07-rr/tasks/T-14.md)、[T-15](../../../../stage_plans/completed/stage-07-rr/tasks/T-15.md) 记录 47 项定向、设备、进程和故障模拟的不同范围 | S3 正式表为空，尚无实测发行预算。保留本阶段分层、设备等待与恢复的证据要求 |
| A-09 写回安全与离线工具 | **部分成立** | T-16 历史卡级 completed；P5/F143 历史证据可追；当前候选 `rr_compile_pack_cli`、`rr_chart_migrator_cli` 定向通过（11/11 中的两项） | **U** 当前退出快照的 P5-01–07 全矩阵、异常/原子恢复与独立消费者未重跑；定向通过不等于 A-09 全量通过 |
| A-10 文档治理 | **部分成立** | [T-18 治理报告](../implementation/2026-11-23-documentation-governance.md)；报告移入 `handoffs/` 后 [doc-gates](../evidence/2026-12-14-exit/doc-gates-20261215.txt) 五项只读短门禁均 exit 0 | **U** 历史 `test_check_docs_facts` 仍有 CMake target facts 未检查项；当前文档路径与相对链接按检查器要求修正 |

### 证据分层与具名例外

| 证据 | 类别/绑定 | 当前含义 |
| --- | --- | --- |
| A-01 dispatch 正例/反向依赖/缺停止条件/恢复 | **M + E**，`dispatch/audit.json`，`a22e255f` ancestry | 限范围接受；RC 序列 `0/1/1/0`；负例日志是可复核的真实门禁失败 |
| candidate Release 延后 Stage 8 | **E**，[acceptance.md:51](../../../../stage_plans/completed/stage-07-rr/acceptance.md#L51) | 已接受具名例外；恢复条件、责任阶段和 Stage 8 承接边界保留，不等于阶段接受 |
| after-06-playing / after-07 / after-07-playing | **M**，`device-evidence-check.json`，Candidate Debug/WASAPI 限定端点 | after-06-playing 是修复前 RC=1 红据；after-07 两例 RC=0，首非零音频延迟 8,753/5,962 µs；2026-12-15 `f551/pause-cut.log` 再补真实 `host.pause`、`cut0` 的 36 断言定向通过；不外推到 Release 或全量 |
| 两轮人工听测 | **M**，`listening-01/20261214-171945-525` 与 `...172036-702` | 8,106/8,888 条、dropped=0、用户主观整体正常；第一轮约 200 ms 处 underrun 0→1，第二轮 underrun=0；第二轮重复部分操作，严格逐项顺序未核实 |
| 历史 audio/OpenGL smoke | **H**，`stage7rr-lead-20261214/device-*.log` | WASAPI 90 frames/exit 0；AMD 与 RTX OpenGL 各 6 frames/exit 0；旧构建历史证据，不是当前 HEAD 设备验收 |
| `final-*-rerun.log`、`final-targeted-ctest.log` | **M**，20:29–20:41 的较早工作树快照 | playback 255/34,382/2 skipped、host 92/52,415、player-control 94/2,751、judgement 261/70,722；只证明该快照，不证明当前未冻结的并发工作树 |
| `device1/`、`play1/` | **M**，2026-12-15 Lead 默认构建定向复验 | `device1`：AMD OpenGL 6 帧、WASAPI 90 帧、exit 0、underrun 0；`play1`：30 秒低音量播至 ended、RC 0、7,996 音频/帧、无丢行/截断/欠载 | 定向证据；不等同 Release 或全矩阵 |
| `f551/pause-cut.log`、`shared-host.log`、`default-fix-ctest.log` | **M**，2026-12-15 Lead 定向复验 | F551 36 assertions/1 case 通过；shared host 92 cases/52,157 assertions 通过；默认入口 4/4 通过 | 定向自动证据；不能替代 Release 或 owner 阶段接受 |
| `default-ctest.log`（早先） → `default-ctest-02.log`（当前） | **M**，默认入口修正前/后与默认 Debug 完整 CTest | 早先默认入口失败项由 `default-fix-ctest.log` 4/4 定向复跑修正；`default-ctest-02.log` 终态为 0 失败/1364、1 skipped（#85） | 默认 Debug CTest 已结束；Release/跨平台与阶段接受仍开 |
| `locator-red.log` → `locator-green.log` | **M**，普通 Project/CXC | 16/16，覆盖显式 `--entry` 的固定条目重开、未声明路径和 bootstrap |
| `f506-b/result.json` | **M**，显式候选测试进程 | packed、detached、no-packed 三例均 exit 0，每例一次 CXC 逻辑读盘，其中两例读后移走载体。未测 OS 全部打开次数 |
| `resume-target-01.log` → `resume-p412-02-ctest.log` → `resume-shared-03-ctest.log` | **M**，候选 Shared | 修正 Completed 身份登记与 Tail 合法时间前置后两项回归都通过。47/47 包括窗口 Retry、D-16、F420、R14 和 P4-12 |
| `current-candidate-debug-01-ctest.log` → `lock-isolation-01-ctest.log` | **M**，候选静态 | 原有四个进程资源锁失败在隔离环境 4/4 通过，保留两轮结果 |

### 当前处置与恢复条件

1. 现役导出、安装消费者和架构检查按当前源码复验。保留原始失败、修正内容及重跑结果。候选 Release 依 2026-12-13 的具名接受交 Stage 8。
2. S3 正式判定支持行须有内容身份、设备和时钟约束、容量实测及正式包正反例。继续保持空表，`testOnly` 预算只适用开发入口。
3. owner 审阅 RR-F551 听测边界、RR-F506 残余及任务级未验项。T-09 核对全部证据和最终阶段接受后，才可切换 Stage 7.5 的活动指针。

### P0/P1/P2 与发现的当前口径

| 发现/项 | 当前状态 | 证据与边界 |
| --- | --- | --- |
| RR-F551 | **部分成立/开放** | [findings.md:1044](../../../../stage_plans/completed/stage-07-rr/findings.md#L1044)；after-07、`device1`、`play1`、12-15 `pause-cut.log`（36 断言）和默认 Debug CTest 0 失败提供证据；owner 处置未接受 |
| RR-F506/R-08 | **部分成立/开放** | [机器摘要](../evidence/2026-12-14-findings/2026-12-14-rr-resume-evidence-summary.json)。三例完整进程计数已取得，任意并发 TOCTOU、其它加载器与跨接口复用仍未覆盖 |
| R14 compiled Resume | **部分成立** | 暂停期间的真实 Release 在 Resume command 上检查了 sequence=2 等字段，核实后续 `canonicalOccurrence` 路径。该观测点无法直接证明全部内核字段 |
| B6/RR-F420 | **部分成立/开放** | 已知缺失记录按条计，可查 tombstone 保留，淘汰时计一次。未知或饱和时非 exact。具名 FrameObservation 和 SessionObservationQuery 通过，查询组合边界详见 T-14 |
| P4-12 失败前缀 | **部分成立** | receipt、前缀、P 槽和独立错误可同时交付，按 job 防重并先于 ACK。封存后 Pause 同步失败保留前缀，Faulted 无成绩，身份有效的 Completed 保留成绩 |
| T-07 20 ID | **部分成立** | 卡面静态核实完毕，F210/F408 保留保护。旧原始清单仍缺失 |
| F306/F405/F510 | **部分成立/开放** | [登记册 §24](../../../../stage_plans/completed/stage-07-rr/findings.md#24-统一实施前设计裁定2026-11-23)；缺实际发布、替代稳定性、独立安装消费者及退出/晋升接受 |
| candidate Release | **已接受延后（E）** | [acceptance.md:51](../../../../stage_plans/completed/stage-07-rr/acceptance.md#L51)；责任 Stage 8，恢复条件保留，非当前待办 |
| D-20/F132 等旧路径 | **保留缺证/门禁** | ADR 0048 只撤销未来旧兼容义务；现役旧路径仍被编译或调用时必须继续测试，不能以文档撤项改判通过 |

### 发现与后续验证

[153 项处置清单](../evidence/2026-12-14-exit/rr-dispositions-20261215.json) 对应登记册 SHA-256 `29c17f925a7a90c80600eca5ac1a87e62cae607e4dc240b47266ff2ee03645c6`。55 项有具体核实记录，98 项仅见迁移归口。按原表统计，108 项开放、1 项处理中、23 项已修、21 项已处置。P0/P1 的 54 项里 33 项开放。32 项开放 P2 均有责任字段，只有 F210、F510 具备显式恢复条件。T-09 未代签延期。

候选 Shared 的 `resume-shared-full-04` 记录 1,764 项，1,756 通过、7 跳过、1 项导出失败。`ExecutionHostAccess` 和 `SourceCredentialAccess` 现按成员名与允许重载数核验。`export-dalton/source-credential-after/verification.log` 中 6 个基线通过、41 个变异被拒绝。实际 DLL 验证覆盖 MSVC，Itanium 采用合成符号表。`on-headless-05` 8/8 含安装、架构和兼容入口。默认 Shared 的 `off-shared-07` 5/5 通过，该轮测试期间候选实现及测试文件有变动。

`final-shared-09` 的 1,767 项中 1,759 通过、7 跳过、F506 载体替换 1 项失败。临时目录隔离后，8 项 F506 用例及其夹具各并行复跑 12 次通过。`f506-s3-11` 的 17 项和 `d14-10` 的 3 项均通过。窗口冻结恢复、关闭预算与正式入口校验范围见 [T-15](../../../../stage_plans/completed/stage-07-rr/tasks/T-15.md)。

## 限制与未做

- 首次清点仅表示当时的工作树。以各轮文件哈希和测试日志辨别其适用范围，未提交修改不属于 HEAD 的 tree。
- 真实设备结果只对应具名构建与设备。D-16 注入的是首次 cleanup 错误，第二次真实关闭成功，另有 64 次持续失败向量。两者进程均按预期退出 1，未生成 Stop 或合成结算。
- 正式支持行、跨平台和完整异常恢复矩阵仍缺证。候选 Release 延后不覆盖任何现役 Debug 回归。
- A-01 的接受只覆盖基线与派单；D-20 限制和现役旧路径门禁继续有效。没有 owner/Lead 的最终阶段接受，不能写“阶段接受”或“阶段完成”。
## 对登记册与合同的影响

登记册已回填 RR-F551、RR-F506、RR-F420 的验证范围，三项均保持开放。F306、F405、F510 依 D-19 逐组维护。报告采用现行 [运行合同](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md)，A-01 只接受基线与派单。
