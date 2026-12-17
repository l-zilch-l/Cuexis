# T-13 hosted CI 与 WSL Linux 车道验证

状态：evidence

更新日期：2026-12-11

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-13-hosted-wsl-lane
status: evidence
authority: none
date: 2026-12-11
-->

## 结论

- **成立**。hosted 车道：PR #47 head `28d17d775955768aa6dc9a77a1b24e544465bdd0` 的 8 个 GitHub-hosted workflow run 于 2026-12-11T15:03:47Z 全部终态；受信 Version Gate pull_request success，失败项仅为既有已知红（Windows MSVC/MinGW 的 4 个 frame/GL 用例、Linux GCC Shared Release 的 `cuexis_reference_host_staging` 与 `pull_request_target` startup_failure），新红 0、未分类 0。
- **成立**。WSL Linux static：preset `headless-release`（Developer tools ON）的 configure、build、ctest 均退出 0，CTest 为 `100% tests passed, 0 tests failed out of 1194`，JUnit 记录 1,194 通过、0 失败、0 跳过，ctest 用时 1,400.35 s（23m20s）。
- **部分成立**。WSL Linux shared：preset `headless-shared-release`（Developer tools OFF）的 configure、build 退出 0，CTest 退出 8，`99% tests passed, 1 tests failed out of 1137`（1,131 通过、1 失败、5 跳过），用时 808.28 s（13m28s）。唯一失败 `#12 cuexis_reference_host_staging` 与 hosted GCC Shared Release 的既有已知红（KR-3）同测试、同错误、同调用点，单测重跑确定性复现，属于既有红而非新红；该车道不是全绿。
- **成立**。QuickChecks：`tools/check_pre_push.ps1 -Mode Quick` 在 `E:\cx13close`（与受验产品同一产品树）退出 0，用时 1 分钟，日志尾行 `All requested checks passed in 00:01:00.`。结论限于预检范围：日志出现 3 次 `NOT CHECKED: CMake target facts are missing`，该项未检查。
- **部分成立**。owner 于 2026-12-11（UTC；本地 2026-12-12 凌晨）接受 T-13 candidate 为部分成立。接受范围为 candidate Debug 双配置、hosted CI 车道、WSL Linux static/shared Release 车道；真实设备验证与 candidate Release 列为 owner 后续/阶段具名例外。T-13 保持 active／部分成立，不写 completed，真实设备验证与测试由 owner 后续完成并回填。

## 范围与方法

受验产品为 `336d85323d139a6d10ed29a372a6970417f1922c`，tree `875afb6c4d6dc833319cb58abe53122af87a1771`，构建 `26.12.11-1`，SDK `0.10.0`。hosted 车道绑定 PR #47 head `28d17d77`（tree `cb8246bb`，docs 提交；产品文件与 `336d8532` 相同）。

WSL 车道在本机 WSL Ubuntu 内执行，工具链为 g++-13 13.4.0、cmake 4.2.3、ninja 1.13.2，vcpkg 固定在 `40f3c709db80acf154ac4b17a1f83c564ebd022e`。仓库从 `/mnt/e/Cuexis` 克隆到 `/home/zilch/cx13wsl-w11`，checkout 受验提交，执行前后 tracked 干净。两条 preset 的 configure、build、ctest 命令与 `tools/check_pre_push.ps1 -Mode Linux` 的 Linux lane 等价：`headless-release` 对应 static（`CUEXIS_BUILD_DEVELOPER_TOOLS=ON`），`headless-shared-release` 对应 shared（`CUEXIS_BUILD_DEVELOPER_TOOLS=OFF`），均带 `--fresh`、`--clean-first`、全量 ctest 与 `VCPKG_TARGET_TRIPLET=x64-linux`。执行窗口约为 2026-12-11T17:29:29Z–18:14:05Z（约 44m36s）；起始时间取自执行会话、未单独归档，结束时间见 `summary.txt` 的 `finished_utc=2026-12-11T18:14:05Z` 与各日志时间线。

hosted 车道由只读 `gh run list`/`gh run view`/`gh api` 回执归档：8 个 run 的结论、各 job 结论与 10 份失败 job 日志；失败集合按既有已知红基线 KR-1–KR-5 逐项比对（KR-5 为 Version Gate 预期成功项，不属于已知红）。QuickChecks 在 `E:\cx13close` 对同一产品树执行，仅覆盖预检。

