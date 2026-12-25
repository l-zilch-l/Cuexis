# Stage 7.5 GE-A 验收

状态：active

更新日期：2026-12-21

<!-- cuexis-meta
id: PLAN-active.stage-07-5.acceptance
status: active
authority: owns
-->

本页只组织 GE-A 的任务级验收，不代表 Stage 7.5 已完成，也不替代 [GE-A1 合同草案](../../../proposals/implementation-input/stage-07-5-ge-a1-contract.md)。GE-B 和 Stage 8 的验收仍按[主计划](plan.md)执行。

## 验收矩阵

| 验收项 | 任务 ID | 阶段判定 | 证据 | 接受者 |
| --- | --- | --- | --- | --- |
| A-01 基线与受验配置 | [T-01](tasks/T-01.md) | 基线、工具链、样谱、入口和正反预期可复现；缺失项明确登记 | `out/review/stage-07-5/ge-a/T-01/` | Lead；范围变化由 owner |
| A-02 计划与预检 | [T-02](tasks/T-02.md) | 类型、依赖、预算、拒绝和诊断边界可以在准备阶段核对 | `out/review/stage-07-5/ge-a/T-02/` | Lead |
| A-03 编译、链接与绑定 | [T-03](tasks/T-03.md) | 模块编译、玩法链接、Chart/CXT 绑定顺序正确，失败阶段可区分 | `out/review/stage-07-5/ge-a/T-03/` | Lead |
| A-04 基础规则执行 | [T-04](tasks/T-04.md) | 首谱的离散输入、时间窗口、事实和有界状态符合独立预期 | `out/review/stage-07-5/ge-a/T-04/` | Lead |
| A-05 Player、记录与回放 | [T-05](tasks/T-05.md) | 无作者工具仍可游玩；暂停、重开、回放和失败恢复符合合同 | `out/review/stage-07-5/ge-a/T-05/` | Lead |
| A-06 首次交付证据 | [T-06](tasks/T-06.md) | 只改谱、只改规则、替换参考库和故意失败的对照齐全 | `out/review/stage-07-5/ge-a/T-06/` | Lead |
| A-07 GE-A5 复审与交接 | [T-07](tasks/T-07.md) | 证据可复现，GE-B 范围和未支持项有具名处置，交 owner 复审 | `out/review/stage-07-5/ge-a/T-07/` | owner |

## 退出规则

- 任务级通过不等于 GE-A 交付接受；GE-A5 必须由 owner 单独复审。
- 候选合同、研究探针、单平台结果和只有正例的测试不能替代任务级正反验收。
- 发现需要改变 GE-A 可观察行为时，停止受影响任务，先修订合同和调度，再继续实施。
- GE-A5 未接受前不得把 GE-B 工作包标为已进入实施，也不得把 Stage 7.5 标记为完成。
