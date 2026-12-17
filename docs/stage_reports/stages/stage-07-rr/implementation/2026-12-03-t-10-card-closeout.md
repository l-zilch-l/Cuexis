# T-10 候选运行内核与当次输出卡级结案

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-10-card-closeout
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

T-10 卡级验收：**成立**。两名审阅者已分别完成 W1–W4、StopCut 终态与 Playback unload/rebind 的动态验证；早先两项 StopCut 红项在修复后的正式回归和独立最小复现中关闭。Franklin 的真实安装消费者结果补入本结论：Windows MSVC candidate-shared-debug 下 `cuexis_gameplay_installed_consumer` 1/1 通过，相关安装/导出/Playback 四项 4/4 通过。

T-10 完成只关闭本卡，不代表 Stage 7-RR 通过。T-11 仍在途；T-13 的真实 installed v3 Prepared Reader/consumer 与 T-14 的 scheduler、capture、Pause/Resume seal、Stop 生产接线均不在本卡结论内。

本卡实际关闭的切片如下：

- W1 session-owned v3 runtime、W2 canonical ingress、W3 同局内存恢复与 legacy/v3 拒绝、W4 Playback binding validator 及 unload/rebind：**成立**。
- 首次成功 StopCut 在自然终界前返回 `completed` 和 normalized score；重复 Stop 与 Stop 后普通 advance 被拒绝，frontier、槽和单元状态不变：**成立**。
- 独立 consumer 与正式测试：**成立**。Hilbert 正例只链接 Core/Judgement，author/timing 两个负例均因安装头不可见而在构建期 C1083 拒绝。
- Franklin 的真实安装消费者：**成立（独立时点）**。该结果晚于 R2 窄冻结，不能表述为与 R2-01 六文件清单绑定。

## 范围与方法

依据为 [T-10 任务卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-10.md)、[runtime/timing 合同](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md)、[T-14 任务卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-14.md)、两份仓内动态复核报告及 Franklin 的安装消费者日志。没有修改产品源码、合同或 T-13/T-14 文档。

受验源码以 HEAD `0063dfb91f66d981e4db7c66a4f516973412ad92` 为 Git 基线，证据分两层：

- Gibbs R2 内容冻结：`D:\Cuexis-build\stage-07-rr\T-10\20261203-final-review-r2-01`；69 项 source manifest，SHA-256 `199D6BC4515C39C274890A5CCC7A94BA3409219EF82201645B205D677118786C`；6 项 StopCut 窄修复清单，SHA-256 `2CC5E6BBD7586CBB42D707BCDF4B9D1623CB0F81797CD11BF6789364E4866C56`。冻结时两份清单均为 0 mismatch。
- 后续稳定动态快照：302 行 source manifest，SHA-256 `777C3134A852F067CA8EEAD55705E929320BB41564B4074AFBF793BE45225A7B`；覆盖 W1–W4 定向、完整 Judgement、Playback 合同、Hilbert consumer 与 StopCut 复现。

这是 dirty-tree 内容冻结，不是 tag。R2 冻结后 T-11 已继续修改 `engine/playback/CMakeLists.txt`；T-10 检查点保留冻结内容，不把 T-11 后续源码、`tests/rpa` 或 `BUILDING.md` 纳入。Franklin 安装回执是另一时点证据，来源为 `out/review/stage-07-rr/T-10/20261203-build-verifier/logs/`，独立 checkout 使用本报告和[结果摘要](../evidence/t-10/2026-12-03/final-evidence-summary.txt)。

## 执行记录

```text
# Gibbs R2 冻结复核
HEAD=0063dfb91f66d981e4db7c66a4f516973412ad92
source manifest: entries=69, mismatches=0
StopCut narrow manifest: entries=6, mismatches=0

# 第二份稳定快照动态复核
targeted Judgement: 13/13 passed, 340 assertions
early StopCut regression: 1/1 passed, 34 assertions
full Judgement ctest: 260/260 passed
cuexis_rr_advance_contract: 713 assertions passed
rr_settlement_buffer: 734 assertions passed
Hilbert consumer positive: 2/2 passed
Hilbert author negative: build exit=2, C1083 cuexis/judgement/timebase.hpp
Hilbert timing negative: build exit=2, C1083 cuexis/timing/timing_map.hpp

# W4 unload/rebind 独立复核
ordinary update buffer reuse: static 10/10, shared 10/10 assertions
equal-identity rebind rejection: static 53/53, shared 53/53 assertions
full static Playback: 196 cases, 36,896 assertions
full shared Playback: 187 cases, 185 passed, 2 skipped, 30,233 assertions
shared export surface: 1/1 passed

# StopCut post-fix 独立最小复现
compile_exit=0
status=1 written=1 processed=1000 score_present=1 receiveClosed=1 nextSequence=2
frontier_before=1000 post_stop_advance=0 post_stop_status=-1 post_stop_written=0
frontier_after=1000
exit=0

# Franklin 真实安装消费者，Windows MSVC candidate-shared-debug
cuexis_gameplay_installed_consumer: 1/1 passed, 15.63 s, exit=0
installed/export/Playback four-test set: 4/4 passed, 17.45 s, exit=0
```

