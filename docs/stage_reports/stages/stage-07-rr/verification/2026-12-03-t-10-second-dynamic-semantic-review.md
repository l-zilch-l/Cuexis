# T-10 第二份动态语义复核

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-10-second-dynamic-semantic-review
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

当前稳定受验快照上的 T-10 第二份动态语义复核：**成立**。本结论只覆盖本报告列出的 T-10 kernel、session、Playback 合同和独立 consumer 切片，不代替 T-14 真实异步生产接线，也不代替整阶段或 T-08 full matrix 验收。

- canonical producer 回填、非计分 prepared 拒绝、错误恢复身份、源销毁后同局恢复、接收关闭与序号重投、owner 线程约束、legacy codec 拒绝 v3 标记，以及 Hilbert 真实 `cuexis::judgement` 目标的正负例：**成立**。
- StopCut 早停终态与 post-Stop 推进关闭：**成立**。同日上午 pre-fix 快照曾经出现两项红项；当前稳定快照的正式测试、完整 Playback 合同用例和独立最小复现均通过，原红项作为历史证据保留在下方。
- T-14 真实 capture、Pause drain、Resume seal 与 Stop 的生产接线：**无法核实**。它属于 T-14 的实现与验收范围，本轮没有用 kernel/session 用例替代生产接线。
- 受验源码是并发写者共享的 dirty 树，但当前产品/测试路径在稳定窗口内未漂移。Git HEAD 为 `0063dfb91f66d981e4db7c66a4f516973412ad92`；最终清单共 302 行，含 292 个现有文件哈希和 10 个已删除路径，SHA-256 为 `777C3134A852F067CA8EEAD55705E929320BB41564B4074AFBF793BE45225A7B`。

未修改产品源码、合同、任务卡或 HANDOFF；未提交、未推送。

## 范围与方法

读取了 [T-10 任务卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-10.md)、[T-14 任务卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-14.md)、[runtime/timing 合同](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md)、`engine/judgement` 的 canonical ingress、advance kernel、session、recovery 与 codec 实现，以及 Playback 合同测试、Judgement 运行测试和 Hilbert 独立 consumer fixture。

重型构建全部使用 D 盘：

- 主构建：`D:/Cuexis-build/T-10-reviewer2-final-20261203-v1`。
- 独立 consumer：`D:/Cuexis-build/T-10-reviewer2-final-20261203-v1-consumer`。
- 配置：Ninja、Windows MSVC Debug、`CUEXIS_IMPLEMENTATION_SHA=0063dfb91f66d981e4db7c66a4f516973412ad92`、`CUEXIS_ENABLE_CHART_V5_CANDIDATE=ON`、`BUILD_TESTING=ON`、`CUEXIS_LIBRARY_TYPE=STATIC`。
- consumer 只链接 Core 与 `cuexis::judgement`，其 include trace 使用同一 D 构建注册的目标。
- 文档门禁另在 D 盘执行 fresh default-debug configure：`D:/Cuexis-build/T-10-reviewer2-doc-default-20261203`。生成的 83 行 target list 与当前 `BUILDING.md` 逐项一致，并作为小型证据复制到 `out/review/stage-07-rr/T-10/20261203-reviewer2-dynamic/fresh-debug/cuexis-targets.txt`，SHA-256 为 `94A756F90B002CE60DDF31BAD7208EFFE217EA148430D529AA563650EAFAF8AA`。

本轮复验开始时，上一份 301 行清单 `A86733920F086616FCC336DBC992FB0DB74C8523BC88FCE678C6662330FAC6AA` 与工作树已有 9 个路径不一致，说明早先红项记录之后又有实现与测试更新。随后形成的中间快照 `777C3134A852F067CA8EEAD55705E929320BB41564B4074AFBF793BE45225A7B` 在最终复核前又发现 3 个 playback/test 路径更新，因此该中间结果也不作为最终依据。工作树之后连续 60 秒无产品/测试变化；在该快照上重建 Playback 目标并重跑全部定向、完整 Judgement、Playback、consumer 与 StopCut 复现。测试前后 302 行 final manifest 均为 `777C3134A852F067CA8EEAD55705E929320BB41564B4074AFBF793BE45225A7B`，最终现行文件核对为 0 mismatch。

