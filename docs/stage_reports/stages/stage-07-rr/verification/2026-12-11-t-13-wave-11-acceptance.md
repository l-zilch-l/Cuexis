# T-13 波次 11 双 Debug 全量、安装与定向验收

状态：evidence

更新日期：2026-12-11

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-13-wave-11-acceptance
status: evidence
authority: none
date: 2026-12-11
-->

## 结论

- **成立**。Shared（`candidate-shared-debug`）全量矩阵注册 1,689，实际执行通过 1,682，失败 0，跳过 7，退出 0；CTest 汇总为 `100% tests passed, 0 tests failed out of 1689`。7 个跳过均为运行期 `SKIP_RETURN_CODE=4`，集合与 2026-12-10 基线一致。
- **成立**。Headless（`candidate-headless-debug`）全量矩阵注册 1,541，实际执行通过 1,539，失败 0，跳过 2，退出 0；CTest 汇总为 `100% tests passed, 0 tests failed out of 1541`。跳过为 Secure file symlink 与 `s2_carrier_generate`，同为运行期 `SKIP_RETURN_CODE=4`。
- **成立**。同构建安装：Shared 构建树与安装前缀的 `cuexis_playback-candidate-0.10d.dll` 同为 SHA256 `DC764EC32AC261411B83F44CAA1BB33E18F2E303942DAAA1409BDC0998AA8581`；Headless 安装绑定 `cuexis_playback-candidate.lib` 为 SHA256 `17932C82F0DB34C553116E3208AA92715E1FCFCE8D85D0521AB5694D44663E2E`。包运行回执两套一致：`14 real processes (12 installed Host + 2 assembler)`，`expected 41, completed 41, passed 41`。
- **成立**。PA-06 独立消费者在新建 `E:/cx13pa06-w11` 配置、构建、CTest 均退出 0，21/21 通过；测试名 `rr_gameplay_compiled_reader`；closure 为 `9 objects, 9 sources/visitors; retained map symbols=['semanticDiff']`；JUnit 无 assertions 属性，断言数 N/A。
- **成立**。R5 定向在 Shared 上 20/20 通过、0 失败、退出 0；19 个由 `-R` 命中，`cuexis_gameplay_player_fixture` 由 CTest fixture 自动加入；15 个断言用例合计 1,889 条 Catch2 断言，5 个进程/脚本用例无断言。
- **部分成立**。T-13 卡级仍为 active／部分成立：候选 Debug 双配置全量、同构建安装、PA-06 与 R5 定向已闭；hosted/WSL、candidate Release、真实设备与卡级接受仍待 owner。RR-F549、RR-F550 处置更新为已修，见[对登记册与合同的影响](#对登记册与合同的影响)。

## 范围与方法

受验产品为 `336d85323d139a6d10ed29a372a6970417f1922c`，tree `875afb6c4d6dc833319cb58abe53122af87a1771`，版本构建 `26.12.11-1`，SDK `0.10.0`。两棵工作树 `E:\cx13close`（preset `candidate-shared-debug`）与 `E:\cx13h`（preset `candidate-headless-debug`）HEAD/tree 同上，tracked 干净。证据根为 `E:/cx13-evidence/wave11-closeout/acceptance-shared-20261211/` 与 `E:/cx13-evidence/wave11-closeout/acceptance-headless-20261211/`，含 `summary.json`、`ctest.junit.xml`、`ctest.log`、`LastTest.log`、`install-binding.json`、`package-execution.json`、`binaries.json`、`steps.log` 及子目录 `r5-targeted/`、`pa06/`。

本批按 `E:/cx13-evidence/wave11-closeout/run-t13-matrix.ps1`（SHA256 `5997BF6402F434D11F95899DDA9224B5A52061A982E8786CCC70899F24ACA389`）以 `-Action Test` 执行：先复算源码 SHA 与 tracked 状态，再做 `--show-only=json-v1` 注册，随后跑全量 CTest（`--parallel 4 --verbose --output-on-failure --output-junit`），最后从 `LastTest.log` 抽取包运行回执并核对安装绑定。`-Action Test` 不重建，构建来自 2026-12-11 09:36–09:37 对同一 SHA 的 prepare（`E:/cx13-evidence/wave11-closeout/pause-shared/steps.log`、`pause-headless/steps.log`，configure/build 均退出 0）。两处 prepare 的 `binaries.json` 与本轮 acceptance 的 `binaries.json` 全部一致（Shared 7/7、Headless 4/4）。

PA-06 使用 `E:/cx13h` 源树中的独立消费者工程 `tests/consumers/gameplay-compiled-reader`，在新建目录单独配置、构建并运行。R5 定向使用 Shared 构建目录的具名 `-R` 选择器，CTest 按 fixture 依赖自动加入玩家夹具。

验收命令、计数与哈希由本轮验收会话执行并归档；本报告作者只读核对 `summary.json`、`ctest.junit.xml`、`ctest.log`、`LastTest.log`、`install-binding.json`、`package-execution.json`、`binaries.json` 与各 `steps.log`，未重新运行产品构建或测试。

## 执行记录

```text
# 构建来源（prepare，2026-12-11；验收前构建，非本轮重建）
09:36:09–09:36:22  E:/cx13close  cmake --preset candidate-shared-debug -DCUEXIS_IMPLEMENTATION_SHA=336d85323d139a6d10ed29a372a6970417f1922c
                    exit 0
09:36:22–09:36:49  E:/cx13close  cmake --build --preset candidate-shared-debug --parallel 5
                    exit 0
09:36:09–09:36:27  E:/cx13h      cmake --preset candidate-headless-debug -DCUEXIS_IMPLEMENTATION_SHA=336d85323d139a6d10ed29a372a6970417f1922c
                    exit 0
09:36:27–09:37:05  E:/cx13h      cmake --build --preset candidate-headless-debug --parallel 4
                    exit 0

# Shared 全量矩阵（-Action Test，不重建）
19:07:22  source=E:/cx13close sha=336d85323d139a6d10ed29a372a6970417f1922c tree=875afb6c4d6dc833319cb58abe53122af87a1771 tracked_clean=true
19:07:22  ctest --test-dir E:\cx13close\out\build\candidate-shared-debug --no-tests=error --show-only=json-v1
          exit 0，registered=1689
19:07:30–19:30:58  ctest --test-dir E:\cx13close\out\build\candidate-shared-debug --no-tests=error --parallel 4 --verbose --output-on-failure --output-junit E:\cx13-evidence\wave11-closeout\acceptance-shared-20261211\ctest.junit.xml
          exit 0，100% tests passed, 0 tests failed out of 1689
19:30:59  source=E:/cx13close sha/tree 同上 tracked_clean=true

# Headless 全量矩阵（-Action Test，不重建）
19:07:45  source=E:/cx13h sha=336d85323d139a6d10ed29a372a6970417f1922c tree=875afb6c4d6dc833319cb58abe53122af87a1771 tracked_clean=true
19:07:45  ctest --test-dir E:\cx13h\out\build\candidate-headless-debug --no-tests=error --show-only=json-v1
          exit 0，registered=1541
19:07:53–19:31:51  ctest --test-dir E:\cx13h\out\build\candidate-headless-debug --no-tests=error --parallel 4 --verbose --output-on-failure --output-junit E:\cx13-evidence\wave11-closeout\acceptance-headless-20261211\ctest.junit.xml
          exit 0，100% tests passed, 0 tests failed out of 1541
19:31:51  source=E:/cx13h sha/tree 同上 tracked_clean=true

# 同构建安装与包运行（由全量矩阵内的 installed consumer / reference host 用例执行）
Shared    install_prefix=E:\cx13close\out\build\candidate-shared-debug/s7a78-installed/27092641f68e/prefix  nonce=27092641f68e
Headless  install_prefix=E:\cx13h\out\build\candidate-headless-debug/s7a78-installed/eca48b28b6e4/prefix  nonce=eca48b28b6e4
Shared/Headless  package-execution：14 real processes (12 installed Host + 2 assembler)
                 expected 41, completed 41, passed 41

# PA-06 独立消费者
19:32:06–19:32:16  cmake -S tests/consumers/gameplay-compiled-reader -B E:\cx13pa06-w11 -G Ninja -C E:\cx13-evidence\wave11-closeout\acceptance-headless-20261211\pa06\initial-cache.cmake
                   exit 0
19:32:16–19:33:26  cmake --build E:\cx13pa06-w11 --parallel 3
                   exit 0
19:33:30  ctest --test-dir E:\cx13pa06-w11 -N --no-tests=error
          exit 0，21 tests
19:33:30–19:33:56  ctest --test-dir E:\cx13pa06-w11 --no-tests=error --verbose --output-on-failure --output-junit E:\cx13-evidence\wave11-closeout\acceptance-headless-20261211\pa06/ctest.junit.xml
          exit 0，100% tests passed, 0 tests failed out of 21
19:33:56  source=E:/cx13h sha/tree 同上 tracked_clean=true

# R5 定向（Shared）
19:31:19–19:31:24  ctest --test-dir E:\cx13close\out\build\candidate-shared-debug --no-tests=error -R "^(ordinary Player (discards changed physical layout|stops before formal submit)|worker Player (rechecks late physical resize|retires empty priming)|T-06 host |T-06 retained |rr_frame_diagnostics$|rr_borrowed_gl_owner_probe$|rr_frame_layout(_gl_bridge|_shared)?$|rr_player_realtime_positive_)" -N
                   exit 0，20 tests
19:31:24–19:31:43  ctest --test-dir E:\cx13close\out\build\candidate-shared-debug --no-tests=error -R "^(ordinary Player (discards changed physical layout|stops before formal submit)|worker Player (rechecks late physical resize|retires empty priming)|T-06 host |T-06 retained |rr_frame_diagnostics$|rr_borrowed_gl_owner_probe$|rr_frame_layout(_gl_bridge|_shared)?$|rr_player_realtime_positive_)" --parallel 1 --verbose --output-on-failure --output-junit E:\cx13-evidence\wave11-closeout\acceptance-shared-20261211\r5-targeted\ctest.junit.xml
                   exit 0，20/20 passed
19:31:43  source=E:/cx13close sha/tree 同上 tracked_clean=true
```

## 结果与证据

### 全量矩阵

| 配置 | 注册 | reported | 实际执行通过¹ | 失败 | 跳过 | 退出码 | CTest 汇总 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `candidate-shared-debug` | 1,689 | 1,689 | 1,682 | 0 | 7 | 0 | `100% tests passed, 0 tests failed out of 1689` |
| `candidate-headless-debug` | 1,541 | 1,541 | 1,539 | 0 | 2 | 0 | `100% tests passed, 0 tests failed out of 1541` |

¹ `summary.json` 的 `passed` 统计 JUnit 中 `status=run` 且无 failure 的条目，即实际执行通过；CTest 的 `100% ... out of N` 分母含 skipped。两数口径不同。注册与 reported 按同名用例出现次数计入。

注册数相对 2026-12-10 基线增加：Shared 1,679→1,689（+10），Headless 1,534→1,541（+7），来自波次 11 新增与翻转的回归用例；两套均 0 失败。

跳过项（均运行期 `SKIP_RETURN_CODE=4`，集合与 2026-12-10 基线一致）：

| 配置 | 跳过项 |
| --- | --- |
| Shared | Secure file rejects physical containment escapes through symlinks、`s2_carrier_generate`、Playback legacy prepare reuses the initial Chart parse、Playback v4 prepare reuses the initial Chart parse、PD3a extraction failure after install preserves committed state and override lifetime、PD3b materializer allocation failure retains the public extraction error boundary、PB-08 owning-copy queries contain allocation failures at the Playback boundary |
| Headless | Secure file rejects physical containment escapes through symlinks、`s2_carrier_generate` |

JUnit 中 6 组同名用例各出现 2 次（5 组 CLK-01、1 组 CLK-03；Headless 无同名重复），按出现次数计入上表注册与 reported。

### 安装与包运行

| 配置 | 安装前缀 nonce | 构建产物 | 安装件 | SHA256 | 退出码 |
| --- | --- | --- | --- | --- | ---: |
| Shared | `27092641f68e` | `...\candidate-shared-debug\bin\cuexis_playback-candidate-0.10d.dll` | `...\prefix\bin\cuexis_playback-candidate-0.10d.dll` | `DC764EC32AC261411B83F44CAA1BB33E18F2E303942DAAA1409BDC0998AA8581` | 0 |
| Headless | `eca48b28b6e4` | `...\candidate-headless-debug\lib\cuexis_playback-candidate.lib` | `...\prefix\lib\cuexis_playback-candidate.lib` | `17932C82F0DB34C553116E3208AA92715E1FCFCE8D85D0521AB5694D44663E2E` | 0 |

包运行行由 `LastTest.log` 抽取，保存于 `package-execution.json`：

| 配置 | 行号 | 内容 |
| --- | --- | --- |
| Shared | 36,171 / 36,511 | `14 real processes (12 installed Host + 2 assembler)`；`expected 41, completed 41, passed 41` |
| Headless | 30,931（Reference host command cases 行）/ 33,013（安装矩阵 real processes 行） | 两行分别为 `expected 41, completed 41, passed 41` 与 `14 real processes (12 installed Host + 2 assembler)` |

### PA-06 独立消费者

| 项目 | 结果 |
| --- | --- |
| 配置 / 构建 / CTest 退出码 | 0 / 0 / 0 |
| CTest | 21 registered，21/21 passed，`100% tests passed, 0 tests failed out of 21` |
| 直读用例 | `rr_gameplay_compiled_reader`（Capsule5 与 Graph2 两载体，释放输入后读取） |
| 闭包 | `9 objects, 9 sources/visitors; retained map symbols=['semanticDiff']` |
| 断言数 | N/A（JUnit 无 assertions 属性） |
| 消费者二进制 | `rr_gameplay_compiled_reader.exe` SHA256 `F0B3B70E5F1BB389EBF09E25EE0C1FC8B042FF05F181DB107EAD1A431110CD39` |

### R5 定向

| 项目 | 结果 |
| --- | --- |
| CTest | 20 registered，20/20 passed，0 失败，退出 0，总耗时 15.44 s |
| 选择方式 | 19 个由 `-R` 命中，`cuexis_gameplay_player_fixture` 由 CTest fixture 自动加入 |
| Catch2 断言 | 15 个断言用例合计 1,889 条 |
| 无断言用例 | 5 个进程/脚本用例：`rr_frame_layout_shared`、`rr_player_realtime_positive_stop_quit`、`rr_player_realtime_positive_quit_only`、`rr_player_realtime_positive_stop_retry_ignored`、`rr_player_realtime_positive_close_failure` |

断言分项：27、37、48、36、20、165、56、15、608、518、23、22、37、62、215。

### 证据落点

- Shared：`E:/cx13-evidence/wave11-closeout/acceptance-shared-20261211/`（全量与安装）、`r5-targeted/`（R5 定向）。
- Headless：`E:/cx13-evidence/wave11-closeout/acceptance-headless-20261211/`（全量与安装）、`pa06/`（PA-06 独立消费者）。
- 构建来源：`E:/cx13-evidence/wave11-closeout/pause-shared/`、`pause-headless/`（`steps.log`、`binaries.json`）。
- 构建身份：两树 CMakeCache 均固定 `CUEXIS_IMPLEMENTATION_SHA=336d85323d139a6d10ed29a372a6970417f1922c`，`CMAKE_BUILD_TYPE=Debug`、`CUEXIS_ENABLE_CHART_V5_CANDIDATE=BOOL=ON`、`BUILD_TESTING=BOOL=ON`；两树 tracked 干净；prepare 与 acceptance 的 `binaries.json` 逐项一致；`install-binding.json` 以同一 SHA256 将构建产物与安装件绑定。

## 限制与未做

- 本轮未重建，是 test-only 矩阵。验收 `steps.log` 只有 source 复算、注册、CTest 与 LastTest 抽取，没有 configure/build 步骤；构建来源是 2026-12-11 09:36–09:37 对同一 SHA 的 prepare，验收只复用该构建与缓存。
- Headless 安装绑定的静态 facade `.lib` 自 2026-12-10 18:32 起未重新链接（`cuexis_playback-candidate.lib` 修改时间 `2026-12-10T18:32:41+08:00`，SHA256 与 2026-12-10 frozen 回执一致）。波次 11 提交未触及 `engine/playback`（`4bfcbce1..336d8532` 的该目录 diff 为空），内容等同最终 SHA，但本轮没有针对最终 SHA 重新构建该 `.lib`。
- Shared 矩阵 `LastTest.log` 的证据副本无法与 live 副本逐字节对绑：live 文件已被随后 19:31:43 的 R5 运行覆盖（37,084 B，SHA256 `A7D7946D5EF72FF4C94A3F3F65A3212740CD43E5AC4E962134AB3082DC50A71D`），证据副本是 19:30:58 的全量矩阵日志（2,468,318 B，SHA256 `3B313B55D67D85A1D092E7F766537FC719359D036D647E17D60B051533203F35`）。副本内部自洽：含 1,689 条 `Testing:` 记录，`package-execution.json` 行号与 JUnit 计数吻合。Headless 的副本与 live 哈希一致（SHA256 `CC3D6AEABDFA795F79DC3FD5466C08B61DF4F2835159E5AB6EE5EB8B2CC24ECE`）。
- 证据由本机命令采集后归档，无签名或第三方时间戳，防篡改无法核实；哈希只能证明归档时刻的文件内容，不证明采集过程。
- `summary.json` 的 `passed` 是实际执行通过，CTest `100% ... out of N` 的分母含 skipped；两者不能互相替代，也不把跳过项算作通过。
- 本机候选 Debug 双配置只覆盖 Windows MSVC／Ninja 与所列构建选项；hosted/WSL、candidate Release、真实设备与卡级接受不在本快照范围。
- 未运行需要真实设备等本机无法替代的环境项目。本报告验收结论写入时点尚未向 PR #47 交付本快照；实际交付、审批评论与 CI 回执见下方两份 2026-12-11 交付补记。

2026-12-11 交付补记：本快照的受验产品提交 `336d8532`（tree `875afb6c`）已随 docs 提交 `1b1fcd89`（tree `ef6dda50`，仅改 docs）推送到 PR #47；审批评论 `7620636773`、Version Gate `48783998589` success；CI 8 run 终态仅既有已知红、0 新红（证据 `E:/cx13-evidence/wave11-delivery/`）。

2026-12-11 第二次交付补记：交付回执 docs 提交 `28d17d77`（tree `cb8246bb`，仅 docs；相对 `1b1fcd89` 仅 4 个 docs 文件）已推送到 PR #47；审批评论 `7623080253`、Version Gate `48799684045` success；第二个 head 的 8 个 run 终态红项均为既有已知红、0 新红（证据 `E:/cx13-evidence/wave11-delivery/push2/`）。

## 对登记册与合同的影响

- [RR-F549](../../../../stage_plans/completed/stage-07-rr/findings.md#53-t-13-成品准备预算首错2026-12-10) 核验状态保持 `已核实`，处置状态由 `开放` 更新为 `已修`。改动修订为 `2f885957`、`949d724c`、`af13577b`、`1c40d785`、`336d8532`；实际验证为本报告的 Shared/Headless 全量矩阵（0 失败）与两套构建后 Reader 定向，F549 定向 CTest 12/12；红绿向量见 `E:/cx13-evidence/wave11-closeout/f549-worker/`。
- [RR-F550](../../../../stage_plans/completed/stage-07-rr/findings.md#54-t-13-成品结构诊断上下文2026-12-10) 核验状态保持 `已核实`，处置状态由 `开放` 更新为 `已修`。改动修订为 `0139dc2c`、`270572a2`；实际验证为同一双 Debug 全量矩阵与 Reader 定向，两载体错误上下文红绿探针及 Debug/Retail STL 分配注入见 `E:/cx13-evidence/wave11-closeout/f550-worker/`。
- [RR-F551](../../../../stage_plans/completed/stage-07-rr/findings.md#55-t-15-暂停重载首帧前混入非零音频2026-12-11) 保持 `已核实／开放`，不在本报告范围，由 T-15 P4-02 跟踪。
- 合同无修订。[稳定拒绝顺序](../../../../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md#限额与稳定拒绝)与[执行与归一化 profile](../../../../stage_plans/completed/stage-07-rr/contracts/prepared-artifact.md#执行与归一化-profile)保持现行文本，本次修订只落实其已写入的预算排序与错误上下文字段。
- T-13 任务卡在本报告同日更新证据段与剩余工作清单；卡级状态保持 active／部分成立，不写 completed。
