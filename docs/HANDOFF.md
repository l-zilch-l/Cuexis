# 当前交接

状态：active

更新日期：2026-11-25

<!-- cuexis-meta
id: STATUS-HANDOFF
status: active
authority: owns
-->

## 当前阶段与工作项

当前为 Stage 7-RR，状态以 [CURRENT_STATUS](CURRENT_STATUS.md) 为准。[T-18 文档治理](stage_plans/active/stage-07-rr/tasks/T-18.md)、[T-01 基线、派单包与冷启动](stage_plans/active/stage-07-rr/tasks/T-01.md)、[T-03 合同与诊断](stage_plans/active/stage-07-rr/tasks/T-03.md)与 [T-04 构建隔离](stage_plans/active/stage-07-rr/tasks/T-04.md)已完成，波次 5 的 T-02、T-05、T-17 也已完成。T-01 把实施基线固定在 `a22e255f`；T-03 订正 8 篇合同、追加四个 `rr2_contract_*` 用例与两条 RPA 对照；T-04 拆开候选与默认闭包、Chart 基础/codec/tools 源表，交付隔离门禁、五档安装消费者与五组阴性对照；T-02 对齐四篇状态事实，T-05 交付像素几何与 GL 边界，T-17 修复会话层 F501/F508/F509/F203。

## 当前任务

T-06 第一轮只完成帧对象、GL 实验桥、安装面与 F135 场景 1/2/3/5，交付记为部分成立，见[部分交付](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-06-frame-bridge-partial.md)。T-10 已完成九轮：值层、计分、作者 CLI、运行 records/Prepared 存储、`cuexis_judgement_compile` 骨架与 `runtime::AdvanceKernel`（编号/Stop、GP-02 四向量、单元耗尽 Fold、GP-04 多单元、最小 replay）；GP-03 内核面已关闭并经独立复核（§46），Playback owning DTO/投影已落地（§47）；剩余 legacy 输入切换、同局恢复与 T-14 访问器。T-12 停在本地检查点 `039d1a83`：Graph2 行 writer、图值收集、GPH0/GPD0 发射完成，`cuexis_rr_timing_contract` 6901 断言通过；GPR0/GRC0、精确原子断言与负例、`InternalJudgementCompile` 实验安装未做。owner 已安排其他 agent 接续，交接见 `out/review/stage-07-rr/T-12/rows/checkpoint.md`。T-14 中间切片 `5d76a0ba` 与生产 locator 修正 `031f1848` 已本地提交：Reload/Rebuild/Retry/Pause 准入、首装限制、按锁定 locator 重开（生产函数级）、D-14 实时/剩余原因、Failed Reload 恢复接通；debug 43 cases/683 assertions、candidate 49/929、P4-01 debug/headless 各 1/1，release 编译与格式通过。bootstrap 解析出的 entry 仍未锁定：player 直接依赖 project/cxc 被 `VerifyArchitecture.cmake:790` 拒绝，playback 也没有公开“返回 resolved bootstrap entry / 按锁定 entry 重开”的 API，需要另开 engine/playback 任务；实时 gameplay 是否真冻结、设备/窗口/音频 smoke 未验证。复核判 T-14 整体仍部分成立。T-08、T-11、T-17 主体完成；T-07、T-13、T-15、T-16 未开始。T-09 退场草稿完成，结论为退场不成立（18 项缺口），Stage 7-RR 保持 active。F508 已按登记册 §42 的拆分落地（§43）：内容卸载保留控制身份，Close 终态清理，`rr_session_unload_lifecycle` 六 SECTION 通过；F135 已按形状 2 实现并独立复核（§44），`Error` 112 B、零分配与持续 OOM 成立；SDK API 已升到 0.10.0。治理树引导 PR 48 已合并（`43eb0c94`），master 已并入分支并把 build 升到 26.11.24-2；PR 47 远端 head 为 `20ae3831`，CI 40 项通过、4 项跳过；审批评论 `7146160357` 绑定该 head 与 UTC 2026-11-24。本地另有一批未推送提交：`a2fbf7ed`、`30cf935d`、`1085b5f7`、`224f23f7`、`5d76a0ba`、`039d1a83`、`031f1848` 及后续 HANDOFF 更新，按 owner 指示暂不推送。CI 随后暴露三类问题：文档链接指向未入库的 `out/`、F135 探针的 `new int` 在 -O2 下被优化掉、只替换 plain new/delete 与 libstdc++ 的 nothrow 分配/ sized 释放不配对触发 ASan mismatch。MinGW release 的失败就是第二类，日志被截断才看起来像中断。`8bc2ec97` 之后的三类修复已推送并复验；`20ae3831` 的 CI 40 项全绿、4 项跳过；后续本地提交待成批推送。波次 5 的交付报告在 [T-02](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-02-state-facts.md)、[T-05](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-05-frame-layout.md)与 [T-17](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-17-session-correctness.md)。