同日上午的 pre-fix 快照 `A867...6AA` 及其红项输出仍保留，用来证明问题曾真实出现；当前结论只使用 post-fix 稳定快照的重新运行结果。报告有意写入关键命令、计数、合同位置和复现参数，使独立 checkout 不依赖 `out/` 日志也能理解结论。

## 执行记录

```text
# VS 18 x64；源码目录 E:/Cuexis-worktree，重型构建目录在 D:
# 当前稳定快照：HEAD 0063dfb9；302 行 source manifest 777C3134...25A7B
# 主测试目标增量构建
pwsh -NoProfile -File tools/with-msvc.ps1 cmake --build
  D:/Cuexis-build/T-10-reviewer2-final-20261203-v1
  --target cuexis_judgement_tests cuexis_playback_tests
exit=0

# consumer 主目标重建
pwsh -NoProfile -File tools/with-msvc.ps1 cmake --build
  D:/Cuexis-build/T-10-reviewer2-final-20261203-v1-consumer
  --target rr_judgement_runtime
exit=0

# 13 个定向 Judgement 用例
ctest --test-dir D:/Cuexis-build/T-10-reviewer2-final-20261203-v1
  -R "<13-case selection>" -V
exit=0; 13/13 passed; 340 assertions

# 本轮新增的早停 StopCut 正式回归
ctest --test-dir D:/Cuexis-build/T-10-reviewer2-final-20261203-v1
  -R "^an early StopCut returns completed status and normalized score$" -V
exit=0; 1/1 passed; 34 assertions

# 完整 Judgement label
ctest --test-dir D:/Cuexis-build/T-10-reviewer2-final-20261203-v1
  -L judgement --output-on-failure
exit=0; 260/260 passed

# Playback 合同切片
ctest --test-dir D:/Cuexis-build/T-10-reviewer2-final-20261203-v1
  -R "^(cuexis_rr_advance_contract|rr_settlement_buffer)$" -V
exit=0; 2/2 passed
rr_settlement_buffer: 734 assertions
cuexis_rr_advance_contract: 713 assertions

# Hilbert 独立 consumer 正例
ctest --test-dir D:/Cuexis-build/T-10-reviewer2-final-20261203-v1-consumer
  -R "^(rr_judgement_runtime|rr_judgement_runtime_include_trace)$"
  --output-on-failure
exit=0; 2/2 passed

# Hilbert 负例；无 author/timing 安装头，目标构建应失败
cmake --build D:/Cuexis-build/T-10-reviewer2-final-20261203-v1-consumer-negative-author
  --target rr_judgement_runtime_negative_author
exit=2; MSVC C1083: cuexis/judgement/timebase.hpp 不存在

cmake --build D:/Cuexis-build/T-10-reviewer2-final-20261203-v1-consumer-negative-timing
  --target rr_judgement_runtime_negative_timing
exit=2; MSVC C1083: cuexis/timing/timing_map.hpp 不存在

# StopCut 最小复现；terminal horizon=1050，cutoff=1000
powershell.exe -NoProfile -ExecutionPolicy Bypass
  -File out/review/stage-07-rr/T-10/20261203-reviewer2-dynamic/current-d-rerun-1/compile-post-stop-stable60.ps1
compile exit=0
run exit=0
status=1 written=1 processed=1000 score_present=1 receiveClosed=1 nextSequence=2
frontier_before=1000 post_stop_advance=0 post_stop_status=-1 post_stop_written=0 frontier_after=1000

# 文档门禁；CUEXIS_TARGETS_FILE 使用 D 盘 fresh configure 的仓库内证据副本
$env:CUEXIS_TARGETS_FILE = "out/review/stage-07-rr/T-10/20261203-reviewer2-dynamic/fresh-debug/cuexis-targets.txt"
python -B tools/check_docs.py
exit=0; 811 Markdown files and 20 candidate JSON/CXT files validated

python -B tools/verification/check_docs_facts.py
exit=0; SDK 0.10.0, build 26.11.24-2 current

python -B tools/verification/gen_docs_map.py --check
exit=0; 792 documents current

git.exe diff --check
exit=0
```

