# Proposal Research

<!-- cuexis-meta
id: PROPOSALS-research.README
status: candidate
authority: none
-->

状态：current index

更新日期：2026-12-21

本目录保存候选设计研究和验证记录。研究稿不等同于生产 API、格式 Spec 或已实施能力；
发生冲突时，以接受的 ADR、生产 Spec 和当前状态页为准。

## 跨阶段规划

[候选计划调整方案](stage-plan-adjustment.md)用一张四轨谱核对玩法、正式发行、工具链、Studio 与共享路径的交接。Stage 7.5 两次交付与新增 Stage 9.5 的分工已写入[路线图](../../ROADMAP.md)，实际范围见[阶段计划](../../stage_plans/README.md)。

## 玩法创作与语言

Stage 7.5 GE-A 的阅读顺序是：[C++ 离线构建决策](../../adr/0049-cpp-gameplay-authoring.md) → [GE-A1 合同草案](../implementation-input/stage-07-5/stage-07-5-ge-a1-contract.md) → [受验配置与证据基线草案](../implementation-input/stage-07-5/stage-07-5-ge-a1-acceptance-baseline.md) → [阶段计划、调度与任务卡](../../stage_plans/active/stage-07-5/README.md)。ADR 记录已确认的路线；两份 GE-A1 文档仍是候选输入，不是已接受 API、ABI 或实现。玩法语义、编译、实体绑定和运行草案从[原型总览](bounded-functional-calculus/README.md)按主题进入；表现、参数与 CXT 展开另见[主题研究稿](bounded-functional-calculus/entity-presentation.md)。19 卷原始讨论稿及配套探针、场景附件已按原路径[归档](bounded-functional-calculus/source-drafts.md)；本机 `out/` 是工作副本，不作为产品验证结论。

- **用成熟玩法制谱**：[Studio 工作区和第一张谱](studio/authoring.md) → [玩法包、Chart 与 CXT](studio/gameplay-packages.md) → [实体与函数绑定](bounded-functional-calculus/entity-bindings.md)。
- **编写和组合玩法**：[双轨练习](bounded-functional-calculus/language-design.md) → [组合对照谱](bounded-functional-calculus/composition-cases.md)。语法、执行与交付按[主稿分工](bounded-functional-calculus/README.md#创作与语言主稿)查阅。
- **核对运行与反馈边界**：[Runtime 与 Player 草案](bounded-functional-calculus/runtime-player.md)，区分已认可的玩法事实、声音和画面消费、恢复与宿主责任。
- **复审设计完整性**：[Stage 7.5 候选设计完整性复审](../../stage_reports/stages/stage-07-5/verification/2026-12-21-design-completeness-review.md)，汇总输入、组合、求解、几何、Chart/CXT、Runtime 与第三方前端的未决边界。
- **追溯设计**：[接力模型](bounded-functional-calculus/derivations/semantics/model.md) · [有限表示与受控误差](bounded-functional-calculus/derivations/signals/finite-representations.md) · [旧路径映射](legacy-paths.md)。

## 延伸与早期研究

- [延伸随想：如果拿掉音符，Cuexis 还能描述什么？](bounded-reactive-systems/sketch.md)：从两拍前的落点想到数字乐器和时间回声解谜，留作毕设构想草稿。
- [Gameplay research](gameplay/README.md)
- [Gameplay V2 redesign research](gameplay-v2/README.md)