T-01 证据在 [基线与派单报告](stage_reports/stages/stage-07-rr/readiness/2026-11-23-t-01-dispatch-baseline.md)；T-03 证据在 [合同与诊断交付](stage_reports/stages/stage-07-rr/implementation/2026-11-23-t-03-contracts-and-diagnostics.md)；T-04 证据在 [构建闭包拆分与隔离门禁](stage_reports/stages/stage-07-rr/implementation/2026-11-24-t-04-build-isolation.md)。派单输入的规范哈希取基线 blob，见 [hashes.txt](stage_reports/stages/stage-07-rr/evidence/t-01-baseline/hashes.txt)，独立 checkout 复算不需要 `out/`。

## 下一步

1. T-14 的可自动化切片已收尾；是否补 bootstrap entry 锁定需要在 engine/playback 增加公开 API 或调整解析归属，涉及架构 allowlist，等 owner 决定。T-12 由 owner 指定的 agent 从 `039d1a83` 与 `out/review/stage-07-rr/T-12/rows/checkpoint.md` 接续，先做 GPR0/GRC0，再做精确原子断言、负例与 `InternalJudgementCompile` 实验安装。之后按[唯一调度](stage_plans/active/stage-07-rr/schedule.md)继续 T-06、T-08、T-13、T-15、T-16。
2. 每卡按其任务级验收取证并回写发现处置；文档变更收尾前运行文档总入口、事实、命名与生成物检查。
3. 实际发布、SDK 晋升与旧 API 退役仍各自单独取得；设备与实体听音项留给 owner。

## 阻塞与待决

owner 于 2026-11-25 决定 T-12 暂由其他 agent 接续，当前停在 `039d1a83`；T-14 已完成可自动化的 Reload/Rebuild/Retry/Pause 与生产 locator 切片（`031f1848`），但 bootstrap entry 锁定、实时 gameplay 真冻结、设备/窗口/音频 smoke 与 renderer 活动资源恢复仍未闭合，其中 bootstrap entry 需要 engine/playback 公共 API 或调整解析归属，等 owner 决定。T-09 退场不成立，18 项缺口；T-07、T-13、T-15、T-16 未开始。PR 47 保持未合并，按 owner 指示本地提交暂不推送；再次推送会更换 head，需重发审批评论并重跑 CI。审批评论 `7146160357` 只对 `20ae3831` 与 UTC 2026-11-24 有效。F135 会让 SDK 公共布局变化，按 0.10.0 处理；F132 旧身份字节基线、D-20 正式语料缺口、F135 五类故障与安装消费者的分工保持不变。

## 验证状态

T-01：文档总入口、事实、生成物、调度与 `git diff --check` 全部退出 0；独立代理复现调度正反例，正本哈希未变；交叉核验重算 202 个派单路径的 blob 哈希，0 不一致；冷启动 T-04/T-06 成立、T-13 补注后复验成立。

T-03：四个预设上 `rr2_contract_packed`、`rr2_contract_beat`、`rr2_contract_entry`、`rr2_contract_input` 与两条 RPA B3 对照均退出 0；本轮修正了 input 用例里一处错误的 `wasForwarded` 断言。F135 故障注入已由 T-06 执行并通过（登记册 §44），安装消费者验收未执行，不能按通过计。

T-04：四个预设（`debug`、`headless-debug`、`candidate-headless-debug`、`candidate-shared-debug`）构建退出 0，各 7 项测试全通过；`rr-f302-minimal` 与 `rr-f302-tools` 两个独立配置门禁通过；五档安装前缀与两种消费者接线 10 组配置-构建-运行退出 0；A1/A3/B 阴性成立，A2 在修复门禁依赖 id 读取（`92539ad4`）后成立；RR-F216/F217/F434 分别成立（F216 的非 Windows 分支未在本机核实）。