## 结果与证据

| 结论 | 证据（file:line） | 状态 |
| --- | --- | --- |
| 当前稳定源码由 HEAD 加 302 行 manifest 绑定；测试前后源集合稳定，全部复跑后逐项核对 0 mismatch | `out/review/stage-07-rr/T-10/20261203-reviewer2-dynamic/current-d-rerun-1/source-tree-final-stable60.tsv`；SHA-256 `777C...25A7B` | 成立 |
| canonical ingress 从 0 开始连续编号，支持整批回填、单条/整批重投不重编号、部分重叠与批内重复在编号前拒绝 | `tests/judgement/runtime_replay_oracle_tests.cpp`；定向用例 `canonical ingress producer backfills the kernel sequence and is idempotent` | 成立 |
| v3 prepare 拒绝无归一化计分的 prepared run，返回 `playback.gameplay.invalid / v3_score_missing`，且不发布 prepared 状态 | 定向用例 `v3 prepare refuses an unscored prepared run without publishing state` | 成立 |
| 恢复输入拒绝缺 run、错 run、错 prepared identity、错 configuration 和错 frontier，失败不改变目标状态 | 定向用例 `runtime recovery inputs reject run identity configuration and frontier mismatches`；`restore rejects a different target identity or frontier without changing target state` | 成立 |
| 源 session 销毁后，同 run v3 内存恢复保留 settled、pending、late rejection 与真实序号，后续推进不重发历史 | 定向用例 `same-run v3 recovery keeps settled pending and rejected records after source destruction`；`an in-memory v3 snapshot restores the same run without re-emitting history` | 成立 |
| Stop 关闭 canonical 接收，拒绝后续输入，并保持 nextSequence 与归档记录不变 | `tests/playback/rr_advance_contract_tests.cpp:981-1018`；`tests/consumers/judgement-runtime/main.cpp:419-481`；定向 13 例合计 340 assertions | 成立 |
| kernel move 保持 owner；外来线程的 `SessionAccess` 被拒绝 | 定向用例 `v3 kernel move preserves owner and SessionAccess rejects a foreign thread` | 成立 |
| legacy codec、snapshot 与 seek 面拒绝 v3 recovery marker，不把 v3 历史误读为旧版本 | 定向用例 `legacy codec and seek surfaces reject a v3 recovery marker`；`terminal v3 snapshots refuse recovery` | 成立 |
| 早于自然终界的成功 StopCut 返回 completed 并发布归一化成绩 | `engine/judgement/src/advance_kernel.cpp:843-865`；`tests/judgement/runtime_replay_oracle_tests.cpp:272-316`；1/1、34 assertions | 成立 |
| Stop 后重复 Stop 和普通 advance 均被拒绝，frontier、slots、记录与 pending 保持 | `engine/judgement/src/advance_kernel.cpp:641-649`；`tests/playback/rr_advance_contract_tests.cpp:985-1008`；`tests/consumers/judgement-runtime/main.cpp:459-481` | 成立 |
| 真实 target 独立 consumer 从 Core/Judgement-only 构建、运行并通过 include trace | `tests/consumers/judgement-runtime/main.cpp`；`tests/consumers/judgement-runtime/verify_include_trace.cmake`；consumer 2/2 passed | 成立 |
| Hilbert author 与 timing 安装头未泄漏；两类负例均在编译期以 C1083 拒绝 | `tests/consumers/judgement-runtime/negative_author_timebase.cpp`；`negative_timing_map.cpp`；两次目标构建 exit 2 | 成立 |
| 完整 Judgement label | 260/260 passed，exit 0 | 成立 |
| Playback 合同切片 | `rr_settlement_buffer` 734 assertions；`cuexis_rr_advance_contract` 713 assertions；2/2 passed | 成立 |
| 文档门禁使用与当前 `BUILDING.md` 一致的 fresh default-debug target facts，两项 `check_docs` 门禁、生成块检查及 `git diff --check` 全部通过 | `out/review/stage-07-rr/T-10/20261203-reviewer2-dynamic/fresh-debug/cuexis-targets.txt`；83 行；SHA-256 `94A7...F8AA` | 成立 |
| T-14 真实 capture、Pause drain、Resume seal 与 Stop 生产接线 | 本轮未构建该路径 | 无法核实 |

