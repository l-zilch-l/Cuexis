# T-10 W4 shared owning settlement unload/rebind independent review

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-10-w4-unload-rebind-independent-review
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

- 独立 bind generation：**成立**。`PlaybackSession::State` 新增 `gameplayBindingGeneration`；成功 `attach` 推进该代际并照旧推进普通 `generation`；普通 `update` 在代际上只推进 `generation`，不触碰 `gameplayBindingGeneration`。settlement buffer 捕获和校验的是前者，因此普通 session mutation 不再使同一 bind 的 buffer 失效。
- 普通更新后 buffer 可复用：**成立**。新 section 先完成一次 advance，再调用真实 `PlaybackSession::update`，同一 buffer 第二次 advance 成功，且 buffer 的 `bindingGeneration` 保持不变。static/shared Debug 均为 10 assertions 通过。
- 相同身份重绑拒绝旧 buffer：**成立**。旧、新 buffer 的 `sessionToken`、`GameplayRunKey`、`preparedIdentity`、`capacity` 完全相同，仅 `bindingGeneration` 不同；旧 buffer 在 preflight 返回 `playback.gameplay.invalid / binding_generation / /buffer`。旧 buffer、新 buffer、新 owner 的 frontier、nextSequence、acceptedThrough、state、fault 和 completed 均保持不变，新 buffer 随后正常完成 advance。static/shared Debug 均为 53 assertions 通过。
- 单 owner：**成立**。`PlaybackSession::State` 仍只有 `std::unique_ptr<judgement::JudgementSession> gameplay`，没有并行 prepared/kernel 字段；`prepareBuffer`、`validateBinding` 和 `advance` 都通过这一 owner。
- 本轮证据边界：**部分成立**。独立复跑覆盖 D: 下 MSVC 18 x64 Debug static/shared 定向构建、static 全 Playback 测试、shared 全 Playback 测试和 shared export surface；没有重跑 T-08 四配置 full fresh matrix，不能据此签收 T-08。
- T-11 源层：**部分成立**。`rr_candidate_schema` 的 277 assertions 已通过，但当前正常 Playback prepare 路由没有 typed source/ChartV5 入口，画幅没有进入 Prepared/commit，A/B 回滚也没有端到端证据。该缺口属于 T-11/T-13 的接入与成品链路，不能据此判定源字段实现错误。

## 范围与方法

读取了 [T-10 卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-10.md)、[T-14 卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-14.md)、[runtime/timing 合同](../../../../stage_plans/completed/stage-07-rr/contracts/runtime-timing.md)、[render/player/writer 合同](../../../../stage_plans/completed/stage-07-rr/contracts/render-player-writer.md)、当前 Playback/Judgement 源码、settlement 测试和历史 W4 回执。

本轮代码切片只修改以下四个文件：

```text
engine/playback/src/playback_session_internal.hpp
engine/playback/src/playback_settlement_internal.hpp
engine/playback/src/playback_session_settlement.cpp
tests/playback/rr_settlement_buffer_tests.cpp
```

`playback_session_internal.hpp` 进入写域是必要的：bind identity 必须落在唯一的 `PlaybackSession::State` 上，才能让 `attach`、`prepareBuffer` 和 `validateBinding` 共享同一 owner，而不建立第二份 kernel 或第二份 prepared。工作树中还存在其他 Playback/Judgement/CMake 改动，未纳入本切片；本轮没有修改它们，也没有进入默认 `out/build`。

独立构建目录：

```text
D:\Cuexis-T11-review-msvc-20261203          STATIC, Debug, MSVC 19.51, Ninja
D:\Cuexis-T11-review-msvc-shared-20261203   SHARED, Debug, MSVC 19.51, Ninja
```

两目录均启用 `CUEXIS_ENABLE_CHART_V5_CANDIDATE=ON`、`CUEXIS_BUILD_TESTS=ON` 和 `CUEXIS_BUILD_DEVELOPER_TOOLS=ON`。命令通过 VS 18 x64 环境运行。

## 执行记录

