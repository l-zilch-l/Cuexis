# T-10 安装 facade 续记：公共 v3 binding 未闭合

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-10-installed-facade-continuation
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

T-10 当前为**部分成立**，任务状态重开为 `active`。W1–W4、StopCut、内部 settlement buffer 动态验证、Hilbert consumer，以及 Franklin 在独立时点取得的安装/导出/Playback 四项 4/4 回执均保留为历史结果；这些结果证明各自切片，不证明任务卡第 61 行的完整公共 facade 路径。

公共 facade 到真实 v3 settlement owner 的集成路径：**不成立（未闭合）**。Franklin 的新安装 probe 在 Windows MSVC `candidate-shared-debug` 上成功执行 `prepareGameplayLoad` 与 `commit`，随后 `experimental::prepareGameplaySettlementBuffer` 以退出码 2 返回 `session.mutation_rejected: the session has no bound v3 advance run`。因此 buffer 的构造、move 构造/赋值、`at/dictionary` 读取和析构仍未被该公共序列实际触达。T-13 后补的同 prefix staged probe 已单独验证私有符号的安装链接阴性，并以精确 `GameplaySettlementAccess::prepareBuffer` 的 `LNK2019 + LNK1120` 失败；该阴性成立，但不能替代仍红的正例。

真实新 v3 内容经源、Capsule5 与 Graph2 三路进入同一拥有型 Prepared 的职责归 T-13；T-10 与 T-13 的共同关闭点见下文。旧 4/4 是回归证据，不因新红据改写，也不把新红据写成旧结果失效。

## 范围与方法

初审只读核对了 T-10 任务卡第 61 行、当前公开实验 facade、Playback 装载/commit/结算实现、Franklin 新安装回执、旧 4/4 日志和已有 T-13 任务卡。T-13 随后只新增 installed facade 正例、精确负导出测试及 staged CMake 接线，没有修改 Playback 生产 bind；使用冻结产品构建和显式后补测试源生成了新安装 prefix 并重跑 staged probe，没有重跑旧 4/4 或全仓矩阵。

初审红据绑定 source head `0063dfb91f66d981e4db7c66a4f516973412ad92` 的安装快照和 `6bc73c189516` 前缀，`6000a4731341` 为随后复现，两次红日志 SHA-256 相同；安装前缀 manifest 为 65 项、0 mismatch。T-13 后补 probe 仍以同一冻结产品 source snapshot 构建，但测试源来自显式后补的 `E:\Cuexis-worktree`，生成新 prefix `8531eaaa5084`；其 65 个安装文件与旧 prefix 按 `(sha256,size,relative_path)` 比较为 0 mismatch，Playback DLL SHA-256 仍为 `6B3492...192B`。旧 4/4 是另一个独立时点的回执，二者只做历史与当前状态的区分，不合并成同一 manifest 结论。

## 执行记录

```text
read Franklin red receipt and both red run logs
  prepareGameplayLoad=ok commit=ok
  session.mutation_rejected: the session has no bound v3 advance run
  run_exit=2
  red_log_sha256=B1559A677C72ECA8188ADDC3E31D5CDB8ECE44A37A2C673007BE2B1EC4E134B4

verify prefix manifest
  65 checked, 65 expected, 65 actual, 0 mismatch

read old independent four-test receipt
  4/4 passed, 17.60 s, exit=0

cross-check source
  public prepare attach stores gameplayContent
  commit carries gameplayContent into PlaybackSession
  settlement prepare rejects valid gameplayContent
  internal attach seam is not a public production caller
verify T-13 explicit later-test staged probe
  product source snapshot=head 0063dfb9, manifest 4A6487F3...F3B
  explicit later test source=E:\Cuexis-worktree
  installed prefix=8531eaaa5084, 65 files, 0 mismatch vs 6000a4731341
  negative export=expected LNK2019 + LNK1120 on GameplaySettlementAccess::prepareBuffer
  staged positive facade=RED: session.mutation_rejected: the session has no bound v3 advance run
  staged_red_sha256=3473FC9F07A186D762669B0B3CD8853007B0527A392E5FFDFBF2D541AF0DE509
```

## 结果与证据