定向 13 例合计 340 assertions，覆盖以下状态链：

- canonical producer：首序号 0、之后 1；整批回填；整批与单条重投幂等；部分重叠和批内重复在编号前拒绝。
- prepared：无 v3 score 的输入不进入 prepared 状态，稳定返回 `playback.gameplay.invalid / v3_score_missing`。
- recovery identity：run、prepared identity、configuration、frontier 任一不符均拒绝，且原状态不变。
- source destruction：源 session 销毁后恢复同 run，保留 settled、pending、rejected 记录和序号；后续推进不重发。
- snapshot/restore：同一 run 恢复，不重新发射历史；不同 target identity 或 frontier 拒绝；terminal snapshot 拒绝恢复。
- StopCut 与 ingress：Stop 前记录游标、关闭接收、拒绝关闭后的新输入、序号和归档不变。
- owner/thread：kernel move 后 owner 仍正确，外来线程访问被拒绝。
- legacy/v3 分离：legacy codec、seek 与 snapshot 路径拒绝 v3 recovery marker。

### 历史 pre-fix 红项与当前处置

以下两项在早先 301 行快照 `A867...6AA` 上真实复现。它们是本次复核过程中的历史证据，不是当前稳定快照的未决结论。

#### T10-R2-01：早先快照的成功 StopCut 返回 ongoing 且缺少归一化成绩

当时的 requirement/terminal horizon 为 1050，Stop cutoff 为 1000；序号 0、1 已被 kernel 接收，序号 1 对应 tick 1000 命中。`advanceStopCut` 返回成功并写出 1 个事件，但状态仍为 `ongoing`，`score_present=0`。当时代码只在自然终界 `finished` 分支设置 `AdvanceStatus::completed` 和 `summary.normalized`；Playback 测试仅检查 processedThrough、接收关闭、frontier 和序号，consumer 只检查 Stop 未 faulted。

当前处置：`engine/judgement/src/advance_kernel.cpp:843-865` 将成功 Stop 纳入 completed 前缀；`tests/judgement/runtime_replay_oracle_tests.cpp:272-316` 的正式用例 `an early StopCut returns completed status and normalized score` 通过 34 assertions；独立最小复现现在输出 `status=1 score_present=1` 且 exit 0。当前稳定切片：**成立**。

#### T10-R2-02：早先快照的 StopCut 后普通 advance 仍可推进

当时成功 Stop 后调用 `advance(Tick{1050}, run, slots)` 仍然成功，`post_stop_advance=1`、`post_stop_status=0`、`post_stop_written=0`，frontier 从 1000 推进到 1050。早先实现的 `receiveClosed_` 只在 `closeReceive=true` 的 Stop 事务中检查；普通 advance 以 `closeReceive=false` 进入。

