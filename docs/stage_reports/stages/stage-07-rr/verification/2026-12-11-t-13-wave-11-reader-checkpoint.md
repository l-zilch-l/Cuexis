# T-13 波次 11 Reader 本地暂停检查点

状态：evidence

更新日期：2026-12-11

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-13-wave-11-reader-checkpoint
status: evidence
authority: none
date: 2026-12-11
-->

## 结论

T-13 波次 11 **部分成立**。本地产品检查点的两套 Windows Candidate Debug 配置、构建、Reader 和 CXC 定向复验通过。T-13 保持 active。

## 范围与方法

受验产品为 `336d85323d139a6d10ed29a372a6970417f1922c`，tree `875afb6c4d6dc833319cb58abe53122af87a1771`。Shared 在 `E:/cx13close`，Headless 在 `E:/cx13h`，构建前后 tracked 文件干净。分别以独立构建目录核对。Worker、复核与设备证据按各自快照绑定。

## 执行记录

在两个工作树用 `tools/with-msvc.ps1` 分别执行 `cmake --preset <preset> -DCUEXIS_IMPLEMENTATION_SHA=336d85323d139a6d10ed29a372a6970417f1922c` 和 `cmake --build --preset <preset> --parallel <jobs>`。Shared 用 `candidate-shared-debug`、5 jobs，Headless 用 `candidate-headless-debug`、4 jobs。四步退出均为 0。

用 `cuexis_gameplay_packed_source_tests.exe` 运行 F549/F550 与相邻 Reader 用例，用 `cuexis_cxc_tests.exe rr_cxc_gameplay_normal_entry_digest` 运行普通入口转交用例。两套均固定 Catch2 seed 13，四步退出均为 0。Headless 的 `cuexis_format_check` 退出 0。完整 argv、日志、CMakeCache 与二进制 SHA-256 分别在 `E:/cx13-evidence/wave11-closeout/pause-shared/` 和 `pause-headless/`。

## 结果与证据

| 配置 | Reader | CXC 普通入口转交 |
| --- | --- | --- |
| Shared Debug | 9 例、6,411 条断言 | 1 例、100 条断言 |
| Headless Debug | 9 例、6,411 条断言 | 1 例、100 条断言 |

RR-F549 的两种直接 Reader 按结构、实测 `maxRequirements`、关系、摘要与宿主镜像顺序检查。最后补入 JPR1 score-unit phase ordinal。Lorentz 在 `55891be2` 的隔离 Headless 树中对新向量做红绿对照，父快照加测试时 26 条断言失败、退出 42，补丁后同一向量 389 条断言通过。独立 JPR1 解码器和写入器保留即时序号检查。原始日志在 `E:/cx13-evidence/wave11-closeout/f549-worker/phase-ordinal-verification.md` 所列目录。

RR-F550 在直接 Reader 边界补齐 `encoding`、`severity`、`faulted`，保留既有字段、Graph2 错误映射与 Playback 转交行为。补字段时发现 MSVC Debug STL 的 Core `Error::withContext` 有分配失败终止路径。加入内部修补后，隔离注入探针在 Debug STL 的两种错误形态下分别于 27 与 33 个分配失败注入点、Retail STL 分别于 8 与 4 个注入点保留原错误，完整上下文二次调用为零分配，注入日志见 `E:/cx13-evidence/wave11-closeout/f550-worker/`。

Banach 复核了 F549 前序修订的红绿、JUnit 与二进制绑定，Herschel 核对最终 phase ordinal 的结构层和关系层顺序、红绿及 12/12 定向 CTest 回执。Herschel 复核了 F550 两个 Reader 的错误映射与转交路径，Mill 独立核对 Debug STL 与异常保留行为，确认 F550 的两个集成提交与 worker 补丁等价。最终交叉复核无必须修改项（复核回执见 `E:/cx13-evidence/wave11-closeout/pause-review-receipt.txt`）。

三次真实 WASAPI 运行另见[暂停 F5 重载设备报告](2026-12-11-paused-reload-wasapi.md)。该报告与产品检查点使用独立快照，T-15 P4-02 继续跟踪提前混出非零样本。

## 限制与未做

本地暂停点位于两套全量 CTest、同构建安装消费者、PA-06 与本轮后续 R5 定向验收之前。PR #47 现有交付仍指向 `c36d01d4`，其 CI 已于 2026-12-10 全部终态，失败仅为既有已知红；本快照 `336d8532` 尚未交付，线上门禁待交付后核对。

Worker 与复核署名来自本会话记录和回执；原始日志、JUnit 与归档未署名。

从 `c36d01d4` 源码可见，TIM1/TIME 比对先于 JPR1 liveness。与 Capsule5 目录顺序有关的同层组合首错保留为静态线索，本轮未取得该基线双故障实测。

## 对登记册与合同的影响

RR-F549、RR-F550 的处置仍为开放，等同一产品快照的验收证据齐备后更新。RR-F551 随独立设备报告登记为已核实／开放。合同保持当前稳定拒绝条款。
