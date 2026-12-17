# T-13 方案一冻结后的双 Debug 验证回执

状态：evidence

更新日期：2026-12-10

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-13-option1-frozen-debug
status: evidence
authority: none
date: 2026-12-10
-->

## 结论

- **成立**。2026-12-10，owner 在 Stage 7-RR 波次 11 的 T-13 工作聊天中以「按照方案一继续」采用 RR-F548 的 profile 合同。见[裁定条文](../../../../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md#执行与归一化-profile)。
- **成立**。Windows Headless 定向 CTest 12/12 通过，退出 0。独立复核 Lorentz 回执为 14 cases、4,542 assertions，按 lead 转述记录。定向覆盖三种普通源入口、两项 Playback 正例、双 Reader 诊断和 Writer 拒绝。
- **成立**。两套全量 CTest 均通过，跳过项见各自回执。
- **成立**。两套新前缀的同构建安装、reference-host staging 和独立 PA-06 Reader 消费者通过。
- T-13 整卡沿用 active／部分成立。设备、hosted/WSL、candidate Release 和接受范围按[任务卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-13.md#任务级验收)。

## 范围与方法

本批基线为 `935a075f55e88665eeceaed45a6a9ada564f58a1`。`7ea75012985c690f8354139ccffcdb155a21d7b9` 记录方案一合同与实施，`a0d7316de05129b0c60ca77e1dec2a7236c0f153` 为 follow-up，Writer 保留。两套 Windows x64／MSVC／Ninja 候选 Debug 回执绑定版本提交 `4bfcbce12ba7604c45aee76617ad8992cbf9f201`，tree `ad5a3622879ffe719813454802966e0f5c4924bf`。冻结记录为 `E:/cx13-evidence/option1-takeover/freeze.json`，冻结时间 `2026-12-10T13:49:48.8422183Z`。

玩法 CXT 先与 Chart common 比较作者 profile。普通作者 `gameplay.execution.t4-k4.v1` lowering 为 `gameplay.execution.beat-us.v1`，显式 `gameplay.execution.t4-k4.rpa.v1` 保留，normalization 逐字节写入 GPH0。对于合法 GPH0，适用内容摘要校验通过后再比较宿主镜像。见[身份终结](../../../../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md#身份终结)。

[原双 Debug 报告](2026-12-10-t-13-frozen-debug.md)记录 `e095b49d` 的六处 Source 准入断言失败和当次安装回执。两套新回执通过 `CUEXIS_IMPLEMENTATION_SHA`、构建日志和测试 steps 绑定到本轮冻结提交。

## 执行记录

集成 Headless 定向构建见 `E:/cx13-evidence/option1-takeover/integrated-focused-build.log`，复验见 `integrated-focused.log` 与 `integrated-focused.xml`。格式、版本和文档预检通过。严格关闭前文档预检见 `E:/cx13-evidence/option1-takeover/strict-before-closeout.log`，使用权威树 `out/build/t13-option1-docs-20261210/generated/cuexis-targets.txt` 的默认 Debug 目标事实。

Headless 的逐步命令与退出码见 `E:/cx13-evidence/option1-takeover/headless/steps.txt`。注册清单 `E:/cx13-evidence/option1-takeover/headless/registrations.json`，JUnit `E:/cx13-evidence/option1-takeover/headless/full-ctest.xml`，全量原始日志 `E:/cx13-evidence/option1-takeover/headless/full-ctest.log`。

Shared 的逐步命令与退出码见 `E:/cx13-evidence/option1-takeover/shared/01-steps.log`。注册清单 `E:/cx13-evidence/option1-takeover/shared/04-registration.json`，JUnit `E:/cx13-evidence/option1-takeover/shared/05-ctest.junit.xml`，全量原始日志 `E:/cx13-evidence/option1-takeover/shared/05-ctest-verbose.log`。

PA-06 从同一干净的 `E:/cx13h` 源树独立配置 `tests/consumers/gameplay-compiled-reader`，在新短路径 `E:/cx13pr2` 构建并全跑。首次配置命令的盘符参数被 PowerShell 包装器拆分；第二次改用 `-C` 初始缓存。第二次配置、构建、CTest 均退出 0。命令、两次日志和 JUnit 在 `E:/cx13-evidence/option1-takeover/pa06-reader/`。

## 结果与证据

| 项目 | 结果与证据 | 状态 |
| --- | --- | --- |
| 普通入口和成品 profile 对照 | Lead 定向 `rr_cxc_gameplay_normal_entry_tokens`、`compiled Readers compare host profiles with the authored GPH0`、`rr_compile_pack_cli`。覆盖三种普通 Source 入口、Packed/Graph 对照、CXT 失配与离线发布，定向与双 Debug 全量均验证匹配准入、失配拒绝和诊断字段。源码核对确认拒绝发生在返回 `PlaybackSource` 前 | 成立 |
| 两项 Playback 正例 | `Compiled GameplayOnly binds the verified RES1 identity without a presentation manifest` 与 `cuexis_gameplay_installed_consumer`。Playback 正例及其安装结算消费者分别在 `playback_gameplay_contract_tests.cpp`、`gameplay_settlement_buffer_consumer.cpp` 明示 `gameplay.execution.beat-us.v1` | 成立 |
| GPH0 空 profile 与 Reader 优先级 | `compiled Readers reject empty GPH0 profile tokens before digest and timing relations`。Capsule5 `packed.requirements.invalid`，Graph2 `graph.structure.invalid`，两者均为 `scalar_invalid`。字段分别为 `/GPH0/normalizationProfileToken` 和 `/GPH0/executionProfile`。空内容 profile 先于摘要失配及 TIM1/TIME 关系错误。现有结构优先测试另验目录计数优先于显式宿主失配 | 成立 |
| RPA 开局 | 两套均通过 `rr_cxc_gameplay_selected_compiled_entry_begins_realtime`，由 Chart 与 CXT 显式声明 RPA 的源编译出 Capsule5 和 Graph2，两载体经 CXC 所选条目进入实时开局 | 成立 |
| Writer | `compiled Writers reject empty GPH0 profile tokens with an updated digest` 与 stale held digest 定向用例通过。两 codec 即使重算 digest 仍拒绝空字段，使用各自结构诊断和上述字段路径 | 成立 |

| 全量 CTest | 注册 | 实跑¹ | 通过 | 失败 | 跳过 | 未运行 | 退出码 | 判定 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `candidate-headless-debug` | 1,534 | 1,532 | 1,532 | 0 | 2 | 0 | 0 | 成立 |
| `candidate-shared-debug` | 1,679 | 1,672 | 1,672 | 0 | 7 | 0 | 0 | 成立 |

¹ 实跑列统计完成并给出通过或失败的项。CTest 归为 skipped 的条目另列，其中可以包含返回跳过码后退出的进程。注册和 JUnit 按同名用例的出现次数对比。

Headless 的异常项按 JUnit 记录，细因见原始日志。

- 跳过 `Secure file rejects physical containment escapes through symlinks`，`SKIP_RETURN_CODE=4`
- 跳过 `s2_carrier_generate`，`SKIP_RETURN_CODE=4`

Shared 的异常项按 JUnit 记录，细因见原始日志。

- 跳过 `PB-08 owning-copy queries contain allocation failures at the Playback boundary`，`SKIP_RETURN_CODE=4`
- 跳过 `PD3a extraction failure after install preserves committed state and override lifetime`，`SKIP_RETURN_CODE=4`
- 跳过 `PD3b materializer allocation failure retains the public extraction error boundary`，`SKIP_RETURN_CODE=4`
- 跳过 `Playback legacy prepare reuses the initial Chart parse`，`SKIP_RETURN_CODE=4`
- 跳过 `Playback v4 prepare reuses the initial Chart parse`，`SKIP_RETURN_CODE=4`
- 跳过 `Secure file rejects physical containment escapes through symlinks`，`SKIP_RETURN_CODE=4`
- 跳过 `s2_carrier_generate`，`SKIP_RETURN_CODE=4`

同名注册分别计数。`CLK-01 a negative chart offset starts the source at a positive logical position` × 2，`CLK-01 an already corrected position equals the raw uncorrected anchor` × 2，`CLK-01 observation, horizon and presentation apply I and D separately` × 2，`CLK-01 raw correction clamps at zero and chart offset moves the logical position` × 2，`CLK-01 stale, foreign, unusable and out-of-window samples are rejected` × 2，`CLK-03 an EOF anchor converts to the compiled logical position without elapsed time` × 2。

安装与隔离探针状态来自本轮 JUnit。

- Headless `cuexis_gameplay_installed_consumer` 通过，`cuexis_reference_host_staging` 通过，`cuexis_rr_playback_isolation` 通过。新前缀 nonce 为 `eb71c0151473`，构建和安装的 Playback archive SHA-256 均为 `17932c82f0db34c553116e3208aa92715e1fcfce8d85d0521ab5694d44663e2e`。安装 host 14 进程，staging 41/41。回执 `E:/cx13-evidence/option1-takeover/headless/install-receipt.md`。

- Shared `cuexis_gameplay_installed_consumer` 通过，`cuexis_reference_host_staging` 通过，`cuexis_rr_playback_isolation` 通过。新前缀 nonce 为 `e7bf8861080a`，构建和安装的 Playback DLL SHA-256 均为 `f799252ff93d3a0ef33767954bcedb0bfcdfd4790b0c7c46fe2612c68d10dac4`。安装 host 14 进程，staging 41/41，私有 `GameplaySettlementAccess::prepareBuffer` 按预期触发 `LNK2019`。回执 `E:/cx13-evidence/option1-takeover/shared/install-receipt.md`。

两套共同的跳过原因是用例环境不可创建目录 symlink、`CUEXIS_S2_CARRIER_DIR` 未设置。Shared 增加两项库私有解析探针及三项只替换测试进程 allocator 的故障注入。

A/C 组复验包括 `rr_candidate_schema`（各 801 条断言）、成品合同（Headless 2,950、Shared 2,946 条断言）、PA-02 锚键、PA-04 锚键阴性、TT-05/06 和正常入口。PA-06 独立消费者 21/21，含两载体直读、作者/Writer/旧装配头和链接阴性及闭包检查。四前缀 ABI 的历史结果见 [T-13 B 组](../../../../stage_plans/completed/stage-07-rr/tasks/T-13.md#b-组四配置--安装--导出)，本次更新两套候选 Debug 前缀。

Shared 全量中的 `rr_frame_layout` 在本机 NVIDIA RTX 4060 Laptop GPU 创建 OpenGL 3.3 上下文，608 条断言通过。成功绘制、FBO 像素与 sentinel、draw failure 后状态恢复实际执行。驱动将缺少 color attachment 的一项判作 framebuffer 完整，该探针未进入 `framebuffer_incomplete` 分支。`rr_frame_layout_gl_bridge` 23 条断言和 `rr_frame_layout_shared` 的像素 smoke 也通过。原始证据见 `E:/cx13-evidence/option1-takeover/shared/05-LastTest.log` 的具名用例。

## 限制与未做

本次复验以本机候选 Debug 为范围。R5 完整验收仍需核对 R5-07 的 Player target 复查，并补 R5-08 同帧双借用、正式呈现观测、第二次 draw/readback 失败注入及设备回执。额外 hosted/WSL、candidate Release 和最终接受仍按 T-13 窗口办理。

[RR-F549](../../../../stage_plans/completed/stage-07-rr/findings.md#53-t-13-成品准备预算首错2026-12-10) 独立开放。Lorentz 用与冻结 Reader 相关代码一致的复核树实测 `maxRequirements`。在 Capsule5/Graph2 中，TIM1/TIME 关系、坏 carrier digest 或宿主 execution 失配各自先于预算报错。基线已有前两条路径，方案一加入宿主镜像比较后也可先返回。八个探针用例中，六条合同首错断言如预期失败，Catch2 退出 42。两项仅预算对照还缺 `reason`、`budgetId`、`limit`、`requiredAtLeast`。原始证据 `E:/cx13-evidence/option1-takeover/budget-probe-seek-proof.md`，与本轮全量 CTest 分开归档。

[RR-F550](../../../../stage_plans/completed/stage-07-rr/findings.md#54-t-13-成品结构诊断上下文2026-12-10) 独立开放。Avicenna 核对 `935a075f` 的既有诊断构造，Lorentz 在与冻结 Reader 一致的独立树记录两载体的 GPH0 空 profile 和已有 BHV1 非法枚举，均缺 `encoding`、`severity`、`faulted`。见 `E:/cx13-evidence/option1-takeover/diagnostic-context-probe-test.log`。

## 对登记册与合同的影响

[RR-F548](../../../../stage_plans/completed/stage-07-rr/findings.md#52-t-13-普通源入口的-profile-准入2026-12-10) 为 **已核实／已修**。Banach 独立复核两套全量，本轮 lead 核对三入口匹配与失配诊断。普通入口用例在 Headless 和 Shared 各通过 436 条断言。

方案一合同沿用 `7ea75012` 的[执行与归一化 profile](../../../../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md#执行与归一化-profile)和[身份终结](../../../../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md#身份终结)。follow-up 收紧现有 GPH0 的空字符串校验及诊断，保留两种现有载体布局和 Writer，冻结差异未改诊断 schema 或目标表。
