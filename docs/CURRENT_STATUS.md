# Cuexis Current Status

<!-- cuexis-meta
id: STATUS
status: current
authority: owns
current_stage: Stage 7-RR
current_item: stage_plans/active/stage-07-rr/plan.md
current_register: stage_plans/active/stage-07-rr/findings.md
-->

状态：current

更新日期：2026-12-16

当前任务、下一步与阻塞见 [交接页](HANDOFF.md)。

本文只维护当前阶段、正在进行的任务和未解决的问题。实施与测量细节见带日期的阶段报告。

## 当前任务

2026-12-16，Stage 7-RR 仍为 active。仓内宿主、参考示例与安装消费者已直接迁移。重开首帧恢复、普通启动静音恢复、渲染资源清理及线程边界已做自动验证。[逐项复核](stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。实机任务见[六项清单](stage_plans/active/stage-07-rr/acceptance.md#真实设备与主观体验复核)。

### 直接迁移前的当前任务记录

2026-12-16，受验源码 `e98ea2b9355d99e5e55c0411957d137eb40b35a1`。F305、F312、F314、F403、F504 已按新源码核对。登记册保留 10 项开放，涉及原有保护边界的决定沿用原范围。F506 已补关闭诊断并隔离换包准备时间，旧版关闭失败的首因未证实。阶段仍 active，待 owner 最终裁定。 [A-01 至 A-10](stage_reports/stages/stage-07-rr/handoffs/2026-12-14-exit-and-handoff.md#结论)、[新矩阵](stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)。

### 修复前的验收记录（`9f8fffd0`）

2026-12-16，Stage 7-RR 保持 active。A-01 仅接受基线与派单。T-09 阶段退出不成立，T-13、T-14、T-15 部分成立。详见[逐项验收与交接](stage_reports/stages/stage-07-rr/handoffs/2026-12-14-exit-and-handoff.md#结论)。

Windows MSVC Debug 冻结源码 `9f8fffd0`。候选 Static 1841/1842（跳过 1）、候选 Shared 1818/1824（跳过 6）、候选 Headless 112/112、默认 Shared 156/157（跳过 1）、默认 Static 156/156。五套均无失败。两个候选桌面配置执行全量，其他三套执行定向检查。分母包含跳过项。 [矩阵和产物摘要](stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)。设备打开后回滚、无音轨自然结束和结清已完成本轮验证。两个原窗口用例各 50/50，按 owner 裁定作为环境波动接受。

F305、F312、F314、F403、F504 仍需逐项处置，见[复核记录](stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)。正式支持行保持为空。Stage 7.5 仍以 owner 接受本阶段为前置。

### 2026-12-15 及此前的历史状态

21:39 历史增量。普通窗口 WASAPI 重载退出 0，默认 Shared、Static 定向检查分别 31/31 和 28/28。公开 Stop 超时后保留事件前缀，两个候选配置各连续 10 次通过。原暂停提前交付的五项回归已在 Shared 复验通过。Windows 候选 Static 的一次 OpenGL 上下文销毁耗时 1,005 ms，超过关闭总预算。失败保留，尚无证据归因驱动。见 [T-14](stage_plans/active/stage-07-rr/tasks/T-14.md#证据)、[T-15](stage_plans/active/stage-07-rr/tasks/T-15.md#证据)。

候选 Shared 定向复跑 47/47 通过，覆盖运行中 Retry、R14 非空输入 Resume、P4-12 失败前缀、F420 缺失计数与 D-16 关闭重试。普通显式条目重开相关 16/16 通过。F506 三例进程各记录一次 CXC 逻辑读盘。RR-F551 人工听测整体正常，第二次只重复部分操作，严格逐项顺序未核实。T-07 的 20 项已逐项核对，F210、F408 继续受保护。RR-F420、RR-F506 和 RR-F551 均已独立复核与技术验收。两套候选 Debug 各连续三次验证换包后 Retry 复用 A、Reload 读取 B 并暂停。

现役导出及安装消费者按修订后源码复验。S3 正式支持表仍为空，未取得正式容量预算与发行包准入证据。2026-12-13 owner 已将 T-13 candidate Release 验收延后至 Stage 8。推送前仍须取得匹配新候选的 SDK 审批。

T-14 三项结算测试修订后在候选 Shared Debug 各连续通过 25 次。两套候选 Debug 的结算、时钟、帧观测和音频定向测试各 16/16 通过。T-15 的 RR-F525 六项窗口等待及受控设备迟到回执通过。普通窗口控制与启动的四套 Debug 定向检查已通过。owner 已授权 Lead 在修复并冻结源码后运行 Shared 和 Static Debug 全量矩阵。S3 正式认证范围见[具名延期](stage_plans/active/stage-07-rr/acceptance.md#延后记录)。

2026-12-14 06:30 合并后历史状态：分支 `stage-7-rr` HEAD `24f35d8d720c413268094729d62950b83691b340`（tree `156bfd72e66aea808b0e629afa33b971a5c9066a`），相对 `origin/stage-7-rr`（`97707f8eb041665de3a687aab18cf7e7bc0c5b4e`）ahead 28 / behind 0，未推送、tracked 干净（其后的状态文档提交不改变代码，仓库 HEAD 以 git 为准）。旧分支 `codex/t13-wave11-paused` 已从 `6ac3617b` 快进到 `24f35d8d` 后删除，本地只剩 `master`/`stage-7-rr`；原 `E:\Cuexis-worktree` 的 110 个 tracked 改动、27 个未跟踪文件、166 行 status 已归档到 `E:/cx13-evidence/branch-merge-20261214/`（patch、untracked、bundle、zip 与 manifest），工作树注册已移除，空目录因当前会话 cwd 占用待重启后删除。

2026-12-14 05:30 合并前状态（历史；其中 RR-F506 双读结论已被当前单快照实现取代）：`codex/t13-wave11-paused` HEAD `de6444278f7e9fa65df83b070d005a4529bb9271`（tree `359478de076213e468c20868be0af963ef05e91f`），相对 `origin/stage-7-rr`（`97707f8eb041665de3a687aab18cf7e7bc0c5b4e`）ahead 27 / behind 0，未推送；tracked 干净。本轮新增 4 笔：T-14 audio pending drain seam 与 1,024 次上限（`8025982d`）、audio pending 证据绑定最终源码（`93763fa6`）、T-15 R-08/RR-F506 读盘探针与计数（`7138b84f`）、RR-F506 证据精度修正（`de644427`，含 T-09 卡 R-08 条目）；累计范围 66 文件、+7,124/−159。T-14 audio pending 部分成立：audio/session 预算与 1,024 次上限成立，audio fence 弃止后 `close()` 仍报 `host.rpa.context_stale`，audio-bearing compiled carrier/P 槽断言缺。T-15 R-08/RR-F506 部分成立：普通入口单次解析与首次结果使用成立；候选 CXC 仍对同一载体读包两次，执行线 `--gameplay-packed` 第三次读包仅读码，TOCTOU 未测，跨卡 `engine/playback` 从已解析包建源工厂未定，收口口径待 owner/T-09。最新计数：execution host 92 cases/52,548 assertions、player control 83/2,657、playback 260/40,948、audio pending 定向 ctest 13/13、R-08 定向 ctest 10/10。T-13/T-14/T-15 保持 active／部分成立；T-09 不成立／active，出口包仍缺 2026-12-13 退出报告、A-01–A-10 索引、阴性复核与 owner 接受。下一步：owner 裁定 R14 空指针修复归属、RR-F506 收口口径与出口包待决项 → 本地 27 笔新批准评论/Version Gate/推送/CI → T-14/T-15/T-13/T-07/T-09 收口。已推送候选 `97707f8e` 的审批/Version Gate/8 run 终态回执只覆盖该 head。

2026-12-13 11:40 当前交付状态：`codex/t13-wave11-paused` HEAD `8c8d94c8d2bcc8a48343c8ad8cdf8e8ed834f9a5`（tree `738937144002a1d93a8092a5929ca29cdc554560`），相对 `origin/stage-7-rr`（`97707f8eb041665de3a687aab18cf7e7bc0c5b4e`）ahead 21 / behind 0，未推送；tracked 干净。21 笔覆盖 T-13 candidate Release 延后记录、T-14 B6/F420、T-14 事件交付/Retry 与两轮复核修复、T-15 批次 A/B 与复核修正、T-14 R13–R16 测试向量与复核修正、T-14 R18 S5 CLK 补测与复核修正、T-13 真实设备回填文档与复核修正；范围 62 文件、+6,135/−152。T-14 R13–R16：R13 成立、R14 部分成立（compiled realtime `resumeSettlement` 空指针停止点，修复归属待 owner；T-10/T-16 已 completed）、R15/R16 部分成立，批次整体部分成立。T-14 R18：S5 注册/生产接入成立，CLK-01/03 纯值/尾段成立，CLK-02 精确上界与 Paused Stop 清理部分成立/未断言，批次部分成立。T-13 真实设备回填已并入卡（自动套件 4/5 项成立、audio-smoke KNOWN、人工 observations 空白→听感项无法核实，卡级 active／部分成立）。T-13/T-14/T-15 保持 active／部分成立；T-09 不成立／active，出口包准备材料见 `E:/cx13-evidence/t09-exit-prep-20261213/`，尚缺 2026-12-13 退出报告、A-01–A-10 索引、阴性复核与 owner 接受。下一步：owner 裁定 R14 空指针修复归属与出口包待决项 → 本地 21 笔新批准评论/Version Gate/推送/CI → T-14/T-15/T-13/T-07/T-09 收口。已推送候选 `97707f8e` 的审批 `7657699880`、Version Gate `49012077217` success、8 run 终态 0 新红回执见 `E:/cx13-evidence/wave11-delivery/push3-20261212T1845Z/`，不覆盖本地 21 笔。

2026-12-13 交付分支 `codex/t13-wave11-paused` 已把 `codex/player-english-ui` 合并为 merge commit `5f71f4c7c08d62fdef59f9a936e33370783c92c2`（tree `f50d33a9ae297cdbaa111e3c4df39da4eb426054`，父 `b5da4fc8` + `8a05ae5e`），相对 `origin/stage-7-rr`（`28d17d77`）ahead 4 / behind 0，尚未推送。合并内容为 D-16 Empty 外壳英文 `No source`、窗口内文字统一 SDL ASCII 调试字体、删除手绘汉字笔画；合并后六道文档门禁通过。分支与工作树清理同日完成：本地分支从 15 个减到 3 个（`master` `aac83e5e`、`stage-7-rr` `6ac3617b`、`codex/t13-wave11-paused` `5f71f4c7`），删除 12 个旧分支，移除 15 个旧工作树目录、保留 6 个（`E:\Cuexis`、`E:\Cuexis-latest`、`E:\Cuexis-worktree` 含嵌套 `prepd-original`、`E:\cx13close`、`E:\cx13h`），释放约 72.89 GiB，归档 `E:/cx13-evidence/branch-cleanup-20261212/`。`D:/cx-is13` 为独立 clone／证据目录，tip `a02a8bf0` 已在 `origin/stage-7-rr` 历史中（0 独有提交），77 个未提交改动已归档，T-13 引用的 4 个文件与 patch 已复制进该归档（`d-cx-is13/references/files/`），目录保留到 T-13 关闭。T-13 保持 active／部分成立，余真实设备验证与回填；candidate Release 已于 2026-12-13 由 owner 延后到 Stage 8（恢复条件见 [T-09](stage_plans/active/stage-07-rr/tasks/T-09.md#2026-12-13-candidate-release-延后到-stage-8) 与[阶段验收延后记录](stage_plans/active/stage-07-rr/acceptance.md#延后记录)）。（以上为合并当日快照，已被 2026-12-13 11:40 当前交付状态取代；下一步仍为 owner 批准评论 → Version Gate → 推送 → CI，本轮不推送。）

2026-12-11 波次 11 由 T-13 独占，任务保持 active／部分成立。本机双 Debug 全量验收已完成：Shared 注册 1,689（实际执行通过 1,682、失败 0、跳过 7、退出 0），Headless 注册 1,541（通过 1,539、失败 0、跳过 2、退出 0）；同构建安装绑定、包运行 14 进程/41/41、PA-06 独立消费者 21/21 与 R5 定向 20/20（1,889 assertions）通过；RR-F549、RR-F550 已核实／已修。见[波次 11 验收报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-acceptance.md)。本批为 test-only 验收，复用同一 SHA 的既有 prepare 构建（未重建）。已交付 docs 提交 `28d17d77`（tree `cb8246bb`，产品文件与 `336d8532` 相同，仅 docs）到 PR #47 的 `stage-7-rr` 分支；审批评论 `7623080253`、受信 Version Gate `48799684045` success；8 个 workflow run 终态，红项均为既有已知红、0 新红；证据见 `E:/cx13-evidence/wave11-delivery/push2/` 与 [HANDOFF 验证状态](HANDOFF.md#验证状态)。hosted CI 车道与 WSL Linux static/shared Release 车道已取得验证回执（static 成立、shared 部分成立）：hosted 8 个 run 终态仅既有已知红、0 新红；WSL static 1,194/1,194 通过，shared 注册 1,137、1 失败（仅 hosted 同款既有红 `cuexis_reference_host_staging`）、5 跳过，非全绿。owner 同日接受 T-13 candidate 为部分成立，范围为 candidate Debug 双配置、hosted CI 车道与 WSL Linux static/shared Release 车道；真实设备验证为后续回填；candidate Release 于 2026-12-13 延后到 Stage 8，卡级保持 active／部分成立。见 [hosted/WSL 车道报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-hosted-wsl-lane.md)。暂停位置见 [HANDOFF](HANDOFF.md#当前任务)，Reader 检查点见[本地检查点](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-reader-checkpoint.md)。

2026-12-09 的最终收尾快照与 push40/push41 回执见 [HANDOFF 历史快照](HANDOFF.md#当前阶段与工作项)；当前事实以本页「当前任务」「阶段状态」及 HANDOFF「验证状态」为准。

2026-12-03 PR 47 已按新指令转为仅本地工作。撤销前最后读回的 PR head 为日期提交 `d12e5d55`。批准助手留下草稿；该状态已于 2026-12-04 刷新：批次重新提交并推送为 `287f8234`，审批评论 `7390273296` 与 Version Gate `47188728656` 成功回执已取得。见 [HANDOFF 验证状态](HANDOFF.md#验证状态)。

维护范围于 2026-11-29 按 [ADR 0048](adr/0048-latest-chart-gameplay-only.md) 调整：只维护当前选定的 Chart v5＋Gameplay v3；维护集合仅含一份 Chart 与一份 Gameplay，不维护跨代版本兼容矩阵；旧格式不属于新主线支持集，不再为持续旧谱兼容、旧规则运行和通用跨代迁移新增维护义务。已有旧实现仍在，退役前其构建与测试继续执行；默认入口和新目标尚待完成切换与实测；此决定不代表 v5/v3 已正式发行，也不改变当前阶段。

当前为 [Stage 7-RR](stage_plans/active/stage-07-rr/plan.md)，包含合同与正确性修正、架构减重、完整结构清理、Gameplay v3 实验实现，以及文档治理。发现与处置以[登记册](stage_plans/active/stage-07-rr/findings.md)为准，任务与依赖见[阶段目录](stage_plans/active/stage-07-rr/README.md)和[唯一调度](stage_plans/active/stage-07-rr/schedule.md)。

RR 的 [T-18 文档治理](stage_plans/active/stage-07-rr/tasks/T-18.md)已完成：规则、登记册保护、校验器、报告分类及证据追踪已落地，转入日常维护。实际通过范围与缺输入项见[交付报告](stage_reports/stages/stage-07-rr/implementation/2026-11-23-documentation-governance.md)。

RR 产品任务已完成本轮设计裁定与实施准备复查。T-01 已完成：实施基线绑定提交 `a22e255f`，交付派单清单、调度正反例、独立冷启动与 D-20 旧内容清单，见[基线与派单报告](stage_reports/stages/stage-07-rr/readiness/2026-11-23-t-01-dispatch-baseline.md)。T-03 已完成 8 篇合同订正与四个回归用例，并在四个预设实测通过，见[交付报告](stage_reports/stages/stage-07-rr/implementation/2026-11-23-t-03-contracts-and-diagnostics.md)。T-04 已完成构建闭包拆分与隔离门禁：四个预设与两个独立配置构建通过，安装消费者五档与阴性对照通过，见[交付报告](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-04-build-isolation.md)。波次 5 已完成：T-02 对齐四篇状态事实，T-05 交付像素几何与 GL 边界（`framebuffer_incomplete` 记无法核实），T-17 修复会话层 F501/F509/F203；F508 在第二轮按“内容卸载/控制生命周期终结”拆分落地，`rr_session_unload_lifecycle` 六个 SECTION 通过，登记册 §43。T-06 总体仍为部分完成：F207 正常 ResourceScope 切片 7/7、F427 两后端局部子进程验收、shared/candidate/static 六帧 smoke 已成立；F207 已由 Kuhn 完成最终独立验证：普通套件 28/357、注入套件 2/110、CTest 21/21、Runtime/Portable 4/4；五类 fallback 均走公开请求，cycle 以三层 dependency_failed 链到 dependency_cycle，并通过状态回滚与恢复检查。生产去重和 owner guard/建库拒环两项局部验收成立，登记为 `已核实 / 已修`；该结论不完成非空作者画幅表跨卡验收。非空作者画幅表端到端继续跨 T-11/T-13，整仓格式门禁已通过；F427 仅为 Windows MSVC debug/真实 GL 局部验收，见[受控动态复核](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-06-f207-controlled-dynamic.md)、[专项复核](stage_reports/stages/stage-07-rr/verification/2026-12-02-t-06-acceptance-review.md)与[部分交付](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-06-frame-bridge-partial.md)。T-08 产品写域保持冻结，最终四配置 full CTest 执行层已在 Windows MSVC Debug 冻结源成立：合计 5,106 项，5,092 通过、14 跳过、0 失败；四安装表面与直接 find_package consumers 均 4/4 通过，默认/候选精确导出 gate exit 0。最终 matrix-state 四条 full 均记录 manifest `1847E863...C9C2B`；candidate 两条直接记录最终值，两条 default full 的 manifest 字段是测试后由 `DC3F13F1...274D9E` 回绑，raw log 仅绑定冻结 source/head，报告保留该组合证据的不确定性。F310 以完整 `ast_shape` 为规范化签名真源；final-freeze 四安装面 full AST 为 1,381 行（9 migrated/1,280 protected-retention/92 internal/0 unclassified；新增特殊成员 38、删除 0），G08 为 2 active-public-retention＋4 dormant-public-retention，G09 为 92 internal-boundary-retained；`new_declaration_names_vs_20261124=202` 是名称级计数而非 202 个违例，可审计差分为 14 个 T-10 实验声明加 friend 前置。F310 分类与兼容保留成立，公共退役/删除、D-19 过渡发布和稳定替代仍未关闭；F306/F405/F510 的公共退出/发布证据仍按原合同开放，T-08 卡总体仍为部分成立，不能由 full CTest 或 F310 分类改记为 completed。见[最终矩阵验收](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-08-final-matrix-acceptance.md)。另，Kuhn 对 `b0a0c7d8` 的 R3/B3 overlay 定向复核（R3 同哈希三次各 12,459 assertions、唯一 lifecycle、B3 108、独立 2/2）只作为新增 overlay targeted，旧 full 5,106 项不回写、不重跑。T-10 仍为部分成立。旧卡级结案、W1–W4、StopCut、内部 buffer、Franklin 4/4 与随后 public facade 的 no-bound-v3 红据保留各自时点；后续两个具名候选 prefix 的公共 prepare/commit→buffer 拥有值切片已通过，实际受验 v3 fixture 是 source.capsule，main.packed 只验旧 lifecycle。该早轮结果仅覆盖buffer窄切片；后续Darwin实际advance/API变异补证另列，T-10/T-13共同关闭点仍部分成立。新的fixture、源变化和余项见 [T-13 具名证据](stage_plans/active/stage-07-rr/tasks/T-13.md#证据)，历史红据见[安装 facade 续记](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-10-installed-facade-continuation.md)。

2026-12-03 当前进展。T-11 单输入作者画幅切片成立，`5ec77124` 时匹配 12/12，`5df19223` 后匹配 11/12（动态验证同型 vector，生产字段接线经读码核对），候选 static/shared 各 1 case/60 assertions，相关 CTest 3/3、1/1；另有独立只读复核确认单一 source entry/loader、同源画幅移交和候选 build-only 边界，未重跑构建。完整 v5 Reader、实际 prepare/commit 与非空画幅帧待 T-13。见[可移植切片回执](stage_reports/stages/stage-07-rr/evidence/t-11/2026-12-03/single-input-scope.txt)。原始独立复核保存在本地 `out/review/stage-07-rr/T-11/20261203-author-framing/t11-scope-independent-check.md`。

T-12 于 2026-12-03 按卡级 Gate 0 完成，终点 `ce9435148cb61e103d2fce6ab111684023fed5c4`。Curie 签核 `a02a8bf0` 的 F302 静态安装和 `F69F272B…` 源文件的 TT-05。Kuhn 签核 `ce943514` 的 Gate 0 总绑定。终点 TT-05 loaded RuntimeSession 17/17、Chart behavior-candidate 71/71；候选 Runtime/Chart 全套分别 10,941/57 cases、42,861/233 cases 通过，Kuhn 独立树 Gate 0 直接运行四个 Catch selector，四项均 exit 0，CTest 注册另存（合同 13,262、Chart ordinal 541、F302 boundaries 43、TT-05 17 assertions）且独立 source consumer exit 0。F302 限于记录中的 Windows/MSVC Debug static default/candidate 安装头、消费者及 source/codec 隔离；prefix 实物绑定 `a02a8bf0`，不宣称由 ce943514 重建，不覆盖 shared/Release、T-13 Reader/Prepared 或阶段接受。旧红据保留为历史。详见 [T-12 卡级证据](stage_plans/active/stage-07-rr/tasks/T-12.md#证据)。

T-13当前为**推进中/部分成立**。批次已提交并推送为`287f8234`（PR 47；审批评论`7390273296`；Version Gate`47188728656`成功）。PA-05 正常入口默认变换（normal-entry default Transform seam）已实施并双复核通过、owner 已接受跨路径统一语义，随本批次提交：对父关系参与者在缺少 authored transform 时补默认单位变换，显式声明不覆盖、非参与者不补，wire/ChartRuntime/Behavior 目标校验不变；证据登记见[T-13证据](stage_plans/active/stage-07-rr/tasks/T-13.md#证据)的 2026-12-04 小节；实现第一版 `f6aeb605…` 每次 prepare 多一次堆分配（runtime 注入断言 10,941→10,964、PD3a 3,782→3,805），最终版改为零额外分配二次遍历（`f3aa5b33…`），runtime 恢复 10,941/57，归因证据在 `out/review/stage-07-rr/t-13-pa05-seam-20261204T040034/attribution/`，最终字节绑定证据在 `on-final-bytes/`（四份完整构建日志 runtime 118 步 98.8s、world 6 步 11.8s、playback 185 步 283.0s、cxc 35 步 52.9s 均 exit 0，`BINARY_BINDING_STABLE=True`；world 测试不链 runtime，作为不变量基线单独 clean 重建 623/30），复核与 owner 接受摘要见同目录 `reviews/`。PA-01/04+Reader封存33/33（新增合同2691 assertions、真实发布190），Playback工厂直达1/1、2219 assertions及既有投影18/18、1943通过；正常非首GameplayOnly九组合112 assertions通过。剩余T-13项：普通源RES1 binding lowering、完整BHV-event/ANI首轮TIM1锚键、三个候选schema、PA-01..06/TT/GP/R5/P5矩阵与T-10/T-11共同关闭点。CI已知红：4个frame/GL用例（hosted runner GL能力限制）、GCC Shared Release的`reference_host_staging`共享库缺失、vcpkg SSL环境、`cuexis_external_consumer_add_subdirectory_audio_sdl`消费者。旧frame/BPM137/材质及PA-04红据保留，旧Reader read archive已在PA-01/04冻结副本按原hash找到；历史31/31与本批33/33分轮。Darwin shared4/4、Miss@1024390、真实at变异和旧headless对照仍只认证各自局部窗口，同源全矩阵待最终冻结。Cicero与Darwin双审签核保留（对象为暂停报告冻结SHA `acc44098bc716967c0acae3827dfa281c7336f4e2e01e47061dd5b667ee84421`及同目录六文件清单，不覆盖其后字节）。

T-14 当前为**部分成立/active**。B2/S0/S1、B3/B4 与 control_pending 回收之后，B5 P4 real vectors 已随 push39 `3c1d7191` 入远端：P4-03/05/11/13 **部分成立**、P4-07 **无法核实**；execution host 85/约 51.5k、playback 245/40,567、`rr_session_control*` 8/114；P4 新向量 3/46。P4-05 `acceptedThrough` 为空、8 上界未证明；P4-07 设备/controller seam 未接；held 相位无法核实；`player_control` 10 红为既有 fixture 缺省、未计通过；S4-4/S5、release 预算、迟到输入 fact、owner 级 P 槽断言与最终接受未闭，卡级不写 completed。证据 `out/review/stage-07-rr/T-14/20261209-b5/`。

T-15 当前为**部分成立/active**。批次 A/B 与两轮复核修正已入交付分支 HEAD `8c8d94c8`：R-07 `--frame-stats` 执行线拒收成立；R-12 画幅/旋转布局映射与 Exact 预检部分成立；R-13 Stop/自然结束控制器级标记部分成立；R-06 真实 `SdlPlayerSurface` 键路由与保留键剔除、R-10 keymap 读取/校验/test-only 支持表、R-16 轨迹差分已入并部分成立；R-17 证据随仓。仍缺正式 release 实时预算/S3、全量 CTest/Release、D-16 真实关闭失败证据、`--judge`/`--entry` 接线、audio-smoke、真实设备与候选内容设备端到端；Stop/自然结束进程级证据部分成立。证据 `E:/cx13-evidence/t15-batch-a-20261213/`、`E:/cx13-evidence/t15-batch-b-20261213/`。

T-07 当前为**部分成立/active**，三批 16 文件已随 push18 提交 `c2511c30`；20 ID 处置见 `T-07/T-07-dispositions.md`，负向链接 0→1→0；CHART_FORMAT 一段暂缓；待 T-09 逐项核实。

T-10/T-11 已完成（completed）：`127b88f1` 单快照矩阵已由 T-10/T-11 卡记录；T-11 关闭映射（801/1 + 2,865/1 + timing/ordinal）已完成。T-13 保持部分成立/active。PA-03 与 PA-05 Project 未选文件已有关闭记录。2026-12-10 的[方案一复验](stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-option1-frozen-debug.md)补齐两套候选 Debug 全量及同构建新前缀，RR-F548 已修。[RR-F549](stage_plans/active/stage-07-rr/findings.md#53-t-13-成品准备预算首错2026-12-10)、[RR-F550](stage_plans/active/stage-07-rr/findings.md#54-t-13-成品结构诊断上下文2026-12-10) 已核实／已修，见[波次 11 验收报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-acceptance.md)。2026-12-11 [方案 A 验证报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-r5-option-a.md)记录 R5-07/08 的 Player 路径及本机真实 GL 向量。额外 hosted/WSL、candidate Release 与最终接受沿 T-13 窗口。T-09 当前为**不成立/active**：2026-12-13 出口包准备只读核对见 `E:/cx13-evidence/t09-exit-prep-20261213/`（缺口矩阵与 owner 决策清单）；仍缺 2026-12-13 退出报告、A-01–A-10 证据索引、阴性复核与 owner 接受。`out/review/stage-07-rr/T-09/exit-draft.md` 为 2026-12-06 冻结快照、只作历史证据；该 `out/` 目录只存在于 `E:\Cuexis-worktree`，`E:\Cuexis-latest` 没有副本。

2026-12-07 T-13 补记：A 组 12/12、B 组四前缀安装/ABI/export、C 组 PA-01/02/04/GP-01/TT-05/06、PA-06、D-20 §51、CXT2/画幅 2,865/1 已成立；PA-03 owner 选 A 接受 test-only carrier `compiled_hold_units.chart.json`（仅测试域，不扩展产品 API/稳定格式），PA-05 Project 未选文件闭合（CXC 17/1、13/1，Project 6/1，authored 11/1，coordinator 7/1）。T-13 仍为部分成立/active，剩余 A/B/C 全量、installed facade 同 build/prefix、R5/GL/Darwin/音频、candidate Release、hosted/WSL 与最终接受。

T-16（候选 Writer 与损失报告）S1–S8 已提交并推送（push15–push19）。两个 checked `ChartWriter::write` 重载返回 `ChartWriteResult`（合法文本和结构化损失）；v3 完整编码 typed 字段，v4 以原 DOM 做差分编辑并保留未编辑参数引用。`ChartMigrator` 在转换与 Writer 两阶段收集损失，按全定位/`kind`/`detail` 排序去重合并后发 `chart.migration.data_loss`，任一损失即 `artifact=nullopt` 且不写失败 report/chart；成功报告与三组 golden 字节不变。`cuexis_chart_migrator` 单独 `--help` 为 stdout/退出 0 且无文件副作用，迁移损失退出 1，参数/读取/路径/提交失败退出 2；提交或恢复失败保留阶段/路径/备份证据。RR-F143 Windows worker 改用 native 宽路径、显式 UTF-8 参数转换与 Windows argv 引用。Windows 本地验证：candidate-headless-debug 的 `rr_chart_migrator_cli` 1/1、`rr_chart_write` 341 assertions/1 case、`ChartMigrator` 169/12、三组 golden 3/3、回归 129/129、完整 chart 套件 43,843 assertions/242 cases；debug-media-tools 的 `cuexis_media_import_tests` 647/25、`[rr_f143]` 15/1、`cuexis_media_importer_tool_tests` 1/1（含非 ASCII 可执行路径用例）。见 [T-16 证据](stage_plans/active/stage-07-rr/tasks/T-16.md#证据)。S7 收口已落代码并通过 candidate-headless-debug 构建/回归（`rr_chart_write` 341 assertions、write+migrator 13/13、三组 golden 3/3、完整 chart 套件 43,851 assertions/244 cases、`chart|Chart|migrat|writer` 回归 131/131）：`behavior_candidate.cpp` 的 semantic identity 路径改用 checked v4 写，遇损失发 `chart.writer.identity_loss`（首损失全定位/`kind`/`detail`，不产生 identity）；migration/closure/characterization/golden 样本改用 checked 写并断言 `losses` 空，新增对应单元测试与源码 characterization；未改 golden。T-16 已于 2026-12-06 完成：S1–S8 全部提交并随 push19 推送（远端 `7e7afd64`，CI 无新红），最终验证 `rr_chart_write` 342 assertions、write+migrator 13/13、三组 golden 3/3、完整 chart 套件 43,853 assertions/244 cases、`chart|Chart|migrat|writer` 回归 131/131、media 647/25 与 `[rr_f143]` 15/1，fixtures/golden 未变；非合同剩余仅有可选的 WSL 非 Windows 补充证据。

早期记录。F508 与 F135 的裁定见登记册 §42，F508 落地与 PR 47 编译修复见 §43，F135 实施与独立复核见 §44；PR 47 的 GCC/MSVC/Clang 编译红灯、隔离门禁 Chart 源表漂移与 shared 导出名表已修复，T-10 第九轮、T-12、F508、F135、基线刷新与 SDK 0.10.0 推进已随 `662b03e7` 推送。F135 已实现并独立复核（`Error` 112 B），SDK API 升到 0.10.0；治理树引导 PR 48 已合并（`43eb0c94`），master 已并入分支，当时的历史构建为 `26.11.24-2`；已代发 owner 审批评论（绑定 `8bc2ec97`）；PR 47 CI 40 项通过、4 项跳过；后续本地提交待成批推送。状态见 [HANDOFF](HANDOFF.md)。

## 阶段状态

| 阶段 | 当前状态 | 入口 |
| --- | --- | --- |
| Stage 7-RR | 当前阶段，active，未接受。13 张卡 active，5 张 completed（T-10、T-11、T-12、T-16、T-18）。验收 9 成立、8 部分成立、1 不成立（T-09）。T-13、T-14、T-15 仍部分成立。Lead 按分项证据验收技术工作，阶段退出须经 owner 接受。 | [总计划](stage_plans/active/stage-07-rr/plan.md)、[文档治理分册](stage_plans/active/stage-07-rr/documentation-governance.md) |
| Stage 7.5 | 尚未实施；以 RR 完成并获接受为入场前置 | [计划](stage_plans/active/stage-07-5/plan.md) |
| Stage 8–14 | 尚未启动；Stage 8 以 Chart v5＋Gameplay v3 为正式主线。二维遮罩按 Stage 9 视觉、Stage 11 基础判定裁切规划 | [路线图](ROADMAP.md)、[计划索引](stage_plans/README.md) |

Stage 7 已按原范围受限退出，旧失败、未认证范围和 testOnly 状态继续有效；原高级能力由 Stage 7.5 承接。历史阶段和批次通过[计划索引](stage_plans/README.md)与[Stage 7 报告索引](stage_reports/stages/stage-07/README.md)追溯。

## 当前遗留问题与生产关闭前置

以下限制仍有效，整理文档不能视为已修复或扩大保证范围。

| 遗留或限制 | 当前处置与边界 |
| --- | --- |
| 输入累积降帧、状态复制和 Replay 保活 | 性能影响尚未全部解释；由 Stage 7.5 的 GE-R 在能力工作线后集中整改，期间仅处理阻断功能实施的必要修复 |
| CPU/设备计时及 Seek 重复性 | 原 inconclusive 与停止补跑结论保留；既有采样额度和设备/P8 台账不因阶段退出或文档整理重置 |
| 完整内存、GPU 与 P8 认证缺口 | ownership/lifetime、释放边界、residency 和 GPU observer 等证据仍不完整；正式 qualification 保持 blocked，原 caps 与历史例外保持 |
| 原 P7 自动门失败和活动证据缺失 | 原失败及未认证范围继续延期；新课程和主观听音结果不替代原门，音乐 retention 适用性独立核实 |
| F3 校准与生产参数 | 保持 testOnly；扩大保证范围前完成相应 profile、设备、规模、余量及超额行为的校准和接受；精确 AV 等缺证项目独立补证 |
| 其他历史限制 | PD-0 慢态、R0 partial、旧 Q4 inconclusive、B5 capture_gap/重复 Pause、CXC 现场持有者未知及旧规模限制继续有效 |

逐项责任、原始指标、证据额度和恢复条件见[受限退出与缺陷交接](stage_reports/stages/stage-07/05-rpa-new/r4/2026-11-14-limited-exit-and-defect-handoff.md)，后续承接见 [Stage 7.5 计划](stage_plans/active/stage-07-5/plan.md)。既有报告中的提交、构建身份和通过结果只适用于其原受验对象，不能外推到当前工作树。

## 当前格式与 SDK 合同

- 当前 SDK API 与日期构建身份见[版本权威](../cmake/CuexisVersion.cmake)，SDK 仍处于 preview。当前消费者的兼容和重建要求见[版本政策](guides/VERSIONING.md)，稳定 C ABI 归 [Stage 14](stage_plans/future/stage-14/plan.md)。
- Gameplay v2 是仍在代码中的旧实施基线，按 ADR 0048 不再承担持续版本维护；顶层合同仍为 candidate，局部实现不等于整批验收。见 [V2 Spec](formats/GAMEPLAY_V2_SPEC.md)、[ABI](api/GAMEPLAY_V2_ABI.md)及 [RPA 合同](formats/rpa-execution-contract.md)。
- 当前维护目标为 Chart v5＋Gameplay v3；Chart v1–v4 与旧 Gameplay 路径的现存代码不再构成持续兼容承诺。Chart v5、CXT v2、Packed Chart 与 Canonical Gameplay Graph 的实际支持仍以实现和测试为准。构建、测试、阶段交接和正式发行门禁保持；旧路径实际退役后才移除其专属验收，不以政策调整豁免现有失败。新目标切换后旧格式明确拒绝，必要样谱按需重制。

格式能力状态与权威入口见[格式索引](formats/README.md)，Playback SDK、Player 与 Studio 的职责见[产品边界 ADR](adr/0027-playback-sdk-product-boundary.md)及 [API 索引](api/README.md)。

## 延期和禁止边界

运行时脚本和逐帧 script callback 无限期延后，不预留字段、capability、bytecode、ABI 或 Playback hook。离线 authoring generator 不会被 pack、prepare 或 Playback 隐式执行。

## 更新规则

本文只保留当前阶段、任务进展和仍有效的限制。完成或被替代的过程描述从摘要中移除；历史测试、提交、授权与处置经过保存在原报告和计划，不向本页追加过程日志。
