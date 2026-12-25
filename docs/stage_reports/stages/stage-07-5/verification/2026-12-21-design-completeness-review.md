# Stage 7.5 候选设计完整性复审

状态：evidence

更新日期：2026-12-21

<!-- cuexis-meta
id: REPORT-STAGE-07-5-DESIGN-COMPLETENESS-20261221
status: evidence
authority: none
date: 2026-12-21
-->

## 结论

- **部分成立：候选设计已形成可继续细化的共同语义骨架，但还没有完成端到端闭合。** 类型、显式连接、状态可见性、事件身份、输入确认、确定性次序和资源拒绝已有较多相互引用的候选说明；输入生命周期、确认进度、创作级组合、求解证据传递、Chart/CXT 根关系及 Runtime/Player 仍有待裁定项。
- **成立：显式性原则应继续保留。** 类型、转换、参数传递与捕获显式书写，同时约束作者理解成本和自研编译器维护成本。该原则属于现行设计原则和候选语言方向，尚不等同于生产语言合同。
- **部分成立：路线 4 的端到端纵切适合作为跨层审查工具。** 它能暴露作者、构建、验证、播放与回放之间的断点；目前证据不足以把它定为唯一首条产品路径或据此冻结 IR。
- **成立：Stage 7.5 的 38 项小目标仍按正式计划逐项负责。** 一个纵切或一个复合样例不能替代计划台账中的逐项验收，也不能替代 GE-R 性能与容量验证或 GE-F 独立验收。
- **无法核实：产品兼容性、真实性能收益和实施可行性。** 本轮没有构建、运行产品、测量 RR 性能或验证 Studio/Player 交互；文档审查不能补足这些证据。

本轮不建议冻结 IR、开始产品实现或据此拆分实施卡。继续设计时应先收敛会改变玩家可观察结果的合同，再回到 IR 与编译产物进行设计复审。

## 范围与方法

本轮先阅读 [Cuexis 设计原则](../../../../architecture/gameplay-design-principles.md)，再交叉复审玩法语言的类型、函数、输入、时间、执行、交付、连续查询、几何、实体绑定与 Runtime/Player 原型；同时核对 Studio 的 Chart/CXT/玩法包关系、候选计划调整方案及 Stage 7.5 正式计划。复审也参考了三组代理的独立只读审查意见：玩法语言与执行、Studio 与创作者流程、IR/Runtime/输入与几何。

复审问题是：候选设计的作者可观察行为是否足以连贯描述；关键输入、时间、身份、数值和资源前提是否能跨模块追踪；一个创作者能否从持久化 Chart 经 CXT/玩法包构建到 Player 播放；哪些边界是有意的保守准入，哪些仍缺规则或证据。

复审以文档和只读源代码交叉核对为主。没有构建或运行 Player/Studio，没有执行性能、容量、设备或完整编译链测试，也没有读取 `out/` 证据。以下意见属于候选设计完整性判断，不是产品行为验收。

## 执行记录

```text
候选设计文档与 Stage 7.5 计划：只读交叉复审
独立设计审查：3 个领域方向，只读意见
产品构建 / 测试 / Studio 或 Player 运行 / RR 性能测量：未运行
python -B tools/check_docs.py：exit 0；861 篇 Markdown 与 20 个候选 JSON/CXT 通过；CMake target facts 未检查（缺少 CUEXIS_TARGETS_FILE）
python -B tools/verification/check_docs_facts.py：exit 0
python -B tools/verification/gen_docs_map.py --check：exit 0
```

## 结果与证据

