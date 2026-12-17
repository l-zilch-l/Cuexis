# Stage 7-RR T-09 当前 HEAD 技术核对（不关闭阶段）

状态：evidence

更新日期：2026-12-17

<!-- cuexis-meta
id: REPORT-stage-07-rr.t09-current-head-20261217
status: evidence
authority: none
date: 2026-12-17
-->

## 结论

- T-09 非设备复核：**成立**，限下表的适用范围及[既有延期](../../../../stage_plans/completed/stage-07-rr/acceptance.md#延后记录)。[本轮回执](../evidence/2026-12-17-current-head/t09-a05-review.json)汇总源码、结果、状态差异和门禁。
- A-05 阶段接受：**不成立**。Stage 7-RR 仍为 active。owner 需按[六项真机清单](../../../../stage_plans/completed/stage-07-rr/acceptance.md#真实设备与主观体验复核)记录结果，再明确接受或拒绝。[Stage 7.5 入场前置](../../../../stage_plans/active/stage-07-5/plan.md)继续生效。

## 范围与方法

`stage-7-rr`，HEAD `22fe33f339a9b8599a709180afabda19baea13ab`，tree `aa738da1a5f53a5d960acce0f77007aa8c6d178a`，Windows MSVC Debug。验收说明和新增证据在工作树。以 [T-09](../../../../stage_plans/completed/stage-07-rr/tasks/T-09.md) 和[验收矩阵](../../../../stage_plans/completed/stage-07-rr/acceptance.md#阶段验收矩阵)为准。[逐项索引](../evidence/2026-12-17-current-head/acceptance-index.json)列出 18 张卡、合同修订、发现 ID、旧证据和本轮复验。

对照 `e98ea2b9` 至本次 HEAD 的 123 个非文档路径，逐项比对[迁移矩阵](../evidence/2026-12-16-direct-migration/matrix.json)及后续 Player 覆盖哈希，包含已删除的渲染头。五配置选定回归 765/765，后续三个候选配置 85/85，分别保留原范围。历史全量结果只对应[当时源码](../evidence/2026-12-16-closure/trace.json)。

## 执行记录

[回归明细](../evidence/2026-12-17-current-head/regression.json)含命令、程序哈希、JUnit 摘要、用例名和未执行记录。各组有重叠，分别计数。

| 构建与范围 | 结果 |
| --- | --- |
| Candidate Static：会话、Runtime、宿主、Player 与实时进程 | 选定 720 项通过。CTest 额外匹配 8 项同名时钟测试，因诊断程序未建而未运行，首轮退出 8。 |
| Candidate Static：补建诊断程序，检查时钟、编译打包、判定、渲染、CXC 等 | CTest 425/426 通过。生成器未设置输出目录而跳过；独立生成器复验 67 条断言通过，两份 CXC 与换包样本逐字节一致，见回归明细的 `s2_standalone`。逐名核对两个程序各自的执行次数，原 8 项全部补齐。两次写入同一日志的中间运行不计入，使用独立复跑结果。 |
| Candidate Static：Chart 与迁移工具 | 250/250，包含指定写回筛选。 |
| Candidate Shared：写回与 Player 定向复验 | 43/43，含 F506、F551 与重载失败。首轮缺少 RPA 和 Player Support 程序，2 项未运行，退出 8。补建后按同一清单整组复跑。 |

F506：增量构建后执行 `ctest --test-dir out/build/candidate-debug --repeat until-fail:50 -VV -R ^rr_player_realtime_positive_f506_retry_reload_source_swap$`。[源码、载体和程序身份](../evidence/2026-12-17-current-head/source-and-f506.json)、[构建输出](../evidence/2026-12-17-current-head/f506-build.log)、[逐次输出](../evidence/2026-12-17-current-head/f506-50x-ctest.log)。50 次均为 A/A/B、逻辑读数 1/1/2、F5 后暂停。`dd910547` [首轮失败后复测](../evidence/2026-12-16-closure/f506-recheck.json)前 43 次通过，第 44 次在 Retry 后、确认 Reload 前再次失败。旧故障首因**无法核实**，没有证据将它归为关闭失败或环境波动。

## 结果与证据

| 门禁 | 判定与证据范围 |
| --- | --- |
| A-01 | 基线与派单限范围成立。核对 a22e255f 祖先关系、冷启动回执、调度正反例和恢复。 |
| A-02 | 现役格式与合同成立。按当前 Chart、CXC、版本拒绝及旧路径用例复核；T-03 身份历史对照只用于其原范围。 |
| A-03 | 现行构建闭包、帧桥和资源路径成立。复核 T-07 的 20 条处置，F210/F408 按直接迁移后的记录。 |
| A-04 | 五配置适用安装消费者、参考宿主及两套 Shared 导出成立。T-08 按直接迁移规则核对，保留实验边界。 |
| A-05 | 阶段接受不成立。材料完整性由隔离复核验证；owner 真机结果和最终接受记录尚缺。 |
| A-06 | 会话、覆盖和寿命检查成立。当前 Static 复核 Prepared、卸载、提交与 Runtime 正反例。 |
| A-07 | Debug 适用项成立。判定、时间、成品、编译打包与版本拒绝见本次补测；T-13 候选 Release 沿用既有例外。 |
| A-08 | 部分成立。会话、重试、重载、窗口恢复、静音首帧及故障分支通过；真机体验待 owner，S3 按原接受范围。 |
| A-09 | 本机写回与离线工具适用项成立。两个候选配置各命中 17 条指定测试。F143 的四个 Windows worker 输入与原回执一致。 |
| A-10 | 本地文档治理成立。文档、事实、调度、生成路由与自测见回执。 |

[发现处置表](../evidence/2026-12-17-current-head/findings-index.json)逐行定位 153 项：76 已修、77 已处置、0 开放，含 53 条 P0/P1。T-07 和 T-08 的历史处置与[直接迁移复核](../evidence/2026-12-16-direct-migration/review.json)交叉核对。A-01 [限基线和派单](../evidence/2026-12-14-exit/a01-limited-acceptance.json)。A-09 [Windows 子进程实测](../evidence/2026-12-16-verification/supplement.json)保留原环境。

[隔离复核](../evidence/2026-12-17-current-head/isolation.json)从当前文件复制字节，分别移除三份必需负例、两条延期接受、A-01 限定接受、Stage 7.5 前置、回归回执或验收索引。每次均识别对应缺项；恢复后仍缺 owner 实测和最终接受。

## 限制与未做

F551 本轮验证的是静音首帧和重载状态，[原 WASAPI 观测](../evidence/2026-12-15-verification/f506-f551.json)保留设备、构建和测点限制。owner 需用本轮 Player 复核暂停、最小化、F5 和恢复的听感；切换输出时分别记录设备与显示参数。缺少回录条件时标为未测，有可用端点及回录环境后再记录。实机异常回到 RR 处理。

T-13 candidate Release 与 S3 容量沿用已接受范围。正式支持表保持为空。本轮按受影响范围复验，不外推全平台或发行资格。

## 对登记册与合同的影响

登记册补记 F506 两轮不同的取证范围。合同、计分和格式沿用现行定义。接受记录由 owner 在完成真机验证后填写接受人、日期、构建、范围与决定。