```text
# builds, exit=0
cmake --build D:\Cuexis-T11-review-msvc-20261203 --target cuexis_playback_tests --parallel 4
cmake --build D:\Cuexis-T11-review-msvc-shared-20261203 --target cuexis_playback_tests --parallel 4

# owning settlement sections, static and shared
cuexis_playback_tests.exe "rr_settlement_buffer"
  --section "an ordinary session update keeps the current binding usable"
  static: 10 assertions passed
  shared: 10 assertions passed

cuexis_playback_tests.exe "rr_settlement_buffer"
  --section "an unload and equal rebind rejects a buffer from the prior binding"
  static: 53 assertions passed
  shared: 53 assertions passed

# full owning settlement test case
cuexis_playback_tests.exe "rr_settlement_buffer"
  static: 734 assertions passed
  shared: 709 assertions passed

# full Playback test executables
cuexis_playback_tests.exe
  static: 196 cases, 36,896 assertions passed
  shared: 187 cases, 185 passed, 2 skipped, 30,233 assertions passed

# CTest registration and shared export surface
ctest -R "^rr_settlement_buffer$"
  static: 1/1 passed
  shared: 1/1 passed
ctest -R "^cuexis_shared_export_surface$"
  shared: 1/1 passed

# source gates
clang-format --dry-run --Werror <four files>
  exit=0
git diff --check -- <four files>
  exit=0
```

执行日志与哈希保存在：

```text
D:\Cuexis-T11-review-msvc-20261203\review-logs\w4-final\
```

主要文件：`static-ordinary-update.log`、`static-equal-rebind.log`、`shared-ordinary-update.log`、`shared-equal-rebind.log`、`static-full-playback.log`、`shared-full-playback.log`、`shared-ctest-export-surface.log`、`exit-codes.txt`、`hashes.txt`、`worktree-state.txt`。

## 结果与证据

