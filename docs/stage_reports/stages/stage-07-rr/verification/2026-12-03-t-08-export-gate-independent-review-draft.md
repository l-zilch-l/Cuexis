# T-08 导出门禁与矩阵独立复核底稿（待采用）

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-08-export-gate-independent-review-draft
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

- T-08 总体：**部分成立，暂不可最终采用**。当前 `VerifySharedExports.cmake` 的默认和候选正例已独立执行通过；ABI/layout、reference-host 操作失败和四配置安装隔离均有现成覆盖。导出差分聚合器、三组变异、最终矩阵回执和 F310 的完整声明/四配置 ABI 回执仍未闭环。
- 当前导出门禁源码：**成立**。本轮在源码 SHA-256 `CA408B8BDEF8F105884601F1839FCF2B001ADCE8D41107EE350EEC3B699E18F8` 上直接执行默认与候选脚本，退出码均为 0。早先并发补丁出现的注释解析错误已不再由当前字节复现；01:20 的 quick export 日志早于该补丁，不能反向证明当前脚本。
- 导出比较回执：**不成立**。`Compare-SharedExports.ps1` 在 `StrictMode` 下把空差分返回为 `$null`，随后访问 `.Count`，独立执行在脚本第 151 行失败；因此 `exports/compare` 不能作为矩阵通过证据。
- 变异证据：**无法核实**。`mutations/` 没有三种模式的 `result.txt` 或实际日志；且矩阵把 `-BuildJobs` 传给不接受该参数的 `Invoke-ContractMutation.ps1`，三组配置在开始构造变异前即被参数绑定拒绝。
- F310：**部分成立**。四配置安装清单、Playback 头文件数、static/shared parity 和私有头缺席已通过；`GameplaySettlementAccess` 已按实际 `friend struct detail::GameplaySettlementAccess` 前置与同版 ABI/安装消费者归类，不再作为独立公共类型或名称级新增违例。完整成员/签名/宏分类与四配置当前 ABI 回执仍未闭合。
- shared/Player 与 reference host：**已有现成覆盖，需在稳定树上补最终回执**。`tests/external/playback_abi_consumer.cpp`、`tests/external/gameplay_facade_consumer.cpp`、`examples/reference_host/tests/verify_operation_failure.cmake` 和 `tests/rpa/run_rr_sdk_execution_host_shared.cmake` 已分别覆盖 ABI/layout、旧/新 facade、真实操作失败、单 DLL 导入和 Pause/Resume/Seek/Close；`abi-default-current-run.log` 与 `abi-candidate-current-run.log` 记录 installed prefix 的 `PlaybackSession=8 PreparedPlayback=8`（experimental 另有 `ExecutionFence=32`）。当前 `gates/candidate-shared-acceptance` 的三项失败是 fixture 缺失和 command-case 写权限冲突，属于并发/共用目录失效，不是产品结论。

- 全量矩阵当前不是绿灯：`full/headless-debug` 退出 8，4/1113 个 external consumer 测试因包构建中的 `frame_layout_attach.cpp` 找不到 `cuexis/playback/playback_session.hpp` 失败；`full/headless-shared-debug` 退出 8，1108 个测试中仅 F135 owning Error 断言失败；该单项已由 [F135 独立回归](2026-12-03-t-08-f135-shared-owning-error.md)在四个 Debug 与 Release static 的全计数覆盖下补证；Release shared 只证明 owning copy 使用独立缓冲区，3 个计数型零分配/OOM 用例显式跳过，不能算 DLL 零分配证据。全量矩阵仍需在稳定树重跑。

## 范围与方法

