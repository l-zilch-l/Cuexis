# 当前交接

状态：active

更新日期：2026-12-03

<!-- cuexis-meta
id: STATUS-HANDOFF
status: active
authority: owns
-->

## 当前阶段与工作项

当前为 Stage 7-RR，状态以 [CURRENT_STATUS](CURRENT_STATUS.md) 为准。[T-18 文档治理](stage_plans/active/stage-07-rr/tasks/T-18.md)、[T-01 基线、派单包与冷启动](stage_plans/active/stage-07-rr/tasks/T-01.md)、[T-03 合同与诊断](stage_plans/active/stage-07-rr/tasks/T-03.md)与 [T-04 构建隔离](stage_plans/active/stage-07-rr/tasks/T-04.md)已完成，波次 5 的 T-02、T-05、T-17 也已完成。T-01 把实施基线固定在 `a22e255f`；T-03 订正 8 篇合同、追加四个 `rr2_contract_*` 用例与两条 RPA 对照；T-04 拆开候选与默认闭包、Chart 基础/codec/tools 源表，交付隔离门禁、五档安装消费者与五组阴性对照；T-02 对齐四篇状态事实，T-05 交付像素几何与 GL 边界，T-17 修复会话层 F501/F508/F509/F203。

## 当前任务

2026-11-29 owner 选择[只维护当前 Chart 与 Gameplay 目标](adr/0048-latest-chart-gameplay-only.md)。本轮同步决策与执行文档，停止为持续旧谱兼容、旧规则等价与通用跨代迁移新增维护义务；现有构建与测试约束保持，旧路径实际退役后才可移除专属验收；当前目标仍为 Chart v5＋Gameplay v3。下列旧任务日志描述原交付状态，后续实施按修订任务卡验收，撤项不计为修复或通过。

owner 随后明确：本轮只更新交接，下一次对话继续 Stage 7-RR 剩余任务；暂时保留旧代码，不安排独立的删除或清理任务，也不新增跨代兼容维护。仍被当前路径调用的实现、共享依赖及其失败项按原任务处理，测试和构建约束不放宽。