| 结论 | 证据（file:line） | 状态 |
| --- | --- | --- |
| 设计原则要求先尝试以现有组合构造表达玩法，并把显式类型、依赖传递和转换纳入编译器维护成本；原则本身不指定唯一演算或 IR。 | [gameplay-design-principles.md:11,25,82](../../../../architecture/gameplay-design-principles.md) | 成立 |
| 输入模型区分观察、正常结束、缺失与真实释放，也提出端口进度 `W` 和有限接纳时长 `L`；但从暂停中断持续输入、断连/释放到作者可查询结果的端到端合同，以及进度记录分批对接纳结果的影响仍需裁定。需要明确规范记录 `P[j]` 的语义、进度承诺由谁产生，以及同一设备观察在不同进度推进序列下允许或不允许得到不同接纳结果；重放和同刻边界随之确定。 | [input-ports.md:110-149](../../../../proposals/research/bounded-functional-calculus/derivations/signals/input-ports.md)、[language-execution.md:146-186](../../../../proposals/research/bounded-functional-calculus/language-execution.md)、[runtime-player.md:250-264](../../../../proposals/research/bounded-functional-calculus/runtime-player.md) | 部分成立 |
| 函数、闭包、类型化输入和带身份的结果足以讨论全局输入分配；但仍缺少一条面向玩法包作者和普通谱师的完整例子，证明跨多个实体/音符的联合仲裁怎样由 Chart、CXT、库和规则接线组成。先用现有语义做贯通样例，遇到最小反例后再考虑新增语义。 | [entity-bindings.md:24-34](../../../../proposals/research/bounded-functional-calculus/entity-bindings.md)、[composition-cases.md](../../../../proposals/research/bounded-functional-calculus/composition-cases.md)、[gameplay-packages.md:21-45,78-108](../../../../proposals/research/studio/gameplay-packages.md) | 部分成立 |
| 点值函数可求值，不代表任意连续真值集合都能在有界成本内求出。原型已把函数类型、函数调用/捕获成本、连续查询证明和资源界分开；证明性质如何随高阶函数、泛型、闭包、第三方模块传递，以及复杂终止证明的准入边界仍未形成统一、可实现的合同。 | [functions.md:81-87,127-146](../../../../proposals/research/bounded-functional-calculus/derivations/language/functions.md)、[continuous-queries.md:61-88](../../../../proposals/research/bounded-functional-calculus/derivations/signals/continuous-queries.md)、[language-delivery.md:82-98,162-186](../../../../proposals/research/bounded-functional-calculus/language-delivery.md) | 部分成立 |
| 连续查询和共享几何已区分点求值、存在性、边界定位、精确时间返回与量化输出；三维定义、查询和网格构造也已分开。当前不能据此承诺任意变形三维实体求交、运行时切割/补面、通用隐式曲面提网格或任意扫掠体查询。各查询要按误差、输出表示与最坏预算分别准入。 | [language-execution.md:232-247](../../../../proposals/research/bounded-functional-calculus/language-execution.md)、[continuous-queries.md:61-88](../../../../proposals/research/bounded-functional-calculus/derivations/signals/continuous-queries.md)、[shared-geometry.md:28-53,73-77](../../../../proposals/research/bounded-functional-calculus/derivations/signals/shared-geometry.md) | 部分成立 |
| 玩法包、Chart 与嵌套 CXT 的创作方向已有说明，但 Chart 中本曲实体如何成为玩法语言的根/输出、如何与 CXT 展开身份及最终闭合播放计划合成，尚缺一份从持久化源文件到 Player 输入的规范贯通样例。该关系会影响 IR 的根、实例身份与创作材料边界。 | [gameplay-packages.md:21-27,47-68,78-108](../../../../proposals/research/studio/gameplay-packages.md)、[entity-bindings.md:24-34](../../../../proposals/research/bounded-functional-calculus/entity-bindings.md)、[compiled-artifacts.md:117-128](../../../../proposals/research/bounded-functional-calculus/compiled-artifacts.md) | 部分成立 |
| Runtime/Player 已有部分方向决定，但定位长音效、练习与演示入口、统一时钟与变速、暂停边界输入、设备故障、反馈冲突、最终确认尾段与旧入口迁移仍待裁定。时钟和确认尾段先于音频定位成为闭合阻塞；其结果会改变计划、恢复点和回放内容。 | [runtime-player.md:248-268](../../../../proposals/research/bounded-functional-calculus/runtime-player.md)、[language-execution.md:272-291](../../../../proposals/research/bounded-functional-calculus/language-execution.md) | 部分成立 |
| 结构和资源验证不能证明第三方前端忠实翻译源码。候选交付稿已要求前端身份、构建记录和跨前端差分对照，但前端身份规范化、信任/证明责任及哪些证据随包交付仍须形成实施合同。 | [language-delivery.md:40-50,162-186,190-192](../../../../proposals/research/bounded-functional-calculus/language-delivery.md)、[compiled-artifacts.md:138-144](../../../../proposals/research/bounded-functional-calculus/compiled-artifacts.md) | 部分成立 |
| 递归证明形态、跨步闭包增长、有限时间内反复触发、无理接触边界的可返回形式与三维几何扩展，是已识别的能力边界。无法证明或超出预算时拒绝是候选设计的有意行为；这些例子本身不证明必须新增语义，但须保留在未来准入反例中。 | [functions.md:133-146](../../../../proposals/research/bounded-functional-calculus/derivations/language/functions.md)、[language-delivery.md:90-128](../../../../proposals/research/bounded-functional-calculus/language-delivery.md)、[continuous-queries.md:80-88](../../../../proposals/research/bounded-functional-calculus/derivations/signals/continuous-queries.md)、[shared-geometry.md:35-53,77](../../../../proposals/research/bounded-functional-calculus/derivations/signals/shared-geometry.md) | 成立 |
| 阶段计划把首条纵切、准入决定、逐项台账、GE-R 和 GE-F 分开；当前记录不足以跳过这些门槛。路线 4 可用于检验端到端，但不等于产品路线、计划修改或实施授权。 | [stage-plan-adjustment.md:88-104](../../../../proposals/research/stage-plan-adjustment.md)、[plan.md:74-89,291-335](../../../../stage_plans/active/stage-07-5/plan.md) | 成立 |

建议后续讨论依次收敛：输入生命周期及进度/迟到合同；Chart/CXT/玩法包的根与联合仲裁贯通例；受控数值误差、连续查询和几何准入边界；Runtime/Player 时钟、暂停、末尾与回放；第三方前端身份和忠实性验证。之后再回到 IR/编译产物并对照 RR 迁移边界。此顺序是复审建议，不是已裁定的阶段计划。

## 限制与未做

- 文档能证明当前写下了哪些候选方向，不能证明这些规则能由编译器实现，也不能证明跨前端结果一致。
- 本轮没有重测 Stage 7-RR 性能、内存或播放延迟；候选设计中“构建期优化可减轻运行时”的收益仍需 GE-R/对应基准验证。
- 本轮没有穷举所有玩法、几何算法或设备进度模型。三名代理提供独立设计审查，不构成产品测试或用户验收。
- 本报告不把未决问题自动转换为新语义、正式缺陷、W-class 记录或 Stage 7.5 验收项。

## 对登记册与合同的影响

本轮只新增候选设计复审证据和索引入口；不修改 ADR、生产 API、Schema、Stage 7.5 计划或登记册，不改变实施权限。现行阶段验收仍以 `docs/stage_plans/active/stage-07-5/plan.md` 的基线、批次规则和小目标台账为准。待 owner 认可后，Lead 再判断哪些设计结论需要进入正式合同或计划登记。
