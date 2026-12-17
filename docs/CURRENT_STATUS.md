# Cuexis Current Status

<!-- cuexis-meta
id: STATUS
status: current
authority: owns
current_stage: Stage 7-RR
current_item: stage_plans/active/stage-07-rr/plan.md
current_register: stage_plans/active/stage-07-rr/findings.md
-->

状态：current

更新日期：2026-12-17

当前阶段、验收与未解决项见本页；当前交接与下一步见 [HANDOFF](HANDOFF.md)。历史实施和验证快照保存在[阶段报告索引](stage_reports/stages/stage-07-rr/README.md)。

## 当前任务

Stage 7-RR 保持 **active**。owner 已确认六项真机验证完成。[PR #47](https://github.com/l-zilch-l/Cuexis/pull/47) 的 `37d2835c` 暴露了 [MinGW 媒体工具测试程序链接失败](https://github.com/l-zilch-l/Cuexis/actions/runs/50043498893/job/154271435531)。测试程序入口修正已通过本地定向验证，仍须核对最新提交的远端结果。A-05 最终接受尚未裁决。

## 阶段状态

1. [T-09 非设备核对](stage_reports/stages/stage-07-rr/handoffs/2026-12-17-exit-and-handoff.md)基于 `22fe33f3`。当时的 153 项发现中 76 项已修、77 项已处置。五配置直接迁移选定回归通过 765/765，候选 Player 定向复验通过 85/85。该基线的 F506 修正路径连续通过 50/50，旧二进制第 44 次失败的根因仍未知。
2. [两轮真机验证](stage_plans/active/stage-07-rr/acceptance.md#真实设备与主观体验复核)共四项通过、两项由 owner 接受。第 3 项在重载错误页修复后复测通过。后续提交的验证范围见 [T-09 增量核对](stage_plans/active/stage-07-rr/tasks/T-09.md#证据)。
3. [A-05 最终裁决](stage_plans/active/stage-07-rr/acceptance.md#最终接受裁决)由 owner 作出。明确接受前，Stage 7.5 保持阻断。PR 合并另按[版本门禁](guides/VERSIONING.md)执行。

## 当前遗留问题与生产关闭前置

- [脚本边界](DOCUMENTATION_POLICY.md#脚本边界)：运行时脚本和逐帧脚本回调无限期延后。

- 765/765、85/85、F506 50/50 仅代表所列自动化用例；不代表完整 CTest、Release、全平台或发行认证。T-13 candidate Release 按 owner 已接受记录延期到 Stage 8。
- S3 容量由 Stage 7.5 GE-R 测量，Stage 8 在启用正式支持行前复核；这是已接受延期，不因此扩大正式支持范围，正式支持表保持为空。
- 实验 Gameplay 仍为候选能力。阶段接受不授予正式晋升或发行资格。
- 不增加新延期、不把 RR 遗留移交后续。任何会改变最终产品行为、计分或格式的决定，先停下询问 owner。

## 更新规则

本页维护当前事实；[HANDOFF](HANDOFF.md)维护任务、下一步和 owner 裁决项；阶段计划与验收定义门禁，带日期的报告保存当时证据。旧快照仅作历史追溯，不覆盖当前状态。
