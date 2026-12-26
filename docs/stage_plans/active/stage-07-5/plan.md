# Stage 7.5 Plan: Partita Foundation（通用玩法基础）

状态：active；GE-A 已获授权按调度推进，T-01 基线证据已完成；T-02 W-06 候选实现、定向验证和独立复核在候选静态范围内成立，W-06 方向已纳入候选类型计划。

更新日期：2026-12-26

<!-- cuexis-meta
id: PLAN-active.stage-07-5.plan
status: active
authority: owns
-->

返回[阶段计划索引](../../README.md)；报告入口见[独立阶段报告索引](../../../stage_reports/stages/stage-07-5/README.md)。
当前进度唯一以[CURRENT_STATUS](../../../CURRENT_STATUS.md)为准。

施工按[调度表](schedule.md)执行，验收按[GE-A 验收矩阵](acceptance.md)组织，任务卡集中在[任务目录](tasks/)；任务依赖只登记在调度表。当前已建立 T-01 至 T-07，owner 已授权按范围推进；T-02 候选预检、差分与发布事务实现已完成实现缺陷收束，`gameplay_prepare.cpp` 保持基线，GE-A1 候选实现位于中性命名的 `gameplay_plan*.cpp`。T-02 在候选静态范围内成立；owner 已通过 W-06 将“有限类型运算与显式值引用”方向纳入候选类型计划（`promoted-to-capability`），该结论不扩展为正式入口、API、ABI、成品 wire、真实编译绑定、运行时行为、Player 或容量接受；T-03/T-04/T-05 继续暂停。

## 1. 阶段定位与范围

**Cuexis Partita**（简称 **Partita**）是 Cuexis 的通用玩法体系。**Motif** 是计划在 [Stage 9.5](../../future/stage-09-5/plan.md) 引入的原生玩法描述语言。不同语言可以生成符合相同约定的 Partita 模块。谱师使用的玩法包还可以包含模板和资源。