owner 进一步确认：后续只维护当前一份 Chart 与一份 Gameplay，旧格式直接退出新主线支持，不继续厘清或扩展跨代兼容矩阵。版本号仍用于识别和明确拒绝；暂时保留旧代码不等于继续承诺旧格式兼容。版本关系入口见 [Gameplay V2 Spec §2](formats/GAMEPLAY_V2_SPEC.md#2-版本层级与兼容)，该节旧组合按 ADR 0048 限定为旧实施记录。

正式默认入口按现行[Stage 8 计划](stage_plans/future/stage-08/plan.md)在 RR 与 Stage 7.5 验收交接后完成，并在 Stage 8 关闭接受后生效；当前没有日历日期承诺。下一次仍先完成 RR 剩余任务。

入口核对：`CMakeLists.txt` 中 `CUEXIS_ENABLE_CHART_V5_CANDIDATE` 默认关闭，Player 的 `--candidate-entry` 要求实验构建；`engine/playback/src/playback_session_prepare.cpp` 的非候选分支仍执行普通文档加载并处理 Chart v4。因此不能把“旧代码全部需要显式开关”作为已隔离的事实，也不能据此直接删除。

2026-12-02 T-06 验收专项复核已补录：F207 七个选定 ResourceScope 用例 7/7、128 assertions 通过，原 owner guard 与建库拒环静态检查保留；F427 在 Windows MSVC debug/真实 GL 的两后端各 6 assertions 通过，错线程析构与 move-assign 均 `exit=91` 且 marker 完整，owner 路径 `exit=0`，只记局部验收成立。真实 Player smoke 修复前复现 reload 发布 Paused 后 Frame 5 未到 625 ms；smoke reload 后显式 Play 后，shared-debug、candidate-shared-debug 与 static debug 均完成 6 帧。非空作者画幅表继续跨 T-11/T-13；格式化后整仓 `cuexis_format_check` 最终退出 0。证据见[验收专项复核](stage_reports/stages/stage-07-rr/verification/2026-12-02-t-06-acceptance-review.md)。

2026-12-03 T-08 最终矩阵：四份 full 原始日志均以冻结源 `ef9793d78f293b95f7ee0a681e3adcce898d5f22` 启动并 `exit=0`，合计 5,106 项（5,092 通过、14 跳过、0 失败）。candidate 两条 state 直接记录最终 manifest `1847E863...C9C2B`；两条 default full 于 `2026-12-02T22:24:22Z` 由旧 `DC3F13F1...274D9E` 事后回绑，raw log 只嵌入 source/head。最终同源判断依赖 `source-manifest.tsv`、`FREEZE_SIGNAL.json`、`matrix-state` 与回绑 audit 的组合证据，不能表述为每份 raw log 自带 manifest 自证。F310 最终展示为 full AST 1,381 行（9 migrated/1,280 protected-retention/92 internal/0 unclassified），G08 为 2 active＋4 dormant，G09 为 92；分类/兼容保留成立，公共退出未关闭。本轮文档检查：`check_docs.py` exit 0（809 个 Markdown、20 个 candidate JSON/CXT），`check_docs_facts.py` 与 `gen_docs_map.py --check` 均 exit 0（790 个生成文档），RR 调度检查与 `git diff --check` 均 exit 0。

2026-12-03 F207 补录：Kuhn 于 2026-12-02 完成最终独立验证。专用 target `cuexis_assets_scope_injected_tests` 从完整公开 scope 事务触发，普通套件仍链接产品库，生产源和安装头未改；普通套件 28/357、注入套件 2/110、CTest 21/21、Runtime/Portable 4/4 通过。五类 fallback 均走公开请求，cycle 的三层 `dependency_failed` 完整指向 `dependency_cycle`，状态回滚与恢复成立；owner guard 与真实建库拒环两项局部验收也成立。F207 记 `已核实 / 已修`，但 T-06 总体仍部分成立。见[受控动态复核](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-06-f207-controlled-dynamic.md)。

2026-12-03 T-08 冻结前历史记录：本轮已授权长矩阵，证据账本在 `out/review/stage-07-rr/T-08/20261203/ledger/`。已有 branch `stage-7-rr` 上的 fresh 配置/构建、targets、四安装、默认/候选 static gates、candidate static full `1386/1386` 以及 dumpbin/compare 时点证据；这些是已有分支证据，不是最终签收。账本位于 `out/`，独立 checkout 不随附，交叉验收须在当前工作树读取或另行导出摘要。T-08 真实红项分开记录：主树 candidate-shared 02:03 构建日志为 C1083；同一 dirty tree 的隔离 candidate-shared 必需目标 02:55 已退出 0，只算局部覆盖，不能替代主树回执。`gates/candidate-shared-acceptance` 0/3（fixture 缺失/command-case 写权限竞争）与 `full/headless-debug` 的 4 个 external consumer 失败仍是当前矩阵红；`full/headless-shared-debug` 的 F135 单项失败归对应 F135 负责人。上述 T-08 红项归 T-08 负责人，不能用既有 quick/历史通过覆盖。T-08 产品写域现已冻结；该段保留冻结前证据快照。当前 T-10 已获独占产品实施许可，正在生产实现，尚未通过整卡或阶段验收。T-08 剩余最后清单展示、报告和 T-09 跨卡矩阵只在同一冻结源复验。

2026-12-03 T-08 最终矩阵验收记录：Windows MSVC Debug 四配置 full CTest 合计 5,106 项，5,092 通过、14 跳过、0 失败，四份日志均 `exit=0`。final-freeze 四安装面与直接 `find_package` consumers 均 4/4 通过，默认/候选精确导出 gate 与比较 `exit=0`；F310 full AST 为 1,381 行，分类与兼容保留成立。两个 default full 的 manifest 字段在测试后从旧值回绑到最终 `1847E863...C9C2B`，raw log 只自证冻结 source/head；最终同源判断是 manifest、state、audit 的组合证据。报告见[最终矩阵验收](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-08-final-matrix-acceptance.md)，可随 repo 摘要见[final-matrix-summary](stage_reports/stages/stage-07-rr/evidence/t-08/2026-12-03/final-matrix-summary.txt)。T-08 卡总体仍为部分成立，公共退出/发布证据不由本矩阵关闭。

2026-12-03 T-10 卡级结案：两名审阅者的 W1–W4、StopCut 终态与 unload/rebind 动态验证通过，Franklin 的真实安装消费者以 1/1、相关四项 4/4 补入；T-10 卡结论为**成立**，报告见[T-10 卡级结案](stage_reports/stages/stage-07-rr/implementation/2026-12-03-t-10-card-closeout.md)。T-08 最终矩阵展示与报告已归档，T-09 跨卡矩阵仍只在同一冻结源复验，不再修改 T-08 产品。T-09 full/跨波矩阵是阶段退出证据，不作为 T-10 开工前置；只有 T-08 卡内消费者、导出、host、F310 等直接红项会影响冻结结论。

以下实施进度与远端 CI 为此前记录的快照，接手时按实际提交和新增证据刷新，不代表本轮复验：

T-06 第一轮只完成帧对象、GL 实验桥、安装面与 F135 场景 1/2/3/5，交付记为部分成立，见[部分交付](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-06-frame-bridge-partial.md)。T-10 已完成九轮：值层、计分、作者 CLI、运行 records/Prepared 存储、`cuexis_judgement_compile` 骨架与 `runtime::AdvanceKernel`（编号/Stop、GP-02 四向量、单元耗尽 Fold、GP-04 多单元、最小 replay）；GP-03 内核面已关闭并经独立复核（§46），Playback owning DTO/投影已落地（§47）；剩余 legacy 输入切换、同局恢复与 T-14 访问器。T-12 停在本地检查点 `039d1a83`：Graph2 行 writer、图值收集、GPH0/GPD0 发射完成，`cuexis_rr_timing_contract` 6901 断言通过；GPR0/GRC0、精确原子断言与负例、`InternalJudgementCompile` 实验安装未做。owner 已安排其他 agent 接续，交接见 `out/review/stage-07-rr/T-12/rows/checkpoint.md`。T-14 中间切片 `5d76a0ba` 与生产 locator 修正 `031f1848` 已本地提交：Reload/Rebuild/Retry/Pause 准入、首装限制、按锁定 locator 重开（生产函数级）、D-14 实时/剩余原因、Failed Reload 恢复接通；debug 43 cases/683 assertions、candidate 49/929、P4-01 debug/headless 各 1/1，release 编译与格式通过。bootstrap 解析出的 entry 仍未锁定：player 直接依赖 project/cxc 被 `VerifyArchitecture.cmake:790` 拒绝，playback 也没有公开“返回 resolved bootstrap entry / 按锁定 entry 重开”的 API，需要另开 engine/playback 任务；实时 gameplay 是否真冻结、设备/窗口/音频 smoke 未验证。复核判 T-14 整体仍部分成立。T-08、T-11、T-17 主体完成；T-07、T-13、T-15、T-16 未开始。T-09 退场草稿完成，结论为退场不成立（18 项缺口），Stage 7-RR 保持 active。F508 已按登记册 §42 的拆分落地（§43）：内容卸载保留控制身份，Close 终态清理，`rr_session_unload_lifecycle` 六 SECTION 通过；F135 已按形状 2 实现并独立复核（§44），`Error` 112 B、零分配与持续 OOM 成立；SDK API 已升到 0.10.0。治理树引导 PR 48 已合并（`43eb0c94`），master 已并入分支并把 build 升到 26.11.24-2；PR 47 远端 head 为 `20ae3831`，CI 40 项通过、4 项跳过；审批评论 `7146160357` 绑定该 head 与 UTC 2026-11-24。本地另有一批未推送提交：`a2fbf7ed`、`30cf935d`、`1085b5f7`、`224f23f7`、`5d76a0ba`、`039d1a83`、`031f1848` 及后续 HANDOFF 更新，按 owner 指示暂不推送。CI 随后暴露三类问题：文档链接指向未入库的 `out/`、F135 探针的 `new int` 在 -O2 下被优化掉、只替换 plain new/delete 与 libstdc++ 的 nothrow 分配/ sized 释放不配对触发 ASan mismatch。MinGW release 的失败就是第二类，日志被截断才看起来像中断。`8bc2ec97` 之后的三类修复已推送并复验；`20ae3831` 的 CI 40 项全绿、4 项跳过；后续本地提交待成批推送。波次 5 的交付报告在 [T-02](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-02-state-facts.md)、[T-05](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-05-frame-layout.md)与 [T-17](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-17-session-correctness.md)。

T-01 证据在 [基线与派单报告](stage_reports/stages/stage-07-rr/readiness/2026-11-23-t-01-dispatch-baseline.md)；T-03 证据在 [合同与诊断交付](stage_reports/stages/stage-07-rr/implementation/2026-11-23-t-03-contracts-and-diagnostics.md)；T-04 证据在 [构建闭包拆分与隔离门禁](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-04-build-isolation.md)。派单输入的规范哈希取基线 blob，见 [hashes.txt](stage_reports/stages/stage-07-rr/evidence/t-01-baseline/hashes.txt)，独立 checkout 复算不需要 `out/`。

## 下一步

下一次对话直接接续 Stage 7-RR，按 ADR 0048、修订任务卡和[唯一调度](stage_plans/active/stage-07-rr/schedule.md)完成剩余实现与验收；旧代码删除不作为开工前置条件。

1. 先核对 HEAD、工作区、CURRENT_STATUS 和登记册，核对本次文档提交并保留后续工作区改动；确认 T-12 是否已有其他 agent 的接续结果，避免覆盖或重复实施。以调度前置关系和现有证据定位最早未闭合任务，已经完成的切片沿用有效证据。
2. 收口 T-06 剩余边界：F207 已由 Kuhn 完成最终独立验证并记 `已核实 / 已修`，五类 fallback、完整 cycle 因果链、状态回滚与恢复均成立；F427 两后端局部子进程验收、六帧 Player smoke 与整仓格式门禁已通过，非空作者画幅表仍跨 T-11/T-13。T-08 产品写域已冻结，最终矩阵与报告已归档，T-09 跨卡矩阵仍只在冻结源复验；T-10 已完成卡级结案；核验在途 T-11 交付后接续 T-12 的 GPR0/GRC0、精确原子断言与负例、实验安装。T-12 原检查点为 `039d1a83`，接手记录在 `out/review/stage-07-rr/T-12/rows/checkpoint.md`，以实际最新进展为准。
3. 按 owner 已采纳的 T-14 Playback 重开凭据方案推进（Kuhn 已实查现行合同/代码，不再等待 owner 决定）：Playback 在首次实际解析时记录实际 carrier、原始载体路径和首次实际 entry，当前播放会话持有内部凭据；来源、首次 entry、用途和启动偏好按合同锁定到进程结束。Retry 复用 A；Reload 使用同一 carrier、同一 entry path 读取新字节。显式 path 解析后绑定，自动选择在首次成功解析 entry 时绑定，包括随后 prepare/device 失败；覆盖 epoch 切换及 prepare/device 失败，旧回执不得改变新局。最小双载体真实验收使用旧 ProjectConfig v1 与旧普通 CXC，复用现有真实目录/Reader，T-15 的 P4-06 再验外壳端到端；ProjectConfig v1 bootstrap 改变时，若当前格式没有其它成员声明义务，继续锁原有效路径并重跑载体验证，格式明确要求成员声明则按格式执行并报告移除。生产 buffer validator 归 T-10，T-14 只接其 facade/P 槽生命周期；仍须验证 gameplay 暂停与恢复、设备/窗口/音频 smoke 及 renderer 活动资源恢复，T-14 保持部分成立。设备与实体听音项由 owner 配合取得证据，未验证项继续保留。
4. 每卡执行原有构建与测试矩阵及任务级验收，回写发现处置和交接；在役旧路径保留检查和未通过项。当前任务遇到共享代码故障时正常修复，暂不开展独立旧代码删除或额外兼容建设。文档收尾运行文档总入口、事实与对应生成物检查；产品构建、测试和阶段退场不得以本轮文档检查替代。

5. T-08 冻结与 T-10 卡级收尾：T-08 产品写域保持冻结，最终四配置 full 矩阵、四安装表面/直接消费者、默认/候选导出 gate 与 F310 full AST 已在冻结源留证；报告见[最终矩阵验收](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-08-final-matrix-acceptance.md)。四配置合计 5,106 项，5,092 通过、14 跳过、0 失败；两个 default full 的 manifest 为测试后回绑，执行日志只自证冻结 source/head，最终同源判断依赖 state/audit。F310 分类与兼容保留成立，F306/F405/F510 的公共退出/发布证据仍按原合同开放，不因 CTest 绿或 F310 分类关闭。T-09 跨波 full 是阶段退出长矩阵，按冻结源另行复验，不是 T-08 卡级内容验收或 T-10 前置。T-10 已按双审动态结果、StopCut 修复和 Franklin 真实安装消费者完成卡级结案；阶段仍未通过，T-11 继续在途。

## 阻塞与待决

owner 于 2026-11-25 决定 T-12 暂由其他 agent 接续，当前停在 `039d1a83`；T-14 已完成可自动化的 Reload/Rebuild/Retry/Pause 与生产 locator 切片（`031f1848`），但 bootstrap entry 锁定、实时 gameplay 真冻结、设备/窗口/音频 smoke 与 renderer 活动资源恢复仍未闭合，其中 bootstrap entry 已由 owner 于 2026-12-03 采纳 Playback 重开凭据方案，按 T-14 合同实施，不再等待 owner 决定；仍需完成该实现及其双载体、epoch 与失败边界验收。T-09 退场不成立，18 项缺口；T-07、T-13、T-15、T-16 未开始。PR 47 保持未合并，按 owner 指示本地提交暂不推送；再次推送会更换 head，需重发审批评论并重跑 CI。审批评论 `7146160357` 只对 `20ae3831` 与 UTC 2026-11-24 有效。T-06 的 F427 两后端跨线程子进程探针已在 Windows MSVC/真实 GL 局部通过，整仓 `cuexis_format_check` 最终通过；非空作者画幅表仍跨 T-11/T-13。F207 已由 Kuhn 完成最终独立验证，生产去重、owner guard、建库拒环、五类 fallback、cycle 完整因果链与恢复均成立，登记为 `已核实 / 已修`；T-06 其余跨卡画幅内容不变。F135 会让 SDK 公共布局变化，按 0.10.0 处理；F132 的旧身份字节对照与 D-20 正式旧谱语料缺口保留为未核实项，只有相关旧路径实际退役后才可按 ADR 0048 改记不适用，不以文档决定清除阻塞；当前目标身份正确性、F135 五类故障与安装消费者仍按对应任务验证。

## 验证状态

2026-12-03 T-10 结案验证：R2 冻结 69 项，6 项窄清单在冻结与收尾复核均为 0 mismatch；static/shared Judgement 各 259/259，`cuexis_rr_advance_contract` 713 assertions，`rr_settlement_buffer` 734 assertions。稳定快照定向 Judgement 13/13（340 assertions），early StopCut 34 assertions，完整 Judgement 260/260，Hilbert consumer 2/2；post-fix Stop 复现 `status=1`、score 存在、`post_stop_advance=0`、frontier 1000。W4 static/shared 的普通更新复用为各 10 assertions，相同身份重绑拒绝为各 53 assertions。Franklin 在 Windows MSVC `candidate-shared-debug` 得到真实安装 consumer 1/1（15.63 s）、相关四项 4/4（17.45 s）。R2 全量当前树收尾时因 T-11 修改 `engine/playback/CMakeLists.txt` 出现 1 个冻结外漂移；T-10 检查点只收冻结内容，导出提交另按 69 项复验。
2026-12-03 F207 补录：Kuhn 最终独立验证为普通套件 28/357、注入套件 2/110、CTest 21/21、Runtime/Portable 4/4；五类 fallback 65 assertions 均走公开请求，cycle 45 assertions 校验三层 dependency_failed 到 dependency_cycle、回滚与恢复。owner guard 14、真实建库拒环 6、manager expiration 9 与 manager fallback failure 46 assertions 成立。fresh `debug` target facts 为 82 项，专用 target 位于第 49 行；`BUILDING.md` 已按该事实刷新。F207 记 `已核实 / 已修`。最终文档检查通过：`CUEXIS_TARGETS_FILE` 指向 fresh facts 时 `check_docs.py` 校验 806 个 Markdown、20 个 candidate JSON/CXT，事实检查版本漂移 0；登记册历史保护、RR 调度、787 个生成文档和 `git diff --check` 均退出 0。

2026-12-02 T-06 补录：F427 两后端各 6 assertions，两个错线程场景 exit=91 且完整 marker，owner exit=0，相邻生命周期 4/4，架构检查通过；F207 七个 ResourceScope 用例 7/7、128 assertions；真实 Player smoke 修复前复现 reload 后 Paused/Frame 5 未到 625 ms，修复后 shared、candidate-shared、static 均完成 6 帧。F427 仅 Windows MSVC debug/真实 GL 局部验收；格式化后整仓 `cuexis_format_check` 退出 0。F207 只记录正常路径受验切片，整体仍开放且动态分支缺证。关键回执已精简为 `docs/stage_reports/stages/stage-07-rr/evidence/t-06/2026-12-02/` 下的脱敏结果摘要和格式摘要；最终 20 个受验代码文件重算后与 manifest 逐项一致（代码集 SHA-256 `B008323570C5C9817735C14D71779DE3177FEDA97681674478DBF2589C3C354C`）。文档总入口检查（805 个 Markdown、20 个 candidate 文件）、事实检查（SDK 0.10.0、build 26.11.24-2）、RR 调度检查、对 `ef9793d` 的登记册历史保护、786 个文档的生成页新鲜度与 `git diff --check` 均退出 0。

2026-11-29 单版本维护澄清：已定位 Gameplay V2 Spec §2 的版本组合与兼容矩阵，并同步 ADR 0048、版本政策和当前计划；当前目标的源/成品一致性、旧输入拒绝及构建测试继续执行。文档总入口、事实、RR 调度、生成页与差异空白检查均退出 0；本次文档修订不代表产品入口已切换或完成发行验收。

2026-11-29 交接补充：本次仅修改 HANDOFF，静态核对候选开关与普通加载分支；`python -B tools/check_docs.py`、`python -B tools/verification/check_docs_facts.py` 与 `git diff --check` 均退出 0。本次未运行产品构建或测试，既有产品验证记录仍按原提交与范围理解。

2026-11-29：ADR 0048 与现行计划/合同已同步为当前 Chart/Gameplay 单版本维护；owner 明确测试和构建约束不放宽。文档总入口、事实、RR 调度与差异空白检查均退出 0；原发现定义保护通过。原 P5 验证向量保留，旧路径在役时仍须执行。此次只修改文档，尚未退役旧实现、切换默认入口或运行产品构建/测试；当前目标的实施与验证由后续对应任务完成，旧实现退役暂不安排。

2026-11-25 二维遮罩排期已同步至 Stage 8–14 提纲和路线图。文档、事实、生成物、命名与差异空白检查通过。下一次设计细化归 Stage 9 启动时处理。

T-01：文档总入口、事实、生成物、调度与 `git diff --check` 全部退出 0；独立代理复现调度正反例，正本哈希未变；交叉核验重算 202 个派单路径的 blob 哈希，0 不一致；冷启动 T-04/T-06 成立、T-13 补注后复验成立。

T-03：四个预设上 `rr2_contract_packed`、`rr2_contract_beat`、`rr2_contract_entry`、`rr2_contract_input` 与两条 RPA B3 对照均退出 0；本轮修正了 input 用例里一处错误的 `wasForwarded` 断言。F135 故障注入已由 T-06 执行并通过（登记册 §44），安装消费者验收未执行，不能按通过计。

T-04：四个预设（`debug`、`headless-debug`、`candidate-headless-debug`、`candidate-shared-debug`）构建退出 0，各 7 项测试全通过；`rr-f302-minimal` 与 `rr-f302-tools` 两个独立配置门禁通过；五档安装前缀与两种消费者接线 10 组配置-构建-运行退出 0；A1/A3/B 阴性成立，A2 在修复门禁依赖 id 读取（`92539ad4`）后成立；RR-F216/F217/F434 分别成立（F216 的非 Windows 分支未在本机核实）。

波次 5：T-02 的四项文档门禁与负例注入退出 0，RR-F105 部分成立，`[packed]` 69 例全过（含修复 T-04b 遗留的 SPEC-02 源单元列表）；T-05 的 `rr_frame_layout` 在 `debug` 4/4、`headless-debug` 3/3 通过，真实 GL 上下文覆盖借用 FBO 与状态恢复，`framebuffer_incomplete` 本机不可构造；T-17 的四例与既有 override 集在 `candidate-headless-debug` 通过，`headless-debug` 默认闭包测试通过、隔离门禁未回退。合并树上重新跑过：candidate 预设 `[packed]` 69/69、T-17 两例与 override 集全过；`debug` 的 `rr_frame_layout` 4/4、`[packed]` 69/69、隔离门禁与 T-03/T-04 七项测试全过。

T-06：帧对象、能力检查、GL 实验桥（窗口路径只编译）、安装面、共享导出与 F135 五类场景通过；第二轮补齐宿主/Player 帧链；非空作者画幅表端到端、F207 两个不可达分支与 F427 子进程探针未闭环。B4/R0 等 7 个 worker 用例在 F508 清零回退后全部恢复，`cuexis_architecture_tests` 因渲染测试直接调用 GL 变红，修复在 task-25。

F508 第二轮：`rr_session_unload_lifecycle` 六 SECTION 通过，`-L rpa` 186/186、`-L execution-host` 71/71、候选 playback 195/35794、默认闭包 137/17556；`cuexis_architecture_tests` 与 `cuexis_format_check` 退出 0，隔离门禁在 `candidate-debug`、`debug` 退出 0。PR 47 的编译修复在本地复现：GCC 全量构建、MSVC Release `cuexis_judgement_compile`、`candidate-debug` 的 `cuexis_chart_tools` 均退出 0；这些修复已随 `662b03e7` 推送，远端编译项转为通过。

F135：lead 在 `candidate-debug` 重跑 F135 七例通过；独立复核重做尺寸、零分配、OOM、负编译与基线重跑，12 项成立，MSVC Release `Error` 112、`optional<Error>` 120、`FaultSlot` 56，`audit_layout.py` 全量重跑的 sizes 键与提交 JSON 一致；shared、Release 全量与 Clang 项目内 ctest 未做。

CMake target 事实已可检查：`debug` 预设 fresh configure 生成的 `cuexis-targets.txt` 已同步到 `BUILDING.md` 目标块，`check_docs.py` 的 target contract 项退出 0。产品行为、设备与 hosted 证据随各责任任务取得。

2026-11-24 暂停前：F135 探针改为整族替换，并用直接 `::operator new` 调用避免 -O2 优化；`debug` 的 F135 与 Diagnostics 11 例、格式门禁、文档／事实／命名／生成物检查均 exit 0。GCC Release、MinGW 与 ASan 上的修复结果要等下一次 CI 重跑。

2026-11-24 修复验证：MinGW g++ `-O2` 的独立驱动上，旧 `new int` 写法 `threw=0`、`attempts=0`，新 `::operator new` 写法 `threw=1`、`attempts=1`；`std::stable_sort` 的临时缓冲经由替换后的 nothrow new 计数 1，说明分配与 sized 释放已成对。HEAD 归档到没有 `out/` 的目录后，`check_docs.py` 不再报断链，只报无 `.git` 时保护检查不可用。GCC Release、MinGW Release 与 ASan 的整树结果仍要等下一次推送后的 CI。

## 接手沿用的产品决定

- 2026-11-25 选定二维遮罩排期。[Stage 9](stage_plans/future/stage-09/plan.md) 在 Chart v6 引入渲染遮罩，[Stage 11](stage_plans/future/stage-11/plan.md) 在 Chart v7 引入独立的基础判定域裁切。三维遮罩搁置。
- 当前采用 ADR 0048：仅维护选定的最新 Chart 与 Gameplay；当前目标为 Chart v5＋Gameplay v3。测试、构建、阶段交接与发行约束保持；省去旧代码实际退役后的维护负担，不凭文档撤掉在役检查。
- 2026-11-29 owner 补充：先保留旧代码，下一次继续 RR 剩余任务；不把删除旧代码作为当前工作。候选入口的显式开关不代表全部旧路径已隔离。
- 2026-12-03 T-14 owner 已采纳 Playback 重开凭据方案：Playback 在首次实际解析时记录实际 carrier 与 entry，当前会话持有内部重开凭据；Retry 复用 A，Reload 使用同一 carrier、同一 entry path 读取新字节。该决定不等于实施或验收完成，T-14 仍为部分成立。
- v5 保持 CXT2、Clip2、Behavior Event2 和整数 render.alpha 的原设计，拒绝旧作者动画语法。
- 设备等待的计时、超时判断和处置归 Player，SDK 不实现该机制；取消/清理及终态须真实发生。
- F501 的内容有效性与独立提交门禁、F135 的分配失败/容量/观测缺失分类、F203 的整批登记验证按已接受合同执行。
- 全面结构清理及逐组 API 过渡沿[登记册裁定](stage_plans/active/stage-07-rr/findings.md#24-统一实施前设计裁定2026-11-23)，实际过渡发布、替代稳定和消费者证据满足后才能裁定旧入口退出。
- 生产源、安装头与构建系统文件名不得带阶段/任务编号，测试与工具可以；遗留路径按 `docs/governance_rules.json` 逐路径豁免。

## 最近改动

2026-12-03：完成 T-10 卡级结案，归档 repo 内报告和证据摘要，记录双审动态结果、StopCut 修复、W4 unload/rebind 与 Franklin 真实安装消费者；同步 T-10 卡、CURRENT_STATUS、阶段计划和报告索引。T-10 完成不等于阶段通过，T-11 在途文件与 T-14 决策文档不进入本卡检查点。
2026-12-03：归档 T-08 最终 full CTest 矩阵验收报告、repo 内摘要和报告索引；记录 5,106 项/14 跳过、两个 default 事后 manifest 回绑边界、四安装/导出/宿主回执与 F310 最终展示，并同步 CURRENT_STATUS/HANDOFF。本轮未重跑产品测试，未修改 T-10/T-14 在途工作。

2026-12-03：补录 F207 最终独立验证、专用测试域与 `已核实 / 已修` 处置；T-06 卡记录 `tests/assets` 测试域补充及最终 target 名称，报告、登记册、当前状态和报告索引同步。`BUILDING.md` target 块由 fresh `debug` 82-target 产物刷新，专用 target 位于第 49 行。

2026-12-02：补录 T-06 F207 7/7 资源用例、F427 两后端 6-assertion 局部验收、reload 后 smoke 根因与六帧修复结果；同步更新 T-06 卡、CURRENT_STATUS、报告索引、登记册 F427 与 §49；F207 定义维持原开放状态。关键 out 回执已精简为脱敏结果摘要和格式摘要。整仓格式门禁通过。

2026-11-29：五个文档工作流 skill 已提交于本地 `b6e30d18`。本次提交归档 ADR 0048 单版本维护政策、相关合同与阶段计划、二维遮罩排期，以及 HANDOFF 的继续工作顺序、保留旧代码的决定与入口核对；后续接手以 git log 核对提交。沿用暂不推送的指示。

历史推送记录（2026-11-24）：PR 47 的 `8bc2ec97` 包括 CI 修复（`3af70852` 探针整族替换、`06fb9751` 与 `2871bb49` 文档与证据）、构建入口（`ae503315`、`6ed02400`、`c7327d11`、`433817a8`）、文档清理（`8bc2ec97`）；更早提交见 `git log`。审批评论 `7140867866` 绑定该 head。
