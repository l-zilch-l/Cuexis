# Cuexis Documentation

<!-- cuexis-meta
id: INDEX-README
status: active
authority: index
-->

状态：现行文档入口

更新日期：2026-12-21

本文档是 Cuexis 文档的导航页，不复制产品合同、阶段证据或完整字段定义。当前项目状态只
以 [CURRENT_STATUS.md](CURRENT_STATUS.md) 为准。

定位入口：[Stage 7 阶段、计划与材料一览](stage_plans/completed/stage-07/README.md)；报告、批次与原始证据从该表直接进入。

## 当前工作入口

- **先读 [Documentation Map](MAP.md)**：它按状态列出全部合同与计划，并给出一条阅读规则；不要全仓 grep `docs/`。
- 查RPA领域词义：[Glossary](api/GLOSSARY.md)。
- 查当前进度：[CURRENT_STATUS](CURRENT_STATUS.md)。
- 新对话先读[交接页](HANDOFF.md)：当前任务、下一步、阻塞与验证状态。
- 写作模板：[templates/](templates/README.md)（plan / task / ADR / report / handoff）。
- 查 Stage 7 后的复核发现与重构批次：[Stage 7-RR 计划](stage_plans/completed/stage-07-rr/plan.md)；
  逐条问题、证据状态与拆分预算事实见[发现登记册](stage_plans/completed/stage-07-rr/findings.md)。