当前处置：`engine/judgement/src/advance_kernel.cpp:641-649` 对任何 `receiveClosed_` 状态返回 `receive_closed`；`tests/playback/rr_advance_contract_tests.cpp:985-1008` 验证重复 Stop、post-Stop advance、sentinel slots 和终态不变，`tests/consumers/judgement-runtime/main.cpp:459-481` 验证同一 session 行为。独立最小复现现在输出 `post_stop_advance=0`、`frontier_after=1000` 且 exit 0。当前稳定切片：**成立**。

原派发责任人仍是 Gibbs；当前代码和正式回归已覆盖该受验切片，后续由 Curie/另一审阅者作独立交叉验证。`T10-R2-01`、`T10-R2-02` 没有写成登记册 ID，也不把当前动态通过升级为整卡或阶段通过。

### 可复现参数与外置证据

最小复现使用 consumer fixture：requirement deadline/terminal horizon 为 1050；构造 `StopCut{run, acceptedThrough=1, cutoff=1000}`；先验证早停结果，再调用 `advance(Tick{1050}, run, slots)`。当前程序同时断言 Stop completed/score 存在且 post-Stop advance 必须失败，因此 exit 0。

本地补齐日志位于 `out/review/stage-07-rr/T-10/20261203-reviewer2-dynamic/current-d-rerun-1/`：

- `build-stable60-final.log`、`consumer-build-stable60-final.log`
- `ctest-targeted-stable60-final.log`、`ctest-early-stop-stable60-final.log`、`ctest-judgement-full-stable60-final.log`
- `ctest-playback-stable60-final.log`、`ctest-consumer-stable60-final.log`
- `consumer-negative-author-stable60-final.log`、`consumer-negative-timing-stable60-final.log`
- `post-stop-compile-stable60.log`、`post-stop-run-stable60.log`
- `source-tree-stable-60s.tsv`、`source-tree-post-tests-stable60.tsv`、`source-tree-final-stable60.tsv`

这些 `out/` 文件在独立 checkout 中通常不可用；本报告已把支撑结论的命令、计数、合同位置、代码位置、当前与历史 manifest 以及最小复现参数写入正文。

## 限制与未做

- 工作树是并发写者共享的 dirty 树。测试前后源集合稳定，最终 302 行 manifest 复验 0 mismatch；它不是提交级 freeze，独立 checkout 不能仅凭本报告重建同一未提交快照。
- pre-fix 红项保留为历史证据；如果审阅者需要核验当时失败，应使用 `A867...6AA` 绑定记录，不得把当前 post-fix 输出回写成当时结果。
- 未在本轮修改 T-10/T-14 产品实现；当前状态只说明本报告切片通过，正式 T-10 关闭、登记册处置和后续独立交叉验证仍由实施线/owner流程完成。
- 未验证 T-14 真实异步 `tryStart`、capture、Pause drain、Resume seal 与 Stop 生产接线；本轮覆盖到 kernel/session/Playback 合同用例、consumer 和 StopCut 最小复现。
- 未重跑全仓 CTest、T-08 四配置 full matrix 或安装后 reference host 全矩阵。这些结果不能替代本轮第二份 T-10 动态语义复核。
- 重型构建和 fresh configure 已放在 D 盘；`check_docs.py` 要求 target facts 位于仓库内，因此只复制 83 行 target list 作为小型证据，没有把构建树或大量环境日志写入工作树。

## 对登记册与合同的影响

本轮不修改 `docs/stage_plans/active/stage-07-rr/findings.md`。`T10-R2-01` 与 `T10-R2-02` 是 review-local 编号；当前 post-fix 受验切片已通过，但正式登记册状态、整卡状态和是否需要独立 finding 条目仍由 owner/Gibbs 流程决定。

合同 `docs/stage_plans/active/stage-07-rr/contracts/runtime-timing.md` 的成功 Stop 完成状态、归一化成绩与推进关闭语义保持不变；当前实现与这两个受验合同点一致。T-14 的真实生产接线属于相邻卡，仍需在相应阶段单独验证。