R2 冻结侧另记录 static/shared Judgement 各 259/259、static/shared Playback 定向通过、format 与 architecture exit 0。稳定快照上的完整 Judgement 为 260/260，多出的注册项来自冻结后的测试演进，不能与前一层 259/259 混为同一 manifest。

## 结果与证据

| 结论 | 证据 | 状态 |
| --- | --- | --- |
| W1：`PlaybackSession::State` 只持有一个 v3 `JudgementSession` owner，没有平行 prepared/kernel/run 状态 | `engine/playback/src/playback_session_internal.hpp`；[W4 独立复核](../verification/2026-12-03-t-10-w4-unload-rebind-independent-review.md) | 成立 |
| W2：canonical producer 从同一 cursor 连续编号，整批回填，同批/跨批重投幂等 | [第二份动态复核](../verification/2026-12-03-t-10-second-dynamic-semantic-review.md)；`tests/playback/rr_settlement_buffer_tests.cpp` | 成立 |
| W3：同 run snapshot 在源 session 销毁后恢复 settled/pending/rejected 与序号；错误 identity/frontier 和 legacy codec 稳定拒绝 | [第二份动态复核](../verification/2026-12-03-t-10-second-dynamic-semantic-review.md)；`tests/judgement/runtime_session_tests.cpp` | 成立 |
| W4：普通 mutation 后 buffer 可复用；相同身份重绑由 bind generation 拒绝，preflight 不修改 input、kernel、slots 或 owner frontier | [W4 独立复核](../verification/2026-12-03-t-10-w4-unload-rebind-independent-review.md) | 成立 |
| 成功 StopCut 在自然终界前返回 `completed`，首次且仅首次交付 normalized score | `engine/judgement/src/advance_kernel.cpp`；`tests/judgement/runtime_replay_oracle_tests.cpp`；post-fix 复现 | 成立 |
| Stop 后新输入和普通 advance 均拒绝，frontier 保持 1000，重复 Stop 不重发 | `tests/playback/rr_advance_contract_tests.cpp`；`tests/consumers/judgement-runtime/main.cpp`；713 assertions 与复现 | 成立 |
| Hilbert consumer 使用真实 `cuexis::judgement` target；Core/Judgement-only 正例通过，author/timing 头负例被安装边界拒绝 | [第二份动态复核](../verification/2026-12-03-t-10-second-dynamic-semantic-review.md) | 成立 |
| Franklin 真实安装 consumer 与相关四项在本机 MSVC 安装前缀通过 | `out/review/stage-07-rr/T-10/20261203-build-verifier/logs/t10-installed-consumer-msvc-rerun-20261203.log`；`...-four-msvc-pass-20261203.log` | 成立（独立时点） |
| T-13 installed v3 Prepared Reader/consumer | 不属于 T-10 交付 | 无法核实 |
| T-14 scheduler/capture/Pause/Resume/Stop 生产接线 | 不属于 T-10 交付 | 无法核实 |

## 限制与未做

- R2 是 dirty worktree 的内容冻结，不是提交或 tag 冻结。检查点提交保留冻结字节；外置清单不能由独立 checkout 自动恢复。
- 当前 dirty 树的全量 R2 清单在文档收尾时已有 1 个预期 T-11 漂移（`engine/playback/CMakeLists.txt`）；窄修复清单仍为 6/6。该漂移不进入 T-10 检查点，冻结提交的导出树仍须按 69 项复验。
- Franklin 安装结果晚于 R2-01 冻结，且不绑定同一 manifest。它支持真实安装消费者，不升级为 T-13 或 T-14 证明。
- 正式 early-Stop 回归的 `score.has_value()` 仍使用 `CHECK` 后立即解引用；独立 probe、34-assertion 回归和 session 回归共同确认当前行为。该测试诊断卫生问题未修改，因为本轮不取得产品/测试写域。
- 本轮没有重跑四配置全仓矩阵、T-09 跨波次长矩阵、设备/窗口/音频 smoke 或 renderer 活动资源恢复；这些不是 T-10 卡级完成的前置或结论。
- `reviewer2-rerun.md` 的早期 “blocked before execution” 文本已由同目录实际成功复跑日志取代；本报告只引用成功日志与正式回归，不改写旧工作底稿。

## 对登记册与合同的影响

无需修改合同。T10-R2-01/02 作为本轮复核 ID 由正式回归和独立复现关闭，不新增正式发现行；历史开放式描述和旧 pre-fix 红项保留，不回写为当时已通过。T-13 的 installed v3 Prepared Reader/consumer 与 T-14 的异步生产接线边界保持不变，Franklin 安装结果不改变这两项归属。