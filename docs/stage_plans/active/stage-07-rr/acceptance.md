# Stage 7-RR 阶段验收

状态：active

更新日期：2026-12-16

<!-- cuexis-meta
id: PLAN-active.stage-07-rr.acceptance
status: active
authority: owns
-->

## 阶段验收矩阵

| 验收项 | 任务 ID | 阶段判定 | 证据 | 接受者 |
| --- | --- | --- | --- | --- |
| A-01 可派单 | [T-01](tasks/T-01.md) | 基线和合同修订可复现。调度正反门禁与独立冷启动均通过。实施采用可逐卡定位 | 基线清单、正反调度日志、独立冷启动回执、采用记录 | owner |
| A-02 事实与合同 | [T-02](tasks/T-02.md)、[T-03](tasks/T-03.md) | 现行事实与源码一致。合同裁定覆盖当前 Chart v5＋Gameplay v3 接受集、显式版本识别、不支持输入拒绝、稳定诊断和回滚证据；现役旧路径仍编译或被调用时必须保留原测试与安装消费者门禁。F135 已接受映射与旧实现分开登记，运行验收交 T-06 | 事实门禁、当前目标/拒绝 fixture 表、具名处置、F135 基线与合同移交、现役路径测试清单 | owner，CI 验证可机械项 |
| A-03 RR-3 | [T-04](tasks/T-04.md)、[T-05](tasks/T-05.md)、[T-06](tasks/T-06.md)、[T-07](tasks/T-07.md) | 核对 D-05 的 R1/R5/R6 及本轮 F302/F207 扩展。默认闭包隔离候选解码并保留通用整包校验；现役旧 Chart/候选/工具闭包与安装兼容在原路径仍编译或调用时继续取证，这类门禁不构成未来旧内容维护承诺。ResourceScope 五类加载去重保持回退、寿命和失败原子性。布局与帧交付、现役消费者和删并对象各有见证；F135 按 T-06 验证分配/容量分类、非致命观测丢失、OOM 报告可用及 submit/present 真实性 | 编译闭包、帧/宿主对照、F135 故障注入及无再分配证据、合同与注释删并清单、现役测试清单、RR-3/RR-5 报告 | owner，CI 验证可机械项 |
| A-04 RR-4 | [T-08](tasks/T-08.md) | 默认/候选安装消费者、精确 shared 导出和仓内 shared Player 各有证据。F310 的完整类型/符号分类、可兼容清理和 F313/F316 的内部入口接线有对照；最终应用分层在 A-08 合验。逐组退役按[发布与迁移门禁](#发布与迁移门禁) | 安装清单、导出差分、消费者/Player 日志、分组处置 | owner，CI 验证可机械项 |
| A-05 RR-6 | [T-09](tasks/T-09.md) | A-01–A-04 与 A-06–A-10 的适用项有通过证据或事后明确接受的具名例外；T-10–T-16 和本轮全面结构清理均不得仅凭设计移交退出。ADR 0048 撤销的未来旧兼容、旧 Writer 新接口与通用迁移义务不算缺口；现役旧路径的测试/构建失败、当前目标正确性或拒绝失败不得被文档撤项关闭。P0/P1 各有处置，P2 延后有归属和恢复条件。状态指针及 Stage 7.5 前置与退出接受范围一致 | 退出报告、A-01–A-10 证据索引、发现处置表、现役测试/安装消费者状态、状态 diff、接受记录 | owner |
| A-06 会话与覆盖正确性 | [T-17](tasks/T-17.md) | RR-F509 的 Prepared owner 生命周期、RR-F508 的 unload 清零各有正反用例；RR-F501 按已接受修订验证 Presentation/GameplayOnly 内容有效性、空/移后/错线程无效、内容与有/无音频访问、表现能力及独立提交门禁。valid 不保证 commit 成功。F203 验临时覆盖登记前整批验证、失败无新 token/无部分写入、既有覆盖仍有效，修正后可继续更新 | 生命周期、状态泄漏与 T-17 有效性/独立提交用例日志；2026-11-23 F501/F203 接受记录及合同修订。未执行不得以设计接受代替通过，延后须按本页逐项接受 | owner，CI 验证可机械项 |
| A-07 实验内核、时间与成品 | T-10–T-13 | 纯运行头/链接边界、v3 判定与计分、共享时间、当前源/两种成品一致性、显式版本识别和不支持输入拒绝通过。v5 动画按原语法验收；现役旧 codec/Reader/Replay 测试照常运行，只有实现实际退役且调用清理后才可按证据不适用，不能把失败降级为撤项 | 运行/编译消费者、GP/TT/PA 向量、CXT2 动画正反例、当前成品等价与版本拒绝证据、现役旧路径测试 | owner，CI 验证可机械项 |
| A-08 会话、Player 与应用分层 | T-14、T-15，T-08 提供内部入口 | 单一生产 owner 驱动普通/判定两用途；暂停、设备恢复、重开/重载、结算和输入路由通过。F313/F316 全部 app 消费经合法边界，player_support 归 app，engine 不反向创建或依赖 app；等待超时归 Player | 会话/窗口正反例、完整准入、安装/架构阴性、默认及实验 static/shared 与 headless 证据 | owner，设备项按适用环境取证 |
| A-09 写回安全与离线工具 | T-16 | 现役 Writer/migrator 按原 P5-01–07 验证字段保真、round-trip/golden、结构化损失、输出预算、异常映射、原子提交/恢复与工具错误；F143 Windows 路径参数编码保持。仅当对应旧实现实际退役、调用清理并通过原有适用构建/测试后，其专属项才可不适用；当前目标的共享功能完整保留 | P5 向量、文件前后对照、非 ASCII/空格参数进程证据、退役/调用清理记录 | owner，CI 验证可机械项 |
| A-10 文档治理 | [T-18](tasks/T-18.md) | 分册适用正反例、发现历史保护、报告迁移和本地/CI 入口一致；实际功能的未实施/未覆盖边界明确，治理验收不替代产品验收 | 文档治理交付报告、原始输入、迁移清单、检查器自测及独立复核 | owner，CI 验证可机械项 |

A-01–A-10 覆盖本轮 T-01–T-18；T-09 是统一退出任务，必须核对全部实施分支。实验合同仍标 candidate，表示未发布；任务纳入本轮不等于已实现。ADR 0048 只撤销未来旧兼容、旧 Writer 和通用迁移的新开发义务，不删除现役构建、测试或安装消费者门禁，也不把实现失败改写为范围外。尚待创建的 schema、目标和测试由对应卡交付后运行，不能以设计检查代替产品通过。旧公共 API 的实际发布窗口按下节处理。

## 交叉验证

四组冷启动与原审查者差量复验的当期结果保留在[首轮设计报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-design-readiness-review.md)。九项修订见[Astra 报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-astra-review-resolution.md#结果与证据)，后续独立 checkout 缺口及可随仓复核的续审回执见[当前处置](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-checkout-review-resolution.md)。A-01 的现有接受只覆盖基线和派单，产品与阶段须分别验收。

主代理按任务卡复跑当前获准执行的门禁。独立冷启动使用任务卡、链接输入和采用记录，抽查 R1、R5 帧桥及一个 `NEXT` 包，确认首改位置、可复现用例、正反期望和停止条件。ADR 0048 只撤销未来旧兼容、旧 Writer 和通用迁移的新开发义务；不新设专项演练。退出时仍按原验收核对现役构建、测试和安装消费者，D20/F132 等既有缺证或失败只有在对应旧代码实际退役且调用清理有证据后才可标不适用。

2026-12-15 owner 裁定 A-08 的两项偶发故障分别验收。Windows 候选 Static Debug 上，`audio_wait_unbounded_retry` 的 Retry 后 OpenGL 关闭超时、`frozen_resume` 的 `codec.version_unsupported` 各按原窗口用例连续验证 50 次。各自 50 次有效执行均通过且故障未复发，即按环境波动接受该项。跳过、未执行不能计为通过，复发须保留失败记录。本裁定只用于这两项的验收归类，不改变运行时关闭预算、首次失败退出规则或其他测试门禁。见 [T-15 证据](tasks/T-15.md#证据)。

## 证据清单

2026-12-16，受验源码 `e98ea2b9355d99e5e55c0411957d137eb40b35a1`。F305、F312、F314、F403、F504 已按新源码核对。登记册保留 10 项开放，涉及原有保护边界的决定沿用原范围。F506 已补关闭诊断并隔离换包准备时间，旧版关闭失败的首因未证实。阶段仍 active，待 owner 最终裁定。 [修复后矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/matrix.json)、[登记册复核](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-closure/review.json)。下列较早记录仅对应各自提交。

- 每卡保留 SHA、合同修订和未提交输入哈希、preset/平台、命令、退出码、fixture、预期与实测、负例及回滚点。阶段索引注明退出基线与较早证据所用基线的差异。受影响的结论附重跑记录。批次报告按[模板](../../../templates/report.md)归档并用规定的四档结论。
- 独立 checkout 必需的复审回执与短门禁输出放进对应报告的 `evidence/`，随修订提交；写清审查 revision、范围、具体裁定及未执行项。`out/` 可留大日志和临时快照，不能作为唯一可取得的设计通过证据。历史回执或日志确实未交付时按缺失记录，重新验证当前修订，不回填过去的“原始”记录。
- 汇总合同变更、安装面、删并清单、受影响消费者与发现处置。适用的跨平台、hosted、GPU、设备或性能结果附环境和日志。目标未建、用例未执行、运行环境缺失分别记录在证据状态。
- 四组审查的范围与结论见随仓[首轮复核](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-design-readiness-review.md)、[修订报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-astra-review-resolution.md#执行记录)和 [A-01 限范围回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-14-exit/a01-limited-acceptance.json)。历史 `out/review/stage-07-rr/T-01/final-20261122/` 在本次 checkout 缺失，未重建原件。现行调度正反例由 T-09 单独记录。
- A-09 的机械检查在两个候选 Debug 构建目录中用 `ctest --test-dir <构建目录> -C Debug --no-tests=error --output-on-failure -R "rr_chart_write|rr_chart_migrator_cli|ChartMigrator|Canonical Writer|Canonical loader validates required extension"` 筛选。要求命中非空、退出码 0、合法写回保真、损失与不支持项被拒绝，失败不提交残缺输出。Windows worker 的真实子进程另按 [F143 回执](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/supplement.json) 检查参数字节与非法输入。其余平台没有本轮实测。

## 发布与迁移门禁

旧 API 逐组记录兼容新增、弃用、实际过渡发布、代表性消费者、替代稳定性及退役裁定。该组至少有一个已发布的过渡版本，替代入口通过宿主和独立安装消费者的正反用例并获准退役后，才核验旧声明与符号退出。ADR 0048 不改变本门禁，通用 SDK API/ABI 不能因旧谱维护撤项而无记录删除。其他组的现有入口随各自窗口保留。RR-4 的新旧对照、R5 渲染入口和 Judgement 晋升各按自身门槛取证。实施采用在[计划](plan.md#唯一派单授权入口)，各组与向量见[运行合同](contracts/runtime-timing.md#rr-4-逐符号兼容迁移)和[呈现合同](contracts/render-player-writer.md#兼容目标及向量)。本阶段不发布（计划 §13），A-04 核验完整分类、可兼容清理、替代接线和本轮安装消费者证据，并逐组登记仍受保护的入口、缺少的发布/稳定性证据与恢复条件。尚无实际发布基线时不要求预填退役版本；由对应 SDK 接口组维护者在后续实际发布时按 D-19 补齐证据并申请该组退出，不统一绑定 Stage 14。稳定 C ABI 本身仍归 Stage 14。仅缺未来发布条件不使本轮兼容新增判失败，也不能据此把已纳入的结构清理或消费者验证延期。

## 延后记录

2026-12-15 owner 接受 S3 范围调整（3C）。A-08 本阶段须验证候选功能正确性、真实窗口与音频时序、设备等待、失败恢复、资源清理及正式入口对未获准内容的安全拒绝。正式支持表缺少实测行时保持为空，不将 `testOnly` 参数用于发行。Stage 7.5 GE-R 在容量整改时承担实测与标定，Stage 8 在启用正式支持行前核验容量依据、适用设备、发行包正反例和发行资格。广泛设备认证随正式化承接；未覆盖设备和端点回录在 T-09 按环境分别登记恢复条件。既有实机证据只覆盖其受验范围。现役功能失败仍须处置，A-05 最终接受由 owner 决定。

`NEXT` 已按[授权入口](plan.md#唯一派单授权入口)纳入本阶段实施；不再整体移交后继。A-05 核验全部已采用任务。阶段内的延后须逐项链接任务/发现 ID、原始失败或缺证据、原因、目的阶段与责任、恢复门槛和 owner 接受记录。技术合同、当前证据结论与延后处置各按其原始时点记录。

2026-12-13 owner 决定：T-13 candidate Release 接受延后到 Stage 8，登记为具名例外；A-05/A-07 已记录的历史结论与 T-13 candidate 部分成立范围保持不变。恢复条件：Stage 8 正式化 candidate Release 时补跑 candidate ON + Release 构建、T-13 A/B/C 矩阵与安装/ABI/导出检查并接受；责任阶段 Stage 8；接受记录日期 2026-12-13。承接边界见 [Stage 8 计划范围与边界](../../future/stage-08/plan.md#范围与边界)，任务见 [T-09](tasks/T-09.md#2026-12-13-candidate-release-延后到-stage-8)。

## 合同与实际验证追踪

2026-12-16 按 `9f8fffd0` 的[同源矩阵](../../../stage_reports/stages/stage-07-rr/evidence/2026-12-16-verification/matrix.json)和[逐项判据](../../../stage_reports/stages/stage-07-rr/handoffs/2026-12-14-exit-and-handoff.md#结论)复核。较早的范围说明保留原取证条件。

本表区分已有测试入口、拟新增验收和实际执行证据。产品任务已部分启动，本表只记证据状态，治理门禁不宣称产品行为通过；未来运行时须绑定具体修订、命令、独立预期和结果。

| 关键承诺 | 合同与实现入口 | 正反验证与责任 | 本轮证据状态 |
| --- | --- | --- | --- |
| v5 接受集、整数 alpha 与拒绝旧作者语法 | [CXT2](../../../formats/CXT_V2_FORMAT.md)、[呈现合同](contracts/render-player-writer.md)；`tests/chart/behavior_candidate_tests.cpp` 的 `V5 Behavior alpha uses integers and rejects unsupported source forms` 提供已有局部样例 | T-11/T-13 完整覆盖源/成品拒绝集；已有局部样例不代替完整新链路 | 两套候选全量通过 v5 alpha、旧作者语法拒绝和成品检查，详见 F547 |
| 当前目标版本识别与拒绝 | [ADR 0048](../../../adr/0048-latest-chart-gameplay-only.md)、D-26、运行合同；现役旧 Reader/Gameplay 仅作在役实现事实 | T-01 固定当前 v5/v3 样谱与成品；T-10/T-13 验新目标入口或切换后对旧/未知组合的显式拒绝。现役旧入口及其 D20/F132 测试和缺证保持原门禁，只有对应代码实际退役且调用清理有证据后才可标不适用 | 当前 fixture、版本拒绝与现役旧路径已跑。F132 两种身份按原始字节对照。未据此退役旧入口 |
| Player 决定等待超时，SDK 不实现机制 | [呈现合同](contracts/render-player-writer.md)及 T-14/T-15 的 owner/控制路径 | T-14 软件状态与取消，T-15 平台交互/ACK 正反例 | 已验短、长、无限等待、Retry 和退出。正式资格及端点回录按 T-09 限定 |
| F203 覆盖登记前整批验证 | [Runtime 合同](../../../architecture/RUNTIME_SESSION.md)、`engine/runtime/src/runtime_session_overrides.cpp`；`tests/runtime/animation_runtime_tests.cpp` 有既有覆盖寿命/冲突测试 | T-17 新增合法混合/非法整批及已有覆盖保持用例；不能把现有寿命测试冒充原子登记证明 | 已实现并通过 T-17 第二轮用例 |
| 公共边界及旧 API 过渡 | [D-19](architecture-design.md#d-19-sdk-示例与宿主试用)、T-08 安装/导出及 T-15 架构阴性 | 安装消费者、默认/实验与 static/shared、逐组真实过渡发布证据 | 五配置已验适用安装消费者，两套 Shared 已验精确导出。实际发布条件仍按 D-19 |
| 文档结构与历史保护 | [T-18](tasks/T-18.md)、文档政策、治理/发现检查器 | 独立预期的临时 fixture、双修订历史及实际仓库阴性对照 | T-18 已完成；通过范围、独立复核及 CMake 缺输入项见[治理交付报告](../../../stage_reports/stages/stage-07-rr/implementation/2026-11-23-documentation-governance.md) |