| 结论 | 证据 | 状态 |
| --- | --- | --- |
| 旧安装/导出/Playback 四项 4/4 仍为真实历史回执 | `out/review/stage-07-rr/T-10/20261203-build-verifier/logs/t10-installed-consumer-four-msvc-recheck-20261203.log`；SHA-256 `E8794DADEC05E3031D24F0380BB3AB94A7298FFC86B6B343EC73A8EE66C7314D` | 成立（历史切片） |
| 公共 `prepareGameplayLoad+commit` 后能取得 v3 settlement buffer | `logs/settlement-buffer-v3-run-public-api-red.log`；`logs/settlement-buffer-v3-6000-run-public-api-red.log`；`red-settlement-buffer-v3-public-bind-receipt.txt` | 不成立（当前红据） |
| 红据由真实代码状态造成，不是 probe 私有装配或 internal seam 绕过 | `engine/playback/src/playback_session_gameplay.cpp:44-45` 设置 `gameplayContent`；`engine/playback/src/playback_session_prepare.cpp:577（当前树）` commit 保留它；`engine/playback/src/playback_session_settlement.cpp:45` 在该值有效时拒绝；`engine/playback/src/playback_settlement_internal.hpp` 的 `GameplaySettlementAccess::attach` 仅测试 seam | 成立 |
| 任务卡第 61 行的 buffer 构造、move、`at/dictionary`、析构完整公共消费者路径 | 调用 `prepareGameplaySettlementBuffer` 返回错误，随后无法在成功对象上执行 move、`at/dictionary` 和析构 | 不成立（未闭合） |
| 安装 DLL 未导出私有 detail 符号 | `negative-export-raw-link-red8-prefix-8531eaaa5084-20261203.log`；SHA-256 `E8E6407FF2CDA787B1808332514F2C8A9E7176F11097784B5D827A0DA1487D16`；精确 `prepareBuffer` 的 `LNK2019 + LNK1120` | 成立 |
| 真实新 v3 内容的三路来源与 Reader | T-13 任务卡规定源、Capsule5、Graph2 各验；本报告不代替 T-13 | 归 T-13，未在本轮验证 |

### T-10/T-13 共同关闭点

1. T-13 提供真实当前 v3 内容，并经源、Capsule5、Graph2 三路进入同一拥有型 Prepared；T-10 不自造替代 fixture。
2. T-10 把该 Prepared 绑定到唯一 `JudgementSession` owner，公共 `prepareGameplayLoad+commit` 与 settlement owner 使用同一状态，不能由 legacy `gameplayContent.valid()` 冲突阻断。
3. 安装消费者从公共 facade 实际构造 buffer，执行 move 构造、move 赋值、`at`、`dictionary` 与析构，并覆盖 session unload 后的所有权边界。
4. 缺 `CUEXIS_PLAYBACK_API` 的阴性必须在符号检查或消费者链接阶段失败。
5. 新安装 probe 与 shared package/prefix manifest 绑定；新红据和旧 4/4 分别保留，不能互相覆盖。
6. 历史 4/4 继续作为回归，不作为第 61 行完整公共路径的关闭证据。

## 限制与未做

- 本报告没有修改 Playback 生产 bind。T-13 后补正例与负导出测试已接入 staged acceptance，并由冻结产品构建产生独立安装 prefix 和原始红据；当前正例仍红。
- 受验红据绑定 `0063dfb91f66d981e4db7c66a4f516973412ad92` 冻结快照；当前工作树还有 T-11/T-14 及其他未提交改动，本报告不外推到这些文件。
- 旧 4/4 的 manifest 与新红据的 prefix manifest 不是同一整体证据链；保留两者时不能合并成“同一 manifest 全绿”。
- 本次没有执行真实 v3 三路内容、T-13 Reader 或 T-14 生产接线；这些不是用文档状态替代的测试结果。私有 detail 链接阴性通过，公共成员去掉 API 注解的变异需单独取证，但正例公共 facade 仍待 Curie bind 修复。
- Curie 交换单已落盘在 `out/review/stage-07-rr/T-10/20261203-build-verifier/handoff-curie-installed-facade.md`，当前为待回执；在收到独立回执前不写“Curie 已交叉核验”。

## 对登记册与合同的影响

无需修改合同文本，也不改变 T-13 的内容所有权。T-10 卡从历史 `completed` 纠正为当前 `active`，记录结论为部分成立；旧结案报告、旧 4/4 回执和原始红据均保留。没有新增登记册处置，也没有代 owner 接受例外。仓库内可移植结果摘要见[安装 facade 续记摘要](../evidence/t-10/2026-12-03/installed-facade-continuation.txt)。