| 结论 | 证据（file:line） | 状态 |
| --- | --- | --- |
| bind identity 与普通 generation 分离 | `engine/playback/src/playback_session_internal.hpp:253-261` | 成立 |
| 成功 attach 推进 bind generation，普通 generation 照旧推进 | `engine/playback/src/playback_settlement_internal.hpp:264-270` | 成立 |
| prepareBuffer 捕获 bind generation | `engine/playback/src/playback_session_settlement.cpp:76-80` | 成立 |
| validateBinding 在 kernel/input/slot/result mutation 前比较 bind generation | `engine/playback/src/playback_session_settlement.cpp:130-166` | 成立 |
| 普通 update 推进 `State::generation`，不触碰 bind generation | `engine/playback/src/playback_session.cpp:122-166`；`playback_session_internal.hpp:238-261` | 成立 |
| 普通更新后同一 buffer 可继续 advance | `tests/playback/rr_settlement_buffer_tests.cpp:1289-1315` | 成立 |
| 相同 token/run/prepared/P 的重绑只由 bind generation 区分 | `tests/playback/rr_settlement_buffer_tests.cpp:1317-1362` | 成立 |
| 旧 buffer 拒绝及 preflight 无修改 | `tests/playback/rr_settlement_buffer_tests.cpp:1364-1399` | 成立 |
| 重绑后新 buffer 仍可用 | `tests/playback/rr_settlement_buffer_tests.cpp:1401-1406` | 成立 |
| 单 owner，无第二份 kernel | `engine/playback/src/playback_session_internal.hpp:250-264`；`engine/playback/src/playback_settlement_internal.hpp:200-270` | 成立 |
| static/shared 定向与全 Playback 回归 | `D:\Cuexis-T11-review-msvc-20261203\review-logs\w4-final\` | 成立 |
| shared export surface | `D:\Cuexis-T11-review-msvc-20261203\review-logs\w4-final\shared-ctest-export-surface.log` | 成立 |
| T-08 四配置 full fresh matrix | 本轮未重跑 | 无法核实 |

最终产物绑定：

```text
playback_session_internal.hpp
CE9C27D6CCC0D3483F1A1C93D15834DCAEA997014C2A10DCF272440723C52E1C
playback_settlement_internal.hpp
6E38C89A07FA874881CAE3D0168205D61882937A305E25B20242967F79FF6A5F
playback_session_settlement.cpp
5903A2827741B528891C10B67D865B3654764F74A224303E2CB9F06F18300AA9
rr_settlement_buffer_tests.cpp
37C7A3A13590793E7EC5EC60ACACF864A268012A110C2144E1E3F2C2F2658C99
static cuexis_playback_tests.exe
4337E996132B078ACC2CF02E7DE9701B87573F3E6A7C0A334B7920B1C30817B7
shared cuexis_playback_tests.exe
96F359690666FEF7AFF19D12D24FBE8116D7CECEAA6F5F37D508FA0A7FD3C870
shared cuexis_playback-candidate-0.10d.dll
E98ECDB2103C660DC59B97F57DAEED41EEACF360C595F328B2E74B9F11E867A2
```

证据快照为 `2026-12-03T08:21:37+08:00`，HEAD 为 `0063dfb91f66d981e4db7c66a4f516973412ad92`。工作树处于并发修改状态；任何后续对上述四个文件或 Judgement owner 的改动都会使这些产物哈希失效。

## T-14 生产接缝

T-14 只应调用唯一的 `GameplaySettlementAccess::validateBinding` 和 `GameplaySettlementAccess::advance`，不得在 session-owned v3 路径复制 kernel、prepared、validator 或第二份 settlement 状态。

成功建立 content/run 绑定时，T-14 应调用现有 `attach` 一次：它创建唯一的 `JudgementSession`，准备 run，写入 `state.gameplay`，然后调用 `bumpGameplayBindingGeneration()`。普通 `update`、advance、capture、pause/resume、seek 和合法 Playback mutation 不得调用该函数。

`prepareBuffer` 从 owner 捕获 `gameplayBindingGeneration`。同一 bind 的多个 buffer 共享该代际，普通 mutation 后仍可复用；unload 后再次 attach 即使产生相同 `sessionToken/run/prepared/P`，也会得到新代际，旧 buffer 在 `validateBinding` 的第一段 preflight 即被拒绝，输入、kernel、slots、结果和新 owner frontier 均保持不变。

T-14 接入 `SessionSettlementCommand/Reply`、首个 poll、start/capture/control/Stop 路径时，应保留这一边界，并在自己的实产物上重跑本报告的两个 section。当前 `attach` 是内部测试 seam；生产 v3 prepare/rebind 调用点仍归 T-14 接线，不能用本轮测试通过替代 T-14 端到端签收。

## 限制与未做

T-08 四配置 full fresh matrix 未重跑，本报告不能作为 T-08 最终签收。外部 installed consumer、reference host 和 shared Playback consumer import inspection 未在本轮重跑；历史记录中的 `cuexis_gameplay_installed_consumer` `FileNotFoundError` 与共享 consumer 空 import inspection 仍按原 T-08/宿主责任保留。文档门禁中 `python -B tools/verification/check_docs_facts.py` 与 `python -B tools/verification/gen_docs_map.py --check` 通过；`python -B tools/check_docs.py` 在并发 CMake 改动下仍失败于 target facts 第 24 行，期望 `cuexis_execution_host_support`、实际 `cuexis_cxc_candidate`，该失败不属于本 W4 切片。

工作树包含大量并发改动，且静态构建期间 `engine/judgement/src/advance_kernel.cpp` 发生过一次重建。最新 static/shared 回归均绑定上述哈希；最终采用前应确认工作树快照未再变化，必要时用同一 D: 目录做增量复跑。

T-11 的 `rr_candidate_schema` 已在本轮 D: static 构建中通过（277 assertions），但 `playback_session_prepare.cpp:193-250` 仍只有 CXC candidate 与 legacy/v4 `loadDocumentStage` 两条分支，Playback 源没有 `ChartV5Loader` 或 `normalizedFramings` 调用；`playback_session_internal.hpp:314-316` 也明确注明 source prepare 会留下空 framings，直到 author Chart v5 reader 或库内测试接线附加校验表。`playback_session_prepare.cpp:563` 的 `state_->framings` 来自 `candidate.framings`，当前生产 prepare 没有填充 typed source 的接线；`FrameLayoutAccess::attachFramings` 只在测试中使用。现成覆盖仍可直接复用：`frame_bridge_tests.cpp:73-135` 覆盖 `attachFramings`、拒绝不改旧表和非空表保留，`frame_bridge_tests.cpp:137-160` 覆盖非空表提交后的选幅与投影；`preparation_characterization_tests.cpp:144-166` 与 `playback_candidate_tests.cpp:381-419` 覆盖 prepare 失败保留 active。它们当前覆盖的是测试接线与 legacy/CXC candidate，不是 ChartV5 typed source 到 Prepared/commit 的生产路径，因此 T-11 的源层测试可继续使用，非空画幅选择与 A/B 回滚的端到端证据仍缺。

## 对登记册与合同的影响

本报告不修改产品合同或登记册状态。用户已确认的“合法普通 mutation 后 buffer 可复用；每次 content/run 真正重新绑定才失效”已由当前代码和两个对照 section 覆盖。T-14 接入时若改变 owner 生命周期、prepare 调用点或 token/run 生成方式，应重跑本报告的两个 section 并更新产物哈希。