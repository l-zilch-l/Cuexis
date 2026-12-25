# Stage 7.5 调度

状态：active

更新日期：2026-12-21

<!-- cuexis-meta
id: PLAN-active.stage-07-5.schedule
status: active
authority: owns
-->

| 波次 | 任务 ID | 前置 ID | 可并行/独占 |
| --- | --- | --- | --- |
| 1 | [T-01](tasks/T-01.md) | — | 独占 |
| 2 | [T-02](tasks/T-02.md) | T-01 | 独占 |
| 3 | [T-03](tasks/T-03.md) | T-02 | 可并行 |
| 3 | [T-04](tasks/T-04.md) | T-02 | 可并行 |
| 4 | [T-05](tasks/T-05.md) | T-03, T-04 | 独占 |
| 5 | [T-06](tasks/T-06.md) | T-03, T-04, T-05 | 独占 |
| 6 | [T-07](tasks/T-07.md) | T-06 | 独占 |
