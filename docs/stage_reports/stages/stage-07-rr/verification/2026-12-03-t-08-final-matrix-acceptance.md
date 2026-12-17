# T-08 最终 full CTest 矩阵验收与 F310 展示

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-08-final-matrix-acceptance
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

- T-08 最终四配置 full CTest 执行：**成立**。受验对象是 Windows MSVC Debug 下的冻结 source/head `ef9793d78f293b95f7ee0a681e3adcce898d5f22`；四份原始日志均 `exit=0`，合计 5,106 项，5,092 项非跳过通过、14 项跳过、0 项失败。
- 冻结 source/head 与最终 matrix-state 的 manifest 对齐：**成立**；把每份 raw log 单独当作 manifest 自证：**不成立**。两份 candidate full 的 state 已记录最终 manifest `1847E8637D9274175A9B7D1BC9B8FEB16A275C0C7D0B8934EEBF25F505EB9C2B`；两份 default full 的该字段是在测试完成后从旧 manifest 回绑，raw log 本身只嵌入冻结 source 和 head。最终同源判断依赖 source manifest、FREEZE_SIGNAL、matrix-state 与回绑 audit 的组合证据。
- 14 个跳过结果的分类：**成立**，但跳过不等于通过。四个配置各有 1 个 Windows 目录 symlink 环境跳过；两个 shared 配置另各有两个 test-only parse probe 跳过和三个 allocator 注入拓扑跳过。对应的 parse/allocator 用例在 static 配置实际执行。
- F310 最终展示：**分类与兼容保留成立，公共退出和删除未成立**。final-freeze 四安装面的完整 AST 共 1,381 行，桶为 `migrated=9`、`protected-retention=1,280`、`internal=92`、`unclassified=0`；G08 为 2 项 active-public-retention 与 4 项 dormant-public-retention，G09 为 92 项 internal-boundary-retained。
- T-08 卡总体：**部分成立**。本次 full CTest 执行层、四安装消费者、导出检查和 F310 分类/兼容保留已有冻结证据；F306/F405/F510 的公共退出、实际过渡发布、稳定替代及其他卡内退出项仍按原合同开放，不能由测试全绿替代。

## 范围与方法

本次只读审计已产生的 T-08 final-freeze 证据，没有重新 configure、build、install 或运行产品测试，也没有修改 T-10/T-14 在途源码。原始结果执行于 2026-12-02 UTC，报告于 2026-12-03 归档。

受验源为冻结 head `ef9793d78f293b95f7ee0a681e3adcce898d5f22` 加 `r3-close-gibbs` overlay；`final-freeze/source/source-manifest.tsv` 的 SHA-256 重算为 `1847E8637D9274175A9B7D1BC9B8FEB16A275C0C7D0B8934EEBF25F505EB9C2B`，与 `FREEZE_SIGNAL.json`、`matrix-state.json` 和 `matrix-state.txt` 一致。当前工作树 HEAD 已包含后续文档 checkpoint，且存在 T-10/T-14 未提交改动，因此下列结果仅绑定该冻结 manifest，不外推到当前 dirty tree。

