# T-13 两套候选 Debug 全量测试与安装验证

状态：evidence

更新日期：2026-12-10

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-13-frozen-debug
status: evidence
authority: none
date: 2026-12-10
-->

## 结论

T-13 **部分成立**。两套候选 Debug 的全量 CTest 和同构建安装已取得回执。两套 installed facade、GameplayOnly 生命周期、结算缓冲区及 reference-host staging **成立**。普通 Source JSON 的宿主 profile 准入 **不成立**，登记为 RR-F548。

## 范围与方法

两套构建使用 Windows x64、MSVC、Ninja 和同一源码提交 `e095b49dfa86fc8f6973ddc677a18c787a6019fc`，tree `45ee4c94031859165cd8eed1009d99462ca8d9eb`。两个 detached worktree 分别为 `E:\cx13h` 和 `E:\cx13s`。两条安装测试分别从各自的构建目录安装到新的 prefix。Headless 由 lead 执行，Shared 由 Mill 执行，Socrates 独立核证。

## 执行记录

两个构建目录先在基准 `255715fc` 上配置与构建。Shared 首次在 Playback 测试目标链接阶段中止。诊断重建确认 Player diagnostics 测试目标也无法链接私有 `sampleCompiledClock`。`e095b49d` 为两个候选 shared 测试目标编入其私有实现，测试链接通过。复验显式将 `CUEXIS_IMPLEMENTATION_SHA` 绑定到 `e095b49d`，重新配置后增量构建，两套构建退出码均为 `0`。CMake File API 回执已存在，两边均注册了 `cuexis_rr_playback_isolation`。

```text
pwsh -NoProfile -File tools/with-msvc.ps1 cmake --preset <candidate-preset> -DCUEXIS_IMPLEMENTATION_SHA=<commit>
pwsh -NoProfile -File tools/with-msvc.ps1 cmake --build --preset <candidate-preset>
ctest --test-dir <build-dir> --show-only=json-v1
pwsh -NoProfile -File tools/with-msvc.ps1 ctest --test-dir <build-dir> --no-tests=error --output-on-failure --output-junit <receipt>
```

Headless CTest 使用 `--parallel 4`，Shared 使用 `--verbose`。启动 CTest 前仅清除进程继承的 `GIT_CONFIG_COUNT`、`GIT_CONFIG_KEY_n` 和 `GIT_CONFIG_VALUE_n`。原环境导致版本门禁的四个临时 Git 用例出错，清除进程覆盖后该门禁通过。逐步命令、时间和退出码见 `E:\cx13-evidence\headless-frozen\steps.txt` 与 `E:\cx13-evidence\shared-frozen\01-steps.log`。

## 结果与证据

| 结论 | 证据 | 状态 |
| --- | --- | --- |
| `candidate-headless-debug` 全量 CTest | `1,531` 注册，`1,528` 通过、`1` 失败、`2` 跳过，退出 `8`。`E:\cx13-evidence\headless-frozen\full-ctest.xml` | 不成立 |
| `candidate-shared-debug` 全量 CTest | `1,676` 注册，`1,668` 通过、`1` 失败、`7` 跳过，退出 `8`。`E:\cx13-evidence\shared-frozen\05-ctest.junit.xml` | 不成立 |
| Static installed facade | 新 prefix `E:\cx13h\out\build\candidate-headless-debug\s7a78-installed\6e70f33be84f\prefix`。GameplayOnly 生命周期、非空结算和 14 进程 installed Gameplay host matrix 均通过。构建和安装目录的 Playback archive 哈希一致。`E:\cx13-evidence\headless-frozen\LastTest-full.log` | 成立 |
| Shared installed facade | 新 prefix `E:\cx13s\out\build\candidate-shared-debug\s7a78-installed\8a424275bd8a\prefix`。同构建 Playback DLL 哈希一致。GameplayOnly、结算和 14 进程 host matrix 均通过，私有 `GameplaySettlementAccess::prepareBuffer` 按预期拒绝链接。`E:\cx13-evidence\shared-frozen\05-ctest-verbose.log` | 成立 |
| 两套 `cuexis_reference_host_staging` | 各自使用本构建的 staging prefix，41 项命令向量、CLI → Packed → CXC → Playback 及 SDK minor 拒绝均通过。对应全量日志可按用例名定位。 | 成立 |
| 普通 Source JSON profile 准入 | `rr_cxc_gameplay_normal_entry_tokens` 的两种 profile mismatch × CXC 内存、CXC 文件、Project 共六个分支仍返回成功，Packed 与 Graph 的十二个对应分支拒绝。Headless 日志记录 226 条断言、6 条失败。 | 不成立 |

Headless 的两个跳过来自目录符号链接不可用及未设置 `CUEXIS_S2_CARRIER_DIR`。Shared 另有两个 DLL 私有解析探针与三个可执行文件分配器注入用例按自身条件跳过。两份 JUnit 的用例名与各自的注册清单一致。

## 限制与未做

本次范围是本机 Windows 候选 Debug。历史 A/C 定向记录与 B 组前缀/ABI/export 证据仍按原提交引用。R5、真实设备、hosted/WSL、候选 Release 与阶段接受继续按 T-13 任务卡推进。修订后还需在同一新冻结提交重跑定向门禁和两套全量 CTest。

## 对登记册与合同的影响

[RR-F548](../../../../stage_plans/completed/stage-07-rr/findings.md#52-t-13-普通源入口的-profile-准入2026-12-10) 已核实且开放。[成品合同](../../../../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md#身份终结) 要求宿主声明与成品匹配。普通 `t4-k4.v1` 的现有成品 `beat-us.v1` 拼写由实测向量确认，具体映射待 owner 裁定。