证据由本轮车道执行者采集并归档，本报告按归档文件整理，未在本机重新执行 WSL 构建、ctest 或 hosted CI。

## 执行记录

```text
# WSL 车道身份与检出（起始 2026-12-11T17:29:29Z 取自执行会话，未单独归档）
repo=/home/zilch/cx13wsl-w11  source=/mnt/e/Cuexis
head=336d85323d139a6d10ed29a372a6970417f1922c
tree=875afb6c4d6dc833319cb58abe53122af87a1771
tracked_dirty=0
vcpkg=/home/zilch/vcpkg-cuexis @ 40f3c709db80acf154ac4b17a1f83c564ebd022e
g++-13 (Ubuntu 13.4.0-10ubuntu1) 13.4.0; cmake 4.2.3; ninja 1.13.2

# static 车道（headless-release，Developer tools ON）
CC=gcc-13 CXX=g++-13 VCPKG_ROOT=... cmake --preset headless-release --fresh \
  -B out/build/pre-push/linux-gcc-static-release \
  -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_MAKE_PROGRAM=ninja \
  -DCUEXIS_BUILD_DEVELOPER_TOOLS=ON \
  -DCUEXIS_IMPLEMENTATION_SHA=336d85323d139a6d10ed29a372a6970417f1922c \
  -DVCPKG_TARGET_TRIPLET=x64-linux                          -> exit 0
CC=gcc-13 CXX=g++-13 VCPKG_ROOT=... cmake --build <dir> --clean-first
                                                             -> exit 0
CC=gcc-13 CXX=g++-13 VCPKG_ROOT=... ctest --test-dir <dir> \
  --no-tests=error --output-on-failure \
  --output-junit logs/static-ctest.junit.xml                  -> exit 0
  100% tests passed, 0 tests failed out of 1194; Total Test time (real) = 1400.35 sec

# shared 车道（headless-shared-release，Developer tools OFF）
CC=gcc-13 CXX=g++-13 VCPKG_ROOT=... cmake --preset headless-shared-release --fresh \
  -B out/build/pre-push/linux-gcc-shared-release \
  -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_MAKE_PROGRAM=ninja \
  -DCUEXIS_BUILD_DEVELOPER_TOOLS=OFF \
  -DCUEXIS_IMPLEMENTATION_SHA=336d85323d139a6d10ed29a372a6970417f1922c \
  -DVCPKG_TARGET_TRIPLET=x64-linux                          -> exit 0
CC=gcc-13 CXX=g++-13 VCPKG_ROOT=... cmake --build <dir> --clean-first
                                                             -> exit 0
CC=gcc-13 CXX=g++-13 VCPKG_ROOT=... ctest --test-dir <dir> \
  --no-tests=error --output-on-failure \
  --output-junit logs/shared-ctest.junit.xml                  -> exit 8
  99% tests passed, 1 tests failed out of 1137; Total Test time (real) = 808.28 sec
  #12 cuexis_reference_host_staging ...***Failed 57.22 sec
# 单测重跑（同一构建目录）
ctest --test-dir <shared-dir> --no-tests=error -R '^cuexis_reference_host_staging$'
                                                             -> exit 8
  1/1 Test #12 ...***Failed 52.20 sec（确定性复现）
  错误：Reference host operation-failure run did not terminate successfully: 127
  stderr：libcuexis_audio-0.10.so.0.10: cannot open shared object file
  调用点：cmake/VerifyReferenceHost.cmake:354 -> examples/reference_host/tests/verify_operation_failure.cmake:60

# QuickChecks（E:\cx13close，同一产品树）
tools/check_pre_push.ps1 -Mode Quick                         -> exit 0
  [pre-push] All requested checks passed in 00:01:00.
  3 x "NOT CHECKED: CMake target facts are missing; set CUEXIS_TARGETS_FILE to fresh configure output"

# hosted 车道（只读 API 回执，2026-12-11T14:11:24Z–15:03:47Z 观测）
8 个 run 全部 completed；失败集合按 KR-1–KR-5 基线逐项比对（KR-5 为预期成功项），extra=[]、missing=[]
```

## 结果与证据

### WSL Linux Release 车道

