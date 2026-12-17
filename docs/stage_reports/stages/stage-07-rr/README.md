# Stage 7-RR 报告与证据

状态：active

更新日期：2026-12-17

<!-- cuexis-meta
id: INDEX-reports.stage-07-rr
status: active
authority: index
-->

返回[报告总索引](../../README.md)；阶段范围见[RR 计划](../../../stage_plans/completed/stage-07-rr/plan.md)，当前进度见 [CURRENT_STATUS](../../../CURRENT_STATUS.md)。报告记录当时的实施、研究及验证，不能替代当前合同或授权。

## 准入与准备

| 日期 | 报告 | 内容 |
| --- | --- | --- |
| 2026-11-24 | [T-02 RR-1 状态事实对齐](implementation/2026-11-24-t-02-state-facts.md) | 四篇状态事实与版本字面量对齐；RR-F105 部分成立，Packed 69 例全过 |
| 2026-11-24 | [T-05 像素几何与 GL 边界](implementation/2026-11-24-t-05-frame-layout.md) | 几何/投影纯值成立，借用 FBO 与状态恢复成立，framebuffer_incomplete 本机不可达 |
| 2026-11-24 | [T-08 独立 RR-4 公共面](implementation/2026-11-24-t-08-rr4-surface.md) | 候选 facade 与逐符号迁移、hooks 拆分、导出对照与四配置消费者成立；--fresh 与全量 CTest 留 T-09 |
| 2026-11-24 | [T-06 帧对象与 GL 实验桥（部分）](implementation/2026-11-24-t-06-frame-bridge-partial.md) | 帧对象/安装/导出与 F135 1/2/3/5 成立；场景 4 与宿主接线未闭环 |
| 2026-11-24 | [T-17 会话层正确性修复](implementation/2026-11-24-t-17-session-correctness.md) | F501/F508/F509/F203 成立，候选与默认闭包测试通过 |
| 2026-11-24 | [T-04 构建闭包拆分与隔离门禁](implementation/2026-11-24-t-04-build-isolation.md) | 四预设与两独立配置的构建、门禁、安装消费者、阴性与 F216/F217/F434 验收；A2 暴露的门禁缺陷已修复 |
| 2026-11-24 | [T-04 安装消费者证据](evidence/t-04/t-04-install.md) | 五档前缀的清单、导出、泄漏检查与消费者运行 |
| 2026-11-24 | [T-04 阴性证据](evidence/t-04/t-04-negatives.md) | A1/A3 结构阴性、A2 修复前后、B 链接 probe 与补充件 |
| 2026-11-24 | [T-04 F216/F217/F434 证据](evidence/t-04/t-04-rr-cases.md) | 三项验收的命令、退出码与断言输出 |
| 2026-11-24 | [当前实现重放两套历史包](evidence/external-corpus/replay-current/replay-current.md) | 聚合判定与历史期望逐字节一致；完整 R4 用例文件受 128 KiB 解析预算限制 |
| 2026-11-24 | [RR-F132 身份字节基线](evidence/t-03/identity-baseline/identity-baseline.md) | T-10 改动前的两套 `judgementIdentity` 规范字节与哈希；仅当前实现，历史发布值仍无法核实 |
| 2026-11-23 | [外部旧设备验收包清点](readiness/2026-11-23-external-legacy-corpus.md) | 仓库外两套内部候选验收包的哈希、期望值与可复现性；D-20 正式发行语料仍为空集 |
| 2026-11-23 | [T-01 基线与派单](readiness/2026-11-23-t-01-dispatch-baseline.md) | 实施基线 `a22e255f`、派单清单、调度正反例、独立冷启动与采用绑定；产品实现未开始 |
| 2026-11-23 | [旧谱兼容语料清单](readiness/2026-11-23-legacy-corpus-inventory.md) | 7 个旧内容组合的交付身份、输入、设置与独立预期；仓库内无正式发行判定组合，缺口交 T-09 |
| 2026-11-22 | [正式实施前计划检查](readiness/2026-11-22-pre-implementation-plan-check.md) | 追踪已接受设计到任务、调度与验收，登记本轮缺口、最小文档订正和实际验证 |

## 设计裁定

| 日期 | 报告 | 内容 |
| --- | --- | --- |
| 2026-11-23 | [设计裁定与统一任务安排](decisions/2026-11-23-design-decisions-and-schedule.md) | v5 原语法、F203 整批验证、全面结构清理及全部任务的调度与验收；仅文档，产品未实施 |

## 实施与交付