波次 5：T-02 的四项文档门禁与负例注入退出 0，RR-F105 部分成立，`[packed]` 69 例全过（含修复 T-04b 遗留的 SPEC-02 源单元列表）；T-05 的 `rr_frame_layout` 在 `debug` 4/4、`headless-debug` 3/3 通过，真实 GL 上下文覆盖借用 FBO 与状态恢复，`framebuffer_incomplete` 本机不可构造；T-17 的四例与既有 override 集在 `candidate-headless-debug` 通过，`headless-debug` 默认闭包测试通过、隔离门禁未回退。合并树上重新跑过：candidate 预设 `[packed]` 69/69、T-17 两例与 override 集全过；`debug` 的 `rr_frame_layout` 4/4、`[packed]` 69/69、隔离门禁与 T-03/T-04 七项测试全过。

T-06：帧对象、能力检查、GL 实验桥（窗口路径只编译）、安装面、共享导出与 F135 五类场景通过；第二轮补齐宿主/Player 帧链；非空作者画幅表端到端、F207 两个不可达分支与 F427 子进程探针未闭环。B4/R0 等 7 个 worker 用例在 F508 清零回退后全部恢复，`cuexis_architecture_tests` 因渲染测试直接调用 GL 变红，修复在 task-25。

F508 第二轮：`rr_session_unload_lifecycle` 六 SECTION 通过，`-L rpa` 186/186、`-L execution-host` 71/71、候选 playback 195/35794、默认闭包 137/17556；`cuexis_architecture_tests` 与 `cuexis_format_check` 退出 0，隔离门禁在 `candidate-debug`、`debug` 退出 0。PR 47 的编译修复在本地复现：GCC 全量构建、MSVC Release `cuexis_judgement_compile`、`candidate-debug` 的 `cuexis_chart_tools` 均退出 0；这些修复已随 `662b03e7` 推送，远端编译项转为通过。

F135：lead 在 `candidate-debug` 重跑 F135 七例通过；独立复核重做尺寸、零分配、OOM、负编译与基线重跑，12 项成立，MSVC Release `Error` 112、`optional<Error>` 120、`FaultSlot` 56，`audit_layout.py` 全量重跑的 sizes 键与提交 JSON 一致；shared、Release 全量与 Clang 项目内 ctest 未做。

CMake target 事实已可检查：`debug` 预设 fresh configure 生成的 `cuexis-targets.txt` 已同步到 `BUILDING.md` 目标块，`check_docs.py` 的 target contract 项退出 0。产品行为、设备与 hosted 证据随各责任任务取得。

2026-11-24 暂停前：F135 探针改为整族替换，并用直接 `::operator new` 调用避免 -O2 优化；`debug` 的 F135 与 Diagnostics 11 例、格式门禁、文档／事实／命名／生成物检查均 exit 0。GCC Release、MinGW 与 ASan 上的修复结果要等下一次 CI 重跑。

2026-11-24 修复验证：MinGW g++ `-O2` 的独立驱动上，旧 `new int` 写法 `threw=0`、`attempts=0`，新 `::operator new` 写法 `threw=1`、`attempts=1`；`std::stable_sort` 的临时缓冲经由替换后的 nothrow new 计数 1，说明分配与 sized 释放已成对。HEAD 归档到没有 `out/` 的目录后，`check_docs.py` 不再报断链，只报无 `.git` 时保护检查不可用。GCC Release、MinGW Release 与 ASan 的整树结果仍要等下一次推送后的 CI。

## 接手沿用的产品决定

- RR 完整实现并实验验证 Gameplay v3；Stage 7.5 完整验收后 Stage 8 以 Chart v5＋Gameplay v3 为正式主线，旧内容按原规则、时间和身份运行。
- v5 保持 CXT2、Clip2、Behavior Event2 和整数 render.alpha 的原设计，拒绝旧作者动画语法。
- 设备等待的计时、超时判断和处置归 Player，SDK 不实现该机制；取消/清理及终态须真实发生。
- F501 的内容有效性与独立提交门禁、F135 的分配失败/容量/观测缺失分类、F203 的整批登记验证按已接受合同执行。
- 全面结构清理及逐组 API 过渡沿[登记册裁定](stage_plans/active/stage-07-rr/findings.md#24-统一实施前设计裁定2026-11-23)，实际过渡发布、替代稳定和消费者证据满足后才能裁定旧入口退出。
- 生产源、安装头与构建系统文件名不得带阶段/任务编号，测试与工具可以；遗留路径按 `docs/governance_rules.json` 逐路径豁免。

## 最近改动

本轮提交已完成并推送至 PR 47 的 `8bc2ec97`：CI 修复（`3af70852` 探针整族替换、`06fb9751` 与 `2871bb49` 文档与证据）、构建入口（`ae503315`、`6ed02400`、`c7327d11`、`433817a8`）、文档清理（`8bc2ec97`）；更早提交见 `git log`。审批评论 `7140867866` 绑定该 head。