| 车道 | preset | Developer tools | configure / build / ctest | 注册 | 实际通过 | 失败 | 跳过 | ctest 耗时 | ctest 汇总 |
| --- | --- | --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| static | `headless-release` | ON | 0 / 0 / 0 | 1,194 | 1,194 | 0 | 0 | 1,400.35 s | `100% tests passed, 0 tests failed out of 1194` |
| shared | `headless-shared-release` | OFF | 0 / 0 / 8 | 1,137 | 1,131 | 1 | 5 | 808.28 s | `99% tests passed, 1 tests failed out of 1137` |

两份 JUnit 归档：

| 配置 | 文件大小 | SHA256 |
| --- | ---: | --- |
| static `logs/static-ctest.junit.xml` | 616,091 B | `3EFA325CD651F6B9C32491A3B0962299F620DD7EB895B0C405DD448F7EA0468A` |
| shared `logs/shared-ctest.junit.xml` | 592,589 B | `CF8865F2056864A10C8C60799D33FA957F5A7BDFE59A87715BDC9B53EBA26F00` |

shared 唯一失败项与已知红定性：

| 项目 | 内容 |
| --- | --- |
| 失败用例 | `#12 cuexis_reference_host_staging`（labels `external;package;reference-host;s6-c4`） |
| 首跑 / 重跑 | 57.22 s / 52.20 s，均失败，确定性 |
| 错误 | `Reference host operation-failure run did not terminate successfully: 127` |
| stderr | `libcuexis_audio-0.10.so.0.10: cannot open shared object file: No such file or directory` |
| 根因 | gate 的 operation-failure 子脚本（`examples/reference_host/tests/verify_operation_failure.cmake`，调用点 `cmake/VerifyReferenceHost.cmake:354`）在 Linux shared 下未设 `LD_LIBRARY_PATH`。安装前缀 lib 含 core/content/audio/playback 四个 `.so`；host exe 的 RUNPATH 只解析直接依赖，glibc 不以主程序 RUNPATH 解析传递依赖；Stage 4 sanitized run 在 `:386-393` 设置 `ENV{LD_LIBRARY_PATH}`、`:394` 执行，Stage 4a 未设 |
| 已知红映射 | 与 hosted GCC Shared Release 的 KR-3 同测试、同错误、同调用点，非新红 |
| 对照 | static 车道同名 staging 用例通过（93.47 s）；带 `LD_LIBRARY_PATH` 的诊断运行产出 `outcome=ok steps=23`，原始输出未归档，只作诊断观察 |

### hosted 车道

| workflow | event | run id | 结论 | 失败分类 |
| --- | --- | ---: | --- | --- |
| Version Gate | pull_request | 48799684045 | success | KR-5：pre-merge job 全 step success，另两 job 按设计 skipped |
| Version Gate | pull_request_target | 48799679996 | startup_failure | KR-4：已知，`total_count=0`，无 job/日志 |
| Windows MSVC | push | 48799674836 | failure | KR-1：release/debug 各仅 4 个既有 frame/GL 用例（1,330/1,340 中 4 失败） |
| Windows MSVC | pull_request | 48799684100 | failure | KR-1：同上 |
| Windows MinGW | push | 48799674852 | failure | KR-2：debug/release 各仅同 4 个用例 |
| Windows MinGW | pull_request | 48799684076 | failure | KR-2：同上 |
| Linux Quality | push | 48799674756 | failure | KR-3：15 job 中仅 GCC Shared Release 的 `cuexis_reference_host_staging` 失败，其余 14 success |
| Linux Quality | pull_request | 48799684031 | failure | KR-3：同上 |

- 4 个既有 frame/GL 用例：`F427 OpenGL candidate detach terminates off owner and permits owner control`、`rr_frame_capabilities_initialization`、`rr_frame_layout_gl_bridge`、`rr_frame_lifecycle_after_close`。
- Linux Quality 的 15 个 job 中 `GCC Release`、`GCC experimental candidate`、`Clang Shared Debug`、sanitizers、coverage、clang-tidy、文档等均 success；`GCC experimental candidate` 是 `candidate-headless-debug` 配置，不代表 candidate Release。Linux push 的 GCC Adapter Coverage 本次 success（基线中曾为环境红，本次转绿，不构成新红）。
- CI 窗口 2026-12-11T14:11:24Z→15:02:06Z，约 50m42s；8 个 run 于 15:03:47Z 观测全部终态，无 cancelled/error/queued 残留；新红 0、未分类 0。
- 绑定边界：hosted 主绑定是 push 事件 head `28d17d77`（自身 tree `cb8246bb`）；PR 事件 run 构建的是 merge commit `3f21899b859808c5d4feb6041bcda8972435d168`，本地不可得、未独立复核其产品树；绿色 job 未归档日志，只有 jobs API conclusion 级信息。