| 日期 | 报告 | 内容 |
| --- | --- | --- |
| 2026-12-03 | [T-10 候选运行内核与当次输出卡级结案](implementation/2026-12-03-t-10-card-closeout.md) | W1–W4、StopCut 终态与 unload/rebind 双审通过；Hilbert consumer 与 Franklin 真实安装 consumer 1/1、相关四项 4/4 补入；仓库内结果摘要随报告归档 |
| 2026-11-23 | [T-03 合同与诊断](implementation/2026-11-23-t-03-contracts-and-diagnostics.md) | 8 篇合同订正、四个 `rr2_contract_*` 与两条 RPA 对照在 candidate-debug 通过；F131 分层、F135 基线表与移交 |
| 2026-11-23 | [文档治理交付](implementation/2026-11-23-documentation-governance.md) | 规则、登记册、检查器、历史保护与报告分类迁移 |
| 2026-11-17 | [文档治理重构（第一批）](implementation/2026-11-17-documentation-refactor.md) | 元数据、MAP/AGENTS 生成、证据统一头、计划状态纠偏、7 处假断言订正、新增事实检查器；含验证结果与未做清单 |

## 审查与验证

| 日期 | 报告 | 内容 |
| --- | --- | --- |
| 2026-12-13 | [T-13 真实设备结果包回填证据索引](verification/2026-12-13-t-13-device-backfill.md) | 2026-12-12 owner 结果包的随仓索引：自动套件 4/5 项成立、audio-smoke 已知问题 #1（KNOWN）、第二次人工会话机器侧成立、`observations.md` 逐项空白；结论部分成立，T-13 保持 active／部分成立。 |
| 2026-12-13 | [T-15 批次 B：surface 键路由、keymap fixture、轨迹差分与证据随仓](verification/2026-12-13-t15-batch-b.md) | R-06 窗口侧闭环（保留键过滤修复，D-14 冻结画面确认归属待 owner/T-14）、R-10 keymap 读取/校验与 test-only fixture 行（8+ 默认分配按合同 token 序）、R-16 wrapper/正式入口轨迹差分可复跑（P4-06）、R-17 批次证据随仓并绑定实现提交 `5f69cc50`；独立复核的覆盖/身份/标签修正已并入；正式支持行、CLI 接线、设备与全量仍开放。 |
| 2026-12-11 | [T-13 hosted CI 与 WSL Linux 车道验证](verification/2026-12-11-t-13-hosted-wsl-lane.md) | hosted 8 个 run 终态仅既有已知红、0 新红；WSL Linux static 1,194/1,194 通过，shared 注册 1,137 中 1 失败（仅 hosted 同款 KR-3 staging 红）、5 跳过，非全绿；owner 接受 T-13 candidate 为部分成立，真实设备与 candidate Release 为具名例外。 |
| 2026-12-11 | [T-13 波次 11 双 Debug 全量、安装与定向验收](verification/2026-12-11-t-13-wave-11-acceptance.md) | `336d8532` 双 Debug 全量（Shared 1,689、Headless 1,541 注册，0 失败）、同构建安装、包运行 41/41、PA-06 21/21 与 R5 20/20；RR-F549/F550 转已修。 |
| 2026-12-11 | [候选 Player 暂停重载的 WASAPI 实测](verification/2026-12-11-paused-reload-wasapi.md) | 三次实机 F5 重载记录首帧前非零混音，登记 T-15 的 RR-F551。 |
| 2026-12-11 | [T-13 波次 11 Reader 本地暂停检查点](verification/2026-12-11-t-13-wave-11-reader-checkpoint.md) | 双 Debug 同一产品快照构建、Reader 与 CXC 定向和暂停边界。 |
| 2026-12-11 | [T-13 方案 A 的 R5-07 与 R5-08 验证](verification/2026-12-11-t-13-r5-option-a.md) | 普通 Player 与 worker 提交门禁，RTX 4060 同帧借用及故障路径，默认与候选 Debug 对照。 |
| 2026-12-10 | [T-13 方案一双 Debug 验证回执](verification/2026-12-10-t-13-option1-frozen-debug.md) | `4bfcbce1`。Headless 注册 1,534、通过 1,532、失败 0、跳过 2、未运行 0、退出 0。Shared 注册 1,679、通过 1,672、失败 0、跳过 7、未运行 0、退出 0。同构建安装具名核证覆盖 Headless、Shared。RR-F548 已核实／已修。 |
| 2026-12-10 | [T-13 两套候选 Debug 全量测试和安装验证](verification/2026-12-10-t-13-frozen-debug.md) | 同提交 Headless 和 Shared 全量及同构建 installed facade 回执。两套安装成立，Source profile 准入 RR-F548 开放（该报告时点；同日方案一回执已修复，见上一行） |
| 2026-12-03 | [T-10 安装 facade 续记](verification/2026-12-03-t-10-installed-facade-continuation.md) | 旧 4/4 与历史静态/动态结果保留；新安装 public facade 在 prepare/commit 后返回无绑定 v3，任务重开为部分成立；列 T-13 三路内容与共同关闭点 |
| 2026-12-03 | [T-12 卡级覆盖与缺项](evidence/t-12/2026-12-03/card-coverage.txt)、[早期 timing 红据与 selector 复验](evidence/t-12/2026-12-03/timing-current-red-summary.txt) | `36d6f506` timing/Chart 12,529/356，`b426e835` 生产接缝 12,529/374。随后独立复跑 TT-01/02 及完整夹具 TT-03 均通过，旧红据按时点保留，Gate 0 开放 |
| 2026-12-03 | [T-10 第二份动态语义复核](verification/2026-12-03-t-10-second-dynamic-semantic-review.md) | D 盘 60 秒稳定快照通过 producer、恢复、序号/接收、Hilbert consumer 与 260 项 Judgement；早先两项 StopCut 红项由 post-fix 正式回归和独立复现关闭，T-14 生产接线仍待验证 |
| 2026-12-03 | [T-10 W4 settlement unload/rebind 独立复核](verification/2026-12-03-t-10-w4-unload-rebind-independent-review.md) | bind generation、单 session owner、相同身份重绑拒绝及 preflight 原子性通过；static/shared 目标与 7 个 Gameplay filter 通过，四配置 T-08 full matrix 未重跑 |
| 2026-12-03 | [T-08 最终 full CTest 矩阵验收与 F310 展示](verification/2026-12-03-t-08-final-matrix-acceptance.md) | Windows MSVC Debug 四配置 5,106 项：5,092 通过、14 跳过、0 失败；记录冻结 manifest 同源组合证据、两个 default 事后回绑边界与 F310 1,381 行最终展示；另附 `b0a0c7d8` R3/B3 overlay 定向复核，不替换旧 full |
| 2026-12-03 | [T-08 导出门禁与矩阵独立复核底稿](verification/2026-12-03-t-08-export-gate-independent-review-draft.md) | 当前导出门禁正例通过；比较器、变异、矩阵回执和 F310 分类缺口待最小补证 |
| 2026-12-03 | [T-08 F135 shared owning Error 独立回归](verification/2026-12-03-t-08-f135-shared-owning-error.md) | 精确复现 `0 > 0`，核对 EXE/DLL new/delete 边界；Debug 四配置与 Release static/shared 的 F135/core 切片通过，T-08 其余补证仍开放 |
| 2026-12-03 | [T-06 F207 受控动态复核](verification/2026-12-03-t-06-f207-controlled-dynamic.md) | 普通 28/357、注入 2/110、CTest 21/21、Runtime/Portable 4/4；五类 fallback、三层 dependency_failed→dependency_cycle、状态回滚与恢复成立，F207 记已核实/已修 |
| 2026-12-02 | [T-06 验收专项复核](verification/2026-12-02-t-06-acceptance-review.md) | F207 正常资源切片 7/7、F427 两后端局部验收与六帧 smoke 已补录；F207 整体仍开放，整仓格式门禁通过，非空作者画幅表继续跨卡 |
| 2026-11-23 | [T-01 调度正反例与基线复核](verification/2026-11-23-t-01-schedule-controls.md) | 17 次独立运行复现调度正反例与正本完整性，并交叉核对派单清单、checkout 与历史差异 |
| 2026-11-23 | [T-01 独立冷启动](verification/2026-11-23-t-01-cold-start.md) | T-04/T-06/T-13 的链接、锚点、target、命令与停止条件抽查；T-13 四项补注 |
| 2026-11-23 | [T-13 冷启动缺口复验](verification/2026-11-23-t-01-cold-start-recheck.md) | 四项补注逐项核对成立、七段结构与链接未坏，T-13 可派单 |
| 2026-11-22 | [独立 checkout 复审处置](verification/2026-11-22-checkout-review-resolution.md) | 核对 8599c83a 的类型、数据流、渲染和任务缺口；区分候选未实现与设计遗漏，补可提交回执和任务结构门禁 |
| 2026-11-22 | [Astra 九项设计修订与交叉复验](verification/2026-11-22-astra-review-resolution.md) | 逐项链接合同、责任卡和验收；记录双方复验及 AX-05 / RR-F131 的入口纠正 |
| 2026-11-22 | [Astra 独立执行者复审](verification/2026-11-22-astra-executor-review.md) | 两人分别接卡推演，主代理复核后保留 4 项 P1、5 项 P2；设计可实施性部分成立，两条撤回判断单列 |
| 2026-11-22 | [自主技术收敛与可实施性审查](verification/2026-11-22-design-readiness-review.md) | 四组首轮发现、补全及最终回执；当期判断为设计可实施、无该轮未决合同项。含 16 卡冷启动定位、调度阴性、算术证据、当期组合检查及输入封存 |
| 2026-11-17 | [架构与实现研究](verification/2026-11-17-architecture-research.md) | 8 个无上下文子代理 + owner 抽查：实测分层、四条轴的真实计数、臃肿来源、会话/时间/渲染/API 重复语义、文档与注释失真、门禁盲区、减重选项与几周路线 |
| 2026-11-17 | [架构与实现探索证据记录](verification/2026-11-17-architecture-evidence.md) | 8 份子代理结论的持久化存证：模块规模与消费者、违规边、双链对照、格式矩阵、时间/渲染/会话重复语义、文档与注释抽样、API 面、owner 抽查与推翻记录、复核命令 |
| 2026-11-17 | [假保证与假实现扫描](verification/2026-11-17-false-guarantees-scan.md) | 7 个无上下文子代理按模块扫描「承诺 vs 实现」：48 条候选、26 条 owner 复核确认、23 条未复核分类、阴性对照、对 R1–R6 的影响与处置顺序 |
| 2026-11-17 | [外部审查（59 条）](verification/2026-11-17-external-findings-review.md) | 外部只读审查原报告：59 条（S1 七条），基线 `aac83e5e`；交叉核对见发现登记册 §8 |
| 2026-11-17 | [tools/ 目录审计](verification/2026-11-17-tools-audit.md) | 5 个无上下文子代理逐文件审计 120 个脚本：分类统计、门禁可达性缺陷、哈希绑定证据、可退役清单与整理动作 |

