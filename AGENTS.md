# Cuexis Agent Guide

<!-- CUEXIS_STATE_BEGIN -->
> 本块由 `tools/verification/gen_docs_map.py` 生成，勿手改；由 `check_docs_facts.py` 在预推送校验。

- 当前阶段：**Stage 7.5**；当前工作项：[stage_plans/active/stage-07-5/plan.md](docs/stage_plans/active/stage-07-5/plan.md)；当前登记册：[stage_plans/active/stage-07-5/plan.md#新增问题登记](docs/stage_plans/active/stage-07-5/plan.md#新增问题登记)；进度以 [CURRENT_STATUS](docs/CURRENT_STATUS.md) 为准。
- 交接：[docs/HANDOFF.md](docs/HANDOFF.md)（当前任务、下一步、阻塞与验证状态）。
- SDK API：`0.10.0`；日期构建：`26.12.17-1`；权威定义在 `cmake/CuexisVersion.cmake`。
- 文档入口：[docs/MAP.md](docs/MAP.md)（先读它，再按任务打开 1–3 篇）。
- 权威规则：事实以代码/schema/CMake 为准；`docs/stage_reports/**` 与 `docs/archive/**` 是证据，不是权威；`candidate`/`future`/`deferred` 不代表已实现。
- 本文件正文只写路由与硬约束，不复述事实；冲突时以上块、`docs/MAP.md` 与 `docs/CURRENT_STATUS.md` 为准。
<!-- CUEXIS_STATE_END -->

## 本文件只写“怎么做”，不写“是什么”

阶段、版本、模块规模、能力状态、格式字段一律去文档取；本文件只保留路由与硬约束。
顶部生成块是唯一例外（版本与阶段由 `--check` 保证新鲜），正文不复述事实。

## 先读什么

1. [docs/MAP.md](docs/MAP.md)：文档路由，按状态列出合同与计划；只打开与任务相关的 1–3 篇
   （复杂任务最多 5 篇，不要通读）。
2. [docs/CURRENT_STATUS.md](docs/CURRENT_STATUS.md)：唯一当前状态；阶段顺序见
   [ROADMAP](docs/ROADMAP.md)。
3. [docs/DOCUMENTATION_POLICY.md](docs/DOCUMENTATION_POLICY.md)：文档角色、状态词、元数据与生成物规则。

**权威顺序**：代码、`schemas/`、`cmake/CuexisVersion.cmake` > 合同文档（`docs/adr`、`docs/api`、
`docs/architecture`、`docs/formats`、`docs/guides`）> 计划 > 证据。
`docs/stage_reports/**` 与 `docs/archive/**` 是**证据**，不是权威；不得据其推断当前实现，也不得改写历史结论。
生成块、MAP、CURRENT_STATUS 三者冲突时：**阶段与遗留**以 CURRENT_STATUS 为准，路由以 MAP 为准，
其余事实按上面的权威顺序。

文档承诺与代码不一致时，以代码为准，并把差异登记到**当前登记册**（路径见生成块的
“当前登记册”）；不要先改代码再改合同。

## 硬约束

- 安装头必须是纯 ASCII；理由与写法见 [CODE_POLICY](docs/guides/CODE_POLICY.md)。
- `core::Result` 不得静默丢弃；异常不得跨模块边界；析构与实时路径不得抛（同上）。
- 公共头不得泄漏第三方类型、EnTT、SDL、GL/GLAD、JSON DOM；边界图与门禁入口见
  [architecture/OVERVIEW](docs/architecture/OVERVIEW.md) 与 [BUILDING](docs/guides/BUILDING.md)。
- 依赖增删必须同步 [DEPENDENCY_POLICY](docs/guides/DEPENDENCY_POLICY.md) 要求的多处记录。
- 生产源码、安装头与构建系统文件名不得带阶段/任务编号；测试与工具可以带。遗留路径登记在
  `docs/governance_rules.json` 的 `source_naming_exceptions`，规则见
  [CODE_POLICY](docs/guides/CODE_POLICY.md#文件与命名)。
- 构建、测试、格式检查、静态分析命令在 [BUILDING](docs/guides/BUILDING.md)；版本与发版规则在
  [VERSIONING](docs/guides/VERSIONING.md)。
- 改 `docs/` 后、声明完成前运行 `python -B tools/check_docs.py` 与 `python -B tools/verification/check_docs_facts.py`，本轮不推送也要执行；
  生成页变化先用对应生成器刷新。缺输入/未运行明确报告，不能计为通过；自测和严格模式见 BUILDING。
- 长任务（完整构建、容量/内存探针、hosted 重跑）先说明范围、能否做、预计耗时，等 owner 选定后执行。
- 阶段 Lead 在详细计划 `plan.md` 中写明每批 PR 的创建与合并安排，核验条件后按授权执行。
  worker 和 reviewer 向 Lead 交付改动与证据。合并授权和版本门禁遵循[版本规范](docs/guides/VERSIONING.md)。

## 工作规则

- 讨论、研究、选型或评审 Cuexis 各模块的设计时，使用
  [cuexis-designer](.agents/skills/cuexis-designer/SKILL.md)。
  设计、规划、实现或评审玩法语义（含输入、判定、规则及影响结果的优化）时同样使用该 skill，
  并先读 [Cuexis 设计原则](docs/architecture/gameplay-design-principles.md)。

- 新 plan / 报告先复制 [docs/templates/](docs/templates/README.md) 对应模板；active plan 用详细模板，
  `stage_plans/future/**` 只用提纲模板（启动时再细化）；active plan 与 2026-11-17 之后的新报告
  必须保留模板的固定 H2 标题（`check_docs.py` 会检查）。
- 改公共头、`schemas/`、CLI 选项、预算常量或格式 wire 时，**同一提交**更新对应合同文档；
  PR 的 `Docs impact` 字段必须写明更新了哪篇，确实不需要时写理由。
- 开工先读 [docs/HANDOFF.md](docs/HANDOFF.md)；收尾或暂停时更新其任务、下一步、阻塞与验证状态
  （`check_docs_facts.py` 检查字段，active 阶段超过 7 天未更新会警告）。
- 报告结论只写“成立 / 部分成立 / 不成立 / 无法核实”；没有验证证据不得写“已修复”。
- 面向 owner 的回复和代拟正文，默认使用清楚、简洁的自然段，每段只讲一个意思；用主动语态直接陈述，先写主要判断，再交代实际操作与结果。
- 禁用英文套语 `delve`、`leverage`、`foster`、`genuinely`、`truly` 和中文套语“值得注意的是”“重要的是”“简而言之”“总而言之”“最简单的理解方式是”；避免自问自答、“不是 X，而是 Y”或“X，不是 Y”的对比框架、机械总结或升华式收尾（如“结论是…”），以及罗列未做事项或不变项。
- 提交 / PR 标题：遵循 [提交与 PR 标题约定](docs/guides/COMMIT_AND_PR_CONVENTION.md)。
- 委派：适合委派的工作优先交给子代理；新建子代理时用 no-context，派单写全任务和所需上下文，不依赖父对话。
  同一议题尽量由同一代理按完整工作单元完成调查、落实和验证。仅在议题结束或确需释放名额时关闭代理，避免小查询后关闭重开、重复读库。
  原代理未关闭时，用 `send_input` 追加任务；若已关闭，优先用 `resume_agent` 恢复后再派发。
- 方案：给 owner 建议/方案时至少 5 个不同选项，写清优劣，并给出推荐与理由。

## 不要

- 不要在本文件或新文档里复述版本、预算、状态数字；链接到权威源或生成页。
- 不要用证据报告的“下一步”推断当前工作。
- 不要把 `candidate` / `future` / `deferred` 描述成已实现能力。