### 证据落点

- WSL 车道：`E:/cx13-evidence/wsl-lane/`（`summary.txt`、`lane-status.tsv`、`environment.txt`、`final-status.txt`、`shared-failure-analysis.txt`、`logs/`、`quick/`）。`summary.txt` 记录 `overall_exit=1`、`finished_utc=2026-12-11T18:14:05Z`，`lane-status.tsv` 记录 static ctest 0、shared ctest 8；`final-status.txt` 为空即 tracked 干净。
- hosted 车道：`E:/cx13-evidence/hosted-wsl-lane/hosted-ci-summary.json`；分类与日志在 `E:/cx13-evidence/wave11-delivery/push2/ci-watch/`（`ci-classification.json`、`ci-classification.md`、`run-*.json`、`jobs-*.json`、10 份 `job-*.log`、`poll-*.json`）。
- QuickChecks：`E:/cx13-evidence/wsl-lane/quick/quick-checks.log`。

## 限制与未做

- WSL shared 车道不是全绿：唯一失败为既有已知红 KR-3 的 staging 用例，本轮未修复该 gate 环境缺口，也没有在 WSL 上取得该用例的绿色回执。
- WSL 车道是 `tools/check_pre_push.ps1 -Mode Linux` 的等价执行，不是 hosted 的逐字节复现：仓库放在 WSL 文件系统克隆 `/home/zilch/cx13wsl-w11`，额外使用 `--output-junit` 与日志采集；hosted runner 的镜像、apt 包、vcpkg 缓存与并行度均不同，结论只覆盖所列工具链、preset 与构建选项。
- WSL 车道的起始时间 2026-12-11T17:29:29Z 取自执行会话，未单独归档；结束时间由 `summary.txt` 的 `finished_utc=2026-12-11T18:14:05Z` 与 `logs/` 时间线支持。
- hosted PR 事件 run 构建的 merge commit `3f21899b…` 本地不可得，其产品树未独立复核；绿色 job 未归档日志，只到 jobs API conclusion 级，不能据其推断具体测试计数或步骤输出。hosted 主绑定为 push 事件 head `28d17d77`，其产品文件与受验提交相同但 tree 不同。
- 带 `LD_LIBRARY_PATH` 的控制实验原始输出未归档（`outcome=ok steps=23` 为诊断观察），报告不把它作为归档回执，也不据此宣称 staging 用例已通过。
- QuickChecks 的 `CMake target facts` 未检查（日志中 3 次 `NOT CHECKED`）；该项不在本轮覆盖内。
- 证据由本机命令采集后归档，无签名或第三方时间戳；哈希只证明归档时刻的文件内容，不证明采集过程，防篡改无法核实。
- 真实设备验证与 candidate Release 不在本轮范围；T-13 卡级保持 active／部分成立，不写 completed。
- 本轮只写文档，未提交、未推送、未改产品代码。

## 对登记册与合同的影响

- 登记册无新增、无改动：[RR-F549](../../../../stage_plans/completed/stage-07-rr/findings.md#53-t-13-成品准备预算首错2026-12-10) 与 [RR-F550](../../../../stage_plans/completed/stage-07-rr/findings.md#54-t-13-成品结构诊断上下文2026-12-10) 保持已核实／已修，[RR-F551](../../../../stage_plans/completed/stage-07-rr/findings.md#55-t-15-暂停重载首帧前混入非零音频2026-12-11) 保持已核实／开放。WSL shared 的 staging 失败按 hosted KR-3 既有红记录，不新开 finding 行。
- 合同无修订。
- [T-13 任务卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-13.md) 同日新增 hosted/WSL 证据段并更新剩余工作清单；卡级状态保持 active／部分成立，owner 接受为部分成立，不写 completed。