## 交接与收尾

| 日期 | 报告 | 内容 |
| --- | --- | --- |
| 2026-12-17 | [最终接受与交接](handoffs/2026-12-17-final-acceptance.md) | A-05 成立。受验实现、构建复验、owner 裁决和两项保留范围。 |
| 2026-12-17 | [两轮真机记录](evidence/2026-12-17-device/owner-device-summary.json)及[重载错误页复验](evidence/2026-12-17-device/verification.json) | owner 确认六项完成，四项通过、两项接受。[最终裁决](../../../stage_plans/completed/stage-07-rr/acceptance.md#最终接受裁决)单独记录。 |
| 2026-12-17 | [T-09 基线技术核对](handoffs/2026-12-17-exit-and-handoff.md) | `22fe33f3` 的 A-01–A-10、F506/F551、写回及反向检查。报告早于两轮真机验证。 |
| 2026-12-17 | [历史证据索引与收口顺序](handoffs/2026-12-14-exit-and-handoff.md#2026-12-17-当前状态与收口顺序) | `22fe33f3` 的直接迁移范围和当时的交接顺序 |
| 2026-12-16 | [Stage 7-RR 退出与交接（2026-12-16 历史工作树快照）](handoffs/2026-12-14-exit-and-handoff.md) | A-01 限范围接受。补入 T-07 逐项核对、F506 进程、真实设备、Retry、R14、D-16、P4-12 和 F420 复验。A-05 不成立，阶段仍 active；当前收口状态见 2026-12-17 摘要 |
| 2026-12-08 | [Stage 7-RR 退出与交接（草案）](handoffs/2026-12-08-exit-and-handoff.md) | 只读收尾审计：A-01–A-10、T-10/T-11 completed、T-13/T-14/T-15 部分成立、设备 D-01–D-08 状态、owner 剩余项；未接受 |
| 2026-11-23 | [实施可执行性复查与接手](handoffs/2026-11-23-execution-readiness-handoff.md) | 复查全部任务的决策、输入、依赖和验收，订正执行口径并提供当前接手入口 |

## 路径与附件

原路径见 [legacy-paths](legacy-paths.md)；原始回执和附件由报告直接链接。报告正文按用途归类，日期和证据身份保持，导航调整见[迁移清单](evidence/documentation-governance/migration.json)。