证据位于 `out/review/stage-07-rr/T-08/20261203/final-freeze/`。该目录不随独立 checkout 提供；可随 repo 取用的计数、跳过项、时间、manifest 与原始日志哈希见[最终矩阵摘要](../evidence/t-08/2026-12-03/final-matrix-summary.txt)。任务卡和判据见 [T-08](../../../../stage_plans/completed/stage-07-rr/tasks/T-08.md) 与 [RR-4 逐符号兼容迁移](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md#rr-4-逐符号兼容迁移)。

## 执行记录

```text
T08-FROZEN head=ef9793d78f293b95f7ee0a681e3adcce898d5f22
manifest=1847E8637D9274175A9B7D1BC9B8FEB16A275C0C7D0B8934EEBF25F505EB9C2B

tools/with-msvc.ps1 ctest --test-dir <final-freeze-build>/<preset> --no-tests=error --output-on-failure --parallel 4

candidate-headless-debug  total=1388 pass=1387 skip=1 fail=0 exit=0
candidate-shared-debug    total=1496 pass=1490 skip=6 fail=0 exit=0
headless-debug            total=1113 pass=1112 skip=1 fail=0 exit=0
headless-shared-debug     total=1109 pass=1103 skip=6 fail=0 exit=0
aggregate                 total=5106 pass=5092 skip=14 fail=0
```

四份 CTest 汇总均为 `100% tests passed, 0 tests failed`。本报告把 CTest 的 `Skipped` 单独计为非通过执行，不计入 5,092 个通过项。

## 结果与证据

### 四配置 full 结果

| 配置 | 总数 | 非跳过通过 | 跳过 | 失败 | 退出码 | 测试耗时 | 原始日志 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| candidate-headless-debug | 1,388 | 1,387 | 1 | 0 | 0 | 714.703 s | `final-freeze/logs/full-candidate-headless-debug.log` |
| candidate-shared-debug | 1,496 | 1,490 | 6 | 0 | 0 | 985.884 s | `final-freeze/logs/full-candidate-shared-debug.log` |
| headless-debug | 1,113 | 1,112 | 1 | 0 | 0 | 437.959 s | `final-freeze/logs/full-headless-debug.log` |
| headless-shared-debug | 1,109 | 1,103 | 6 | 0 | 0 | 477.948 s | `final-freeze/logs/full-headless-shared-debug.log` |
| **合计** | **5,106** | **5,092** | **14** | **0** | **0** | — | 四份均以 `exit=0` 结束 |

原始日志只记录冻结 source、head 和命令，没有嵌入 manifest hash。本次重新计算的四份日志 SHA-256 如下，供独立核对日志未被替换：

| 配置 | 原始日志 SHA-256 |
| --- | --- |
| candidate-headless-debug | `CEC4E72A1F4084F9E0B844EC77E43554AB33CEC063B1F188C3EB3F3AFBA933E4` |
| candidate-shared-debug | `D6F39BCBCE3E25B40388430688221C4620614A61F91DA9C5C2C294764A16CBC9` |
| headless-debug | `BC60DBC1BD748225B94D84A73FD5235576BB862C158AAEFA61F9DE25F8557A94` |
| headless-shared-debug | `FCE33075CAFCC59DCCF65E5E50810F4BABB72D28CD879753B85EADBD8B0D9B0A` |

### 14 个跳过结果

原因键：

- `S`：Windows 环境不能创建目录 symlink，测试按设计调用 `SKIP`；依据 `tests/filesystem/secure_file_tests.cpp:182-192`（冻结 head）。
- `P`：test-only parse counter 属于各 shared DLL，测试 executable 看不到该 probe；依据 `tests/playback/preparation_characterization_tests.cpp:650-679` 与 `tests/playback/CMakeLists.txt:151-160`（冻结 head）。
- `A`：executable 的 allocator 注入不能拦截 shared Playback DLL 内分配；依据 `tests/playback/playback_allocation_tests.cpp:341-347`、`tests/pd/post_install_extraction_tests.hpp:5-8,33-36` 与 `tests/playback/CMakeLists.txt:157-160`（冻结 head）。

| # | 配置 | 跳过项 | 原因 |
| ---: | --- | --- | --- |
| 1 | candidate-headless-debug | Secure file rejects physical containment escapes through symlinks | S |
| 2 | candidate-shared-debug | Secure file rejects physical containment escapes through symlinks | S |
| 3 | candidate-shared-debug | Playback legacy prepare reuses the initial Chart parse | P |
| 4 | candidate-shared-debug | Playback v4 prepare reuses the initial Chart parse | P |
| 5 | candidate-shared-debug | PB-08 owning-copy queries contain allocation failures at the Playback boundary | A |
| 6 | candidate-shared-debug | PD3a extraction failure after install preserves committed state and override lifetime | A |
| 7 | candidate-shared-debug | PD3b materializer allocation failure retains the public extraction error boundary | A |
| 8 | headless-debug | Secure file rejects physical containment escapes through symlinks | S |
| 9 | headless-shared-debug | Secure file rejects physical containment escapes through symlinks | S |
| 10 | headless-shared-debug | Playback legacy prepare reuses the initial Chart parse | P |
| 11 | headless-shared-debug | Playback v4 prepare reuses the initial Chart parse | P |
| 12 | headless-shared-debug | PB-08 owning-copy queries contain allocation failures at the Playback boundary | A |
| 13 | headless-shared-debug | PD3a extraction failure after install preserves committed state and override lifetime | A |
| 14 | headless-shared-debug | PD3b materializer allocation failure retains the public extraction error boundary | A |

计数为：symlink 4、parse probe 4、allocator 拓扑 6。两个 static 配置除 symlink 外没有跳过，说明 `P`/`A` 对应用例在 static 配置实际执行；这些 shared 跳过仍限制 shared 动态覆盖，不能改写成 14/14 都通过。

### manifest 同源与两个 default 的事后回绑

| full stage | 开始 UTC | 测试完成 UTC | state 原值 | 最终 state | 处理 |
| --- | --- | --- | --- | --- | --- |
| candidate-headless-debug | 2026-12-02T21:44:38Z | 2026-12-02T21:56:33Z | `1847E863...C9C2B` | `1847E863...C9C2B` | 无回绑 |
| candidate-shared-debug | 2026-12-02T21:22:28Z | 2026-12-02T21:38:54Z | `1847E863...C9C2B` | `1847E863...C9C2B` | 无回绑 |
| headless-debug | 2026-12-02T22:00:10Z | 2026-12-02T22:07:28Z | `DC3F13F1...274D9E` | `1847E863...C9C2B` | 2026-12-02T22:24:22Z 事后回绑 |
| headless-shared-debug | 2026-12-02T22:10:55Z | 2026-12-02T22:18:53Z | `DC3F13F1...274D9E` | `1847E863...C9C2B` | 2026-12-02T22:24:22Z 事后回绑 |

冻结 source overlay 的应用时间为 `2026-12-02T20:59:47Z`。两个 default full 都在该时间之后启动，raw log 头均指向 `final-freeze/source` 和同一 head。`matrix-state-manifest-rebind-audit.txt` 记录了 13 个阶段从旧 manifest 回绑；其中包含两个 default full 行，候选 full 行未回绑。备份 `matrix-state.before-manifest-rebind.20261202T222422322Z.json` 保留旧值。

组合证据支持“两个 default full 实际在最终冻结源上执行、最终状态再统一指向最终 manifest”，但不支持更强的“raw log 在启动时自带最终 manifest 的密码学自证”。这是本节保留的唯一 manifest 不确定性。

### T-08 关联直接回执

`final-freeze/T-08-direct-receipts.txt` 记录同一冻结 manifest 的补充结果：四安装表面 4/4 passed，直接 `find_package` consumers 4/4 configure+build+run passed，默认/候选精确导出与 dumpbin compare 均 `exit=0`（默认 current 109、候选 current 282；T-08 新增 56、后续准许 T-10 新增 7，未解释导出 0）；object/GL 的 static/shared target facts 为同一哈希 `94A756F90B002CE60DDF31BAD7208EFFE217EA148430D529AA563650EAFAF8AA`，架构与 `rr_frame_` 定向检查通过，显式 GL skip 为 `exit=4`、setup failure 为 `exit=42`。这些回执支持 T-08 的安装、导出、宿主和定向门禁，但不能替代 F306/F405/F510 的公共退出证据。

### F310 最终展示

最终展示优先使用 `final-freeze/install/*` 的实际安装头。四配置数字如下：

| 配置 | 总安装头 | Playback 头 | 顶层 Playback 名称索引 | full AST scope |
| --- | ---: | ---: | ---: | ---: |
| default static（headless-debug） | 26 | 10 | 94 | 602 |
| default shared（headless-shared-debug） | 26 | 10 | 94 | 602 |
| candidate static（candidate-headless-debug） | 33 | 17 | 207 | 1,381 |
| candidate shared（candidate-shared-debug） | 36 | 17 | 207 | 1,381 |

`94/207` 是名称级索引，不能替代 full AST 的 `602/1,381`。full AST 的 1,381 行按桶分为 `migrated=9`、`protected-retention=1,280`、`internal=92`，`unclassified=0`。AST 修正新增 38 行 `CXXConstructor=32`、`CXXDestructor=6`、`CXXConversion=0`；旧 1,343 行全部保留，删除 0。

F310 的可展示结论为：分类与兼容保留成立。四配置显式节点覆盖为 default static `690=602+88`、default shared `696=602+94`、candidate static `1,579=1,381+198`、candidate shared `1,592=1,381+211`。G08 共 6 行：`active-public-retention=2`、`dormant-public-retention=4`；两项 active 为 `builtInRendererProfileVersion` 与 `SessionState::Failed`，后者只有 reference-host/external consumer 引用，不构成新的可达运行状态；四项 dormant 为 `ShaderStage`、`ShaderStage::Vertex`、`ShaderStage::Fragment` 与 `shaderGlslEs300`。G09 共 92 行 `internal-boundary-retained`。`GameplaySettlementAccess` 只作为 `detail` friend 前置出现，不是独立公共类型。

`final-freeze/f310-actual/summary.txt` 的 `new_declaration_names_vs_20261124=202` 是名称级比较，不是 202 个未批准新增。可审计差分是 14 个 T-10 `experimental/gameplay.hpp` 声明加 `GameplaySettlementAccess` friend 前置；static/shared parity 与 private-header absence 均 passed，未发现未知新增违例。

早期 ledger 中把安装前缀写成 `out/build/*/ec/host/prefix`，并称“尚无四配置 full 新日志”的文字属于历史展示。本次最终展示改用同一冻结快照的 `final-freeze/install/*` 与四份 full 日志；两者不混写。full CTest 变绿只关闭测试执行层，不关闭公共退役、删除、D-19 过渡发布、稳定替代或独立消费者退出。

### 最终阶段报告可用摘要

> T-08 在 Windows MSVC Debug 的冻结 source/head 上完成四配置 full CTest：5,106 项中 5,092 通过、14 跳过、0 失败，四份日志均 `exit=0`。两个 default full 的最终 manifest 是测试后回绑，raw log 只自证冻结 source/head，最终同源结论依赖状态、manifest 与 audit 的组合证据。F310 以 final-freeze 四安装面和 1,381 行 full AST 支撑 9 migrated / 1,280 protected-retention / 92 internal 的分类与兼容保留；公共退出和 T-08 其他发布证据仍开放。

### 2026-12-03 R3/B3 overlay 定向附注

Kuhn 已复核 Gibbs 的本地提交 `b0a0c7d81583f57cfcb5785c8510055be885a1eb`：据 owner 转述的独立回执，同一哈希上一个 R3 注册项重复执行三次，各 12,459 assertions，唯一 lifecycle 为 close accepted/retired/confirmed 各 1、owners exited、control sequence 前进一次；B3 为 108 assertions；独立定向复核 2/2。该提交是在 clean snapshot `cb833dee` 上只叠加 `tests/rpa/r3_seek_matrix_tests.hpp` 与 `tests/rpa/rpa_b3_checkpoint_tests.cpp`，属于新增 overlay 的定向证据。

上述结果不替换前文的四配置 full：旧 full 仍是 `ef9793d` 加 `r3-close-gibbs` overlay 的 5,106 项、5,092 通过、14 跳过、0 失败回执，本附注没有重跑该 full，也没有把 R3/B3 定向结果升级为更广矩阵或 T-08 卡级完成。可随 repo 取用的摘要见[`r3-b3-overlay-summary.txt`](../evidence/t-08/2026-12-03/r3-b3-overlay-summary.txt)。

## 限制与未做

- 四配置均为 Windows MSVC Debug；没有用本矩阵证明 Linux、GCC、Clang、Release、设备、hosted、GPU 或性能结果。
- 14 个跳过结果没有执行；其中 4 个 symlink 用例受 Windows 环境限制，4 个 shared parse-probe 和 6 个 shared allocator 用例受测试拓扑限制。static 执行不自动证明 shared 动态行为。
- 两份 default full 的 manifest 字段不是原始日志内嵌值，而是测试完成后回绑；若独立验收要求日志启动时即绑定最终 manifest，本组证据只能提供事后组合证明，不能提供该更强保证。
- 当前工作树有 T-10/T-14 未提交改动，HEAD 也不是受验 `ef9793d`；不能把本报告外推为当前 dirty tree 或后续 T-10/T-14 改动已通过。
- `out/review/.../final-freeze` 不随独立 checkout 提供；repo 内摘要保留计数、时间、哈希和边界，但完整 raw log 仍需从当前工作树读取或另行导出。
- T-08 卡没有因本报告改为 completed；F306/F405/F510 的公共退出、实际过渡发布、稳定替代、独立消费者退出和卡内其他停止条件仍未由 full CTest 或 F310 分类关闭。

## 对登记册与合同的影响

无登记册状态变更，无合同文本变更，也没有代 owner 接受例外。F310 只修正最终展示口径并保留历史 ledger；F306/F405/F510 的原处置和公共退出约束继续有效。本报告和[最终矩阵摘要](../evidence/t-08/2026-12-03/final-matrix-summary.txt)只作为最终阶段报告的 T-08 证据输入。
