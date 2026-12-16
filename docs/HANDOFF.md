# 当前交接

状态：active

更新日期：2026-12-16

<!-- cuexis-meta
id: STATUS-HANDOFF
status: active
authority: owns
-->

## 当前阶段与工作项

2026-12-16，Stage 7-RR 仍为 active。仓内宿主、参考示例与安装消费者已直接迁移。重开首帧恢复、普通启动静音恢复、渲染资源清理及线程边界已做自动验证。[逐项复核](stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。实机任务见[六项清单](stage_plans/active/stage-07-rr/acceptance.md#真实设备与主观体验复核)。

### 直接迁移前的当前阶段与工作项记录

2026-12-16，受验源码 `e98ea2b9355d99e5e55c0411957d137eb40b35a1`。F305、F312、F314、F403、F504 已按新源码核对。登记册保留 10 项开放，涉及原有保护边界的决定沿用原范围。F506 已补关闭诊断并隔离换包准备时间，旧版关闭失败的首因未证实。阶段仍 active，待 owner 最终裁定。 [验收报告](stage_reports/stages/stage-07-rr/handoffs/2026-12-14-exit-and-handoff.md#结论)。

### 修复前的交接快照（`9f8fffd0`）

2026-12-16，Stage 7-RR 保持 active。A-01 仅接受基线与派单。T-09 阶段退出不成立，T-13、T-14、T-15 部分成立。详见[逐项验收与交接](stage_reports/stages/stage-07-rr/handoffs/2026-12-14-exit-and-handoff.md#结论)。

Windows MSVC Debug 冻结源码 `9f8fffd0`。候选 Static 1841/1842（跳过 1）、候选 Shared 1818/1824（跳过 6）、候选 Headless 112/112、默认 Shared 156/157（跳过 1）、默认 Static 156/156。五套均无失败。两个候选桌面配置执行全量，其他三套执行定向检查。分母包含跳过项。 [矩阵和产物摘要](stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)。设备打开后回滚、无音轨自然结束和结清已完成本轮验证。两个原窗口用例各 50/50，按 owner 裁定作为环境波动接受。

F305、F312、F314、F403、F504 仍需逐项处置，见[复核记录](stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/review.json)。正式支持行保持为空。Stage 7.5 仍以 owner 接受本阶段为前置。

以下为 2026-12-15 及此前的取证快照。

21:39 历史增量。普通窗口 WASAPI 重载退出 0，默认 Shared、Static 定向检查分别 31/31 和 28/28。公开 Stop 超时后保留事件前缀，两个候选配置各连续 10 次通过。原暂停提前交付的五项回归已在 Shared 复验通过。Windows 候选 Static 的一次 OpenGL 上下文销毁耗时 1,005 ms，超过关闭总预算。失败保留，尚无证据归因驱动。见 [T-14](stage_plans/active/stage-07-rr/tasks/T-14.md#证据)、[T-15](stage_plans/active/stage-07-rr/tasks/T-15.md#证据)。

以下各节中较早日期的记录只对应当时的提交和工作树。

2026-12-11 方案 A 的定位验证提交为 `c6f300a9824c1f794535e6973fa3aa794c0c0fda`（tree `4fd0573…`，定向 20/20）；全量候选 Shared 回执绑定 `842bafdd`（tree `6c3c49b…`）。T-13 保持 active／部分成立，继续独占波次 11。[方案 A 验证报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-r5-option-a.md)。

2026-12-10 T-13 受验提交为 `4bfcbce12ba7604c45aee76617ad8992cbf9f201`，tree `ad5a3622879ffe719813454802966e0f5c4924bf`，任务仍为 active／部分成立。

裁定前验证快照（`e095b49d`）。2026-12-10 本地受验代码为 `e095b49d`，tree `45ee4c94`。工作项为 [T-13](stage_plans/active/stage-07-rr/tasks/T-13.md) 的候选 Debug 验证，仍为 active／部分成立。

2026-12-09 最终交接快照（历史；当前见本节方案 A 段与「验证状态」）：远端/本地 HEAD `8c1f2774`（56 笔，tree `263fa6df`，版本 `26.12.9-1`，SDK 0.10.0）。push40 第 55 笔 `33648480` 审批 `7538834779`、Version Gate `48217790109` success；push41 第 56 笔 `8c1f2774`（5 docs，+8/−8）审批 `7547191134`、Version Gate `48275575230` rerun success（首跑 approval_mismatch）。CI：push41 回执（2026-12-09T10:32Z）显示 Linux push `48275562564` failure 仅既有 GCC Shared Release staging，其余 5 个 Windows/Linux run（`48275562473`、`48275562433`、`48275575195`、`48275575224`、`48275575267`）当时仍 in_progress；后续回执显示含 Linux push 在内的 6 个 run 均已完成且 conclusion=failure，Windows/Linux 失败 job 名称仍属既有测试类别，未逐用例重新分类（2026-12-11 gh 只读查询）。push40 已知红为 Windows 4 GL/frame、Linux staging。PR 47 保持 open/base `43eb0c94`，未合并。T-10/T-11 任务级 completed；T-12/T-16/T-18 completed；T-13/T-14/T-15 部分成立/active；T-09 退场不成立。当时工作树仅 `E:\Cuexis`、`E:\Cuexis-latest`、主 `E:\Cuexis-worktree`（`6ac3617b`，证据仓库）、`out/sources/r4/prepd-original`；2026-12-11 另有 `E:\cx13close`（Shared）与 `E:\cx13h`（Headless）停在 `336d8532`；最新工作树是 `E:\Cuexis-latest`。归档在证据仓库 `E:\Cuexis-worktree\out\review\`：`worktree-audit-20261209/`、`stage-07-rr/worktree-archive-20261209/`、`stage-07-rr/cd-builds-archive-20261209/`、`stage-07-rr/archives-20261209/`。

当前为 Stage 7-RR，状态以 [CURRENT_STATUS](CURRENT_STATUS.md) 为准。[T-18 文档治理](stage_plans/active/stage-07-rr/tasks/T-18.md)、[T-01 基线、派单包与冷启动](stage_plans/active/stage-07-rr/tasks/T-01.md)、[T-03 合同与诊断](stage_plans/active/stage-07-rr/tasks/T-03.md)与 [T-04 构建隔离](stage_plans/active/stage-07-rr/tasks/T-04.md)已完成；T-01/T-03/T-04 仍 active（T-03/T-04 历史验收成立，T-01 部分成立），波次 5 的 T-02/T-05/T-17 也仍 active。T-01 把实施基线固定在 `a22e255f`；T-03 订正 8 篇合同、追加四个 `rr2_contract_*` 用例与两条 RPA 对照；T-04 拆开候选与默认闭包、Chart 基础/codec/tools 源表，交付隔离门禁、五档安装消费者与五组阴性对照；T-02 对齐四篇状态事实，T-05 交付像素几何与 GL 边界，T-17 修复会话层 F501/F508/F509/F203。

PR #47 更早的产品版本交付 head `c36d01d4`（tree `c3acf7a7`，审批评论 `7596138225`，Version Gate `48615870025` success，UTC 2026-12-10 的日期构建 `26.12.10-1`）；上一交付 docs 提交 `1b1fcd89`（tree `ef6dda50`，审批评论 `7620636773`，Version Gate `48783998589` success）；最新交付 docs 提交 `28d17d77`（tree `cb8246bb`，审批评论 `7623080253`，Version Gate `48799684045` success）已推送到 `stage-7-rr`（PR head 以 git 为准）。`204a30a0` 的 MinGW Release push 和 PR 构建报告普通 Player 可选 target reader 缺少显式初始化。后续为普通 Player 与 worker 的新可选 reader 写明空默认值，保留原调用语义。复验见 `E:/cx13-evidence/option-a-r5/delivery-mingw-followup-r5/`，最新 commit、tree、审批及线上状态见 `E:/cx13-evidence/option-a-r5/remote-mingw-followup/remote-delivery.json`。首轮推送的原始回执见 `E:/cx13-evidence/option-a-r5/remote/remote-delivery.json`。前一轮回执保留于 `E:/cx13-evidence/option1-takeover/remote-delivery.json`。

## 当前任务

原 10 项开放记录与 75 项既有处置的变更影响已复核。登记册末尾列明直接迁移范围和失败复验。候选 Player 已补测恢复失败停音与重开期间退出。

### 直接迁移前的当前任务记录

2026-12-16，受验源码 `e98ea2b9355d99e5e55c0411957d137eb40b35a1`。F305、F312、F314、F403、F504 已按新源码核对。登记册保留 10 项开放，涉及原有保护边界的决定沿用原范围。F506 已补关闭诊断并隔离换包准备时间，旧版关闭失败的首因未证实。阶段仍 active，待 owner 最终裁定。 [A-01 至 A-10](stage_reports/stages/stage-07-rr/handoffs/2026-12-14-exit-and-handoff.md#结论)、[新矩阵](stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)。

### 修复前的验收记录（`9f8fffd0`）

2026-12-16，Lead 已核对 [T-09](stage_plans/active/stage-07-rr/tasks/T-09.md) 的技术证据。源码基线 `9f8fffd02cd5807ea8133f0583bfd996d082416a`，后续文档提交独立于受验源码。普通派单使用 DeepSeek V4.1 Flash max，仅疑难问题使用 Astra medium。以下早期记录按取证日期保留。

2026-12-15 Lead 已技术验收 RR-F420，本地提交 `2ceb4934`。S4-3、事件先于成绩、超时恢复在 Shared Debug 各复跑 25 次，两套候选 Debug 的 16 项定向测试均通过。F506 已加入合法 B 和真实进程测试，Shared Debug 与音频工作线程同批复验 44/44。F551 两次 WASAPI 记录按设备核实首个非零样本晚于首帧及显式恢复。Averroes 已独立复核 F506 与 F551，Lead 已按 2C 技术验收。合法 B 的提交为 `9b438110`。候选 Debug 两套构建的换包测试各连续三次通过。普通窗口等待与重载已通过四种 Debug 配置的定向验证。`38a6f2a3` 修正设备快照发布顺序与关闭后等待。测试范围与日志见 [T-14](stage_plans/active/stage-07-rr/tasks/T-14.md) 和 [T-15](stage_plans/active/stage-07-rr/tasks/T-15.md)。

2026-12-15 owner 已接受 1C、2C、3C、4B、5B。Lead 负责技术验收、集成和本地分批提交，实施与独立复核指定 DeepSeek V4.1 Flash（`ccs-opencode/deepseek-v4.1-flash`），思考强度固定为 `max`。推送及 SDK 审批需另行请示。重大语义变更、额外延期、高风险遗留接受及最终阶段接受由 owner 决定。

2026-12-15 首轮 `max` 派单复验。Lead 重建候选 Shared Debug 的 `cuexis_playback_tests`，定向 3 项通过 2 项。Mill 的 T-14 事件先于成绩交付用例通过，`rr_s4_3_realtime_host_compiled_p_slot_and_capture_seal` 仍报 `finished == 0`、`scoreSeen == false`。Mill 继续核查初始时钟、采样间距及超时恢复。Bohr 的 RR-F525 关闭预算耗尽后迟到音频回执用例通过，覆盖受控设备下原事务的回收与释放，普通窗口同步打开设备仍须单独核验。Carson 的 RR-F506 因 429 中断，已转交 Dalton 验证合法 A/B 载体的 Retry 与 Reload。证据见 `E:\cx13-evidence\stage7rr-resume-20261214\lead-shared-20261215-133007-018-build.log` 和同前缀的 `-playback.log`、`-playback.xml`。该轮结果限于上述三项，暂不关闭任务。

2026-12-15 对照[退出草案](stage_reports/stages/stage-07-rr/handoffs/2026-12-14-exit-and-handoff.md)复核 A-01–A-10。证据根为 `E:\cx13-evidence\stage7rr-resume-20261214`。T-07 的 20 项静态复核已完成，18 项已有处置，F210、F408 保持开放。F306、F405、F510 各自按 D-19 记录后续发布与退出条件。

2026-12-14 06:30 分支合并与清理（历史；05:30 及更早快照保留在下文作历史）：本地 `stage-7-rr` 从 `6ac3617b` 快进到 `24f35d8d`（tree `156bfd72`），相对 `origin/stage-7-rr`（`97707f8e`）ahead 28 / behind 0，tracked 干净、未推送；`codex/t13-wave11-paused` 已删除，本地分支只剩 `master` 与 `stage-7-rr`（其后的状态文档提交不改变代码，仓库 HEAD 以 git 为准）。原 `E:\Cuexis-worktree` 的 110 个 tracked 改动、27 个未跟踪文件、166 行 status 已归档到 `E:/cx13-evidence/branch-merge-20261214/stage7-worktree/`（`worktree-tracked.patch`、`untracked/`、`pre-merge-delivery.bundle`、manifest 与 zip `stage7-worktree.zip`，zip SHA-256 `0D4D53DE…6712A9`），工作树注册已移除；目录因当前会话 cwd 占用只剩空壳，需下次重启后删除。剩余工作树为 `E:\Cuexis`（master）、`E:\Cuexis-latest`（stage-7-rr）、`E:\cx13close`/`E:\cx13h`（T-13 设备构建，保留）。下列 05:30 段记录的是合并前分支/计数，用于历史追溯。

2026-12-14 05:30 历史状态（11:40 及更早快照保留在下文作历史）：交付分支 `codex/t13-wave11-paused` HEAD 为 `de6444278f7e9fa65df83b070d005a4529bb9271`（tree `359478de076213e468c20868be0af963ef05e91f`），相对 `origin/stage-7-rr`（`97707f8eb041665de3a687aab18cf7e7bc0c5b4e`）ahead 27 / behind 0，**尚未推送**，HEAD 不在任何 remote-tracking 分支上；tracked 干净，仓库根保留既有未跟踪日志/patch（未入库）。本轮新增 4 笔：`8025982d`（T-14 audio pending drain seam 与 1,024 次上限，产品代码）、`93763fa6`（audio pending 证据绑定最终源码）、`7138b84f`（T-15 R-08/RR-F506 读盘探针与计数）、`de644427`（RR-F506 证据精度修正，含 T-09 卡 R-08 条目）；此前另有 `468ee9f0`、`d592163f` 两笔状态文档提交。27 笔累计范围 66 文件、+7,124/−159。T-14 audio pending（部分成立）：audio/session 预算分支与 1,024 次上限边界成立（新增 4 例；`cuexis_execution_host_tests` 92 cases/52,548 assertions），但 audio fence 被弃止后 `close()` 仍返回 `host.rpa.context_stale`（"Confirmed owner identity mismatch"），未修复，与本卡 S5 段 Paused Stop 后的 close 失败同属清理路径问题；现有 fixture 无 audio-bearing compiled carrier，audio 路径的 P 槽断言仍由既有 compiled `P4-13` 用例覆盖，本切片未补。T-15 R-08/RR-F506（历史快照，已被当前单快照实现取代；部分成立）：普通启动入口只解析一次并使用首次读取结果成立；候选 CXC gameplay 分支仍对同一载体读包两次（选择一次、`fromCxcFileGameplayEntry` 一次）；执行线 `--gameplay-packed` 的第三次读包仅读码、未做进程级计数，两次读取之间任意载体变化的 TOCTOU 未测；跨卡“从已解析 `GameplayPackage` 构造 `PlaybackSource`”的 `engine/playback` 工厂未定，仅复用字节可去掉第二次读盘但会解析两次，RR-F506 是否收口待 owner/T-09 裁定（T-09 卡已补条目，未关闭发现、未改登记册受保护行）。其余沿用：T-13 真实设备回填已并入卡（部分成立）、T-14 R13–R16 与 R18 S5 部分成立、T-15 批次 A/B 部分成立、T-14 R14 compiled realtime Resume 空指针停止点仍待 owner 裁定修复归属。T-09 出口包仍缺 2026-12-13 退出报告、A-01–A-10 索引、阴性复核与 owner 接受；T-09 不成立／active，阶段未接受。证据 `E:/cx13-evidence/t14-audio-pending-20261214/`、`E:/cx13-evidence/t15-r08-20261214/`。

2026-12-13 11:40 历史状态（早间的合并与清理快照保留在下段作历史）：交付分支 `codex/t13-wave11-paused` HEAD 为 `8c8d94c8d2bcc8a48343c8ad8cdf8e8ed834f9a5`（tree `738937144002a1d93a8092a5929ca29cdc554560`），相对 `origin/stage-7-rr`（`97707f8eb041665de3a687aab18cf7e7bc0c5b4e`，tree `11050eba5cb830b6fb7f3a34b270c6428d663b35`）ahead 21 / behind 0（交付代码；其上 `468ee9f0` 与本次交接提交为状态文档提交，仓库 HEAD 以 git 为准），**尚未推送**，HEAD 不在任何 remote-tracking 分支上；tracked 干净，仓库根保留既有未跟踪日志/patch（未入库）。21 笔覆盖 T-13 candidate Release 延后记录（`8108d590`）、T-14 B6/F420（`1171ca60`–`fdf18e76`）、T-14 事件交付/Retry 与复核修复（`9130eafd`、`b12d734c`、`953f7f8e`）、T-15 批次 A/B 与复核修正（`70008961`–`8724fb0a`）、T-14 R13–R16 测试向量与复核修正（`a78bcca4`、`aa44b2c3`）、T-09 出口包准备同步（`1cf6ebe6`）、T-14 R18 S5 CLK 补测与复核修正（`b0a940f6`、`8c8d94c8`）、T-13 真实设备回填与复核修正（`93b633f2`、`2afe9b8d`），范围 62 文件、+6,135/−152。T-14 R13–R16 批次（测试与文档，零产品改动）：R13 成立；R14 部分成立并登记**产品停止点**——compiled realtime `resumeSettlement` 对非空 trace 解引用 `GameplayAccess::content()` 的 nullptr（`engine/playback/src/playback_session_realtime.cpp:940-943`；`compiled=1`、`trace=1` 时 SIGSEGV，冻结期间有输入的 Resume 均可能命中，属生产可达路径），修复归属待 owner 裁定（T-10/T-16 均已 completed，不能默认承接）；R15/R16 部分成立；批次整体部分成立，卡级 active／部分成立。证据 `E:/cx13-evidence/t14-tests-20261213/`。T-13 真实设备回填已并入卡（`93b633f2`、`2afe9b8d`；自动套件 4/5 项成立、audio-smoke KNOWN、人工 observations 空白→听感项无法核实，卡级 active／部分成立）；T-14 R18 S5 已补测并订正卡面（`b0a940f6`、`8c8d94c8`；注册/生产接入成立、CLK-01/03 成立、CLK-02 精确上界与 Paused Stop 清理部分成立）；T-15 批次 A/B 已入、S3/D-16/`--judge`/全量 CTest/Release/真实设备未闭；T-07 20 个 ID 待 T-09 逐项核实；T-09 出口包准备材料已形成（`E:/cx13-evidence/t09-exit-prep-20261213/`），缺 2026-12-13 退出报告、A-01–A-10 索引、阴性复核与 owner 接受。T-09 不成立／active，阶段未接受。

2026-12-13 交付分支 `codex/t13-wave11-paused` 已把 `codex/player-english-ui` 合并为 merge commit `5f71f4c7c08d62fdef59f9a936e33370783c92c2`（tree `f50d33a9ae297cdbaa111e3c4df39da4eb426054`，父 `b5da4fc8` + `8a05ae5e`），相对 `origin/stage-7-rr`（`28d17d77`）ahead 4 / behind 0，尚未推送；合并内容为 D-16 Empty 外壳英文 `No source`、窗口内文字统一 SDL ASCII 调试字体、删除手绘汉字笔画，合并后六道文档门禁通过。分支与工作树清理同日完成：本地分支从 15 个减到 3 个（`master` `aac83e5e`、`stage-7-rr` `6ac3617b`、`codex/t13-wave11-paused` `5f71f4c7`），删除 12 个旧分支，移除 15 个旧工作树目录、保留 6 个（`E:\Cuexis`、`E:\Cuexis-latest`、`E:\Cuexis-worktree` 含嵌套 `prepd-original`、`E:\cx13close`、`E:\cx13h`），释放约 72.89 GiB，归档 `E:/cx13-evidence/branch-cleanup-20261212/`。`D:/cx-is13` 为独立 clone／证据目录，tip `a02a8bf0` 已在 `origin/stage-7-rr` 历史中（0 独有提交），77 个未提交改动已归档，T-13 引用的 4 个文件与 patch 已复制进该归档（`d-cx-is13/references/files/`），目录保留到 T-13 关闭。T-13 保持 active／部分成立，余真实设备验证与回填；candidate Release 已于 2026-12-13 由 owner 延后到 Stage 8（恢复条件见 [T-09](stage_plans/active/stage-07-rr/tasks/T-09.md#2026-12-13-candidate-release-延后到-stage-8) 与[阶段验收延后记录](stage_plans/active/stage-07-rr/acceptance.md#延后记录)）。（以上为合并当日快照，已被 2026-12-13 11:40 当前状态取代；下一步仍为 owner 批准评论 → Version Gate → 推送 → CI，本轮不推送。）

2026-12-11 波次 11 的 T-13 双 Debug 全量验收已完成。产品 `336d85323d139a6d10ed29a372a6970417f1922c`（tree `875afb6c4d6dc833319cb58abe53122af87a1771`）在 `E:/cx13close`（`candidate-shared-debug`）与 `E:/cx13h`（`candidate-headless-debug`）按 `-Action Test` 完成：Shared 注册 1,689、实际执行通过 1,682、失败 0、跳过 7、退出 0；Headless 注册 1,541、通过 1,539、失败 0、跳过 2、退出 0。同构建安装绑定（Shared DLL `DC764EC3…`、Headless 静态 facade `.lib` `17932C82…`）、包运行 14 进程与 41/41、PA-06 独立消费者 21/21、R5 定向 20/20（1,889 assertions）均通过。RR-F549、RR-F550 处置更新为已修。本轮未重建，构建来自 09:36–09:37 对同一 SHA 的 prepare。证据根为 `E:/cx13-evidence/wave11-closeout/acceptance-shared-20261211/` 与 `acceptance-headless-20261211/`，报告见[波次 11 验收](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-acceptance.md)。2026-12-11 12:36 UTC 已发布 SDK 批准评论 `7620636773`，并把 docs 提交 `1b1fcd89`（tree `ef6dda50`，相对 `336d8532` 只含 docs、12 文件；产品代码/构建仍为 `336d8532`）推送到 PR #47 的 `stage-7-rr` 分支；受信 Version Gate `48783998589` 于 12:37:09Z success；8 个 workflow run 于 13:34:17Z 全部终态，仅既有已知红、0 新红。证据根 `E:/cx13-evidence/wave11-delivery/`。第二次交付（2026-12-11 14:11 UTC）：交付回执 docs 提交 `28d17d77`（tree `cb8246bb`，相对 `1b1fcd89` 只改 4 个 docs 文件，产品文件仍与 `336d8532` 相同）推送到 `stage-7-rr`；审批评论 `7623080253`、受信 Version Gate `48799684045` success（14:11:53Z）；第二个 head 的 8 个 workflow run 于 15:03:47Z 全部终态，仅既有已知红、0 新红；CI 约 50m42s。证据 `E:/cx13-evidence/wave11-delivery/push2/`。hosted CI 与 WSL Linux static/shared Release 车道已于 2026-12-11 关闭：hosted 8 个 run 终态仅既有已知红、0 新红；WSL static 1,194/1,194 通过，shared 注册 1,137、1 失败（同款既有 staging 红）、5 跳过；QuickChecks 退出 0（`CMake target facts` 未检查）。owner 同日接受 T-13 candidate 为部分成立，范围为 candidate Debug 双配置、hosted CI 车道与 WSL Linux static/shared Release 车道；真实设备验证与 candidate Release 为后续/阶段具名例外。见 [hosted/WSL 车道报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-hosted-wsl-lane.md)。

2026-12-11 波次 11 的 T-13 依 owner 指令暂停于本地 Reader 检查点。产品提交 `336d85323d139a6d10ed29a372a6970417f1922c`，tree `875afb6c4d6dc833319cb58abe53122af87a1771`。RR-F549、RR-F550 的实现、交叉复核与双 Debug 定向复验已收取。`E:/Cuexis-latest` 当前检出本地交接分支 `codex/t13-wave11-paused`，`E:/cx13close`（Shared）和 `E:/cx13h`（Headless）均停在受验产品提交。详见[本地 Reader 检查点](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-reader-checkpoint.md)与[独立设备报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-paused-reload-wasapi.md)。

2026-12-11 方案 A 实施普通 Player overlay 后和提交前的完整 target 复查、worker 请求与提交的目标及期限复查，以及真实 GL 双借用与原子失败探针。设备证据见[方案 A 验证报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-r5-option-a.md)。

2026-12-10 方案一及 follow-up 已冻结。Headless 注册 1,534、通过 1,532、失败 0、跳过 2、未运行 0、退出 0。Shared 注册 1,679、通过 1,672、失败 0、跳过 7、未运行 0、退出 0。同构建安装具名核证覆盖 Headless、Shared。RR-F548 已核实／已修。见[T-13 方案一双 Debug 回执](stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-option1-frozen-debug.md)。

裁定前验证快照（`e095b49d`）。2026-12-10 已在同一冻结提交跑完两套本地候选 Debug 的全量 CTest 与各自的 installed facade。两套安装均通过，普通 Source JSON profile 准入在两套 CTest 中复现，见[T-13 验证报告](stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-frozen-debug.md)。

2026-12-09 当前任务：T-10/T-11 completed；T-12/T-16/T-18 completed；T-13/T-14/T-15 部分成立/active；T-09 退场不成立。剩余主项：B6 归属（F420/F406/F407，owner 裁定）；T-14 held/outcome/S4-4/S5/release 预算/迟到 fact/P 槽；T-15 release/S3/真实设备/全量 CTest/Release/D-16 真实关闭/audio seam；T-13 A/B/C/installed facade/R5/hosted/Release/最终接受；T-06/T-08/T-17 残项；设备/hosted/candidate Release/D-02/D-06/A-01/阶段接受。PR 47 保持 open。

2026-12-04 T-13 已恢复推进。在途批次已提交并推送为 `287f8234`（PR 47）；审批评论 `7390273296`；Version Gate `47188728656` 成功。PA-05 正常入口默认变换修复已实施（`engine/runtime/src/chart_world_instantiator.cpp`、`tests/playback/rr_compiled_capsule_contract_tests.cpp` 为本批次工作改动），已双复核通过、owner 已接受跨路径统一语义，随本批次提交。本轮另修复 hosted CI 新增的两个红：`engine/gameplay_packed/src/compiled_capsule_read.cpp` 缺 `<cstring>`（GCC candidate 编译红）与 HANDOFF 指向 `out/` 的断链；`<cstring>` 已提交为 `fe7f9b91`，随本批次推送；HANDOFF 断链修复随本批次推送后复跑 hosted CI。当前 hosted CI 既有红：Windows MSVC/MinGW 的 4 个 frame/GL 用例（`F427 OpenGL candidate detach`、`rr_frame_capabilities_initialization`、`rr_frame_layout_gl_bridge`、`rr_frame_lifecycle_after_close`）、GCC Shared Release 的 `reference_host_staging` 共享库缺失、vcpkg SSL 环境红、`cuexis_external_consumer_add_subdirectory_audio_sdl` 消费者红。

2026-12-03 本批文档收尾记录（历史）。三个已派worker的本批交付已收齐、独立读核并写入正式本地报告 `out/review/stage-07-rr/T-13/20261203-continued/poincare-batch-pause-report.md`；原子登记见同目录 `poincare-status-draft.md` S5。Cicero与Darwin双审签核均已收，两位未发现本批交付阻断，见`out/review/stage-07-rr/T-13/20261203-continued/pause-secondary-signoff-20261203.md`（本地证据，`out/` 不入库）。该暂停状态已于 2026-12-04 解除：T-13 恢复推进，批次提交并推送为 `287f8234`，PA-05 正常入口默认变换修复随本批次提交；本段保留为历史记录。

2026-12-03 PR 47 交接转为仅本地。撤销后续推送、批准评论及远端重跑。撤销前的推送回执记录 `stage-7-rr` 从 `5ec77124` 快进到 `d12e5d55cb6405971aaffe0da43690af183bc5ad`，推后读回 base `43eb0c94a015230afd336543058fda0f74c1d21b`、tree `36cdf0e4c04aa382bb6808ec7c0e8ec8a8fb0064`。本次推送只交付日期提交。Curie 和 Gibbs 分别签核了日期提交 `d12e5d55`。版本工具生成了绑定该 head 的 SDK 批准评论草稿。现有回执仅覆盖草稿生成，Stage 7-RR 正式接受仍开放。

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

2026-12-03 T-08 R3/B3 overlay 定向附注：前面的 5,106 项 full 结果仍是冻结 source/head `ef9793d` 加 `r3-close-gibbs` overlay 的旧 full 回执，不因新提交改写。Kuhn 复核 `b0a0c7d8` 后，R3 同一哈希三次各 12,459 assertions、唯一 lifecycle（accepted/retired/confirmed 各 1、owners exited、control sequence 一次），B3 108 assertions，独立 2/2；这些是新增 overlay 定向证据，不是新的四配置 full 或 T-08 卡级完成。可移植摘要见[`r3-b3-overlay-summary.txt`](stage_reports/stages/stage-07-rr/evidence/t-08/2026-12-03/r3-b3-overlay-summary.txt)，报告索引仍指[最终矩阵验收](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-08-final-matrix-acceptance.md)。

2026-12-03 T-10 卡级结案（历史时点）：两名审阅者的 W1–W4、StopCut 终态与 unload/rebind 动态验证通过，Franklin 的真实安装消费者以 1/1、相关四项 4/4 补入；T-10 卡结论为**成立**，报告见[T-10 卡级结案](stage_reports/stages/stage-07-rr/implementation/2026-12-03-t-10-card-closeout.md)。T-08 最终矩阵展示与报告已归档，T-09 跨卡矩阵仍只在同一冻结源复验，不再修改 T-08 产品。T-09 full/跨波矩阵是阶段退出证据，不作为 T-10 开工前置；只有 T-08 卡内消费者、导出、host、F310 等直接红项会影响冻结结论。

2026-12-03 T-10 安装 facade 续记（原红据时点）：旧卡级结案、W1–W4、StopCut、内部 settlement buffer、Hilbert consumer 与 Franklin 真实安装 4/4 均保留原历史结果，不重写。该轮 T-10 重开为**部分成立**：新安装 probe 在 `candidate-shared-debug` 的公共路径上 `prepareGameplayLoad+commit` 成功后，`prepareGameplaySettlementBuffer` 以退出 2 返回 `session.mutation_rejected: the session has no bound v3 advance run`；当时源码显示公共 attach/commit 保留 `gameplayContent`，而 settlement prepare 在该值有效时拒绝，内部 `GameplaySettlementAccess::attach` 没有公共生产调用者。该轮第 61 行的 buffer 构造、move、`at/dictionary` 与析构未闭合；私有 detail 链接阴性已由 LNK2019 + LNK1120 证实，公共成员去掉 API 注解的变异待证。真实新 v3 内容经源、Capsule5、Graph2 三路进入同一拥有型 Prepared 的职责归 T-13；T-10/T-13 共同关闭点、红据哈希与 4/4 历史边界见[安装 facade 续记](stage_reports/stages/stage-07-rr/verification/2026-12-03-t-10-installed-facade-continuation.md)。Curie 交换单已落盘在 `out/review/stage-07-rr/T-10/20261203-build-verifier/handoff-curie-installed-facade.md`，原轮待独立回执；后续两个具名 prefix 的窄正例与余项见下述 T-13 续记及任务卡证据。

2026-12-03 T-11 单输入作者画幅切片成立。`5ec77124` 的 12 项源哈希一致，候选 static/shared 定向各 1 case/60 assertions，相关 CTest 3/3、1/1；另有独立只读复核确认 single-source entry/loader、生产 `PrepareArtifact` 接线（动态用例写入同型 vector）、v5 拒绝与失败重载保留 A，未重跑构建。此 scoped 结论不等于 T-11 全卡或 T-13 真实 Reader/prepare/非空帧验收。见[可移植回执](stage_reports/stages/stage-07-rr/evidence/t-11/2026-12-03/single-input-scope.txt)及本地独立复核 `out/review/stage-07-rr/T-11/20261203-author-framing/t11-scope-independent-check.md`。

T-12 卡级 Gate 0 于 2026-12-03 以 `ce9435148cb61e103d2fce6ab111684023fed5c4` 完成。Curie 签核 `a02a8bf0` 的 F302 静态安装和 `F69F272B…` 源文件的 TT-05。Kuhn 签核 `ce943514` 的 Gate 0 总绑定。终点、94ca6d4d dirty-tree 与最终提交差异、F302 边界和断言依据见 [T-12 卡级证据](stage_plans/active/stage-07-rr/tasks/T-12.md#证据)。F302 不扩展为 T-13 Reader/Prepared、shared/Release 安装矩阵或阶段接受。

T-13当前为**推进中/部分成立**。批次已提交并推送为`287f8234`（PR 47；审批评论`7390273296`；Version Gate`47188728656`成功）；PA-05 正常入口默认变换已实施并双复核通过、owner 已接受跨路径统一语义，随本批次提交（详见[T-13证据](stage_plans/active/stage-07-rr/tasks/T-13.md#证据)的 2026-12-04 小节）。PA-01/04+Reader33/33（新增合同2691 assertions、真实发布190 assertions），Playback工厂直达路径1/1、2219 assertions及既有投影回归18/18、1943 assertions；正常nonfirst的GameplayOnly九组合112 assertions通过。剩余T-13项：普通源RES1 binding lowering、完整BHV-event/ANI首轮TIM1锚键、三个候选schema、PA-01..06/TT/GP/R5/P5矩阵与T-10/T-11共同关闭点。CI已知红：4个frame/GL用例（hosted runner GL能力限制）、GCC Shared Release的`reference_host_staging`共享库缺失、vcpkg SSL环境、`cuexis_external_consumer_add_subdirectory_audio_sdl`消费者。报告/manifest/实测EXE分轮绑定；历史31/31与本批33/33分轮。PA-05 第一版实现 `f6aeb605…` 每次 prepare 多一次堆分配（runtime 注入断言 10,941→10,964、PD3a 3,782→3,805），最终版改为零额外分配二次遍历（`f3aa5b33…`），runtime 恢复 10,941/57；归因证据在 `out/review/stage-07-rr/t-13-pa05-seam-20261204T040034/attribution/`，最终字节绑定为 `on-final-bytes/`（四目标 clean 重建构建日志均 exit 0，`BINARY_BINDING_STABLE=True`，新二进制 runtime `a0d74d71…`、playback `833da3ed…`、cxc `9dd22c7b…`、world `8e2db6da…`、runtime.lib `fcedfd50…`；world 测试不链 runtime，作为不变量基线单独 623/30），复核与 owner 接受摘要见同目录 `reviews/`。

当前工厂直达切片的材质寿命、整数sampler和权威RES1消费已有新绿据；普通Source JSON的RES1 binding lowering、完整BHV-event/ANI首轮TIM1锚键继续开放。PA-03 fixture写入权威binding行后重新终结/digest，保存beat3变异另声明未绑定BHV Step，不能外推普通源lowering或完整锚全集。frame04/BPM137、124999材质红据、PA-04 reason及其后生产反例、旧public-bind和安装4/4全部保留时点。Darwin具名shared4/4、四参数Miss@1024390、真实at API变异及旧headless对照仍仅各自局部窗口；完整PA/TT/GP/R5/P5和T-10/T-11共同关闭点不缩减。

以下实施进度与远端 CI 为此前记录的快照，接手时按实际提交和新增证据刷新，不代表本轮复验：

T-06 第一轮只完成帧对象、GL 实验桥、安装面与 F135 场景 1/2/3/5，交付记为部分成立，见[部分交付](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-06-frame-bridge-partial.md)。T-10 已完成九轮：值层、计分、作者 CLI、运行 records/Prepared 存储、`cuexis_judgement_compile` 骨架与 `runtime::AdvanceKernel`（编号/Stop、GP-02 四向量、单元耗尽 Fold、GP-04 多单元、最小 replay）；GP-03 内核面已关闭并经独立复核（§46），Playback owning DTO/投影已落地（§47）；剩余 legacy 输入切换、同局恢复与 T-14 访问器。T-12 停在本地检查点 `039d1a83`：Graph2 行 writer、图值收集、GPH0/GPD0 发射完成，`cuexis_rr_timing_contract` 6901 断言通过；GPR0/GRC0、精确原子断言与负例、`InternalJudgementCompile` 实验安装未做。owner 已安排其他 agent 接续，交接见 `out/review/stage-07-rr/T-12/rows/checkpoint.md`。T-14 中间切片 `5d76a0ba` 与生产 locator 修正 `031f1848` 已本地提交：Reload/Rebuild/Retry/Pause 准入、首装限制、按锁定 locator 重开（生产函数级）、D-14 实时/剩余原因、Failed Reload 恢复接通；debug 43 cases/683 assertions、candidate 49/929、P4-01 debug/headless 各 1/1，release 编译与格式通过。bootstrap 解析出的 entry 仍未锁定：player 直接依赖 project/cxc 被 `VerifyArchitecture.cmake:790` 拒绝，playback 也没有公开“返回 resolved bootstrap entry / 按锁定 entry 重开”的 API，需要另开 engine/playback 任务；实时 gameplay 是否真冻结、设备/窗口/音频 smoke 未验证。复核判 T-14 整体仍部分成立。T-08、T-11、T-17 主体完成；T-07、T-13、T-15、T-16 未开始。T-09 退场草稿完成，结论为退场不成立（18 项缺口），Stage 7-RR 保持 active。F508 已按登记册 §42 的拆分落地（§43）：内容卸载保留控制身份，Close 终态清理，`rr_session_unload_lifecycle` 六 SECTION 通过；F135 已按形状 2 实现并独立复核（§44），`Error` 112 B、零分配与持续 OOM 成立；SDK API 已升到 0.10.0。治理树引导 PR 48 已合并（`43eb0c94`），master 已并入分支并把 build 升到 26.11.24-2；PR 47 远端 head 为 `20ae3831`，CI 40 项通过、4 项跳过；审批评论 `7146160357` 绑定该 head 与 UTC 2026-11-24。本地另有一批未推送提交：`a2fbf7ed`、`30cf935d`、`1085b5f7`、`224f23f7`、`5d76a0ba`、`039d1a83`、`031f1848` 及后续 HANDOFF 更新，按 owner 指示暂不推送。CI 随后暴露三类问题：文档链接指向未入库的 `out/`、F135 探针的 `new int` 在 -O2 下被优化掉、只替换 plain new/delete 与 libstdc++ 的 nothrow 分配/ sized 释放不配对触发 ASan mismatch。MinGW release 的失败就是第二类，日志被截断才看起来像中断。`8bc2ec97` 之后的三类修复已推送并复验；`20ae3831` 的 CI 40 项全绿、4 项跳过；后续本地提交待成批推送。波次 5 的交付报告在 [T-02](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-02-state-facts.md)、[T-05](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-05-frame-layout.md)与 [T-17](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-17-session-correctness.md)。

T-01 证据在 [基线与派单报告](stage_reports/stages/stage-07-rr/readiness/2026-11-23-t-01-dispatch-baseline.md)；T-03 证据在 [合同与诊断交付](stage_reports/stages/stage-07-rr/implementation/2026-11-23-t-03-contracts-and-diagnostics.md)；T-04 证据在 [构建闭包拆分与隔离门禁](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-04-build-isolation.md)。派单输入的规范哈希取基线 blob，见 [hashes.txt](stage_reports/stages/stage-07-rr/evidence/t-01-baseline/hashes.txt)，独立 checkout 复算不需要 `out/`。

## 下一步

owner 按[设备清单](stage_plans/active/stage-07-rr/acceptance.md#真实设备与主观体验复核)记录结果，异常在 RR 内复现并修复。阶段接受另行裁定。

### 本轮复验前的下一步记录

迁移仓内调用，补行为回归，再对变更后的源码重新验收。

### 直接迁移前的下一步记录

按修复后的验收表由 owner 最终裁定。下列旧版本待办按时间保留。

1. 对照 T-09 和发现索引处置五项技术遗留。保留缺证和受保护项。若改动构建输入，重新冻结并复验受影响配置。
2. 由 owner 根据 A-01 至 A-10 作最终阶段裁定。获得接受后再同步阶段指针。
3. 交付时核对 UTC 日期构建、SDK、PR #47 的 base、候选提交和 tree。取得对应审批后按 Version Gate 与 CI 的实际回执登记。旧远端 head 的审批 `7657699880` 和 Version Gate `49012077217` 只适用于 `97707f8e`。

2026-12-06 更新：

1. T-08 补证已完成；按结果回填 A-04（仍部分成立，F306/F405/F510 owner 处置待定）并更新文档。
2. T-10/T-11 已完成（completed）；T-13 的 PA-03/PA-05 已闭合，继续 A/B/C 全量、installed facade 同 build/prefix、R5/hosted/Release 与最终接受材料。
3. T-13：PA-03 已按 owner A 接受 test-only carrier，PA-05 Project 未选文件已闭合；重跑 A/B/C 与 full CTest，补齐 installed facade 同 build/prefix 记录后整理最终接受材料。
4. T-14：B5 已入；继续 held/outcome、S4-4/S5、release 预算、迟到输入 fact、owner 级 P 槽断言；B6 归属（F420/F406/F407）待 owner 裁定。
5. T-15：S2 已入；补正式 release 实时预算/S3、真实音频/显示设备、全量 CTest/Release、D-16 真实关闭失败路径与 audio pending 注入 seam；保持部分成立。
6. T-13/T-09：T-13 补 A/B/C、installed facade、R5/hosted/Release 与最终接受；T-09 逐项核实 T-07 20 个 ID，执行阴性复核与最终门禁，退场仍不成立；清 T-06/T-08/T-17 残项。设备/发布按 `device-verification-checklist.md` 取得 R5/GL、Darwin、音频、实体设备/GPU 证据；owner 裁定 hosted/WSL、candidate Release、F306/F405/F510、D-02/D-06/A-01；最后请求阶段接受。

## 阻塞与待决

实际设备、听感和显示效果待 owner 验证。判定 Seek 保持实验准入，未改变格式和计分。SDK 发布及阶段退出仍由 owner 决定。

### 本轮复验前的阻塞与待决记录

旧接口迁移已获授权。F506 旧版关闭首因仍缺直接证据；正式容量和发行设备验证沿用已批准范围。

### 直接迁移前的阻塞与待决记录

2026-12-16，五项登记册修复已有复验记录。F506 旧版自发关闭失败首因未证实，保留为 A-08 的复核限制。开放项 10 项，范围见[登记册](stage_plans/active/stage-07-rr/findings.md)。推送、SDK 审批、阶段退出、Stage 7.5 入场由 owner 决定。以下为历史记录。

2026-12-16，F305 状态归属、F312 线程注释、F314 工具源归属及 F403/F504 两项预算边界未获具名豁免。T-13 Release 和 S3 正式容量按现有决定承接。SDK 审批、推送和阶段接受均由 owner 决定。下列历史待办以本节最新记录为准。

2026-12-15 S3 的正式容量标定与发行认证按[具名延期](stage_plans/active/stage-07-rr/acceptance.md#延后记录)承接。本阶段仍须验证正式入口安全拒绝。RR-F551 复用已有听测并补自动时序验证，RR-F506 须验证首次读取、载体替换、Retry 复用 A 与 Reload 读取 B，RR-F420 按现行计数语义补已知、未知和饱和边界。三项须分别凭证据关闭。

2026-12-14 05:30 历史阻塞快照：① T-14 audio pending（部分成立）——audio/session 预算与 1,024 次上限成立，但 audio fence 被弃止后 `close()` 仍返回 `host.rpa.context_stale`（"Confirmed owner identity mismatch"），清理路径未修复，与 S5 段 Paused Stop 后的 close 失败同类；现有 fixture 无 audio-bearing compiled carrier，audio 路径 P 槽断言缺，若需补齐要新增载体（身份重生成，另立切片）。② T-15 R-08/RR-F506（历史快照，已被当前单快照实现取代；部分成立）——普通入口单次解析成立，旧快照记录候选 CXC 二次读包；执行线 `--gameplay-packed` 第三次读包仅读码、未做进程计数；两次读取之间任意载体变化的 TOCTOU 未测；真正单次解析需跨卡 `engine/playback` 从已解析 `GameplayPackage` 构造 `PlaybackSource` 的工厂（实验/公共头），是否以“仅复用字节”收口待 owner/T-09 裁定。③ T-14 R14 compiled realtime `resumeSettlement` 空指针停止点仍待 owner 裁定修复归属（T-10/T-16 均已 completed，不能默认承接）。④ 本地 28 笔交付提交及状态文档未推送、无新 candidate 的批准评论/Version Gate/CI 回执；PR #47 在线状态与远端实时 head 未联网核实（已知回执 head `97707f8e`）。⑤ T-09 出口包仍缺 2026-12-13 退出报告、A-01–A-10 证据索引、阴性复核、登记册处置同步与 owner 接受；T-09 不成立／active。⑥ T-14 held/outcome、P4-12、release 预算、迟到输入 fact、owner 级 P 槽；T-15 S3、D-16、`--judge`/`--entry`、audio-smoke、全量 CTest/Release、真实设备；T-13 人工观察；T-07 20 个 ID 核实。owner 裁定项汇总见 `E:/cx13-evidence/t09-exit-prep-20261213/owner-decisions.md`。

2026-12-13 11:40 历史阻塞：① 新产品缺陷（修复归属待 owner 裁定）——compiled realtime 会话在 Pause 冻结期间接收输入后 Resume，`engine/playback/src/playback_session_realtime.cpp::resumeSettlement` 对非空 trace 无条件以 `GameplayAccess::content(...)` 归一化；compiled 会话该指针为 nullptr，`trace` 非空时稳定 SIGSEGV，属生产可达路径（T-14 R14 停止点，向量未提交、未改 engine；日志与根因见 `E:/cx13-evidence/t14-tests-20261213/d12-conflicted-boundary-analysis.md`）。T-10/T-16 均已 completed，不能默认承接，需 owner 裁定重开或新建切片。② 本地 21 笔未推送、无新 candidate 的批准评论/Version Gate/CI 回执；PR #47 在线状态与远端实时 head 未联网核实（已知回执 head `97707f8e`）。③ T-09 出口包仍缺 2026-12-13 退出报告、A-01–A-10 证据索引、阴性复核、登记册处置同步与 owner 接受；T-09 不成立／active。④ T-14 held/outcome、S4-4/S5、release 预算、迟到输入 fact、owner 级 P 槽、P4-12、CLK-02 精确上界/Paused Stop 清理未断言；T-15 S3、D-16 真实关闭、`--judge`/`--entry`、audio-smoke、全量 CTest/Release、真实设备；T-13 人工观察与候选内容设备端到端；T-07 20 个 ID 核实。⑤ owner 裁定项汇总见 `E:/cx13-evidence/t09-exit-prep-20261213/owner-decisions.md`（B6 两项、P4-12、S3、D-16、RR-F551、T-13 人工项、全量矩阵、F306/F405/F510、A-01、设备例外、R14 空指针修复归属、最终接受）。

2026-12-11 波次 11 验收完成后，T-13 的 candidate Debug 双配置全量、同构建安装、PA-06 与 R5 定向已闭；hosted CI 与 WSL Linux static/shared Release 车道同日关闭，owner 接受 T-13 candidate 为部分成立；T-13 仅余真实设备验证与回填；candidate Release 已于 2026-12-13 延后到 Stage 8（恢复条件见 [T-09](stage_plans/active/stage-07-rr/tasks/T-09.md#2026-12-13-candidate-release-延后到-stage-8) 与[阶段验收延后记录](stage_plans/active/stage-07-rr/acceptance.md#延后记录)）。RR-F549、RR-F550 已核实／已修；RR-F551 保持已核实／开放（T-15 P4-02）。B6 归属（F420/F406/F407）与 T-14 的 held/outcome/S4-4/S5/release 预算/迟到 fact/P 槽、T-15 的 release/S3/全量 CTest/Release/D-16 真实关闭/audio seam 仍待各自窗口。PR #47 保持 open、MERGEABLE，headRefName `stage-7-rr`，head `28d17d77`；未合并、未关闭；两次交付与 CI 已核对（第二次审批 `7623080253`、Version Gate `48799684045` success、8 run 终态仅既有已知红/0 新红），剩余 owner 裁定与额外车道。本地交付分支 HEAD `5f71f4c7`（merge，tree `f50d33a9`）相对 `origin/stage-7-rr`（`28d17d77`）ahead 4 / behind 0、未推送（HEAD 以 git 为准）；下次推送前须重新发布 SDK 批准评论并重跑 Version Gate/CI。

2026-12-11 owner 已授权方案 A 的本机设备及长任务。T-13 继续单独跟踪 candidate Release、真实设备与接受。真实 GL 夹具覆盖故障传播和资源归还。原生暂停重载已在 WASAPI 播放流取得三次独立观测，端点回录待验证。

2026-12-10 [RR-F548](stage_plans/active/stage-07-rr/findings.md#52-t-13-普通源入口的-profile-准入2026-12-10) 已核实／已修。Banach 独立复核两套全量，本轮 lead 核对三入口匹配与失配诊断。普通入口用例在 Headless 和 Shared 各通过 436 条断言。R5、真实设备、hosted/WSL、Release 与接受按 T-13 后续窗口。

[RR-F549](stage_plans/active/stage-07-rr/findings.md#53-t-13-成品准备预算首错2026-12-10) 在 2026-12-10 复现时为独立开放，2026-12-11 验收后已更新为已修；下列保留原始复现场景。Lorentz 用与冻结 Reader 相关代码一致的复核树实测 `maxRequirements`。在 Capsule5/Graph2 中，TIM1/TIME 关系、坏 carrier digest 或宿主 execution 失配各自先于预算报错。基线已有前两条路径，方案一加入宿主镜像比较后也可先返回。八个探针用例中，六条合同首错断言如预期失败，Catch2 退出 42。两项仅预算对照还缺 `reason`、`budgetId`、`limit`、`requiredAtLeast`。原始证据 `E:/cx13-evidence/option1-takeover/budget-probe-seek-proof.md`，与本轮全量 CTest 分开归档。

2026-12-09 当前阻塞：B6 归属（F420/F406/F407）待 owner 裁定；T-14 held/outcome/S4-4/S5/release 预算/迟到 fact/P 槽；T-15 release/S3/真实设备/全量 CTest/Release/D-16 真实关闭/audio seam；T-13 A/B/C/installed facade/R5/hosted/Release/最终接受；T-09 退场不成立，T-06/T-08/T-17 残项；设备、hosted/WSL、candidate Release、D-02/D-06、A-01 与阶段接受待 owner。PR 47 保持 open。CI：push41 回执（2026-12-09T10:32Z）显示 Linux push `48275562564` failure 仅既有 GCC Shared Release staging，其余 5 个 Windows/Linux run（`48275562473`、`48275562433`、`48275575195`、`48275575224`、`48275575267`）当时仍 in_progress；后续回执显示含 Linux push 在内的 6 个 run 均已完成且 conclusion=failure，Windows/Linux 失败 job 名称仍属既有测试类别，未逐用例重新分类（2026-12-11 gh 只读查询）。push40 已知红为 Windows 4 GL/frame、Linux staging。未外推 push41。D-20 §51 已落位，F132 保留到旧路径退役。

F135 会让 SDK 公共布局变化，按 0.10.0 处理；F132 的旧身份字节对照与 D-20 正式旧谱语料缺口保留为未核实项，只有相关旧路径实际退役后才可按 ADR 0048 改记不适用，不以文档决定清除阻塞；当前目标身份正确性、F135 五类故障与安装消费者仍按对应任务验证。2026-12-05 D-20 已按 ADR 0048 在 findings §51 登记为“正式旧语料不适用、内部候选语料可回归”；旧代码退役前不关闭 F132/D-20 未核实项。

[RR-F550](stage_plans/active/stage-07-rr/findings.md#54-t-13-成品结构诊断上下文2026-12-10) 2026-12-11 全量验收后更新为已修，覆盖两 Reader 的既有结构诊断上下文。RR-F549 的完整修复须同时核对结构先于预算、预算先于关系与摘要，避免提前单项限额时掩盖其他结构错误。

## 验证状态

Windows MSVC，旧拍位映射分层后用同一份源码运行的选定回归：`debug` 272/272、`candidate-debug` 454/454、`shared-debug` 12/12、`candidate-shared-debug` 18/18、`candidate-headless-debug` 9/9。所有受验运行库均无旧映射符号，编译库各保留一个定义。较早的 Release 线程回归 66/66。失败、跳过和复验按各自源码分列，见[逐项复核](stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/review.json)、[验证矩阵](stage_reports/stages/stage-07-rr/evidence/2026-12-16-direct-migration/matrix.json)。

五配置基线之后补测候选 Player：`candidate-debug` 32/32、`candidate-shared-debug` 31/31、`candidate-headless-debug` 22/22。实时恢复激活音频后失败，模拟设备在 Close 前已停止；重开首帧的暂停等待复用可轮询的音频请求，退出时由 Close 接管。三套增量复验按独立源码摘要记录。两个测试初次在载体加载处失败，改用测试音轨后验证到停音断言。详见验证矩阵的 `player_followup`。

### 本轮复验前的验证状态记录

当前维护改动待独立复验。下方仅为此前各版本的结果。

### 直接迁移前的验证状态记录

candidate-debug 通过 1850/1851，跳过 1；candidate-shared-debug 通过 1827/1833，跳过 6；candidate-headless-debug 通过 121/121，跳过 0；shared-debug 通过 164/165，跳过 1；debug 通过 164/164，跳过 0。该源码五套均无失败。前一版 `dd910547` 的 F506 首次关闭故障曾复发，首因未证实。 [修复后证据](stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)。以下为历史记录。

2026-12-16，[最终源码检查](stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/checks.json)与[隔离负例](stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/isolation.json)已记录。五套配置的源码清单一致。目录符号链接受环境限制，Shared 跳过的解析和故障注入另在 Static 实跑。F551 人工听测以原端点和实际操作为限。

2026-12-15 22:29，已逐次核对两组 50 次的进程日志及 JUnit。100/100 通过，零跳过，见 [窗口复验回执](stage_reports/stages/stage-07-rr/evidence/2026-12-15-verification/window-50.json)。22:17 新增的设备已打开后失败回滚用例在打开前报 `playback.mode.content_mismatch`，未覆盖目标分支，另行修正。以下按历史受验范围保留。

2026-12-15 21:48 增量更新：`lead-natural-recheck-20261215-214321-614-*` 候选 Static、Shared 各 96/96；`lead-rollback-20261215-214821-339-*` 各 4/4。`frozen_resume` 21:36 的 v3 查询错误在两套候选各一次复验中未重现。继续检查设备已打开后失败的原错误与清理错误保留、无音轨表现尾、冻结恢复及 OpenGL 上下文销毁超时。详见 [T-14](stage_plans/active/stage-07-rr/tasks/T-14.md#证据) 和 [T-15](stage_plans/active/stage-07-rr/tasks/T-15.md#证据)。以下为历史回执。

2026-12-15 已核对各轮证据。候选 Shared 定向复跑 47/47 通过，覆盖运行中 Retry、R14 非空输入 Resume、P4-12 失败前缀、F420 缺失计数与 D-16 关闭重试。普通显式条目重开相关 16/16 通过。F506 三例进程各记录一次 CXC 逻辑读盘。RR-F551 人工听测整体正常，第二次只重复部分操作，严格逐项顺序未核实。默认 Debug 1,364 项，1,363 通过、1 跳过。候选 Shared 首次完整复跑发现新增的跨 DLL 成员未通过精确导出检查。实际设备证据限于具名构建和场景，未补做新的主观听测。

T-14 事件交付用例在旧全量 `final-shared-16-ctest.log` 中为 1,779 项中唯一失败项。后续定向复跑连续 12 次通过，JUnit 记录的单次为 49 条断言。间歇缺少 Completed 回调的原因仍待核实。T-15 RR-F525 的六项窗口用例随定向 Shared Debug 55/55 通过，尚未覆盖关闭预算耗尽后才收到 fence 回执的情形。两组定向结果不替代最终源码的完整矩阵。

2026-12-14 06:30 历史验证状态：分支 `stage-7-rr` HEAD `24f35d8d`（tree `156bfd72`）相对 `origin/stage-7-rr`（`97707f8e`）ahead 28 / behind 0、未推送、tracked 干净；`stage-7-rr` 由 `6ac3617b` 快进，`codex/t13-wave11-paused` 已删除。分支/工作树清理前状态、脏工作树归档与 bundle 证据见 `E:/cx13-evidence/branch-merge-20261214/`；测试计数沿用下方 05:30 段（合并未改文件内容）。

2026-12-14 05:30 历史验证状态：HEAD `de644427`（tree `359478de`）相对 `origin/stage-7-rr`（`97707f8e`）ahead 27 / behind 0、未推送、tracked 干净。本机 `candidate-debug` 批次回执：`cuexis_execution_host_tests` 92 cases/52,548 assertions、`cuexis_player_control_tests` 83/2,657、`cuexis_playback_tests` 260/40,948，均 exit 0；audio pending 定向 ctest `^rr_session_control` 13/13、`[f525]` 5/5、`[cap]` 20/20；T-15 R-08 定向 ctest `^(t14_r16|rr_f506)` 10/10；`cuexis_format_check` exit 0（证据 `E:/cx13-evidence/t14-audio-pending-20261214/`、`E:/cx13-evidence/t15-r08-20261214/`）。六道文档门禁与 `git diff --check` 在本轮工作树与提交后复跑均 exit 0（回执 `E:/cx13-evidence/t09-exit-prep-20261213/gates/t3-*`；`test_check_docs_facts` 另报 2 条 `NOT CHECKED: CMake target facts are missing`，缺 `CUEXIS_TARGETS_FILE`）。**未验证**：本地 27 笔的远端 CI、全量 CTest/Release、真实设备复测、PR #47 在线状态、R14 崩溃向量的独立复现与空指针修复、候选 CXC 跨卡单次解析。T-13/T-14/T-15 部分成立/active，T-09 不成立/active。

2026-12-13 11:40 历史验证状态：HEAD `8c8d94c8`（tree `73893714`）相对 `origin/stage-7-rr`（`97707f8e`）ahead 21 / behind 0、未推送、tracked 干净。本机 `candidate-debug` 回执：T-14 R13–R16 批次 `cuexis_playback_tests` 256/40,878、`cuexis_player_control_tests` 78/2,572、`cuexis_execution_host_tests` 88/52,314；T-14 R18 S5 `[compiled-clock]` 12/157、全量 playback 260/40,948、`cuexis_player_diagnostics_tests` 12/190；均 exit 0，定向 ctest 14/14 与合同 target 1/1 通过。T-13 回填文档复核独立核验结果包/现场 `out` 28 文件哈希、`E:\cx13close` 构建身份与文档门禁，均成立。本提交同步后六道文档门禁与治理自测应全部 exit 0；`test_check_docs_facts` 另有 2 条 `NOT CHECKED: CMake target facts are missing`（缺 `CUEXIS_TARGETS_FILE`）。**未验证**：本地 21 笔的远端 CI、全量 CTest/Release、真实设备复测、PR #47 在线状态、R14 崩溃向量的独立复现（临时断言/诊断未提交）、`engine/playback` 空指针修复、CLK-02 Paused Stop 的 capture route/`acceptedThrough` 复用断言（已收窄表述并登记）。T-13/T-14/T-15 部分成立/active，T-09 不成立/active。

2026-12-13 交付分支状态：HEAD `5f71f4c7`（tree `f50d33a9`）为 `b5da4fc8` + `8a05ae5e` 的 merge commit，相对 `origin/stage-7-rr`（`28d17d77`）ahead 4 / behind 0，未推送；合并后六道文档门禁 exit 0（`check_docs`、`check_docs_facts`、`gen_docs_map --check`、`check_findings`、`check_plan_schedule`、`git diff --check`；回执 `E:/cx13-evidence/branch-cleanup-20261212/merge/gates.json`）。分支/工作树清理与 `D:/cx-is13` 归档见[当前任务](#当前任务)；T-13 余真实设备验证与回填；candidate Release 已于 2026-12-13 延后到 Stage 8。

2026-12-11 hosted 与 WSL 车道（受验产品 `336d8532`）：hosted 8 个 run 于 15:03:47Z 全部终态——Version Gate pull_request `48799684045` success、`pull_request_target` `48799679996` startup_failure（已知 KR-4）、Windows MSVC push `48799674836`/PR `48799684100` 与 Windows MinGW push `48799674852`/PR `48799684076` 各仅 4 个既有 frame/GL 用例失败（KR-1/KR-2）、Linux Quality push `48799674756`/PR `48799684031` 各 15 job 中仅 GCC Shared Release `cuexis_reference_host_staging` 失败（KR-3，其余 14 success，push 的 GCC Adapter Coverage 转绿）；新红 0、未分类 0；证据 `E:/cx13-evidence/hosted-wsl-lane/hosted-ci-summary.json` 与 `E:/cx13-evidence/wave11-delivery/push2/ci-watch/`。WSL Linux（WSL Ubuntu、g++-13 13.4.0、cmake 4.2.3、ninja 1.13.2、vcpkg `40f3c709…`；约 17:29:29Z（执行会话时间）–18:14:05Z）：static `headless-release` 1,194/1,194、0 失败、0 跳过、退出 0，JUnit SHA256 `3EFA325C…0468A`；shared `headless-shared-release` 注册 1,137、通过 1,131、失败 1（`cuexis_reference_host_staging`，同 hosted KR-3，单测重跑确定性复现）、跳过 5、退出 8，非全绿，JUnit SHA256 `CF8865F2…A26F00`；QuickChecks 在 `E:\cx13close` 退出 0、1 分钟，`CMake target facts` 未检查。证据 `E:/cx13-evidence/wsl-lane/`，报告见 [hosted/WSL 车道报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-hosted-wsl-lane.md)。

2026-12-11 波次 11 交付（`1b1fcd89`）：SDK 批准评论 `7620636773`（12:36:16Z，作者 `l-zilch-l`）；受信 Version Gate pull_request run `48783998589` success（12:37:09Z，pre-merge job 全 step success，20s）；截至 13:34:17Z 观测 8 个 run 全部终态（最后更新 13:33:32Z）——Version Gate pull_request success、`pull_request_target` startup_failure（已知；KR-4，见 `E:/cx13-evidence/wave11-delivery/ci-watch/ci-classification.md`）、Windows MSVC push `48783988673`/PR `48783998733` 与 Windows MinGW push `48783988627`/PR `48783999064` 均仅 4 个既有 frame/GL 用例失败（F427 detach、`rr_frame_capabilities_initialization`、`rr_frame_layout_gl_bridge`、`rr_frame_lifecycle_after_close`）、Linux Quality push `48783988743`/PR `48783999031` 均仅 GCC Shared Release 的 `cuexis_reference_host_staging` 失败；新红 0、无法分类 0；Linux push 的 GCC Adapter Coverage apt job 本次转绿（相对基线属改善，不是红）。CI 从 12:36:45Z 到 13:33:32Z 约 56m47s。证据 `E:/cx13-evidence/wave11-delivery/`（`remote-delivery.json`、`approval-readback.json`、`version-gate-run.json`、`ci-watch/ci-classification.json` 与 `.md`）。

2026-12-11 第二次交付（`28d17d77`）：交付回执 docs 提交 `28d17d77`（tree `cb8246bb`，相对 `1b1fcd89` 只改 4 个 docs 文件，产品文件仍与 `336d8532` 相同）推送到 `stage-7-rr`；SDK 批准评论 `7623080253`（14:09:36Z，作者 `l-zilch-l`）；受信 Version Gate pull_request run `48799684045` success（14:11:53Z，pre-merge job 全 step success）；第二个 head 的 8 个 workflow run 于 15:03:47Z 全部终态——Version Gate pull_request success、`pull_request_target` startup_failure（已知；KR-4，见 `E:/cx13-evidence/wave11-delivery/push2/ci-watch/ci-classification.md`）、Windows MSVC push `48799674836`/PR `48799684100` 与 Windows MinGW push `48799674852`/PR `48799684076` 均仅 4 个既有 frame/GL 用例失败、Linux Quality push `48799674756`/PR `48799684031` 均仅 GCC Shared Release 的 `cuexis_reference_host_staging` 失败；新红 0、无法分类 0；Linux push 的 GCC Adapter Coverage 再次转绿。CI 窗口 14:11:24Z→15:02:06Z 约 50m42s。证据 `E:/cx13-evidence/wave11-delivery/push2/`（`approval-readback.json`、`version-gate-run.json`、`ci-watch/ci-classification.json` 与 `.md`）。

2026-12-11 波次 11 验收（`336d8532`，`-Action Test`，本轮未重建）：Shared 注册 1,689、实际执行通过 1,682、失败 0、跳过 7、退出 0；Headless 注册 1,541、通过 1,539、失败 0、跳过 2、退出 0；两套 CTest 汇总均为 `100% tests passed`。同构建安装 Shared DLL SHA256 `DC764EC3…`、Headless 静态 facade `.lib` SHA256 `17932C82…`；包运行 14 进程、41/41。PA-06 独立消费者 21/21，R5 定向 20/20（1,889 assertions）。构建身份来自 09:36–09:37 对同一 SHA 的 prepare，两处 `binaries.json` 与本轮 acceptance 全部一致。见[波次 11 验收](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-acceptance.md)。

产品 `336d85323d139a6d10ed29a372a6970417f1922c` 的 Windows MSVC Candidate Headless 和 Shared Debug 配置、构建均退出 0。每套均通过 Reader 9 例、6,411 条断言与 CXC 1 例、100 条断言；Headless 的 `cuexis_format_check` 退出 0。该快照的全量与同构建安装已完成，交付/CI 已核对（见上方两段 2026-12-11 交付记录）。已交付 head `c36d01d4` 的 CI 已于 2026-12-10 全部终态：受信 Version Gate success，失败仅为既有 Windows 4 个 frame/GL 用例、GCC Shared Release staging、GCC Adapter 环境失败与 pull_request_target startup_failure，未发现新红；回执见 `E:/cx13-evidence/option-a-r5/remote-mingw-followup/remote-delivery.json`。执行记录见[本地 Reader 检查点](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-reader-checkpoint.md)。

2026-12-11 `842bafdd` 与 `c6f300a9` 的验证绑定见[方案 A 验证报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-r5-option-a.md)。RTX 4060 上完成 R5-08 的 518 条断言。默认 Shared Debug 与候选 Static Debug 的独立对照通过。

2026-12-10 `4bfcbce1`。Headless 注册 1,534、通过 1,532、失败 0、跳过 2、未运行 0、退出 0。Shared 注册 1,679、通过 1,672、失败 0、跳过 7、未运行 0、退出 0。同构建安装具名核证覆盖 Headless、Shared。RR-F548 已核实／已修。Headless 定向 12/12、PA-06 独立消费者 21/21，均退出 0。Shared 已实际运行 OpenGL 3.3 布局和现有帧桥用例。见[T-13 方案一双 Debug 回执](stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-option1-frozen-debug.md)。

裁定前验证快照（`e095b49d`）。2026-12-10 `e095b49d` 两套增量构建通过。Headless 1,528 通过、1 失败、2 跳过，Shared 1,668 通过、1 失败、7 跳过。唯一失败为 `rr_cxc_gameplay_normal_entry_tokens`，两边均为六条 Source 断言。两套同构建安装、14 进程 host matrix、reference-host staging、Playback 隔离和本地版本门禁通过，shared 私有 `prepareBuffer` 按预期拒绝链接。原始证据在 `E:\cx13-evidence\headless-frozen` 与 `E:\cx13-evidence\shared-frozen`。

2026-12-09 历史验证快照（当前见上）：push41 Version Gate `48275575230` rerun success（candidate `8c1f2774`、utc 2026-12-09）；T-15 S2 24/24、T-14 B5 P4 3/46（85 cases/约 51.5k）、playback 245/40,567、`rr_session_control*` 8/114 保留；`player_control` 10 红未定位、未做基线对照、不计通过。push41 CI 回执快照：Linux push failure 仅既有 staging，当时其余 5 个 run in_progress；后续回执显示 6 个 run 均已完成且 conclusion=failure，失败 job 名称仍属既有测试类别；push40 已知红为 Windows 4 个 GL/frame 与 Linux GCC Shared Release staging。

2026-12-09 push39 快照：T-14 B5 P4 真实向量 3/46；`cuexis_execution_host_tests` 85 cases/51,554 assertions（约 51.5k；回执 51,539）、playback 245/40,567、`rr_session_control*` 8/114；P4-03/05/11/13 部分成立、P4-07 无法核实；`player_control` 10 红未定位、未做基线对照、不计通过（需另行基线对照）。push38/39 审批与 Version Gate 成功；CI 无新红，Windows 仅既有 4 GL/frame、Linux 仅既有 GCC Shared Release staging。

2026-12-09 push37 快照：T-15 S2 进程用例 24/24（20 process + 4 positive，连续两轮）、stop_quit 30/30；playback 40,567/245、execution host 82/51,711、player control 59/1,130、session-control 5/68、CLK 8/8。T-14 B3/B4：playback 242/40,532、execution host 80/51,872、diagnostics 10/146、session-control 5/68、CLK 1/1；held 相位仍为 100 miss，无法核实。CI：Windows 四 lane 只余既有 4 GL/frame 红，Linux 只余 GCC Shared Release staging 红。

2026-12-08 T-14 B2/S0/S1：host Stop 收尾/controller `stopExecution` 最小接缝；`PlayerRealtimeOwner` 单创建点；Stop 保窗、Quit 无结果、bounded close/首错锁存、D-16 谓词与 P 槽回送。B2 测试 16/16、playback 222/40,342、execution host 78/51,602、player control 59/1,130；S0/S1 24/24、playback 230/40,403、execution host 78/52,118。S2 生产选栈/窗口 Stop、release 预算、迟到输入 fact、owner 级 P 槽断言未闭；卡级仍部分成立。

2026-12-08 T-09 收尾：设备 D-01 主项成立（`framebuffer_incomplete` 子项见 D-06，无法核实/部分成立）、D-03/D-04 成立，D-05 部分成立，D-07 成立（限 detach），D-08 部分成立，D-02/D-06/hosted GPU 无法核实；T-15 push27–push30 修复进程级启动/错误窗口，P4-01 主要向量/P4-02 峰值工作集已补（Stop/自然结束仍部分成立）。T-09 退场仍不成立，缺 owner 接受、阴性复核与最终门禁。

2026-12-07 `127b88f1` 单快照：T-10 judgement 260/70,711、packed 51/5,641、playback 208/40,051、architecture、old 4/4、installed consumer、四前缀安装/ABI/export 全 exit 0；T-11 801/1、timing 13,310/1、ordinal 541/1、CXT2/画幅 2,865/1；5 个非零项为证据/命令问题，复核后全绿。T-13 PA-03 owner 选 A（test-only carrier），PA-05 Project 未选文件 CXC 17/1、13/1，Project 6/1，authored 11/1、coordinator 7/1。

2026-12-06 冻结快照 `0399e6ef`（37 笔，tree `86ade817`，版本 `26.12.6-1`）：T-08 补证完成，四配置 full CTest 合计 5,376 项/5,362 通过/0 失败/14 跳过（candidate-headless 1483、candidate-shared 1607、headless 1145、headless-shared 1141；781.1/998.1/519.2/565.1s）；T-10/T-11 同 HEAD 46 steps/0 failed，old 4/4、四前缀安装/header/version gate、shared export/import gates 3/3、T-11 diagnostics 全过；mutation A/B 成立，export/format/shared 全绿，shared-debug full build 修复（253s）。T-16 completed：`rr_chart_write` 342/1、chart 43,853/244、chart 回归 131/131、media 647/25；T-07 `c2511c30`；T-14 ExecutionHost 78/51,821（host Stop 最终修复后）。A-04 仍部分成立（F306/F405/F510 owner）。

2026-12-04 本轮文档门禁：修正 HANDOFF 中 3 处指向 `out/` 的断链（改为纯文本本地证据引用，`out/` 不入库），并把交接事实更新到 T-13 恢复推进、批次推送 `287f8234`、PA-05 正常入口默认变换已双复核通过并随本批次提交。`python -B tools/check_docs.py` exit 0（813 Markdown、20 candidate JSON/CXT）、`python -B tools/verification/check_docs_facts.py` exit 0（版本漂移 0）、`python -B tools/verification/gen_docs_map.py --check` exit 0（794 文档）；生成物已是最新，未刷新生成页。

2026-12-04 PA-05 最终字节重绑：`out/review/stage-07-rr/t-13-pa05-seam-20261204T040034/on-final-bytes/RESULTS-v2.md` 记录四目标 clean rebuild（runtime 118 步/98.8s、world 6 步/11.8s、playback 185 步/283.0s、cxc 35 步/52.9s，均 exit 0）与全部重跑计数（world 623/30、runtime 10,941/57、playback 198/199 仅既有 :456 红、CXC 17/17、gameplay_packed 61/61、contract 2,303、PA-05 235/130）；`binaries-v2.tsv` 绑定新二进制，测试前后 `BINARY_BINDING_STABLE=True`。第一版“每次 prepare 多一次分配”的归因保留在 `attribution/`；world 测试不链 runtime，仅作不变量基线单独重建。复核摘要与 owner 接受记录见同目录 `reviews/`（原始复核输出未单独落盘）。

2026-12-03本批暂停接收独立复算：Reader封存1670/1670、留存源452/452与产物216/216；Playback23/23源副本、14/14证据和保存EXE；PA-05 12/12源及副本、8/8二进制、9/9fixture和4/4日志及副本均吻合。受验目录、配置、命令/退出码和SHA-256见T-13证据及本地S5，不能合并为同源全矩阵。原文档门禁`pause-doc-gates.json`、原始两门日志及六项清单`pause-final-doc-identities.json`均保留签核前冻结内容与哈希；Cicero和Darwin双审已收，见`out/review/stage-07-rr/T-13/20261203-continued/pause-secondary-signoff-20261203.md`（本地证据，`out/` 不入库）。本次HANDOFF形成签核后的文档版本，两门重跑回执另存同目录`signoff-doc-gates.json`。

2026-12-03 Darwin局部增补只读复核：新增报告、日志和清单161/161，二进制身份19/19，新shared产品87/87、复用static93/93，32份result及原日志哈希吻合；shared局部1599输入四清单相同。旧headless96/96和旧shared91/91产品仍吻合。Reader EXE/map/Judgement三份旧hash副本3/3吻合，Reader read归档已被后续工人刷新且无旧hash副本；13:00的103/103只表示历史瞬时实算。S4时局部清单已有30份源变化，该轮绿据只认证原局部窗口。独立审计与分轮身份见本地草稿S4和T-13证据。 S5另从PA-01/04的`frozen-pa06`独立核得349/349留存文件，包含旧read archive精确SHA `34ef3d834b961b3f69e9c8bfc1b361b4533b75d21696b7a06069383fbb0ee315`副本；此前S4“无旧副本”为当时观察，留存缺项现有新证据补齐。

2026-12-04 PR 47 事实复核：PR #47 状态 open、headRefOid `287f8234`（与本机 HEAD 一致，已推送）；审批评论 `7390273296` 经 gh 只读确认存在（2026-12-03T19:48:49Z）；Version Gate run `47188728656` conclusion=success、headSha=`287f8234`。此前“缺评论 ID、缺 Version Gate 结果、无法核实”的记录由本轮刷新；SDK 批准评论的发布读回不在本交接范围。

旧 head `5ec77124` 的 Documentation contracts 作业 `144056564918` 配置成功。第 9 步首条命令 `check_docs.py` 报一项错误：[BUILDING](guides/BUILDING.md) 生成块第 20 项缺 `cuexis_playback_frame_layout_attach_object`，退出 1，同一步后十条命令随即停止。隔离树 `5df19223` 用既有 debug 清单复现同一错误，补一行后 83 项顺序完全匹配，工作流第 9 步的 11 条命令在本地均退出 0。本次文档成稿及生成页修正待独立双审。

2026-12-03 T-10 历史结案验证（保留）：R2 冻结 69 项，6 项窄清单在冻结与收尾复核均为 0 mismatch；static/shared Judgement 各 259/259，`cuexis_rr_advance_contract` 713 assertions，`rr_settlement_buffer` 734 assertions。稳定快照定向 Judgement 13/13（340 assertions），early StopCut 34 assertions，完整 Judgement 260/260，Hilbert consumer 2/2；post-fix Stop 复现 `status=1`、score 存在、`post_stop_advance=0`、frontier 1000。W4 static/shared 的普通更新复用为各 10 assertions，相同身份重绑拒绝为各 53 assertions。Franklin 在 Windows MSVC `candidate-shared-debug` 得到真实安装 consumer 1/1（15.63 s）、相关四项 4/4（17.45 s）。R2 全量当前树收尾时因 T-11 修改 `engine/playback/CMakeLists.txt` 出现 1 个冻结外漂移；T-10 检查点只收冻结内容，导出提交另按 69 项复验。

2026-12-03 T-10 安装 facade 续记（原红据时点）：Franklin 新安装 probe 的 `prepareGameplayLoad=ok commit=ok` 后，`prepareGameplaySettlementBuffer` 返回 `session.mutation_rejected: the session has no bound v3 advance run`，run exit=2；红日志 SHA-256 `B1559A677C72ECA8188ADDC3E31D5CDB8ECE44A37A2C673007BE2B1EC4E134B4`，prefix manifest 65 项 0 mismatch；T-13 staged negative-export log SHA-256 `E8E6407FF2CDA787B1808332514F2C8A9E7176F11097784B5D827A0DA1487D16`，精确 `prepareBuffer` 的 `LNK2019 + LNK1120` 成立。旧 4/4（17.60 s，exit 0）保留为历史时点，不能覆盖该公共路径红据。

2026-12-03 T-13 scoped 续记：Reader 最终回执记录 31 registered、31/31、exit 0；13:00 UTC 文档编辑前独立复算源246/246、二进制103/103、封存文件297/297吻合。headless/shared 的具名 prefix 各1/1，实际 v3 fixture 为 source.capsule；仅覆盖 buffer 拥有值窄路径。frame-contract-04 为1217 assertions/7 failed、CTest exit8；BPM137边界为96 assertions/6 failed，原回执记进程exit42；后续loops-owning-05为219 assertions通过，未绑定完整selector/新冻结。PA-04 Capsule reason红据run1独立保留。回执身份、材质寿命与FactBinding分列、源漂移及未验项详见[T-13证据](stage_plans/active/stage-07-rr/tasks/T-13.md#证据)。这些是他人原始运行的独立读核/复算；本轮不运行产品构建或测试。

2026-12-03 状态同步文档门禁全部 exit 0。`check_docs.py` strict 校验 813 篇 Markdown、20 份 candidate JSON/CXT，并复用 fresh `debug` 的 83 项 target 清单（SHA-256 `94A756F90B002CE60DDF31BAD7208EFFE217EA148430D529AA563650EAFAF8AA`）。`check_docs_facts.py` 版本漂移 0，`gen_docs_map.py --check` 794 项，RR 调度 17 active / 0 candidate / 1 completed，`git diff --check` exit 0。

2026-12-03 T-10/T-11 文档门禁（较早记录）：`check_docs.py` exit 0（813 Markdown、20 candidate JSON/CXT），`check_docs_facts.py` exit 0，`gen_docs_map.py --check` exit 0（794 generated documents），RR 调度检查 exit 0（17 active、0 candidate、1 completed），`git diff --check` exit 0。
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
- 2026-11-29 的暂缓清理决定已被 2026-12-16 的[直接迁移规则](stage_plans/active/stage-07-rr/acceptance.md#发布与迁移门禁)取代。候选入口的显式开关不代表全部旧路径已隔离。
- 2026-12-03 T-14 owner 已采纳 Playback 重开凭据方案：Playback 在首次实际解析时记录实际 carrier 与 entry，当前会话持有内部重开凭据；Retry 复用 A，Reload 使用同一 carrier、同一 entry path 读取新字节。该决定不等于实施或验收完成，T-14 仍为部分成立。
- v5 保持 CXT2、Clip2、Behavior Event2 和整数 render.alpha 的原设计，拒绝旧作者动画语法。
- 设备等待的计时、超时判断和处置归 Player，SDK 不实现该机制；取消/清理及终态须真实发生。
- F501 的内容有效性与独立提交门禁、F135 的分配失败/容量/观测缺失分类、F203 的整批登记验证按已接受合同执行。
- 全面结构清理及逐组 API 过渡沿[登记册裁定](stage_plans/active/stage-07-rr/findings.md#24-统一实施前设计裁定2026-11-23)，本轮公开接口按[直接迁移规则](stage_plans/active/stage-07-rr/acceptance.md#发布与迁移门禁)核验，清理仓内调用和旧符号，不要求未知消费者的过渡发布。
- 生产源、安装头与构建系统文件名不得带阶段/任务编号，测试与工具可以；遗留路径按 `docs/governance_rules.json` 逐路径豁免。

## 最近改动

2026-12-16，完成本轮直接迁移复核，旧区间 Stop 映射移至非安装编译侧。

2026-12-16，复核五项修复并单独订正 Writer 深度样本。另见 [F506 旧版失败与复验](stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/f506-recheck.json)。

2026-12-16，完成设备与初装回滚、无音轨表现尾、结果交付、SDL 发布和 HostClock 回退。合入定向回归与辅助目标调整，按冻结提交刷新任务卡、登记册、验收索引及交接。

2026-12-15 更新 Playback 结算、Player 重开与重试、Host 音频和帧观测、相关测试及退出草案。`findings.md` 同步三项当前证据。

2026-12-14 06:30 分支合并与接手清理：`stage-7-rr` 快进到 `24f35d8d`，删除 `codex/t13-wave11-paused`，本地只剩 `master`/`stage-7-rr`；归档并移除原 `E:\Cuexis-worktree`（含 110 tracked 改动、27 未跟踪文件、bundle 与 zip），保留 `E:\Cuexis`、`E:\Cuexis-latest`、`E:\cx13close`、`E:\cx13h`。HANDOFF/CURRENT_STATUS 同步到 28 笔本地未推、远端 `97707f8e` 与剩余 owner 待决项；未推送。

2026-12-14 历史收尾状态同步：更新本交接与 CURRENT_STATUS 到交付分支 HEAD `de644427`（tree `359478de`，27 笔本地未推，相对 `origin/stage-7-rr` ahead 27 / behind 0），记录 T-14 audio pending（预算与 1,024 次上限成立；audio fence 弃止后 close `context_stale` 清理路径、audio-bearing compiled carrier/P 槽断言未闭）与 T-15 R-08/RR-F506（普通入口单次解析成立；候选 CXC 二次读包、执行线第三次读包仅读码、TOCTOU 未测、跨卡工厂待定），并刷新计数（execution host 92/52,548、player control 83/2,657、playback 260/40,948、audio pending ctest 13/13、R-08 定向 10/10）。T-09 卡已有 R-08 条目（`de644427`），本次只核对不重复；未改登记册受保护行。证据 `E:/cx13-evidence/t14-audio-pending-20261214/`、`E:/cx13-evidence/t15-r08-20261214/`。仅文档改动，未推送。

2026-12-13 11:40 收尾同步：交付分支 HEAD `8c8d94c8`（tree `73893714`，21 笔本地未推，相对 `origin/stage-7-rr` `97707f8e` ahead 21 / behind 0）。本轮补入 T-14 R18 S5 CLK 补测与卡面订正（`b0a940f6`、`8c8d94c8`）、T-13 真实设备回填与复核修正（`93b633f2`、`2afe9b8d`）；两笔均经独立复核，需修项已落地。T-14 R13–R16、T-13 回填、T-09 出口包准备的当前口径见「当前任务」「阻塞与待决」「验证状态」。本次仅文档改动，未推送。

2026-12-13 同步 T-09 出口包准备与交付状态（历史快照，已被 11:40 收尾同步取代）：更新本交接与 CURRENT_STATUS 到交付分支 HEAD `aa44b2c3`（16 笔本地未推，tree `02f37252`），登记 T-14 R13–R16 批次结论与 compiled realtime Resume 空指针停止点（修复归属待 owner），并在 [T-09](stage_plans/active/stage-07-rr/tasks/T-09.md) 增加 2026-12-13 出口包准备与缺口段。证据 `E:/cx13-evidence/t09-exit-prep-20261213/` 与 `E:/cx13-evidence/t14-tests-20261213/`。本次仅文档改动，未推送。

2026-12-13 回填 owner 决定：candidate Release 接受延后到 Stage 8，T-13 剩余仅真实设备验证与回填；同步 T-13 卡、T-09 延后项、阶段验收延后记录、Stage 8 计划承接边界、CURRENT_STATUS 与本交接。本次仅文档改动，未推送。

2026-12-13 记录交付分支合并与分支/工作树清理：HEAD `5f71f4c7`（tree `f50d33a9`，merge `codex/player-english-ui`），相对 `origin/stage-7-rr` ahead 4 / behind 0、未推送；本地分支 15→3、删除 12 个旧分支、移除 15 个工作树目录并保留 6 个，释放约 72.89 GiB；`D:/cx-is13` 77 个未提交改动与 T-13 引用 4 个文件归档。证据 `E:/cx13-evidence/branch-cleanup-20261212/`。本次仅文档改动；分支未推送。

2026-12-11 记录 hosted CI 与 WSL Linux static/shared Release 车道结果，并回填 owner 对 T-13 candidate 的部分成立接受：新建[hosted/WSL 车道报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-hosted-wsl-lane.md)，更新 T-13 证据与剩余清单、CURRENT_STATUS、本交接与报告索引。产品代码未改，未提交、未推送（本轮仅文档改动；本地另有未推送 docs 提交 `3a0094ca`）。

2026-12-11 回填第二次交付回执：交付回执 docs 提交 `28d17d77`（tree `cb8246bb`，仅 docs）推送到 `stage-7-rr`；审批评论 `7623080253`、受信 Version Gate `48799684045` success；第二个 head 的 8 个 workflow run 终态仅既有已知红且 0 新红；CI 约 50m42s。证据 `E:/cx13-evidence/wave11-delivery/push2/`。

2026-12-11 回填波次 11 交付回执：SDK 批准评论 `7620636773`、docs 提交 `1b1fcd89` 推送到 `stage-7-rr`、受信 Version Gate `48783998589` success、8 个 workflow run 终态仅既有已知红且 0 新红；PR #47 保持 open、未合并、未关闭。证据 `E:/cx13-evidence/wave11-delivery/`。

2026-12-11 记录 T-13 波次 11 双 Debug 全量、同构建安装、PA-06 与 R5 定向验收；新建[波次 11 验收报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-wave-11-acceptance.md)，更新 T-13 证据与剩余清单、RR-F549/RR-F550 处置、CURRENT_STATUS、本交接与报告索引。产品代码未改，未提交、未推送（后已随 `1b1fcd89` 提交并推送）。

2026-12-11 独立核验交接事实并修订过期陈述：更新阶段表的产品检查点与版本、PR #47 已交付 head 及其 CI 终态分类、push41 历史快照的最终状态、T-13/T-14/T-15/findings/报告索引的更新日期与 RR-F551 相关表述、三份 12-11 报告的局部措辞。原始证据见 `E:/cx13-evidence/wave11-closeout/` 与 `E:/cx13-evidence/option-a-r5/`。

2026-12-11 将本地交接分支检出到 `E:/Cuexis-latest`，同步 `CURRENT_STATUS.md`、T-13 任务卡和恢复路径。双 Debug 受验工作树与原始日志路径见「验证状态」和本地检查点报告。PR #47 最新已交付提交为 `c36d01d4`，本地交接分支待完成验收后交付。

2026-12-11 回填普通与 worker 的 R5-07 提交门禁，记录 R5-08 同帧、FBO 读回、故障和默认 Shared 烟测证据。[方案 A 验证报告](stage_reports/stages/stage-07-rr/verification/2026-12-11-t-13-r5-option-a.md)。

2026-12-10 记录 `4bfcbce1` 的两套全量 CTest 回执，更新 T-13 与 RR-F548。见[T-13 方案一双 Debug 回执](stage_reports/stages/stage-07-rr/verification/2026-12-10-t-13-option1-frozen-debug.md)。

2026-12-10 `e095b49d` 补齐 candidate shared 两个测试目标的私有时钟实现链接。新增 RR-F548、T-13 验证报告和本交接。

2026-12-09：写最终 HANDOFF 交接快照（`8c1f2774`/56 笔/tree `263fa6df`/`26.12.9-1`/SDK 0.10.0）；记录 push40/push41 审批与 Gate、push41 CI 状态待回执、四个 worktree 与四组归档路径；剩余 B6、T-14/T-15/T-13、T-09、设备/发布/阶段接受移交下一对话。

2026-12-09：更新到 push39 `3c1d7191`/54 笔/`26.12.8-1`；T-14 B5 P4-03/05/11/13 部分成立、P4-07 无法核实，记录 85/约 51.5k、245/40,567、8/114 与未闭项；T-15 S2/T-13 carrier 口径保持；记录工作区保留与归档路径，下一步 docs 收尾、设备复核、B6 归属与阶段接受准备。

2026-12-09：push36/37 后刷新 T-15 S2、T-14 B3/B4 与 T-13 carrier 联动；记录远端 dee05ca7/52 笔/26.12.8-1、24 项进程证据、control_pending 回收与 held 无法核实；下一步 B5、docs、设备与阶段接受。

2026-12-08：T-14 B2/S0/S1 落本地 patch/headless 证据（host Stop 收尾、controller 最小接缝、PlayerRealtimeOwner、Stop 保窗/Quit 无结果/bounded close/D-16 谓词）；owner 批准 S0–S4 分期与 5 项裁定；S2 与 S4-4/S5 仍未闭，卡级保持部分成立。

2026-12-08：完成 T-09 退出材料只读审计并生成退出报告草稿；补记 T-15 push27–push30 进程级启动/错误窗口修复；设备 D-01–D-08 收口为 D-01 主项成立（子项见 D-06）、D-03/D-04 成立、D-05 部分、D-07 限范围成立、D-08 部分，D-02/D-06/hosted GPU 无法核实；T-09 退场仍不成立。

2026-12-07：`127b88f1` 单快照复核 T-10/T-11 全矩阵成立并记录 completed；T-13 闭合 PA-03（owner A：test-only carrier，仅测试域）与 PA-05 Project 未选文件；T-13 保持 active/部分成立，剩余 A/B/C 全量、installed facade 同 build/prefix、R5/hosted/Release 与最终接受。

2026-12-06：T-08 在冻结 HEAD `0399e6ef` 完成补证，四配置 5,376/5,362/0/14，T-10/T-11 同 HEAD 46 steps/0 failed；mutation A/B、export/format/shared 全绿。T-16 completed、T-07 提交 `c2511c30`、T-14 host Stop 最终修复后 78/51,821。A-04 仍部分成立（F306/F405/F510 owner）；T-10/T-11 已完成（completed）。T-09 退场不成立，阶段接受以 owner 签署为准。

2026-12-04：三页文档校正 PA-05 最终字节证据：补记第一版 `f6aeb605…` 每次 prepare 多一次堆分配（runtime 10,941→10,964、PD3a 3,782→3,805）与最终零额外分配二次遍历 `f3aa5b33…`（runtime 恢复 10,941/57）；引用 `on-final-bytes/`（四目标 clean 重建、`BINARY_BINDING_STABLE=True`、world 不链 runtime 的单独基线）与新增 `reviews/owner-acceptance.md`、`reviews/review-receipts.md`；同步 `<cstring>` 已提交为 `fe7f9b91`。

2026-12-04：T-13 恢复推进交接更新。批次已推送 `287f8234`（PR 47、审批评论 `7390273296`、Version Gate `47188728656` 成功，均经 gh 只读核对）；PA-05 正常入口默认变换修复已实施并双复核通过、随本批次提交；修复 hosted CI 新红（`engine/gameplay_packed/src/compiled_capsule_read.cpp` 补 `<cstring>`、HANDOFF 三处 `out/` 断链改纯文本），文档门禁重跑均 exit 0；4 个 frame/GL 用例分诊为 hosted runner GL 1.1 环境限制。

2026-12-03：按 Cicero 三条具体修正更新本地 T-13 中间草稿，将 E05 六表级对照订正为五阴一阳，分开材质寿命与 FactBinding 证据，补具名帧/BPM137红据及 Reader 更新身份；仅将冻结 scoped 事实同步到 HANDOFF、CURRENT_STATUS 和 T-13 证据段。状态仍部分成立，历史红据、全量目标和 T-14 用户差异保留；双重二次验收由另一代理负责。

2026-12-03：完成 T-10 卡级结案，归档 repo 内报告和证据摘要，记录双审动态结果、StopCut 修复、W4 unload/rebind 与 Franklin 真实安装消费者；同步 T-10 卡、CURRENT_STATUS、阶段计划和报告索引。T-10 完成不等于阶段通过，T-11 在途文件与 T-14 决策文档不进入本卡检查点。
2026-12-03：新增 T-10 安装 facade 续记，纠正当前卡级状态为部分成立/active；保留旧结案、旧 4/4 与原始红据，登记公共 v3 绑定未闭合、T-13 共同关闭点和 Curie 待回执。同步报告索引、CURRENT_STATUS 与计划状态。
2026-12-03：归档 T-08 最终 full CTest 矩阵验收报告、repo 内摘要和报告索引；记录 5,106 项/14 跳过、两个 default 事后 manifest 回绑边界、四安装/导出/宿主回执与 F310 最终展示，并同步 CURRENT_STATUS/HANDOFF。本轮未重跑产品测试，未修改 T-10/T-14 在途工作。

2026-12-03：补录 F207 最终独立验证、专用测试域与 `已核实 / 已修` 处置；T-06 卡记录 `tests/assets` 测试域补充及最终 target 名称，报告、登记册、当前状态和报告索引同步。`BUILDING.md` target 块由 fresh `debug` 82-target 产物刷新，专用 target 位于第 49 行。

2026-12-02：补录 T-06 F207 7/7 资源用例、F427 两后端 6-assertion 局部验收、reload 后 smoke 根因与六帧修复结果；同步更新 T-06 卡、CURRENT_STATUS、报告索引、登记册 F427 与 §49；F207 定义维持原开放状态。关键 out 回执已精简为脱敏结果摘要和格式摘要。整仓格式门禁通过。

2026-11-29：五个文档工作流 skill 已提交于本地 `b6e30d18`。本次提交归档 ADR 0048 单版本维护政策、相关合同与阶段计划、二维遮罩排期，以及 HANDOFF 的继续工作顺序、保留旧代码的决定与入口核对；后续接手以 git log 核对提交。沿用暂不推送的指示。

历史推送记录（2026-11-24）：PR 47 的 `8bc2ec97` 包括 CI 修复（`3af70852` 探针整族替换、`06fb9751` 与 `2871bb49` 文档与证据）、构建入口（`ae503315`、`6ed02400`、`c7327d11`、`433817a8`）、文档清理（`8bc2ec97`）；更早提交见 `git log`。审批评论 `7140867866` 绑定该 head。