- 查 Stage 7A 历史实施与已接受交接：[plan-a S7A-7/8接手与决策](stage_plans/completed/stage-07/01-a/plan.md#34-s7a-78-下一轮决策首用合同与接手2026-10-07)；全局路线见[Stage 7总计划](stage_plans/completed/stage-07/plan.md)。
- 查玩法引擎两次交付与性能验收：[Stage 7.5：Partita Foundation](stage_plans/active/stage-07-5/plan.md)；Motif 原生语言与 Partita 工具链：[Stage 9.5](stage_plans/future/stage-09-5/plan.md)；实时架构、命名及实体设备/同步验收：[RPA计划（2026-10-11，已归档）](archive/stage-07-planning/03-rpa-legacy/2026-10-11-rpa-plan.md)；判定/表现解耦重构：[Stage 7-PD计划](stage_plans/completed/stage-07/04-pd/plan.md)。
- 查已受限退出的 RPA R1–R4 历史整改与限制：[RPA性能整改候选设计](stage_plans/completed/stage-07/05-rpa-new/plan.md)、[R1实施计划](stage_plans/completed/stage-07/05-rpa-new/r1/plan.md)；历史性能修改方案：[2026-10-14 已归档](archive/stage-07-planning/03-rpa-legacy/2026-10-14-rpa-performance-modification-plan.md)。
- 查方案与反例：[5/6候选实施输入](proposals/implementation-input/stage-07/s7a-5-6-design-selection.md)。
- 当前实施只在本地工作树；准入树只读保留，迁移验证与授权边界见[两树整合记录](stage_reports/stages/stage-07/90-shared/worktree-consolidation/2026-10-26-worktree-consolidation.md)。
- 查已有证据：[Stage 7分类报告索引](stage_reports/stages/stage-07/README.md)。

## 按用途查找

| 要回答的问题 | 文档类别 / 入口 |
| --- | --- |
| 为什么这样设计、是否接受 | [ADR](adr/README.md) |
| 字段和运行语义是什么 | [格式与系统Spec](formats/README.md)；发布SDK调用见 [API](api/README.md) |
| 接下来做什么、按什么门禁退出 | [阶段计划](stage_plans/README.md) |
| 哪次实现/审查/验证提供了证据 | [阶段与专题报告](stage_reports/README.md) |
| 如何构建、编码和维护版本 | [工程指南与政策](guides/README.md) |
| 尚未生产化的方案、研究或样例 | [候选输入](proposals/README.md)、[样例](examples/README.md) |
| 被取代的计划和历史背景 | [归档](archive/README.md)；旧名称见 [迁移映射](legacy-paths.md) |

## 推荐阅读顺序

带注解的完整路线——每一步读什么、每份文档回答什么问题、哪些地方最容易读错——见
[阅读顺序](guides/reading-order.md)。下面是精简版：

1. [当前状态](CURRENT_STATUS.md)
2. [项目指南](PROJECT_GUIDE.md)
3. [产品与模块边界](architecture/README.md)
   - [音乐游戏玩法抽象模型](architecture/GAMEPLAY_ABSTRACTION_MODEL.md)
4. [ADR 索引](adr/README.md)，先读 ADR 0027、0024、0025、0026、0037、0038 和 0040
5. [格式索引](formats/README.md)
   - [Gameplay Judgement Spec](formats/GAMEPLAY_JUDGEMENT_SPEC.md)（已 superseded；Gameplay I 历史候选基线）
   - [Gameplay V2 Spec](formats/GAMEPLAY_V2_SPEC.md)（Stage 7A 的 V2 字段与运行语义唯一权威，candidate）
6. [Stage 6 关闭报告](stage_reports/stages/stage-06/completion.md)（阶段已关闭并归档）
7. [指南索引](guides/README.md)
8. [API 参考](api/README.md)
9. [构建与验证](guides/BUILDING.md)

## 文档权威关系

| 文档类型 | 唯一职责 | 当前入口 |
| --- | --- | --- |
| ADR | 记录重大决策的背景、取舍和接受状态 | [adr/README.md](adr/README.md) |
| Format/System Spec | 定义稳定或候选的数据和运行语义 | [formats/README.md](formats/README.md) |
| Stage Plan | 定义阶段目标、批次、门禁和交接 | [stage_plans/README.md](stage_plans/README.md) |
| Stage Report | 保存带日期的实施、审查和验证证据 | [stage_reports/README.md](stage_reports/README.md) |
| Proposal | 记录候选合同和延期设计输入 | [proposals/README.md](proposals/README.md) |
| Example | 提供评审和验证样例，不代表生产支持 | [examples/README.md](examples/README.md) |
| Guide/Policy | 说明构建、编码、依赖和版本操作规则 | [guides/README.md](guides/README.md) |
| API Reference | 说明已发布 SDK 的入口、生命周期、诊断和兼容边界 | [api/README.md](api/README.md) |
| Current Status | 唯一的当前阶段和实现状态摘要 | [CURRENT_STATUS.md](CURRENT_STATUS.md) |
| Archive | 历史格式、历史计划和过期审视材料 | [archive/README.md](archive/README.md) |

同一事实只能有一个权威拥有者。其他文档可以有一段摘要，但必须链接权威文档，不得复制
完整字段、完整验收矩阵或当前阶段结论。

## 当前产品与架构

- [项目指南](PROJECT_GUIDE.md)
- [架构总览](architecture/README.md)
- [音乐游戏玩法抽象模型](architecture/GAMEPLAY_ABSTRACTION_MODEL.md)
- [模块边界](architecture/MODULE_BOUNDARIES.md)
- [Player 应用结构](architecture/PLAYER_APPLICATION.md)
- [RuntimeSession](architecture/RUNTIME_SESSION.md)
- [项目路线图](ROADMAP.md)
- [文档整理政策](DOCUMENTATION_POLICY.md)
- [Playback SDK API 参考](api/README.md)
- [Gameplay Judgement ABI（已 superseded）](api/GAMEPLAY_JUDGEMENT_ABI.md)
- [Gameplay V2 ABI（候选）](api/GAMEPLAY_V2_ABI.md)

## 格式和运行语义

- [格式索引](formats/README.md)
- [Chart v1/v2/v3 生产格式](formats/CHART_FORMAT.md)
- [Chart v4 接受合同](formats/CHART_V4_FORMAT.md)
- [Chart v5 谱面编写指南](guides/CHART_V5_AUTHORING.md)
- [CXC v1 接受合同](formats/CXC_FORMAT.md)
- [CXT v1 接受合同](formats/CXT_FORMAT.md)
- [CXT v2 候选合同](formats/CXT_V2_FORMAT.md)
- [Packed Chart v1 物理存储候选合同](formats/PACKED_CHART_FORMAT.md)
- [TimingMap](formats/TIMING_MODEL.md)
- [Animation Mixing](formats/ANIMATION_MIXING.md)
- [Portable Presentation v1](formats/PORTABLE_PRESENTATION.md)
- [Material/Shader v1](formats/MATERIAL_SHADER.md)

## 工程指南和政策

- [指南索引](guides/README.md)
- [构建、安装和质量门禁](guides/BUILDING.md)
- [编码、错误和线程政策](guides/CODE_POLICY.md)
- [依赖政策](guides/DEPENDENCY_POLICY.md)
- [版本政策](guides/VERSIONING.md)

## 延期设计输入

这些文档描述方向或研究输入，不是当前生产 API 或格式合同：

- [延期设计索引](proposals/deferred/README.md)
- [移动端策略](proposals/deferred/MOBILE_STRATEGY.md)
- [粒子时间轴](proposals/deferred/PARTICLE_TIMELINE.md)
- [Shader 管线历史输入](proposals/deferred/SHADER_PIPELINE.md)（字段合同见
  [MATERIAL_SHADER.md](formats/MATERIAL_SHADER.md)）

运行时脚本和逐帧脚本回调已无限期延后，不属于当前或已排期阶段。该决定及其格式影响见
[ADR 0038](adr/0038-cxc-v1-and-chart-v4-boundary.md) 和
[CXT_FORMAT.md](formats/CXT_FORMAT.md)。

## 旧路径兼容入口

根目录只保留稳定入口、状态合同和集中迁移清单；格式、指南、架构和延期设计的旧逻辑路径见
[legacy-paths.md](legacy-paths.md)。该清单映射旧名称到 canonical 文档，但不承诺旧的逐文件 URL。

## 阶段、证据和示例

- [阶段计划索引](stage_plans/README.md)
- [Stage 6 关闭报告](stage_reports/stages/stage-06/completion.md) 与
  [已归档计划](stage_plans/completed/stage-06/plan.md)
- [Foundation 交接加固已完成计划](stage_plans/completed/chart-format-foundation-hardening/plan.md)
- [Foundation 交接加固 R5 回归与交接报告](stage_reports/stages/chart-format-foundation/2026-09-17-r5-regression-and-handoff.md)
- [Chart Format Foundation 已完成计划](stage_plans/completed/chart-format-foundation/plan.md)
- [Chart Format Foundation 关闭与交接记录](stage_reports/stages/chart-format-foundation/2026-09-16-closure-and-handoff.md)
- [Chart Format Foundation 交接复核与加固决定](stage_reports/stages/chart-format-foundation/2026-09-16-handoff-review.md)
- [Stage 8 Chart v5 正式发行计划](stage_plans/future/stage-08/plan.md)
- [260830-followup 已完成计划](stage_plans/completed/260830-followup/plan.md)
- [Stage Chart Format Update 计划](stage_plans/completed/chart-format-update/plan.md)
- [Stage 4 计划](stage_plans/completed/stage-04/plan.md)
- [Stage 5 计划](stage_plans/completed/stage-05/plan.md)
- [260829 Full Review 整改计划](stage_plans/reviews/full-review-2026-08/remediation-plan.md)
- [阶段报告索引](stage_reports/README.md)
- [Chart Format Foundation F0 基线报告](stage_reports/stages/chart-format-foundation/2026-09-05-f0-baseline.md)
- [Chart Format Foundation F1/F3 实现报告](stage_reports/stages/chart-format-foundation/2026-09-05-f1-f3-semantic-model-and-codecs.md)
- [Chart Format Foundation F2 缺口闭合报告](stage_reports/stages/chart-format-foundation/2026-09-07-f2-core-gap-closure.md)
- [Chart Format Foundation F4-F6 Packed tables/IO 报告](stage_reports/stages/chart-format-foundation/2026-09-07-f4-f6-packed-tables-io.md)
- [260830-followup 最终关闭报告](stage_reports/reviews/260830-followup/2026-09-01-final.md)
- [Full Review 最终关闭](stage_reports/reviews/full-review-2026-08/2026-08-30-final.md)
- [候选提案索引](proposals/README.md)
- [候选示例索引](examples/README.md)
- [历史文档归档](archive/README.md)