Stage 7.5 用临时 C++ 构造接口交付 Partita 的第一套候选实现。开发者从玩法源码生成独立成品，玩家用同一条 SDK 路径游玩和回放。本阶段承接 [Stage 7-RR 的最终接受裁决](../../completed/stage-07-rr/acceptance.md#最终接受裁决)，按[两次交付](#3-工作线与实施顺序)推进：

- **GE-A1 至 GE-A5：最小可用玩法引擎。** 先让开发者改一条规则、制一张谱，在没有创作工具的机器上实际游玩。用试用结果复审第二次交付。
- **GE-B1 至 GE-B7：完整候选玩法引擎。** 补全规则、输入、创作和游玩能力，分项验证表达能力与性能。独立验收并获 owner 接受后才能交接 [Stage 8](../../future/stage-08/plan.md)。

2026-12-21，owner 同意两次交付和上述编号。GE-A、GE-B 共用本计划和[验收台账](#61-stage-75-小目标核验台账)。施工、PR 和新证据引用 GE 编号；S7B、S7C 标识原验收责任。原 GE-0、GE-R、GE-F 分别由 GE-A1、GE-B6、GE-B7 承接。第 6–9 节保留原题名，供既有交接和引用定位。阶段顺序见[路线图](../../../ROADMAP.md)。

Gameplay 留作内部旧称。现役格式、代码标识与历史证据仍用原名，后继格式的版本与迁移合同另行评审。[ADR 0048](../../../adr/0048-latest-chart-gameplay-only.md) 规定只维护当前目标。新执行行为按 [CURRENT_STATUS](../../../CURRENT_STATUS.md) 指定的组合核验。只要旧路径仍参与构建或仍有调用方，就继续运行其专属测试，保留未通过项。

玩法设计与实施遵循 [Cuexis 设计原则](../../../architecture/gameplay-design-principles.md)。**本阶段目标方案取消独立的 Gameplay 能力注册表。** Tap、Flick 等名字保留在库、验收场景和发行评审中，不要求按名字申请动作 ID，也不以名字判定能否运行。作者组合新玩法后，按[执行计划的实际需求](#s7b-0执行计划预检与拒绝验证)、执行规范、输入合同和资源前提判断能否运行。GE-A1 须按 S7B-0 明确执行规范如何标识可用运算；这不恢复玩法名称注册。迁移前仍按现役注册表的合同验证。新增内核原语须给出已有构造无法合理表达的反例。

[有界函数演算原型](../../../proposals/research/bounded-functional-calculus/README.md)以接力蓄能串联数学模型、因果反馈与有界执行，并用类型、泛型与联合选择说明如何保留触点身份；域与关系的具体写法仍在评审。[接力模板](../../../proposals/research/bounded-functional-calculus/derivations/language/modules.md)用于检验参数化创作与模块接口，[动态域](../../../proposals/research/bounded-functional-calculus/derivations/semantics/dynamic-domains.md)用跨小节生成检验身份与有界反馈。已认可的原型方向和待决项见[设计进度](../../../proposals/research/bounded-functional-calculus/README.md#读者可以依赖哪些结论)。

[共享几何定义与多种派生表示](../../../proposals/research/bounded-functional-calculus/derivations/signals/shared-geometry.md)记录已认可的跨阶段候选方向。几何来源可复用，判定结果须独立于显示网格的细分程度；三维查询仍遵循本阶段的准入边界。

## 阶段目标

玩法开发者用临时 C++ 构造接口描述规则，再用普通 C++ 编译器编译作者程序。修改规则后重新构建作品，无需重编 Player。谱师可用文本工具编辑 Chart、CXT 和公开参数，重跑可信的构建程序。玩家只需成品和运行资源。引擎开发者用相同输入复核事实、时机、状态、回放与运行成本。

**临时入口与长期实现。** C++ 构造接口和一个参考库仅在离线构建时使用。它们向本期 C++ 编译后端交付类型化描述；调用方不得把作者函数地址、宿主对象或构建期代码带入播放计划。内部表示可以调整。先编译玩法模块，再链接为玩法定义，最后绑定本曲的 Chart 和 CXT。本期可由同一工具完成这些步骤。独立验证、执行与回放需能在替换创作入口后继续使用。Motif、公开模块规范与临时入口退役归 [Stage 9.5](../../future/stage-09-5/plan.md)。

### 首版玩法构建与播放

2026-12-21，owner 确认 [ADR 0049](../../../adr/0049-cpp-gameplay-authoring.md) 的 C++ 离线构建路线。沿用有界函数演算描述规则。下表给出首条路径要验证的行为，具体接口和产物结构待评审。

| 环节 | 首版交付与核验 |
| --- | --- |
| 编写 | 玩法开发者用 C++ 类型化构造接口（EDSL）定义规则。只配一个与作者同权限的 C++ 参考库。用工程内等价写法替换库函数，核对结果与时机；再只改边界条件，核对预期差异。 |
| 绑定与编译 | 作者显式运行可信的构建程序。用 C++ 实现的 Cuexis 后端绑定本曲数据，生成编译后的 Chart、闭合玩法计划及验证依据，明确所需运行资源。给直接实体和 CXT 实例绑定同一规则、传入相同参数，核对判定行为一致且各自的身份与状态不混用。 |
| 加载与游玩 | Player 通过统一 SDK 独立预检，在没有编译器、作者源码和参考库的环境中仍可游玩。仅有源码、产物不匹配、依赖缺失、越权或超预算时给出诊断，保留原活动会话。禁止自动运行作者工具或加载作者本机代码。 |
| 记录与回放 | 固定产物、初态、配置和规范化输入及进度，按同一路径复算。对照独立预期，比较判定事实、首次公开时机、顺序、状态与故障前已交付的结果。 |

GE-A 用[四轨开区练习](../../../proposals/research/stage-plan-adjustment.md#用同一张谱检验分工)验证一张不计分的小谱：在第二轨第 16 拍按下，开启一个区域；第 18 拍的输入落在该区域内，应命中。只省去第 16 拍的输入，第 18 拍应无法命中。先以直接实体和同参 CXT 两种写法核对结果，再用一对边界输入区分改参数、等价换库和改判定条件。GE-B 用[四轨合奏](../../../proposals/research/bounded-functional-calculus/composition-cases.md#四轨合奏)等更复杂的作品核对逐项反馈、联合选择、恢复与资源成本。两类样例分别给出独立预期。

**实施前须裁定。** 离线程序按[脚本边界](../../../DOCUMENTATION_POLICY.md#脚本边界)单列创作工具合同，明确作者启动、输入输出、失败处理和诊断。首批构造、端口确认、时间与数值语义、计划表示、验证依据和现役入口迁移由 GE-A1 限定，按[准入要求](#51-新语义与执行路径准入记录)进入适用的 ADR／Spec／ABI。设计原型不直接决定产品字段、格式或执行算法。

## 2. 前置基线与依赖

RR 已交付统一会话、共享时间、成品读取和候选 Gameplay 运行路径。复用同一份准备结果和会话所有权，避免重复建立时钟、会话或已完成的结构清理。产品实施仍须逐项满足第 5 节的准入要求。

### 当前实现与验收边界

| 路径 | 能沿用的事实 | 适用限制 |
| --- | --- | --- |
| 构建与 Player | [构建选项](../../../../CMakeLists.txt)显式启用候选构建；[正式支持表](../../../../app/player/src/player_keymap.cpp)由 `formalPlayerSupportRows` 返回 | 当前表为空。[Player 准入](../../../../app/player/src/player_control.cpp)明确拒绝未获准的玩法请求。候选验证和正式发行分别验收。 |
| 成品与判定 | [成品 Reader](../../../../engine/gameplay_packed/src/compiled_global.inc)核对玩法和图版本；[编译器](../../../../engine/judgement_compile/src/beat_us_compile.cpp)处理作者等级表、计分模式和阶段窗口 | [会话准备](../../../../engine/playback/src/playback_session_prepare.cpp)复用判定内核持有的准备结果。只有带实时配置的来源才能绑定实时入口。 |
| 时间与校准 | [实时绑定](../../../../engine/playback/src/playback_session_realtime.cpp)接入输入补偿和显示提前量；[共享时间映射](../../../../engine/playback/src/compiled_clock_mapping.cpp)区分观测、推进和呈现时点 | 校准身份、谱面偏移和设备补偿分别核对。基础映射不覆盖高级设备策略。 |
| 恢复与控制 | [内存恢复用例](../../../../tests/judgement/runtime_session_tests.cpp)覆盖同一运行实例的快照恢复、身份不匹配拒绝及旧接口拒绝；[Replay 对照](../../../../tests/judgement/runtime_replay_oracle_tests.cpp)核对恢复后的历史 | 旧二进制编码及旧 Seek 接口拒绝 v3 恢复标记。内核的暂停与恢复用例不能证明所有成品实时控制入口可用。 |

[RR 最终验收](../../../stage_reports/stages/stage-07-rr/handoffs/2026-12-17-final-acceptance.md)分别记录选定回归、真机复测和 CI 的受验对象。GE-A1 按源码、工具链、构建选项、内容、设备和入口核对适用范围；差异影响的路径须复验。历史通过仅覆盖对应构建和场景。

### 能力依赖

下表列出每项验收需要的前提，施工顺序见第 3 节。依赖 S7B-0 时，先为本次使用的运算、输入和配置补齐预检、拒绝用例和独立对照，再接入功能。GE-A2 先验证构建与预检，GE-A4 补入口与回放，GE-A5 汇总首张谱的证据；GE-B 新增组合逐项扩充，GE-B5 再做综合复验。

| 验收索引 | 最低依赖 | 边界 |
| --- | --- | --- |
| S7B-0 | RR 已接受的运行路径、受限 RPA-F4 交接、7A 类型合同及现役查询与拒绝行为 | 逐入口对照执行规范、端口、资源和拒绝行为，列明旧查询调用方的迁移范围 |
| S7B-1 continuous／Slide | S7B-0；连续 Slider 另依赖连续采样子项 | handoff 不自动要求 Slider，不复用 7A preparedGrace |
| S7B-2 Flick | S7B-0；使用连续 motion 时依赖相应 S7B-1 子项 | 离散子集可独立提案，不假设轨迹已支持 |
| S7B-3 multi-contact | S7B-0、contact identity／input projection；轨迹子项另依赖 S7B-1 | 键盘多键不等于多触点能力 |
| S7B-4 action families | S7B-0 及实际消费的 S7B-1/2/3 子项 | 各动作族分项验证，允许共用实现，既有 Release/tail 不重做 |
| S7C-1 calibration | S7B-0 与实际设备／profile 合同 | 高级策略不自动接受历史 F3 生产参数或精确 AV |
| S7C-2 Ruleset package | S7B-0、已接受 Ruleset Interface | 现役有限模块实现与外部包拒绝是基线；自定义规则如何编译、链接及执行尚待裁定，不由 Gameplay 能力注册表决定 |

基线包含 PD 路径时，按[版本交接](../../completed/stage-07/04-pd/design.md#127-跨阶段交接版本与维护成本)核对实际合同修订、SDK 与安装消费者。涉及呈现时，核对 phase/outcome、FactBinding、聚合、快照恢复、Replay 及表现预算。必需绑定无法满足时在 prepare 拒绝，不能跳过 Fact 后推进 cursor。历史约束见 [PD 能力边界](../../completed/stage-07/04-pd/design.md#121-能力演进与-factbinding)。

## 3. 工作线与实施顺序

### GE-A：最小可用玩法引擎

从一张可编辑的小谱贯通构建与游玩。GE-A1 先记下成功、失败和拒绝时应观察到什么。随后每个工作包用同一工程增加一段可验证的路径，从首次可运行起记录构建、准备、输入反馈与回放成本。

| 工作包 | 交付范围 | 核验与停止条件 |
| --- | --- | --- |
| GE-A1 基线承接与架构裁定 | 按[GE-A1 合同草案](../../../proposals/implementation-input/stage-07-5/stage-07-5-ge-a1-contract.md)接收 RR 基线，固定实现、工具链、样谱、设备与入口；列出现役调用方、可复用和须替换的部分，核对遗留成本。按首张谱确定最小构造、验证依据和回退点 | 留存现役行为和独立预期，核对一次错误绑定和一次省略输入。执行语义、权限或迁移断点未获批准，停在对应设计，不启动受影响的实施 |
| GE-A2 C++ 构造接口与最小编译路径 | 显式运行可信 C++ 构建程序，用同一接口编写规则与一个参考库。绑定直接实体和 CXT，生成编译后的 Chart、闭合玩法计划、验证依据及运行资源清单 | 核对实例身份、参数与依赖。独立检查未知运算、漏报端口、冲突写入和超预算；失败不得把旧成品当作新结果 |
| GE-A3 基础规则执行与状态反馈 | 用离散输入、时间窗、具名函数、作者事实和有界状态实现开区练习。复用共享时间和会话责任，先在无头路径核对实际成品 | 比较有无首次输入、边界内外和等价替换。核对首次公开时机、状态、顺序及重复上报；不能靠播放端识别示例玩法得出答案 |
| GE-A4 Player 游玩、记录与回放 | 在明确的候选入口加载工程，独立预检并接入真实输入，给出可感知反馈。按谱面结束时刻交付结果，记录规范化输入、确认进度和身份，按同一计划复算 | 移除作者源码、参考库与编译器仍可玩。缺失资源、错误版本或回放身份不符须拒绝；准备失败保留旧会话。复算结果与独立预期对照 |
| GE-A5 第一次交付验收与设计复审 | 交付可重建的示例工程、可独立游玩的成品、回放、诊断及本轮证据。实际改谱、改规则、重建、游玩、回放，记录创作负担、表达缺口和性能风险 | 复验省去第 16 拍输入对第 18 拍判定的影响、实体与模板等价、参考库替换及失败恢复。由 owner 评审试用结果，决定补做、调整或继续；未接受前不进入 GE-B |

任务卡按候选合同约定各自门槛，合同规则只从[GE-A1 合同草案](../../../proposals/implementation-input/stage-07-5/stage-07-5-ge-a1-contract.md)引用。实施按[调度表](schedule.md)推进，合同第 5 节适用项在对应实现前评审；需 owner 裁定的触发边界见合同第 6 节。

| 任务 | 本轮候选门槛 |
| --- | --- |
| [T-02](tasks/T-02.md) | **成立（候选静态范围）**：手工构造有限类型计划已明确表达 `Observe`、`AtLeast/Exactly`、`EarliestTime`、`Subtract`、`Match`、查询、条件、值引用和受条件控制的副作用；静态预检与差分覆盖阈值、空范围、覆盖缺口、静态／增量读取、引用与标签分支、实例和路径来源、预算边界、溢出及拒绝不半发布；同一发布对象 A→无效 B 保持 A，另验证绑定旧结果的现役 `JudgementSession`；不改 Player，不做真实编译、绑定或成品验收 |
| [T-03](tasks/T-03.md) | 真实离线 C++ 编译、链接、Chart/CXT 绑定和闭合播放成品，保留阶段失败与源规则等价证据 |
| [T-04](tasks/T-04.md) | 无头真实执行行为、首次公开、失败前缀、确认与回放确定性 |
| [T-05](tasks/T-05.md) | 真实 Player 与同一 `PlaybackSession` 的路径选择、`Load`/`Reload` 分阶段失败、暂停截止、观看和独立核验 |

**复审边界。** GE-A5 要能分清编译错误、规则本身的结果和设备缺失。按试用记录逐项核对 GE-B 的必要性、先后和验收条件。改变范围时先记录受影响的原验收行、替代行为、证据及 owner 裁定，再修订本计划。首张谱跑通不关闭其他行。

### GE-B：完整候选玩法引擎

以下是第二次交付的工作范围，GE-A5 复审后再细化。每项沿用 GE-A 的可运行工程、失败对照和[统一门禁](#52-统一实现和退出门禁)。新增行为按可观察结果验收，优先让作者用现有构造组合。

| 工作包 | 交付范围 | 核验与停止条件 |
| --- | --- | --- |
| GE-B1 完善规则执行与时间语义 | 有界集合、有限迭代与日程，规则读写、事件投递、归约、输入确认和独立推进 | 验证同刻蓄能、首项先反馈与收齐后判定、前一小节影响后一小节。用预定有限容量检查上界；缺失、等待和失败须可区分 |
| GE-B2 高级输入与空间能力 | 逻辑端口与设备映射、校准、触点身份与归属、连续量、区域、轨迹、方向、速度及误差 | 覆盖换手、掉样、断连、重报、同刻竞争、超量程及配置切换。键鼠与触摸按实测范围交付；规范化输入只能验证特殊控制器的表达 |
| GE-B3 创作工具、参考库与编译优化 | 完善同一个参考库、实例引用与参数、构建期展开和静态计算、成品诊断与只读调试视图。按 S7C-2 核对规则边界 | 对照替换库、修改绑定与优化前后的结果、时机和身份；核算成品体积与准备开销。权限或资源依据不足时拒绝生成 |
| GE-B4 完整游玩生命周期 | 完善事件驱动音画、暂停与持续输入中断、恢复、固定终点及结果交付。分别验证记录、回放、快照及适用定位入口 | 同一事件不重发，暂停期间输入无效，截止后作品音画停止。区分最终判定与宿主结算；设备故障不改写事实，恢复后复核已提交前缀 |
| GE-B5 玩法表达能力综合验证 | 用四轨合奏、连续换手、方向动作、多点合击、复杂尾判、有限计数、累计量和无分数玩法等覆盖[原台账](#61-stage-75-小目标核验台账) | 每项分别给出正反输入、边界、预期、差分、恢复和拒绝范围。共用实现不能合并验收结论。无法安全表达时按第 5.3 节处理 |
| GE-B6 性能稳定与局部重构 | 按第 8 节核验剩余复制与保活成本、反馈延迟、新增负载及 S3 容量 | 同条件实测并复核语义。超额保留原值，按停止条件处置，不用历史证据替代新增负载 |
| GE-B7 独立验收与阶段交接 | 按第 9 节核对全部适用行、平台与消费者证据、遗留责任和 Stage 8 选入建议 | 逐项列出支持、拒绝与未核验范围，缺口不得计为通过。owner 接受完整阶段后才进入 Stage 8 |

GE-B1、GE-B2 可在前提明确后分别验证；GE-B3、GE-B4 只接入已有依据的组合。GE-B5 汇总各自的专项证据并做跨项对照，GE-B6 在代表性负载齐备后集中复测。若发现阻断当前交付的性能或正确性问题，先定位并处理，复验受影响的组合。一次请求只由一条执行路径决定结果。

### PR 创建与合并安排

GE-A 已获 owner 授权。阶段 Lead 按下表核对目标分支、已有 PR、验证范围与回退边界，再按授权创建草稿或沿用同组 PR。相同验收和回退范围可以共用 PR；改变分组先更新本节。Lead 在合并前按第 5 节及第 6.1 节核对最终提交的检查、复核、回归和回退依据，取得 owner 的[合并授权](../../../guides/VERSIONING.md)后执行。计划本身不授予远端操作权限。

| 工作包 | 创建或沿用条件 | 合并或暂缓条件 |
| --- | --- | --- |
| GE-A1 | 只核对基线不开 PR；可单独运行的基线工具可独立建草稿，其余随 GE-A2 | 工具能复现基线并识别故意引入的差异；缺少受验输入时暂缓 |
| GE-A2 | 构建、绑定和预检有独立样例时建草稿，可沿用 GE-A1 工具 PR | 正反例与迁移检查通过，未迁移的调用方仍走原合同 |
| GE-A3 | 成品可在无头入口执行时建草稿；与 GE-A2 不可分时沿用其 PR | 事实、状态、时机和拒绝符合独立预期，越权或不确定结果阻塞合并 |
| GE-A4 | 候选 Player 能消费 GE-A3 成品时建草稿 | 独立游玩、记录回放、拒绝与旧会话保留通过；不改正式支持表 |
| GE-A5 | 只评审不开 PR；示例与交付记录随末批或单独提交 | 证据可复现、复审意见有处置。PR 合并不代替 owner 复审 |
| GE-B1 | 复审后，调度与状态规则有独立对照时建草稿 | 错时确认、同刻归约、故障前缀和有界性通过；规则权限未定时暂缓 |
| GE-B2 | 可独立验证的输入、几何或设备配置分别建草稿；共用采样与回退的部分合并审查 | 核对量程、身份、归属、校准参数和实测条件。设备证据不足不扩大范围 |
| GE-B3 | 构建工具与优化可独立回退时建草稿 | 等价对照、依赖与拒绝通过；规则分发相关项等 S7C-2 裁定 |
| GE-B4 | 反馈、控制与恢复有成品验证入口时建草稿 | 核对校准事务、设备回执、暂停切点、终点及恢复，失败后保留正确的已提交结果 |
| GE-B5 | 随对应功能 PR 验证，跨项样例可单独建草稿 | 核对每个覆盖项的独立证据，缺项单列，不以整谱播放成功代替 |
| GE-B6 | 成本问题可复验时建草稿，共用对照和回退的修正可共用 PR | 语义回归与同条件测量通过。超预算的改动暂停合并，按第 8 节处置 |
| GE-B7 | 只组织验收不开 PR；交接材料随末批，必要时另开 | 第 9 节证据和交接清单齐全，阶段接受由 owner 单独裁定 |

涉及多项的 PR 须满足全部纳入项的条件。未满足时保留草稿，在[交接页](../../../HANDOFF.md)写明缺项及恢复条件。回退按入口撤下未获接受的候选实现，保留原活动会话与适用回归；不将新请求静默降级为旧语义。

## 4. 遗留责任与维护边界

[RR 延后记录](../../completed/stage-07-rr/acceptance.md#延后记录)明确了两项责任：GE-B6 实测 S3 容量；Stage 8 在启用正式支持行前复核容量，并补做 T-13 候选 Release 验证。旧二进制 F506 的根因仍无法核实，修正路径的复测结果只适用于受验构建。

[Stage 7 受限交接](../../../stage_reports/stages/stage-07/05-rpa-new/r4/2026-11-14-limited-exit-and-defect-handoff.md#3-遗留项处置与恢复条件)保留当时的性能、内存、GPU、设备、P7/P8、旧 DFJK 对照与 F3 限制。GE-A1 对照 RR 已接受范围核实哪些限制仍适用。已有主观听音反馈按原范围引用，仪器数据缺口单列。正式测量次数与原停止条件继续有效。

## 5. Stage 7.5 能力线的统一规则

每项能力须分别验证内存快照、Replay 和适用的 Seek 入口。普通播放跳转、既有类型化回放与成品实时控制分开验收；未支持的组合验证稳定拒绝。新能力若依赖未支持的实时跳转，须先明确合同和版本影响。

### 5.1 新语义与执行路径准入记录

每项新增语义或执行路径在开工前都要写明适用的验收场景、实现责任和以下准入依据。多个场景可共用同一实现；场景名只用于追踪验收，不对应运行时能力 ID。

```text
acceptance case and observable results
language / library / compiler / runtime ownership and affected legacy contracts
prepare-time fields and quantization
runtime state additions and snapshot representation
logical input ports / mapping / observation requirements
arbitration and ownership interaction
timing, geometry and numeric range
identity components and Replay version impact
budget profile and worst-case limits
unsupported/rejection diagnostics
current Chart / CXT / Packed / CXC representation decision
headless golden and applicable revision / rejection strategy
applicable execution / artifact version and acceptance entry
proposed Stage 8 disposition: included / candidate / deferred / rejected (for review)
```

沿用既有字段含义。语义不兼容时，按实际受影响的 Chart、Gameplay、成品编码、执行规范或 Replay 版本分别识别和拒绝。明确哪些执行配置、数值约定和输入映射参与身份校验。保留现役修订检查，不新增同义的 `semanticRevision` 字段。迁移验证限已接受的适用范围。

### 5.2 统一实现和退出门禁

每项新增语义都必须经过：

```text
proposal + threat model
  -> independent reference predicate / model
  -> typed prepare and static validation
  -> runtime implementation
  -> deterministic golden and differential tests
  -> Replay / identity / snapshot tests
  -> budget and cross-toolchain tests
  -> plan validation / rejection / migration tests
  -> Stage 7.5 acceptance evidence and recommendation for Stage 8 review
```

GE-A5 与 GE-B7 分别按交付范围提交 owner 复审和接受。正式发行选入由 Stage 8 依据第 7 节另行决定。

研究性实现、手写条目、单平台结果和只测正例的 golden 都不能单独退出。实现与参考模型必须
至少有短轨迹穷举；长轨迹可用固定种子随机化补充，但若结果依赖自动机/Pattern 编译，须增加
编译产物与独立谓词的等价性检查。跨编译器结果差异先归为阻塞，不能以“整数运算应当确定”
解释；所有几何平方、乘法和加法必须有范围证明或显式拒绝。

### 5.3 W 类缺口记录（W-class gap record）

W 类缺口沿用原分类，用于记录合同层无法安全表达的需求。判断本阶段是否存在缺口时，先核对现役编译、成品读取和运行路径。

字段定义（唯一权威）在
[SUPPORT_AND_REJECTION_MATRIX.md](../../../proposals/gameplay-v2-acceptance/SUPPORT_AND_REJECTION_MATRIX.md) §6：
`wId` / `statement` / `unableLayer` / `affectedCaseIds` / `blockedBy` / `attemptedWorkarounds` /
`stableRejectCode` / `ownerDecision` / `reviewDate`。本节只规定它在本独立阶段中的登记与引用规则，
**不重新定义字段**，也不改变其处置词。

- 遇到无法表达的跨实体约束、几何量或连续量时，**先登记** W 类缺口记录，**再**稳定拒绝；不得把无法表达
  的关系藏进 Pattern、近似为已支持语义，或留成未声明行为。
- 引用具体缺口时必须给出已登记的 `wId`。**未登记的缺口不得编造编号**；需要引用时先补登记。
- 登记**不等于**纳入：W 类缺口不进入 7A 支持集合，也不自动成为本阶段的交付承诺；是否纳入由 owner
  决策并写入 `ownerDecision`。
- 每条记录必须带 `stableRejectCode`，使拒绝可被 golden 与诊断测试机械核对。
- W 类记录描述当前无法安全表达的需求。第 5.1 节的准入依据说明拟采用的表达、验证方式和支持范围。

## 6. Stage 7.5 分批规划

下列各节保留原验收分组。第 3 节决定施工顺序，第 6.1 节按工作包分配证据责任。先验证通用运算与作者规则能否保留这些行为，再考虑增加内核机制。对现役版本已有的行为、边界和拒绝规则，替换实现时逐项回归；确需更改合同的，先提交版本影响和 owner 裁定。

### S7B-0：执行计划预检与拒绝验证

**现役入口。** [静态清单](../../../../schemas/cuexis.gameplay-capabilities.v1.json)仍声明旧玩法格式。[候选查询与解码](../../../../engine/playback/src/gameplay_candidate.cpp)使用 `gameplayCapabilities()` 和 `enabledCapabilities` 校验注册项、启用配置及修订。这是待迁移现状，不构成目标语言必须保留玩法名称 ID 的理由。[成品选择](../../../../engine/playback/src/gameplay_selected_entry_internal.hpp)构造解码上下文，[会话查询](../../../../engine/playback/src/playback_session_gameplay.cpp)还区分活动内容与待用配置。迁移前保留这些入口的现行合同和回归。

**目标。** 不再按玩法名称查询注册表，直接核验一份编译成品能否在指定入口和配置下运行。验证对象包括成品可达运算、执行规范版本、逻辑输入端口及其前提、依赖闭包、精度约定和资源上界。执行规范如何枚举或标识受支持运算、哪些前提可重算及哪些必须随成品保存，由 GE-A1 定义首批要求，GE-B3 复核扩展后的完整性。

| 责任 | 核对内容 |
| --- | --- |
| 玩法作者与参考库 | 用同一套 C++ 接口构造表达式，显式规定输入含义、精度、采样与缺失处理。动作名和模板名不决定准入 |
| Cuexis 编译后端 | 从本曲的播放入口出发，在实例化、绑定和适用的优化后汇总可达运算、逻辑端口、外部依赖及资源上界。可证明不可达的内容不增加播放要求。仍可能执行的分支须覆盖 |
| 验证器 | 按执行规范与版本重查必需运算、类型、依赖、终止性和资源证据。能从计划重算的条件直接重算，外部前提必须随成品给出。伪造或漏报需求不能获得准入 |
| Player 与宿主 | 先确定请求的是普通播放、判定还是回放，再核对该入口接受的执行规范、输入来源、时间与精度保证及可用预算。给出只读诊断，指出缺少的条件。准备失败保留原活动会话 |
| Replay 与恢复 | 核对规则、执行配置、量化、输入与恢复所需身份。同名动作不能证明兼容，身份不符时稳定拒绝 |

**对照用例。** 只用点按的谱面可以随完整包带上未使用的压感模板。移到无压感设备，未引用该模板的谱面仍能按原规则判定。若改为运行时分支可能读取必需的压力值，且没有满足约定的映射，则准备判定时拒绝。再删除成品对该依赖的声明，验证器仍须识别缺口。另用两个都被称作 Flick 的验收场景对照：一个只需起止位置，另一个还需末段观测。准备结果由真实执行计划与端口合同决定，不能由共同的玩法名称决定。

**迁移与退出。** 按入口列出旧查询、配置、身份、成品解码和消费者的替代或保留路径。复核 [CXC 入口用例](../../../../tests/cxc/gameplay_package_playback_tests.cpp)与[外部消费者](../../../../tests/external/gameplay_consumer.cpp)。迁移并验证后再按适用版本政策退役旧接口。新路径逐项覆盖未知运算/版本、该入口不支持的运算、输入或资源前提缺失、依赖漏报、超预算及不兼容回放。沿用差分与跨工具链验证。

预检不为具体动作分配注册 ID。GE-B3 按 S7C-2 在既有执行限制内裁定 Ruleset 的模块与分发边界，不能借此引入作者脚本、宿主回调或动态插件。表现资源声明及正式 Player 支持表另行核对。

### S7B-1：连续输入、区域采样、Slide 和 handoff continuity

**起点。** [编译器](../../../../engine/judgement_compile/src/beat_us_compile.cpp)处理 press、release 和 update。[运行内核](../../../../engine/judgement/src/advance_kernel.cpp)按阶段窗口、资源占用和竞争顺序选择命中对象。离散 update 事件不证明已有连续采样或接触轨迹。

**目标。** 在既有 Tap/Hold 生命周期上扩展换手连续性、Gap 恢复、连续采样和 Slider，保留已有 grace 与 Release/tail 语义。

**范围。** 连续 position/amount 规范格点、区域/轨迹域、局部坐标到判定域的量化、segment 进度、
handoff Hold、Slider continuity grace、尾部 deadline、sameContact 和多段 coverage。S7B-1 的 segment
进度只表示单一连续 Requirement 的 coverage；分段 tick 的独立计分语义属于 S7B-4。

**固定边界。** handoff 使用独立的 prepared `continuityGrace`，判定式为
`event.t < releasedAt + continuityGrace`；不得复用或覆盖 7A 的 `preparedGrace`。恢复时沿用普通命中仲裁，资源意图的现有限制见 S7B-3。
原 Hold deadline 仍为 `end+preparedGrace`；Slider deadline 为
`t1+max(window.maxLate,continuityGrace)`；Gap 中保留段号和进度；不新增运行期 Hook、`reconnect`
Fact 或 Pattern 原语。

**必须验证。** 1/4/8 ms 上报率、重采样相位、插值误差、轨迹边界含/不含、连续/断开/恢复、
sticky 与 handoff、多个 Gap 重叠、Slider 段不回退、C10-C14 矩阵、快照恢复、新头部竞争、
跨编译器宽整数一致性和真实几何量程。

**退出产物。** 换手、连续 Slider 和 `sameContact` 各有可观察行为、适用的 Spec/ABI 差异、区域或轨迹 golden、Replay 身份、预算、Packed 表达或拒绝证据及 Stage 8 选入建议。保留原 `preparedGrace` 及终止后的单资源槽位复用语义。原提案中的 `resource.handoff.v1` 只作换手用例追溯。

### S7B-2：Flick、方向、速度和位移约束

**目标。** 支持具有明确方向和连续量约束的动作。

**范围。** press/release 或 press/motion 的动作窗口、方向向量/角度、最小位移、速度区间、
方向容差、一次性量化、设备能力声明和输入丢样本处理。

**固定边界。** 所有几何和速度计算在 prepare 声明的整数域完成；不使用平台浮点容差、墙钟或
未声明的设备采样率；不能把 Flick 失败降级成 Tap 命中。

**必须验证。** 方向正交/反向/边界、零位移、过快/过慢、press-release 顺序、采样稀疏、设备
最低上报率、跨坐标系、量程溢出、重复事件和 replay identity；独立参考谓词与 runtime 差分。

**不包含。** 3D 方向斩、连续音高、自由体感控制；这些超出当前 L2 范围，需另立 ADR。

### S7B-3：多接触点、和弦、资源占用和跨 requirement 聚合

**现状。** [作者 schema](../../../../schemas/candidate/cuexis.gameplay-author.beat-us.v3.schema.json)允许资源意图 observe、consume 和 claim。[源编译](../../../../engine/judgement_compile/src/beat_us_compile.cpp)和[成品投影](../../../../engine/gameplay_packed/src/compiled_runtime_projection.inc)仅转换 observe 和 claim；显式 consume 返回 `unsupported_resource_intent`。资源意图的可编码范围与运行时的命中仲裁须分开核验。

**目标。** 支持多指/多通道输入，同时保留 requirement 间仲裁的确定性。

**范围。** 接触点 identity、生命周期、并行 requirement、chord 聚合、fanout、claimKey、槽位
复用、observe/consume 可见性、同接触点约束和有限跨 requirement fold。对新增的 fanout、并行槽位、
接触点复用、`capacity > 1` 与多触点归属，分项核对执行前提、身份、Replay 和预算。
7A 的 `fanout=1`、单一 `capacity=1` exclusive resource 和终止后的有限 slot reuse 语义保持不变。

**设计边界。** 多指 Slide 默认是多个独立 requirement 加 L3 聚合，不恢复 Pattern 积；跨 requirement
共享或交替等约束须由规则或聚合显式表达，不能隐藏在 Pattern 或 claim 副作用中。
跨实体约束若无法在现有 L2/L3 表达，先登记 W 类缺口（登记与引用规则见 §5.3）并稳定拒绝。

**必须验证。** 扩展后的同锚点 fanout 1 或声明上限内的有限 fanout、交错接触、接触点复用前后、未终止归属
阻挡、observe 同时可见、同 Tick 多手、输入顺序置换、聚合部分成功/失败、快照中接触归属和
设备上限预算；`all` 不能表示无界 fanout，必须先解析为有限上限；同时验证 7A 固定 fanout=1 和单 resource golden 未被改变。

### S7B-4：高级尾判、Lift、计数和连续动作族

**目标。** 在既有 Hold 和显式尾判基础上，增加需要额外状态、独立评级或有界重复的动作语义。原 Release/tail 保留在同一 Requirement 内，不得改变其边界或拆成隐式独立 Requirement。

**验收场景。** 高级 Hold tail/release grading、Lift、Roll/连打、有限计数、Spinner/累积量、
分段 Slider tick。各场景分别核验输入、边界、状态、回放和预算。

**共同门槛。** phase/category 独立 Fact；计量和 grading 可分别定义；累积型 measure 必须声明
采样周期敏感性，端点型 measure 必须给出一个周期的最坏延迟；计数、循环和状态数有 checked
预算；超出范围稳定拒绝。

**不自动承诺。** 研究案例可表达不等于全部进入 v5；复杂规则若需要跨 requirement 约束、3D
几何或连续音高，归入 W 类缺口（§5.3）或超出范围。

### S7C-1：校准、设备延迟和 Judgement Policy

**现状。** 复用第 2 节的时间映射、会话绑定和作者计分规则。设备等待、超时判断与处置由各平台 Player 负责。基础时间映射的验收范围不包含下列新增策略。

**目标。** 将 timing offset、input latency、窗口等级和设备能力变成显式、可复现的策略。

**范围。** `JudgementConfig`、`CalibrationProfile` 的新增策略、设备最低上报率、Life/Accuracy policy 和逻辑端口与设备配置的匹配。
输入/输出 offset 的单位、符号与应用时点沿适用版本的既有合同；v3 等级窗口与计分表复用 RR 作者规则，
v3 的新增可配置项不得让宿主覆写内容声明的规则；各版本均不得重复叠加校准。

**边界。** 校准不得读隐式历史或宿主私有类型；Chart offset、输入 offset、输出估算不能重复
叠加；profile 变更必须通过 prepare/session transaction；设备不满足能力时拒绝或按显式策略降级。

**验证。** 相同 profile 跨机器一致、正负 offset、seek/reload、profile 迁移、热插拔/设备变化、
窗口边界、identity 变化和 Replay 重放；未经批准不把设备序列号或硬件私有信息写入 Chart identity。

### S7C-2：Ruleset package、模块扩展和 Replay 演进

**现状。** [内置 Ruleset 校验](../../../../engine/judgement/src/ruleset.cpp)已有有限模块、顺序和策略检查，外部包返回 `ruleset.package_unsupported`。成品中的计分规则绑定不授予外部包加载能力。

**与首版创作工具的关系。** GE-A2、GE-A3 只验证构建期闭合的规则子集及其执行预算、写入权和冲突拒绝。C++ 参考库不作为 Ruleset 包交给 Player。GE-B1 先独立确定完整规则的执行权限，GE-B3 再据此裁定是否需要独立分发，GE-B4 验证回放身份。[Stage 9.5](../../future/stage-09-5/plan.md) 的创作模块供编译后端链接，不授予 Player 外部规则包加载权限。

**待裁定。** 这里的模块实现目录是现役 Ruleset 路径的一部分，与已取消的 Gameplay 玩法名称注册表不同。候选稿中的“清单、常量和已注册有限模块参数”仍未获接受，也不能据此排除作者函数编译成闭合计划。先用一个作者自定义规则比较构建期闭合链接与运行期静态模块两种边界，说明允许的运算、状态写入权、验证责任及不可信输入的拒绝点。

**目标。** 决定内置与分发 Ruleset 如何复用同一 Interface，并为选定路径定义不可信输入的安全边界。

**范围。** `cuexis.ruleset` package manifest、interface projection、module/fold 顺序、Hook owner、
`programPolicy`、`outcomeScope`、package identity、签名/完整性（如另行批准）和 Replay revision。

**候选边界，待裁定。** 旧提案规定 Ruleset 包复用 CXC v1 ZIP32 Stored 载体形状但不伪装成 Chart entry，并限制为 manifest、常量和有限模块参数。该限制目前是候选，不是本阶段已接受的运行合同。如考虑独立分发，须对照已有构建期闭合路径，说明另由 Player 选择引擎内置模块的必要性；相应定义状态写入权、依赖、版本身份、预算、失败与恢复。非图灵完备设计目标不等于只能调用预注册玩法模块；也不自动授予任意宿主 API、IO、随机或无界执行权限。

**验证。** 按选定路径覆盖未知运算/模块/outcome/hook、独占 owner 冲突、可交换聚合、规则策略、
适用修订识别和不兼容 Replay 拒绝；若采用独立包，再核对字节/清单置换、升级及恶意/超预算输入的时间、内存和 decoded bytes 限制。

### 6.1 Stage 7.5 小目标核验台账

下表 ID 用于追踪验收。最后一列列出负责汇总证据的工作包；箭头左侧负责先行验证，右侧负责补全或跨项复验。GE-A5 只接受实际试用范围。GE-B7 汇总全部适用行和原始证据，有条件项须写明采用或不采用的裁定依据。多行共用实现时仍分别核对正反例、预算和恢复，满足全部依赖后才能提交 Stage 8 选入评审。表内涉及发行矩阵的条目，本阶段交付建议行、验证依据与拒绝范围，正式选入依第 7 节裁定。

| ID | 小目标 | 必要产物 | 核验标准 | 工作包 |
| --- | --- | --- | --- | --- |
| S7B-0.1 | 执行需求与只读查询 | 按入口推导需求、核对执行规范和配置、列出旧查询迁移对照 | 未知运算/版本、已知但该入口不支持的运算、缺少输入或资源前提、条件满足可区分。无活动内容或配置不匹配时不得误报可用。只读查询不改变会话。规则与有效配置进入适用身份 | GE-A4 → GE-B4 |
| S7B-0.2 | 准备前检查 | 计划、端口、依赖、预算与拒绝用例 | 运算不支持、版本错误、缺必需观测或资源、依赖漏报、超限及非法组合稳定失败。无半准备状态，保留旧会话 | GE-A2 → GE-B3 |
| S7B-0.3 | 执行与回放版本 | 执行规范、成品与 Replay 版本识别、Replay header 和拒绝表 | 区分兼容扩展与语义变化。旧版本、未知版本和不兼容 Replay 稳定拒绝，不静默降级，不新增同义的 `semanticRevision` 或跨代迁移义务 | GE-A4 → GE-B4 |
| S7B-0.4 | extension fixture harness | 独立预期、C++ 构建与绑定样例、差分 runner、固定种子和报告格式 | 短轨迹穷举、边界负例、长轨迹固定种子、跨编译器逐行对照可重复；按[首版路径](#首版玩法构建与播放)提供参考库替换、成品独立播放与回放的对照用例。研究模型与产品 binary 分开 | GE-A5 → GE-B5 |
| S7B-1.1 | 连续量规范格点 | 连续 position/amount event fixture | 同设备类别在最低上报率以上格点相同；插值误差、相位和最大延迟有声明上界；低速设备稳定拒绝 | GE-B2 |
| S7B-1.2 | 区域/轨迹判定域 | 2D region、corridor、segment 的 typed domain | 边界含义、局部坐标、半宽/长度量程和转换 identity 冻结；平方/乘加不溢出，超量程明确拒绝 | GE-B2 |
| S7B-1.3 | 换手与 Gap 恢复 | 独立 continuityGrace、Gap state、timer 和 snapshot 增量 | 单独核验宽限与资源前提。不得重用 7A preparedGrace。C10-C14 全部通过；严格 `<`、零 grace、一次 Break、普通仲裁恢复和 Hook 不追溯修改均可复现；7A 无 handoff 回归保持通过 | GE-B2 → GE-B5 |
| S7B-1.4 | Slider 段进度 | segment index、progress、head/body/tail Fact | 断开恢复后段号不回退、head 只产生一次、尾 deadline 使用 `max(window.maxLate, grace)`；新头部竞争按 claimKey 决定 | GE-B5 |
| S7B-1.5 | 连续能力预算 | activity/Gap/sample/geometry profile | 真实和压力内容分别测量 activity peak、Gap timer、sample count、snapshot bytes 和 Seek；研究 96 条切片不直接冻结限额 | GE-B2 → GE-B6 |
| S7B-1.6 | Slide release/拒绝 | 支持/不支持的 Slide 表和 Packed/CXC 决策 | 缺轨迹、错误接触点、段顺序、超密度和未声明采样策略稳定拒绝；不降级成 Hold/Tap | GE-B3 → GE-B5 |
| S7B-2.1 | 方向量化 | direction vector/angle typed projection | 正交、反向、零向量和边界方向得到规范整数结果；平台浮点库和未声明容差不参与决策 | GE-B2 |
| S7B-2.2 | Flick 生命周期 | press→motion→release 状态和窗口 | 正确顺序、早/晚动作、重复 release、无 press、窗口边界和超窗口均有稳定 Fact/diagnostic | GE-B5 |
| S7B-2.3 | 位移/速度约束 | min/max displacement、speed/amount measure | 量程、单位、除零、过快/过慢和累计误差有 checked arithmetic；同一规范事件跨工具链结果一致 | GE-B2 |
| S7B-2.4 | 稀疏输入和丢样本 | sparse/duplicate/drop fixture | 声明最低上报率以下拒绝或按批准策略处理；不能把缺样本假设成静止或成功 Flick | GE-B2 |
| S7B-2.5 | Flick replay/identity | identity、Replay 和 migration golden | 改变方向表、量化、窗口或采样策略只影响规定 identity 分量；旧 Replay 不被静默解释为 Tap | GE-B4 → GE-B5 |
| S7B-2.6 | Flick 场景选入 | Stage 8 matrix entry 或 deferred record | 编码、预算、拒绝、headless、external consumer 和回滚证据齐全后才能标记 included/candidate | GE-B7 |
| S7B-3.1 | 接触点生命周期 | contact begin/move/end、source identity fixture | 接触点唯一性、重用、越界、同时结束和 device limit 有明确状态；顺序置换不改变已声明语义 | GE-B2 |
| S7B-3.2 | 多点 claim 仲裁 | claimKey/fanout/observe/slot fixture | 多触点的同锚点、交错输入、未终止归属、已终止复用和 observe 可见性与 Ruleset 一致；每事件消费数符合声明的 fanout；7A 固定 fanout=1 回归通过 | GE-B2 |
| S7B-3.3 | chord 聚合 | 多 requirement + L3 显式聚合 | 部分成功、超时、成员顺序置换、重复成员和缺成员均有稳定结果；聚合不回写 L2 Requirement | GE-B1 → GE-B5 |
| S7B-3.4 | 跨 requirement 约束审计 | W-class gap record（§5.3）或显式 aggregate contract | 同指/交替/共享资源等无法表达的关系不得藏入 Pattern；无法安全表达时生成稳定 unsupported 诊断 | GE-B1 → GE-B5 |
| S7B-3.5 | 多点 snapshot/replay | contact ownership 和 aggregate snapshot | 任意 contact/Gap/aggregate 恢复后尾部输入逐位一致；Replay 不依赖设备私有 pointer 或线程顺序 | GE-B4 |
| S7B-3.6 | 多点容量 profile | max contacts、activity、Fact 和 snapshot measurements | 设备上限、最坏候选数、聚合状态和 snapshot bytes 分别计量；超限保留旧状态并稳定失败 | GE-B2 → GE-B6 |
| S7B-4.1 | 高级 tail grading/Lift | phase-specific requirement 和 grading | 仅验证超出 7A 最小 Release/tail 的新增行为。高级 tail 或 Lift 的时间/电平边界独立计量；7A Hold/Release/tail golden 不改变；未声明尾判明确拒绝 | GE-B5 |
| S7B-4.2 | Roll/有限计数 | bounded repeat/count register | count 上限、重复输入、超计数、窗口和饱和均有边界；循环有 checked state/event budget，不允许无限 repeat | GE-B1 → GE-B5 |
| S7B-4.3 | Spinner/累积 measure | sample-period declaration、accumulator 和 grading | 采样周期进入执行前提与适用身份。周期变化结果可解释；溢出和过量采样稳定拒绝 | GE-B2 → GE-B5 |
| S7B-4.4 | Slider tick/分段事件 | finite tick anchors、coverage 和 arbitration | tick 数量、段间隙、重复命中、缺段、同接触点和段顺序有 golden；不生成未声明的动态 requirement | GE-B5 |
| S7B-4.5 | 复杂动作族分项选入 | 各场景的行为约定、所需运算与输入条件、验收矩阵行 | 分项保留 Replay、预算、适用迁移、拒绝证据和 owner 决定。共用实现不能替代各项验收 | GE-B7 |
| S7C-1.1 | CalibrationProfile 数据 | profile schema、单位/符号/范围和 identity 表 | 正负 offset、零值、越界、未知版本和迁移稳定；Chart/input/output offset 不重复叠加 | GE-B2 |
| S7C-1.2 | 应用时点和事务 | prepare/session apply 状态矩阵 | profile 只在批准时点生效；活动会话不回读文件；失败保留旧 effective profile 和旧 identity | GE-B4 |
| S7C-1.3 | 窗口/Accuracy policy | 适用版本的既有 grade table、允许扩展的 JudgementConfig 和 life policy | 复用 RR 已验收的 v3 等级/计分基础；验证新增策略与窗口边界、累计和已支持的恢复/Replay 行为；v3 宿主不得覆写作者规则，表 ID 只增不改 | GE-B1 → GE-B5 |
| S7C-1.4 | 设备能力协商 | 端口匹配与显式替代策略 | 不满足最低上报率、触摸/压力/方向能力或设备变化时按显式拒绝/降级；不写入未经批准的硬件私有 identity | GE-B2 |
| S7C-1.5 | 校准 Replay 与版本识别 | profile identity、Replay fixture、适用版本拒绝用例 | 相同输入与 profile 跨机器一致；profile 变化影响预期 identity；不兼容 Replay 明确拒绝 | GE-B4 |
| S7C-2.1 | Ruleset package manifest（若保留独立分发） | `cuexis.ruleset` manifest、interface projection 和 hash，或无需独立包的裁定依据 | 若采用独立包：package 字节/清单顺序规范化；缺字段、未知字段、重复 module 和 hash mismatch 在 prepare 失败 | GE-B3 |
| S7C-2.2 | 模块／fold 写入权 | 最终执行模型对应的写入权、归约顺序与冲突策略 | 独占写目标只有一个 owner；派生值使用可交换/可结合算子；冲突不能靠实例枚举顺序决定 | GE-A3 → GE-B1 |
| S7C-2.3 | programPolicy/outcomeScope（如适用） | 最终保留的规则来源与结果范围合同及 fixtures | 合同定义的非法组合、未声明 outcome、未声明 Hook 或越权扩展稳定拒绝；结果集合进入适用身份 | GE-B1 |
| S7C-2.4 | Ruleset package execution boundary | 按最终选定的分发/链接模型定义预算、decoded bytes、终止与副作用检查 | 若该路径允许不可信规则包，明确其可执行内容和拒绝边界；超时/超内存保留旧 session。不得把尚未裁定的静态模块方案当作已接受合同 | GE-A2 → GE-B3 |
| S7C-2.5 | Ruleset replay evolution | 规则来源身份、Replay revision 和 migration | 模块、Hook、fold 或闭合计划语义变化影响预期 identity；旧 Replay 不因“玩法名称相同”而误接收 | GE-B4 |
| S7C-2.6 | package/candidate publication | 若保留独立 Ruleset 分发，定义 entry kind 与 production/candidate matrix | Ruleset entry 不伪装成 Chart entry；source/compiled/playback 分层清晰；默认 Writer 不发布未接受 package。若规则已在构建期闭合，则记录无需独立运行期 entry 的依据 | GE-B7 |

## 7. Gameplay Evolution 与 Stage 8 的选入规则

GE-B7 按当前维护目标逐项提交验收证据、拒绝范围和选入建议。Stage 7.5 完成并获 owner 接受后，Stage 8 才评审哪些已验收能力进入正式发行。以下条件由 **Stage 8** 核对：

- Stage 7.5 所用执行语义、输入前提与 typed prepare 合同已接受，能按入口判断支持范围。
- Chart v5/CXT v2/Packed/CXC 有明确编码、identity 和 resource closure；
- 默认 Writer、candidate Writer、Playback preflight 和 Player 入口的支持/拒绝一致；
- headless golden、Replay、snapshot/seek、budget、cross-toolchain 和 external consumer 证据齐全；
- 当前目标版本识别、旧版本稳定拒绝和回滚路径可执行；
- owner 在 Stage 8 发行矩阵中明确接受。

已验收但未选入正式发行的能力仅允许通过明确的候选入口使用。默认生产入口须稳定拒绝，禁止降级为 Tap/Hold 或旧版语义。计划外能力另行立项；不得借发行选入推迟未完成的验收或改写既有字段含义。

## 验收标准

- **第一次交付（GE-A5）**：用同一示例工程各做一次仅改规则、仅改谱面参数的重建；再在没有创作工具的环境中游玩、记录和回放。核对独立预期和故意失败的变体，留存可复现输入与 owner 复审意见。
- **第二次交付（GE-B7）**：完成 S7B-0–4、S7C-1/2 当前计划范围的逐项退出、GE-B6 性能处置和独立验收。交付候选引擎、样谱、预算、版本识别、拒绝和跨平台证据及 Stage 8 交接清单，取得 owner 对整个阶段的接受。

范围调整须显式修订计划。不得用发行矩阵的 candidate/deferred、研究原型、单平台结果、只有正例的 golden 或历史报告替代应有的实现与验证。

## 8. GE-R：局部重构与性能稳定

**GE-B6** 承接 [Stage 7-RR 的 S3 容量标定](../../completed/stage-07-rr/acceptance.md#延后记录)。按拟支持的内容、设备和时钟组合实测通道、队列、结果与解码容量，记录负载、适用范围、超限拒绝和证据标识，供 Stage 8 核验。缺乏实测依据的组合不得进入正式支持表，`testOnly` 限额不作发行依据。

GE-A1 按路径核实现役成本，GE-A 至 GE-B 各工作包保留可比的负载和测量条件。GE-B6 对照编译耗时、成品体积、准备峰值、稳态和输入到反馈的延迟，检查前移计算造成的成本变化。RR 完成的结构清理沿用原验收证据；性能判断需要当前实现和适用负载的新测量。

- [当前判定内核](../../../../engine/judgement/src/advance_kernel.cpp)提交输入时复制历史容器，生成 Replay 时重建记录、待处理项与结算事件。分别核对提交频率、历史长度及快照存活时间。
- [旧内核归档](../../../../engine/judgement/src/execution_kernel_archive.cpp)涉及日志展开和恢复索引。仅在仍使用该路径时核对 receipts、accepted 和历史保活，不能按旧对象布局推断当前运行时成本。
- [呈现事务](../../../../engine/runtime/src/runtime_session_overrides.cpp)在 updateGameplay 中复制求值状态，成功后交换候选。复制、重置和旧状态释放的耗时须分别测量。

源码能确认操作存在，无法单独确定卡顿原因或预算结果。保留历史、重放、判定和事务失败语义，不得事后提高上限掩盖超额。

验证须保持当前目标 query／Snapshot／Replay 结果、页边界、故障／回滚和会话状态不可变语义；
同内容、同输入、同适用环境分别比较 correctness、Advance／呈现耗时、输入累积斜坡、
长活动内存与最终释放。进程 private commit 不代替完整语义 owning 图，present wall 不代替 GPU 时间。

原明显卡顿、renderer submit 差额与长期影响仍未完全归因。每轮先声明问题、组数、停止条件和受影响门，
不无界补跑、不继承或重置旧正式额度。新增高频／连续／多点能力须为对应负载与预算单独留档，
不能从旧密集键盘诊断或研究切片推定容量。性能范围须在新测量前明确，不能把某一次改善比例作为通用保证。

GE-B6 退出须有可复核的成本证据、语义回归及全部未解决项的具名处置。超预算的改动须修正或撤回，再按原门禁复验。对仍存在的基线缺陷，保留失败证据和受影响范围，注明责任人与恢复条件，交 GE-B7 由 owner 单独裁定。接受遗留不改变失败结果，也不授权合并超预算的改动。

## 9. GE-F：独立验收与 Stage 8 交接

**GE-B7** 独立核对最终实现及其相对首次交付的变化。按工作包和原验收 ID 记录实现点、工具差异、命令、内容、profile、环境、原始输出／hash、
必要的本地与 hosted 验证、headless／static／shared／external consumer、适用平台和未执行项。按实际影响复验新代码与新版本，旧构建的证据仅供对照。

确定性、语义或生命周期失败阻塞受影响能力；超预算保留原慢值／超额，停止条件与正式额度继续适用。
不可信内容应稳定拒绝并保留旧 active session；合同变化先进入 ADR／Spec／ABI／版本决定。
运行时脚本、逐帧 callback、宿主字节码、任意 IO／随机、动态 Requirement 与未版本化插件执行权无限期排除。

退出包包括全部 S7B/S7C 适用行的证据、GE-B6 结论、继承缺口的准确处置、能力／拒绝／依赖闭包表，
以及 Chart v5/CXT v2/Packed/CXC 表达、Replay／identity、资源 closure 和发行选入建议。
F3 与 testOnly 的改变仍需具体校准／生产接受；只退出开发阶段不自动解除。
Stage 8 必须取得本阶段当前范围的完成及 owner 接受，发行矩阵仅决定默认选入哪些已验收能力。

## 10. 排除项与旧路径

- [Stage 8](../../future/stage-08/plan.md)决定正式编码、默认 Writer、发行支持行及完整与精简 CXC 的适用范围。本阶段仅交付候选编译、独立校验、实际游玩与回放所需的产物和证据。
- [Stage 9.5](../../future/stage-09-5/plan.md)负责原生语言、最小标准库、公开模块与链接规范及跨语言验证。GE-A、GE-B 保留独立参考模型与跨 C++ 工具链差分。用多个 C++ 编译器编译同一构建程序，不能替代 Stage 9.5 的第三方前端联测。
- [Stage 10](../../future/stage-10/plan.md)负责 Studio、玩法包与库依赖工作流。本阶段的 C++ 参考库随作者程序构建，不提前实现包管理。
- 不纳入通用 Autoplay 反求、通用连续求解器、任意程序等价证明、未准入的三维查询或自由体感、通用插件、运行时脚本及稳定 C ABI。独立运行期 Ruleset 分发须按 S7C-2 另行裁定。

归档来源：[拆分前的阶段计划](../../../archive/stage-07-planning/2026-11-14-stage-07-before-gameplay-evolution-split.md)。后续阶段只消费已接受的接口和证据。

## 11. 交接

GE-A5 留下可复现的试用工程、输入与回放、实际问题及 GE-B 范围决定。GE-B7 将第二次交付的实现与验证结果按第 9 节移交。证据归[本阶段报告目录](../../../stage_reports/stages/stage-07-5/README.md)。暂停或结束时更新[交接页](../../../HANDOFF.md)的当前任务、下一步、阻塞与验证状态。

## 新增问题登记

在本节登记新发现的缺陷和合同差异，记录触发条件、受验版本、证据、影响、责任及处置。历史问题按 [RR 原登记册](../../completed/stage-07-rr/findings.md)追溯，已接受的延期见第 4 节。

**GE-F001：旋转覆盖混合的累加初值。** 已核实（源码差异）／开放。复核者：Codex。受验版本：`62a7f0cd`。[覆盖合同](../../../formats/ANIMATION_MIXING.md#override-blendgroup)要求半球对齐、加权求和后归一化。[weightedOverride](../../../../engine/animation/src/animation_mixer.cpp#L232) 的和以 [Quat{}](../../../../engine/core/include/cuexis/core/math.hpp#L24) 起算，初始 w 为 1。单个满权重的绕 Z 轴 90° 样本按当前累加式得到 45°，与合同预期 90° 不符。证据限于源码与独立算术，尚未运行产品。GE-A1 基线复核时由动画维护者补单样本、等价反号和多样本测试，核定受影响入口及处置。

**W-06：GE-A1 手工类型计划缺少合同所需的条件与公开顺序表达。** unableLayer：`L2 + format`；affectedCaseIds：`A-01`、`A-02`、`A-03`、`A-04`（原登记为 `A-01`、`A-04`）。blockedBy：已解除；T-02 已完成有限类型运算、显式值引用、路径来源、条件分支和公开顺序的候选静态实现、定向验证与独立复核；T-03/T-04/T-05 继续暂停。attemptedWorkarounds：未采用绕过合同的 workaround；按 W-06 补充稿扩展候选类型、校验器、摘要、指纹、差分和拒绝测试。stableRejectCode：`gea1.plan.condition.unsupported`（历史登记中的稳定拒绝码，当前具体缺陷使用更细的诊断码）。ownerDecision：`promoted-to-capability`，表示方向纳入候选类型计划；T-02 结论为候选静态范围成立，不表示正式 API/ABI、产品入口或解除 T-03/T-04/T-05。reviewDate：`2026-12-26`。证据：Lead clean-first 构建 116/116；`[ge-a1]` 1232 assertions / 29 cases；`[t-02]` 1267 / 30；候选发布 35 / 1；v3 无计分拒绝 7 / 1；Sol 独立只读复核成立且无阻断漏项。真实编译绑定、运行时和 Player 验收仍待后续任务。
