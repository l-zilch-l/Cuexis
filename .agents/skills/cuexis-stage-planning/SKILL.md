---
name: cuexis-stage-planning
description: 为 Cuexis 创建、启动、重写或维护阶段计划时使用，包括 future 提纲、active 详细计划、schedule 波次、T-xx 任务卡、acceptance 验收状态和阶段交接；也响应“规划新阶段、启动阶段、排任务、调整依赖、更新阶段验收”等请求。单个 ADR 决策使用 cuexis-adr-lifecycle；普通实现或 bug 修复不要仅因涉及 docs 就加载本 skill。
---
# Cuexis 阶段计划

## 路由与权威

先读 `docs/MAP.md`，再按任务读 `docs/CURRENT_STATUS.md`、`docs/HANDOFF.md`、`docs/DOCUMENTATION_POLICY.md` 和 `docs/stage_plans/README.md`。只打开相关合同；按 `HANDOFF` 的当前任务、下一步、阻塞和验证状态接手对话，不凭旧报告推断当前工作。

当前阶段、工作项和登记册以 `CURRENT_STATUS` 为准；当前任务、下一步和阻塞以 `HANDOFF` 为准；阶段顺序以 `ROADMAP` 为准。版本、预算、上限、诊断和构建 target 从代码、schema、CMake 或生成页链接，计划只引用权威源。代码、schema、CMake 高于合同文字，合同文字高于计划，报告和历史材料只作证据。

计划可以说明已接受 ADR/Spec 授权了什么，不能自行授予公共 API、wire、默认格式、SDK 版本、发布或合并权限。

## 选择计划形态

| 场景 | 位置 | 模板 | 可见状态 | 元数据 |
| --- | --- | --- | --- | --- |
| 阶段未启动 | `docs/stage_plans/future/<stage>/plan.md` | `docs/templates/plan-outline.md` | `状态：future；未启动，仅为方向提纲` | `status: future`、`authority: none` |
| 阶段已获 owner 启动 | `docs/stage_plans/active/<stage>/plan.md` | `docs/templates/plan.md` | `状态：active` | `status: active`、`authority: owns` |
| 阶段完成或限制退出 | `docs/stage_plans/completed/<stage>/plan.md` | 保留详细计划并更新结论 | `状态：completed` | `status: completed`，所有权按保留主题决定 |

新计划直接复制对应模板，保留模板的 H1、固定标题、状态和 `cuexis-meta` 结构，用正文替换占位。future 只写候选目标、边界、入口、方向和待决问题，不写任务看板、批次、完成定义、具体命令或数值承诺。active 写可验收成果、非目标、依赖与入场门禁、决策台账、风险与回滚、任务分解、验收矩阵、证据计划和交接规则。

`check_future_stage_plans` 的精确标题和状态行只适用于 `tools/verification/check_docs.py` 中 `STAGE_PLAN_REQUIREMENTS` 列出的路径。新 future 计划按模板原名；只有命中该名单时才按名单的精确门禁处理，不要把这个特例推广到其他提纲。active 同理：遵循实际模板和对应检查器，不把某个现行计划的额外章节或标题形式强加给所有计划。

启动阶段前确认 owner 已接受启动或入口裁定、依赖有可追溯证据、基线足以支撑详细计划。启动时把提纲重写为详细计划并迁入 `active/`，在变更记录中说明替换；只改 `status` 不够。同步更新计划索引和 `ROADMAP`。多个 `active/` 计划可以并存；只有 owner 实际切换全局当前阶段时，才更新 `CURRENT_STATUS` 的可见正文与 `current_stage/current_item/current_register`。`HANDOFF` 按对话级用途更新当前任务、下一步、阻塞和验证状态。

计划中的数字只链接权威源。owner 已决定与待决定分开记录；提案、模型建议和候选能力保持原状态。不可逆点、兼容断点、失败回滚和停工判据要写具体，拒绝类合同准备反例。

Lead 在详细 `plan.md` 的批次内写明 PR 范围、创建和合并条件，以及暂缓时的恢复条件。能一起验收和回退的批次可共用同一 PR。只在计划中维护这份安排，future 提纲不预拆 PR。执行与授权边界见 [Lead 职责](../cuexis-stage-lead/SKILL.md#owner-决策与-pr-纪律)。

## 调度、任务与验收

任务卡从 `docs/templates/task.md` 复制，保留模板的七段结构和元数据外形。卡片可见状态只写一个稳定值，并与 `cuexis-meta.status` 完全一致；允许值为 `active`、`candidate`、`completed`。任务依赖只写同阶段 `schedule.md`，卡片不得定义 `depends_on`；精确题名和结构以任务模板及 `check_plan_schedule.py` 为准。

`candidate` 会接受结构检查，但不属于当前阶段派单，需要单独采用。`active` 表示已采用并可满足 schedule 前置后派发。`completed` 表示任务级退出已有实际证据，不再派发。`active` 或 `completed` 不能依赖 `candidate`；`completed` 前置可以存在，但不会再次执行。

采用任务时记录 owner 授权、基线提交或 revision、写域、输入哈希和验收入口，再同步卡片状态。共享文件按 schedule 串行汇合，不覆盖其他作者的文件，不用宽泛回退命令整理工作树。

`schedule.md` 是依赖和派单顺序的唯一入口。若阶段使用调度，保持表格外仅有单 H1、状态/日期、元数据和可选 Mermaid；检查器要求四列 `波次 | 任务 ID | 前置 ID | 可并行/独占`。波次为正整数且非降序，前置在更早波次，无前置写 `—`，模式只写 `可并行` 或 `独占`，独占波次只能有一个任务。每个 `T-xx` 卡片都要调度一次；可选 Mermaid 必须与表格节点和依赖边一致。

如果阶段有 `acceptance.md`，矩阵用任务链接或显式 ID 覆盖全部 `T-xx`，检查器也会拒绝未知 ID。矩阵写验收项、任务、阶段判定、证据和接受者。正例、反例、回归或兼容结果要来自实际执行；测试名、target 名、构建成功或结构检查不能单独证明行为。

任务状态推进顺序是：起草 `candidate`；记录采用与基线后改 `active`；完成任务级正反和回归验收并记录证据后改 `completed`；owner 接受完整阶段矩阵后更新 `CURRENT_STATUS`。设计接受、任务完成、运行验证、阶段接受和发布分别表述，前一项不替代后一项。

## 验证

文档变更后运行：

```powershell
python -B tools/check_docs.py
python -B tools/verification/check_docs_facts.py
```

阶段已有 `schedule.md`、任务卡或 `acceptance.md` 时再运行：

```powershell
python -B tools/verification/check_plan_schedule.py --stage-dir docs/stage_plans/active/<stage>
```

该检查器默认指向一个特定阶段，实际阶段必须传 `--stage-dir`。生成页受影响时先刷新生成器，再运行 `python -B tools/verification/gen_docs_map.py --check` 和事实检查。缺输入、未运行或失败都要如实保留，不能写成通过。