读取了 [T-08 卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-08.md)、[运行时机合同安装与窗口](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md#安装与窗口)、[RR-4 逐符号迁移](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md#rr-4-逐符号兼容迁移)、[F310 分类](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md#公共类型分类与兼容清理f310)、当前 CMake/测试源码，以及 `out/review/stage-07-rr/T-08/20261203/` 下的状态、日志和 ledger。本 checkpoint 的可审查摘要见[evidence manifest](../evidence/t-08/2026-12-03/manifest.txt)。

本轮没有改产品代码、T-08 卡、登记册或 HANDOFF，也没有启动新的 clean build 或全量 CTest；本轮开始时 worker 仍在 `out/build` 并发运行，随后完成了 `full/headless-debug` 和 `full/headless-shared-debug`；测试源码又在 02:36 发生变更，最终稳定快照仍未冻结。所有需要封存的新构建均留待稳定后执行。独立执行的只有不需要重新编译的接收器检查：当前 symbol gate 的默认/候选正例、比较脚本失败、变异脚本参数绑定失败。评审快照为 HEAD `ef9793d78f293b95f7ee0a681e3adcce898d5f22`，工作树不是干净树。

## 执行记录

```text
HEAD=ef9793d78f293b95f7ee0a681e3adcce898d5f22
VerifySharedExports.cmake SHA-256=CA408B8BDEF8F105884601F1839FCF2B001ADCE8D41107EE350EEC3B699E18F8

cmake ... -DCUEXIS_SHARED_LIBRARY=out/build/shared-debug/bin/cuexis_playback-0.10d.dll
  -DCUEXIS_GAMEPLAY_CANDIDATE=OFF -P cmake/VerifySharedExports.cmake
  exit=0

cmake ... -DCUEXIS_SHARED_LIBRARY=out/build/candidate-shared-debug/bin/cuexis_playback-candidate-0.10d.dll
  -DCUEXIS_GAMEPLAY_CANDIDATE=ON -P cmake/VerifySharedExports.cmake
  exit=0

Compare-SharedExports.ps1 with the current dump and baseline files
  exit=1; "The property 'Count' cannot be found on this object" at line 151

Invoke-ContractMutation.ps1 -Mode repair -BuildJobs 1
  exit=1; "A parameter cannot be found that matches parameter name 'BuildJobs'"

Get-ChildItem out/review/stage-07-rr/T-08/20261203/mutations -Recurse -File
  (no result files)
```

独立原始记录：`out/review/stage-07-rr/T-08/20261203-independent/gate-and-receipt-check.txt`。

## 结果与证据

| 结论 | 证据（file:line） | 状态 |
| --- | --- | --- |
| 当前 `VerifySharedExports.cmake` 可解析；默认库 109 个导出、候选库当前 282 个导出均通过正例 | `cmake/VerifySharedExports.cmake:56-108,155-208,326-455`；独立 gate 记录 `out/review/stage-07-rr/T-08/20261203-independent/gate-and-receipt-check.txt` | 成立 |
| 当前正例不能替代基线差分；独立 ledger 的 Python 比较为 `symbol_surface_status=pass`、`deliverability_status=partial`，但矩阵实际调用的 PowerShell 比较器在第 151 行失败 | `out/review/stage-07-rr/T-08/20261203/Compare-SharedExports.ps1:26-31,72-78,151`；`out/review/stage-07-rr/T-08/20261203/ledger/exports/export-summary.json` | 部分成立 |
| 三组变异没有实际结果；脚本参数契约不匹配，尚未到达 `missing-export`、`extra-experimental-overload`、`extra-detail-member` 的源码修改或门禁诊断 | `out/review/stage-07-rr/T-08/20261203/Invoke-ContractMutation.ps1:1-8,124-205`；`out/review/stage-07-rr/T-08/20261203/Invoke-T08Matrix.ps1:385-394`；`mutations/` 为空 | 无法核实 |
| F310 安装隔离本身已通过：四配置分别为 26/26/33/36 个头，Playback 头为 10/10/17/17，实验头为 0/0/4/4，私有头为 0/0/0/0；static/shared parity 通过 | `out/review/stage-07-rr/T-08/20261203/ledger/f310-four-install.tsv`；`out/review/stage-07-rr/T-08/20261203/f310-actual/summary.txt` | 成立（仅清单与隔离） |
| `GameplaySettlementAccess` 在默认和候选安装的 `playback_session.hpp` 中出现，实际是 `detail::GameplaySettlementAccess` 的 friend 前置，不是独立安装类型；`abi-default-current-run.log` / `abi-candidate-current-run.log` 的 installed-prefix ABI 回执与源码 friend 锚点共同支持分类，不直接判名称级新增违例 | `out/review/stage-07-rr/T-08/20261203-installed-abi-and-f209-f412/abi-{default,candidate}-current-run.log`；`engine/playback/include/cuexis/playback/playback_session.hpp:46-48,475`；`tests/external/playback_abi_consumer.cpp:41-55` | 分类已补；四配置当前回执未闭合 |
| ABI/layout 已有可直接复用的独立消费者：`PlaybackSession` 和 `PreparedPlayback` 的 pointer-size/alignment/move、`ExecutionFence` 的 4×u64，以及 facade 函数类型和默认参数均静态检查 | `tests/external/playback_abi_consumer.cpp:41-71,73-269`；`cmake/VerifyReferenceHost.cmake:247-309` | 成立（源码覆盖） |
| reference-host 的真实操作失败分支已有独立断言：精确 `playback.session.prepare_failed`、活动内容/帧保留、错误原因 mutation 拒绝、缺项目 load 失败和 `SessionState::Failed` 不参与等待 | `examples/reference_host/tests/verify_operation_failure.cmake:19-141`；`cmake/VerifyReferenceHost.cmake:349-360`；`examples/reference_host/src/host_runner.cpp:292-330`；`examples/reference_host/src/host_runner_command.cpp:146-165` | 成立（源码覆盖） |
| shared Player 驱动已覆盖 Player 与消费者各只导入一个实验 DLL、16 个允许的 `ExecutionHostAccess` 导出，以及 Pause/Resume/Seek/Close；具体覆盖是否当前有效仍取决于稳定后的重跑 | `tests/rpa/run_rr_sdk_execution_host_shared.cmake:29-60,62-79,86-106`；`tests/rpa/rr_sdk_execution_host_shared_tests.cpp:24-149,151-221` | 部分成立（最终回执待补） |
| `gates/candidate-shared-acceptance` 的当前日志 3/3 失败：前两项是 owning typed fixture 不存在，reference-host 项是 `n05b-too-many-commands.cmd` 写入 Permission denied；该配置与其他进程共用 `out/build/candidate-shared-debug/ec`，不能据此判产品失败 | `out/review/stage-07-rr/T-08/20261203/logs/gates-candidate-shared-acceptance.log:5-60`；`out/review/stage-07-rr/T-08/20261203/state.json` 中该 stage `exitCode=8` | 不成立（无效并发回执） |
| 当前 `full/headless-debug` 为 4/1113 失败：包构建中的 `frame_layout_attach.cpp` 找不到 `cuexis/playback/playback_session.hpp`，导致四个 external consumer 测试失败；其中 `add_subdirectory_playback`、`find_package_playback`、`find_package_core` 属于 T-08 默认 static 外部消费者要求 | `out/review/stage-07-rr/T-08/20261203/logs/full-headless-debug.log:1989-1991,2837-2878,3624,3697-3703`；`engine/playback/src/frame_layout_attach.cpp`；`engine/playback/experimental_include/cuexis/playback/experimental/frame_layout.hpp:9` | 不成立（当前矩阵；需稳定重跑） |
| `full/headless-shared-debug` 全量 CTest | `full-headless-shared-debug.log:2245,2321-2324`；原仅 F135 owning Error 断言失败，非 T-08 符号/ABI 项；最终切片已在 Debug shared/static 与 Release static 通过，Release shared 仅通过 owning-copy 地址身份并显式跳过 3 个 no-hook 计数用例；全量回执待重跑 | 部分成立（历史日志） |
| 旧 `build/candidate-shared-debug` 全量构建在 02:03 以 `presentation_materializer.hpp:6` 找不到 `cuexis/runtime/presentation_read.hpp` 退出 2；这不是 T-08 第 45 行指定 target 清单的直接失败，且早于当前 frame-layout 并发修正，不能作为当前产品结论 | `out/review/stage-07-rr/T-08/20261203/logs/build-candidate-shared-debug.log:614-617`；T-08 卡第 45 行 | 历史失效（全量构建） |
| `matrix-completed.txt` 仍写 `phase=Install`；`state.json` 的 `preflight/summary` 仍为 `running`，后续只出现 Gates/Full 的部分状态；当前不存在全矩阵完成回执 | `out/review/stage-07-rr/T-08/20261203/matrix-completed.txt`；`out/review/stage-07-rr/T-08/20261203/state.json`；`out/review/stage-07-rr/T-08/20261203/matrix-state.txt` | 不成立（回执不完整） |

### 必需补证（最小集）

1. 修复或替换 `Compare-SharedExports.ps1` 的空差分处理，在当前两份 dumpbin 与 T-06 基线上成功完成一次 `exports/compare`；Python ledger 的 `symbol_surface_status=pass` 只能作为辅助，不能替代矩阵回执。
2. 让变异入口与矩阵调用契约一致，然后在隔离 snapshot 中实际运行三种模式；每项必须留下 `result.txt`、门禁退出码和精确诊断。预期的现有脚本诊断分别是缺少具名导出、`Additional same-name overloads or members are not allowed`、`exported symbol outside the public allowlist`。恢复源码后的 baseline gate 也必须通过。
3. 串行重跑候选 shared 的三个 acceptance 测试，避免共用 `ec/host`、`ec/a` 和生成 fixture 的并发覆写：`cuexis_gameplay_installed_consumer`、`cuexis_reference_host_staging`、`cuexis_rr_sdk_facade_compat`。这不是新增测试，只是恢复现有卡面回执。
4. 在稳定树上重跑 `rr_sdk_execution_host_shared`，保留 Player/consumer 单 DLL 导入、16 个允许导出和 Pause/Resume/Seek/Close 的最终日志。`advance_retention` 和 proof 正反例可以保留作覆盖，但不应在尚未获准退出协调组时额外升级成 T-08 签收门槛。
5. F310 ledger 已把 `GameplaySettlementAccess` 记为实际 friend 前置，并以同版 ABI/布局和安装消费者验证；后续补完整声明全集、成员/签名/宏分类及四配置当前回执，不能据名称差直接判违例或删头。
6. 修复当前 `frame_layout_attach` 包构建的 include 传播问题，然后在稳定树上重跑 T-08 第 45 行的 target 清单和第 46 行默认 external consumer 过滤器；当前 `full/headless-debug` 的四个 external consumer 失败不能被 01:42/02:15 的旧通过日志覆盖。
7. 所有新回执写入同一最终证据目录后，再更新 `matrix-completed.txt` 与状态终态；不能把 `phase=Install` 或 `preflight/summary=running` 当作矩阵完成。

### 可选加固（不扩张 T-08 门槛）

- 四个 preset 的 `--clean-first` 全量构建和全量 CTest 属于矩阵/T-09 级证据；T-08 卡第 62 行已把 `--fresh` 四配置、全量 CTest 与符号移除变异列为后续补证。它们可以用来发现集成问题，但不能反向扩张本卡的符号、ABI 或退出判据。当前 `full/headless-debug` 的 external consumer 红色仍与 T-08 默认 external 过滤器重叠，必须在稳定后重跑该过滤器；`full/headless-shared-debug` 的 F135 单项已由 [F135 独立回归](2026-12-03-t-08-f135-shared-owning-error.md)修复：四 Debug 与 Release static 有全计数覆盖，Release shared 的 owning copy 有地址分离证据且 no-hook 计数用例显式跳过；仍不作为 T-08 新增门槛。
- 当前 shared host 驱动中的 `advance_retention`、proof 正反例和完整 B5 行为是有价值的加固；在协调组尚未获准退出时，不把其失败写成新的 T-08 通过条件。
- 四个安装 surface probe、`playback_abi_consumer.cpp` 和 `gameplay_facade_consumer.cpp` 已经覆盖足够的具体向量；不需要再建一套常驻 ABI/F310 测试框架或新增目录通配门禁。

## 限制与未做

- worker 的 full phase 已结束，但测试源码在 02:36 继续变化，且本轮快照的工作树和已落盘日志仍在变化；上述“当前”结论绑定到 `2026-12-02T18:30Z` 左右的源码、DLL 和日志状态，最终采用前必须按同一源码快照重跑必需项。
- 本报告没有独立构建、没有运行新的共享 host CTest、没有完成全量 CTest；没有把过期日志中的 pass 当成当前通过。直接 gate 正例只证明当前脚本能读取当前 DLL，不证明差分聚合器或变异负例。
- `gates/candidate-shared-acceptance` 的失败可定位到 fixture/写权限竞争；未把它认定为产品缺陷。`full/headless-debug` 的包构建失败是可复现的当前矩阵红项，但根因位于并发修改的 frame-layout 对象/包构建接线，需由稳定源码重跑后再归因。
- ABI/layout 和 reference-host 失败分支的源码覆盖是现成证据；本报告不把它们冒充为新的最终运行结果。`PlaybackSession`、`PreparedPlayback`、`ExecutionFence` 与 F310 类型/枚举/布局的最终判断，仍以稳定树上的安装前缀消费者执行为准。

## 对登记册与合同的影响

本底稿不修改 `findings.md`、HANDOFF、CURRENT_STATUS 或 T-08 卡；不写入新的 finding 状态。`GameplaySettlementAccess` 的 friend 前置/同版 ABI 分类已回落账本，剩余合同级缺口是完整声明全集和当前四配置消费者回执。导出差分器、变异参数和矩阵状态属于证据工具/回执修复，不改变运行时机合同；A-08/ABI 要求仍由 T-08 卡第 45–52 行和合同第 152、158、169 行约束。本报告采用状态为“部分成立，待最小补证”，不代表 owner 接受 T-08 或阶段完成。
## 账本后续状态（2026-12-03 03:11）

本节只追加账本采样后的时点更新，不替换上文 02:30 左右的独立复核结论：

- 导出比较回执已补：02:46 的 `exports-compare.log` 完成默认/候选差分，默认增删 0，候选 T-08 56 项与 T-10 7 项、移除 0，`unexpected_symbols=0`；早先脚本在空差分上的失败保留为历史。
- 变异回执已补：隔离 snapshot、configure、必需目标构建以及 `missing-export`、`extra-experimental-overload`、`extra-detail-member` 三种负例均被门禁捕获；恢复后的 `isolated-final-export` 与 `isolated-final-host` 通过。
- 当前矩阵仍不是全绿：主树 candidate-shared 02:03 构建日志 C1083；同 dirty tree 的隔离 candidate-shared 必需目标 02:55 通过，只作局部覆盖。`gates/candidate-shared-acceptance` 0/3（fixture/写权限竞争）、`full/headless-debug` 4 个 external consumer 失败继续保留；`full/headless-shared-debug` 的 F135 失败是历史日志，最新 final5 切片已按上述边界补证，但全量 shared 回执仍须重跑。
- F310 四安装表、`GameplaySettlementAccess` 的 actual friend 前置/同版 ABI 分类和六份 current/staging ABI 回执已整理到 `out/review/stage-07-rr/T-08/20261203/ledger/`；完整声明全集、候选 shared 主树/full 消费者和最终冻结仍由 T-08 负责人处置。

## 2026-12-03 04:24 独立增量：F310 全集、变异与当前矩阵边界

本节是当前采用建议，替代前文对 F310、变异和矩阵的未决措辞；前文保留为对应时点的历史记录。

### F310 全集分类

新交付的 `f310-final-classification.md` 及其 TSV 可独立抽查并采用。`f310-full-classification.tsv` 有 1,343 条声明记录，每条都有 `bucket` 和 `group_id`；分组为 G01=9、G02=233、G03=12、G04=166、G05=427、G06=256、G07=150、G08=6、G09=84，记录中没有 `unclassified`、空决定或空退出条件。G08 的六个休眠枚举/字段均归入 `protected-retention/dormant-public-retention`，没有激活新功能或重排布局。G09 的 84 条均为安装头中的 friend、前置或私有状态；`GameplaySettlementAccess` 只以 `detail::` 前置和 friend 出现，没有被误列为独立公共类型。

`f310-full-header-hashes.tsv` 的 `__playback_set__` 与四份安装前缀逐一比对一致：default static `F7C6BF2E...`、default shared `AF25CD14...`、candidate static `34EC26E6...`、candidate shared `15394BB7...`。同一 flavor 的 static/shared 只有 `playback_export.hpp` 哈希不同；宏表中 static 的两个 API 分支为空，shared 为 `__declspec(dllexport)`/`__declspec(dllimport)`，`CUEXIS_PLAYBACK_NO_DEPRECATED` 位于 `#if 0`。21 个内部源码头在四前缀全部缺席，7 个 Core/Content/Audio 依赖单独列为外部合同依赖。

这项证据关闭的是“全集分类、逐项决定、保留动作”，不关闭 F310 的公共退出或最终矩阵；`PlaybackSession`/`PreparedPlayback`/`ExecutionFence`、facade、旧头消费者已有现成正例，可直接复用，不需要新建测试框架。

### 三个变异回执

`missing-export`、`extra-experimental-overload` 和 `extra-detail-member` 的 `result.txt` 均显示预期红、基线恢复绿和 `source_restored=passed`。门禁 `VerifySharedExports.cmake` 的源码哈希在 mutation snapshot、final-freeze 和当前工作树均为 `CA408B8BDEF8F105884601F1839FCF2B001ADCE8D41107EE350EEC3B699E18F8`；三个被变异源文件的当前与 final-freeze 哈希也一致。因此可以接受为“该门禁结构及这三处变异的机械负例成立”，但不能说 mutation snapshot 整体等于 final-freeze，也不能把它当成当前四配置全量矩阵。若最终采用要求由 final-freeze 产出的全量负例回执，再补重跑；否则无需扩张门槛。

### 当前矩阵与可签收范围

2026-12-03 04:18–04:24 的当前 final-freeze 源码已有定向产物：候选 shared 增量构建 `exit=0`；candidate shared boundary/export 6/6 通过；F135 7/7 通过；真实 shared host 1/1 通过；rr-frame 11/11 通过。另有独立直接执行 default/candidate export gate，两个 `exit=0`；独立 shared host 脚本也通过 Player/consumer 单 DLL 导入、内部导出和 Pause/Resume/Seek/Close 行为。上述回执见 `out/review/stage-07-rr/T-08/20261203/final-freeze/logs/gibbs-candidate-shared-*.log`、`gibbs-candidate-shared-real-host.log`、`gibbs-candidate-shared-rr-frame.log` 和 `out/review/stage-07-rr/T-08/20261203/independent-gates/`。

仍不能签收 T-08 全卡或“最终四配置全绿”：`full/headless-debug` 是 overlay 前的 exit=8（4 个 external consumer 失败），`full/headless-shared-debug` 是 overlay 前的 F135 红项，candidate-headless 的 1386/1386 和 candidate-shared 的 1494/1495 都早于 04:02 Gibbs overlay；后者唯一失败是 R3 `host->close()`，隔离连续重跑 3 次通过，证据只能说明 flaky，不能升级为全绿。`configure/headless-debug` 还留有 overlay 前 `running`，且当前没有新的四配置 full receipt。

最小必需补证因此是：以同一最终 source manifest 重跑四配置 configure/build/full CTest，并把 default/candidate export gate、install consumer、ABI/facade 和 shared host 回执绑定到该 manifest。现有 targeted 回执和 ABI/消费者可直接使用；三个 hash 对齐的变异无需为 T-08 再扩一套常驻门禁。当前判定为：F310 分类、导出门禁机械负例、candidate-shared targeted 与 shared host 证据成立；T-08 最终矩阵仍不成立/无法核实，等待新的四配置 full receipt。
### 04:20 后新增源码边界

当前工作树又出现两项 final-freeze 之后的测试源码变化：`tests/rpa/f135_owner_channel_error_tests.cpp` 当前哈希 `6CFB263A...`，final-freeze 为 `C7A2DAC8...`；`tests/rpa/r3_seek_matrix_tests.hpp` 当前哈希 `048B87EA...`，final-freeze 为 `CF624CA0...`。前者增加了 OwnerChannel 跨模块控制断言并已在当前 candidate-shared 定向运行 `40 assertions / 1 test case` 通过；后者只增加 R3 close 失败诊断。因此 04:02 manifest `DC3F13F1...` 的 full 回执不能覆盖当前工作树，最终快照必须重新取 manifest 后重跑受影响的四配置，尤其 candidate-shared full。该变化不是给 T-08 扩张新门槛，而是同一既有 full/filter 要求下的快照失效。