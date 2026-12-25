# 玩法语言原型：有界函数演算（Bounded Functional Calculus）

<!-- cuexis-meta
id: PROPOSALS-research.bounded-functional-calculus
status: candidate
authority: index
-->

状态：candidate（候选设计）

更新日期：2026-12-21

**Partita 的 Stage 7.5 首版从[阶段计划](../../../stage_plans/active/stage-07-5/plan.md#首版玩法构建与播放)读起。** 按 [ADR 0049](../../../adr/0049-cpp-gameplay-authoring.md) 用 C++ 构造玩法，后端绑定 Chart 和 CXT，Player 只执行独立验证通过的产物。GE-A 先用[四轨开区练习](../stage-plan-adjustment.md#用同一张谱检验分工)验证状态反馈，[C++ 构建示例](language-delivery.md#首版用例)用 GE-B 的四轨合奏说明如何复用条件。原生玩法描述语言 Motif 和跨语言链接归 [Stage 9.5](../../../stage_plans/future/stage-09-5/plan.md)，实现进度查[当前状态](../../../CURRENT_STATUS.md)。

要了解长期创作设计，复用现成玩法制谱看[第一次制谱](../studio/authoring.md#第一次制谱)，改玩法看[双轨练习](language-design.md)。本目录中的语法、库与编辑器示例均为研究原型。

最近一次[候选设计完整性复审](../../../stage_reports/stages/stage-07-5/verification/2026-12-21-design-completeness-review.md)指出：候选语义可继续细化，但还不足以冻结 IR 或启动产品实施。

19 卷原始讨论稿及配套探针、场景附件已从易清理的本机 `out/` 另存为[可恢复的研究材料快照](source-drafts.md)。本索引和下列主题稿是整理后的阅读入口；快照保留原始细节，二者状态均不替代阶段计划和候选合同。

**已认可保留有界函数演算作为数学描述基础。** 模型说明哪些结果成立、何时能被观察。工程复审推荐[结构化闭合计划与单一有界执行器](compiled-artifacts.md#工程候选结构化闭合计划与单一有界执行器)：前端忠实翻译，统一后端完成有限绑定，Runtime 直接执行绑定后的规则。具体实现取舍仍为候选。可从[给金槽多接一路输入](language-delivery.md#给金槽多接一路输入)看它如何处理等待、容量和回放。

[创作与语言主稿](#创作与语言主稿) · [已认可与待评审](#读者可以依赖哪些结论) · [后续设计基线评估](#后续设计基线评估) · [Stage 7.5 设计缺口](../stage-plan-adjustment.md#实施前还需确定什么) · [核对算例](#从设计到核验) · [旧路径](../legacy-paths.md)

## 创作与语言主稿

| 要完成的任务 | 先读 | 需要时再查 |
| --- | --- | --- |
| 用 C++ 构造一条判定规则 | [构建期与播放期](language-delivery.md#首版用例) | [编译与交付](compiled-artifacts.md#创作者和工具各自交付什么) · [四轨替换对照](composition-cases.md#同一张谱如何换库和交付) |
| 用四轨玩法包铺谱、改场景 | [Studio：从选包到保存](../studio/authoring.md) | [玩法包、Chart 与 CXT](../studio/gameplay-packages.md#从下载玩法到发布作品) · [一份 CXC 里有什么](../studio/gameplay-packages.md#一份-cxc-里有什么) |
| 从放置音符到换库、导出、游玩与恢复 | [四轨合奏](composition-cases.md#四轨合奏) | [十六条进度记录](composition-cases.md#十六条进度记录) · [恢复和单项改动](composition-cases.md#恢复和单项改动) |
| 自制一个方块，或把它做成可复用音符 | [实体、函数与状态绑定](entity-bindings.md) | [表现、参数与展开预算](entity-presentation.md) · [时间轴显示与写回](entity-bindings.md#cxt-编辑元数据) · [封装与复制](../studio/gameplay-packages.md#如何核对封装前后的行为) |
| 修改判定条件或组合两套玩法 | [从单个目标到双轨改线](language-design.md) | [组合对照谱：对战、错时确认与回声](composition-cases.md) |
| 查一条语句怎样写、是否合法 | [原生文法与类型](language-reference.md) | [实例与接线](language-reference.md#实例与边界) · [标准库签名](language-reference.md#标准库的最小接口) |
| 让按下发声、光环跟手、涟漪留在原地 | [属性绑定与事件绑定](entity-bindings.md#属性绑定与事件绑定) | [动态表现的封装](entity-bindings.md#用普通-cxt-封装动态表现) · [播放与恢复](entity-bindings.md#播放与恢复的边界) |
| 在游玩画面中放血条、数字或技能按钮 | [用普通实体制作作品界面](entity-bindings.md#用普通实体制作作品界面) | [文字拼贴](entity-bindings.md#文字拼贴) · [宿主分工](runtime-player.md#故障资源和结果归属) |
| 决定一局何时结束、谁来计分和结算 | [结束与结果交付](language-execution.md#一局的结束与结果交付) | [最后一刻的判定](language-execution.md#最后一刻的判定) |
| 确定谁能读到结果、何时提交 | [执行与回放](language-execution.md) | [输入进度](language-execution.md#端口与进度) · [故障边界](language-execution.md#失败的可观察行为) |
| 区分回放、练习接管和自动演奏 | [Runtime 与 Player](runtime-player.md#回放重练与-autoplay) | [输入来源](runtime-player.md#四种输入模式边界) · [暂缓的求解研究](runtime-player.md#暂缓的求解研究) |
| 引入第三方库，核对构建、发布和播放 | [库、构建与一致性](language-delivery.md) | [编译、存储与调试](compiled-artifacts.md) |

**如何处理不同稿件的差异。** 根目录主稿给出当前候选写法和行为。`derivations/` 保留专题推导和反例，按需查阅。推导中的省略类型、普通调用创建实例、隐式事实名和直接发送等旧记号只作示意。研究独立原生语言的写法时按[语言参考](language-reference.md#原生文法)声明类型、实例和具名端点；比较运行结果按[执行稿](language-execution.md#逻辑批次)逐条规则核对。

## 读者可以依赖哪些结论

[设计原则](../../../architecture/gameplay-design-principles.md)要求用少量可组合的数学抽象表达尽可能多的玩法。下列专题按设计问题归类。**已认可**指设计方向；**候选**标出还可以调整的具体选择。两者都须另行核对工程准入。

[创作与复用](#创作与复用) · [模型与反馈](#模型选择与反馈) · [语言与库](#语言与库) · [时间与空间](#时间输入与空间) · [构建与播放](#构建与播放)

### 创作与复用

创作者侧本轮讨论暂告一段落。下列方向和[两种 CXC 导出方式](../studio/gameplay-packages.md#一份-cxc-里有什么)保留为候选设计，具体工具和格式另行评审。

- **已认可：** [一张谱绑定一个玩法包](../studio/gameplay-packages.md#已确认的方向)。Chart 记录本曲编排，[普通 CXT 可以搭起完整场景](../studio/gameplay-packages.md#用普通-cxt-搭起场景)。直接实体与 CXT 实例的[玩法绑定能力相同](../studio/gameplay-packages.md#直接实体与-cxt-实例的绑定能力)。
- **已认可：** CXT 可[嵌套并逐层公开稳定成员](../studio/gameplay-packages.md#嵌套与公开成员)，与玩法模板共用静态实例化规则，也可[随附局部玩法源码](../studio/gameplay-packages.md#随-cxt-提供局部玩法源码)。
- **已认可：** 显式传入实体成员，跨实体关系可独立命名并继续参与计算。[绑定同一个实例](entity-bindings.md#类型化实例与状态绑定)即可共享状态，复制时重建内部引用、保留外部引用。模板作者声明编辑属性，时间轴标记可独立于实体生命周期。
- **待评审：** [新建时复制布局或保留整体引用](../studio/authoring.md#组合方式的取舍)、提取和解开 CXT、跨选区引用、公开成员的具体写法、同包升级与交付格式。

### 模型、选择与反馈

- **模型推导：** 用[接力蓄能](derivations/semantics/model.md)理解域、组合、归约和因果记忆；四者是否都不可消去，仍要用[边界反例](derivations/semantics/boundary-cases.md)检验。
- **方案比较：** 用有限关系推导候选、裁决结果、更新状态，沿用已有的集合与函数。事件驱动的状态转换可以作为执行方式。若统一要求联合判断等到窗口收齐，会推迟已能确定的结果；若允许未收齐的两路输入每形成一对就对外发布并继续组合，又增加了逐对身份和发布时机的承诺。两项都不随执行方式引入。内部增量计算须保持[原有的提交时机](language-execution.md#参考推进顺序)。
- **已认可：** [观察不消耗、保留多解、显式约束与归约、确定性提交](derivations/semantics/selection.md#五条组合规则)。锁定与释放由规则和有界状态表达。[快照与显式值依赖](derivations/semantics/causality.md#快照与显式值依赖)区分同刻传值和后续状态。[有界执行](derivations/semantics/execution.md#三种有界性分别检验)允许有限遍历、良基递归与有耗尽行为的显式额度。
- **已认可：** [活跃目标有上限](derivations/semantics/dynamic-domains.md#活跃目标上限和超限处理)，超限更新默认拒绝并诊断，跨轮只保留有界结果。
- **候选：** 用带键有限族表示[动态域](derivations/semantics/dynamic-domains.md)，在[关系运算](derivations/semantics/relations.md)中区分按来源映射与去重投影。
- **已认可** [按规则独立推进和局部提交](language-execution.md#逻辑批次)。同一个模板实例内允许多条规则读取同一状态，至多一条规则写入。读者取[严格早于自身逻辑时刻的值](language-execution.md#时间推进与旧状态)。需要一起生效的决策交给同一条规则。
- **已认可** [首项、收齐与各读者进度](language-execution.md#收齐与确认无贡献)分别判断。投递可共享，规则与纯转换在[同一个循环](language-execution.md#参考推进顺序)提交。内联须保留反馈时机和故障前已公开的结果。
- **已认可** [端口逐项输入](language-execution.md#逐项输入的接纳与投递)只增加一种接线来源，暂写作 `p.items`。对照[同刻分批到达](composition-cases.md#同刻输入分批到达)，每个落点分别反馈，只问有无的规则触发一次，完整读取等收齐并检查覆盖。
- **已认可** [属性绑定](entity-bindings.md#属性绑定与事件绑定)求当前值，事件绑定按已提交的公开事实逐项触发。动态表现用普通 CXT 封装，构建时确定结构和资源，播放时只维护[有界的实例数据](entity-bindings.md#用普通-cxt-封装动态表现)。
- **已认可** [作品界面](entity-bindings.md#用普通实体制作作品界面)复用普通实体和 CXT，文字由库提供素材和拼贴方法。仅计划新增一项通用渲染深度属性。暂停、退出等操作由宿主提供。
- **已认可** [事件动画起点](runtime-player.md#动画年龄与未曾显示的反馈)默认取发生时刻，可选首次公开时刻。[暂停](runtime-player.md#暂停和恢复)关闭玩法输入，冻结作品音画与判定，恢复后继续处理此前的输入。真人暂停会中断持续按压。[到达 Chart 终点](runtime-player.md#作品截止与结果交付)停止作品音画，最后的判定仍按合同确认并交付。
- **已认可** 普通游玩不允许自由拖动进度条。回放使用原记录，[练习](runtime-player.md#练习起点与真人接管)另起一轮。[自动演奏](runtime-player.md#自动演奏的职责)构造合法输入，沿用真人判定，优先对准理想时刻，允许失误。漏判不能证明谱面无解。
- **暂缓研究** [从玩法反推输入及通用求解](runtime-player.md#暂缓的求解研究)不列入阶段计划，语言、IR、Runtime 和标准库均无须为此预留能力。
- **待评审** [Runtime 与 Player 草案](runtime-player.md#仍待裁定)中的定位音效、练习与演示入口、时钟与变速、设备故障、反馈冲突，以及首条播放路径和验证范围。

### 语言与库

**首版只配一个 C++ 参考库**，用于检验作者能否用相同接口重新组合或替换规则。以下原生语法、标准库与第三方库条目保留为长期方向，本文和各专题中的原生代码及 `Std.*` 调用不约定首版 C++ 接口。

- **已认可：** [C 风格分块](language-reference.md#作者语法的书写方向)，类型、转换与捕获显式书写。[具名函数](derivations/language/functions.md#首版只定义具名函数)可局部定义、传递和返回；[泛型函数](derivations/language/generics.md)前置声明形参，调用时显式给出类型或空间，替换运算时传普通函数值。
- **初步认同：** [类型系统](derivations/language/types.md)的量纲、空间、身份、记录、变体与带键有限族，可按反例回修。
- **已认可：** 标准库、玩法库和模板逐层复用。源码[显式传参](derivations/language/modules.md#显式填写参数)，[取值时机](derivations/language/modules.md#固定参数怎样产生动态效果)由调用点表达。IDE 补全公开成员，模板作者自行说明用法、决定是否给示例。
- **候选：** 用普通记录与具名函数组织[玩法模块](derivations/language/modules.md)。
- **已认可：** [第三方库](derivations/language/libraries.md)由作者维护描述和实现，工具生成公开接口、可链接产物和构建记录。工程[逐条锁定依赖](derivations/language/libraries.md#依赖锁定与多版本共存)，允许多个补丁版本共存。外部成员用模块名或别名限定，共享声明可直接传值，独立记录显式适配。

### 时间、输入与空间

- **已认可：** [时间与节拍](derivations/signals/time.md)区分点和差量，局部时间显式映射，精确比例保留到量化边界。同刻按有限批次和显式依赖求值，允许延迟确认。
- **已认可：** 谱面声明[逻辑端口](derivations/signals/input-ports.md)，Player 用可复用、可版本化的设备配置映射并检查兼容性。按端口保留带身份、时间、来源和类型的观察，[采样之间由玩法解释](derivations/signals/input-ports.md#采样之间由玩法解释)，[断连按缺失处理](derivations/signals/input-ports.md#设备断连按输入缺失处理)，不补发释放。标准库封装窗口、计数和相邻样本；按发生时间处理，单调推进确认边界，按[查询的确认条件](language-execution.md#缺失提前确定与迟到)尽早给出结果。
- **已纳入草案**的[单点计数](language-execution.md#单点计数)沿用窗口计数的提前确认条件。只问同刻的数量条件是否成立时，可用[标准库的单点写法](derivations/signals/input-ports.md#同一时刻的两次按下)表达条件。具体函数名仍为候选。
- **已认可：** [连续时间查询](derivations/signals/continuous-queries.md#已认可的五条原则)保留开闭边界与孤立点，连续与采样由作者选择，函数求值与查询求解分开检查。[共享几何](derivations/signals/shared-geometry.md)按需派生轨迹、区域、距离场与网格，显示细分不得改变判定。
- **候选：** [有限表示与受控误差](derivations/signals/finite-representations.md)用余弦、相切与永久挖洞说明数值误差、查询结果和跨步资源的区别。示例精度不构成平台承诺。

### 构建与播放

- **已认可** [一局可无音乐或使用多首音乐](language-execution.md#一局的结束与结果交付)。首版按 Chart 指定的时间结束。玩法作者决定是否计分，SDK 在通知正常结束前提供最后的公开结果，宿主负责记录与结算界面。
- **已认可：** [完整 CXC 可编辑，精简 CXC 仅播放](../studio/authoring.md#保存工程与导出作品)。两者共用编译后的 Chart、Gameplay 和运行资源；完整包另带原始 Chart、CXT、玩法源码及完整的玩法包内容。
- **已认可的长期方向：** [多个语言前端共用一套后端](language-delivery.md#多语言接入的工程边界)。首版只接入 C++ 构造接口。统一后端负责实例化、静态链接与整体验证。Player 只使用经验证的播放产物。[编辑工程](entity-bindings.md#玩法源码与编译产物)时，Studio 提示未知语言或缺少编译器；编译输入变更后，依赖谱面禁止沿用旧产物预览或发布。
- **已认可：** [构建期](compiled-artifacts.md#用双轨练习划分编译期与运行期)消解静态依赖、共享结构并有限特化，保留实例与事实身份。[播放期](compiled-artifacts.md#player-怎样准备和推进)分开管理只读计划、活跃状态和追加式历史。用 [FlatBuffers 与 Zstandard](compiled-artifacts.md#二进制可读视图与压缩)表示和压缩玩法载荷，从同一 Schema 派生 JSON 视图，可选调试映射把逻辑键连回源码。
- **已认可** 首条实现用[一套推进循环](language-execution.md#参考推进顺序)，后端[按读者选择状态存储](language-delivery.md#按读者选择状态存储)。优先覆盖只读值和单规则自读自写。按需准入有界的跨规则读取，暂缓通用版本回收。作者沿用现有声明。
- **工程候选，待裁定：** [按参考键逐个尝试](compiled-artifacts.md#从一次触发到一次提交)，受阻时只保留具体查询和必要证据，条件解除后从头重算。与[只在读取处暂停的定长规则帧](compiled-artifacts.md#何时从重算改为保留现场)比较重算和驻留成本。[正文尝试次数](language-delivery.md#等待与重试的计量)有条件上界，日程和查询复查仍需单独核算。
- **已认可的设计方向。** [按执行计划预检](../../../stage_plans/active/stage-07-5/plan.md#s7b-0执行计划预检与拒绝验证)，取消独立 Gameplay 能力注册表；Tap、Flick 等名称不对应运行时能力 ID。作者声明输入与精度前提，编译器汇总实际可达运算与需求，验证器独立核对，Player 按执行规范、入口、设备和预算判断。受支持的运算如何被执行规范标识仍需设计；未用模板和仅供创作的库不增加播放要求。
- **工程准入：** [资源验证](language-delivery.md#按执行计划验证资源)分开核对存储、吞吐与确认进度。产物结构和玩法语义分别验证。数值配置、容量实测、生产格式和版本、验证器与适用工具链的一致性证据须按[阶段合同](language-delivery.md#与产品阶段的交界)另验。

## 后续设计基线评估

**建议以有界函数演算和当前执行语义作为后续设计的比较基线。** 后续讨论可以直接引用下列行为，用能改变结果的反例提出修订。工程路线仍按[七项复审](#工程简化的复审顺序)保留改选条件。

| 评估对象 | 建议沿用的内容 | 需要重审的情形 |
| --- | --- | --- |
| [可观察区别保留原则](../../../architecture/gameplay-design-principles.md#可观察区别保留原则) | 作为长期评审依据。压缩或回收前，检查相同后续操作下的接纳、事实、时机、故障与恢复。 | 新消费者需要原先未承诺的身份、次序或历史时，重新核对相关摘要和预算。 |
| [单点计数](language-execution.md#单点计数) | 作为输入语义的对照。范围增加单点，复用已有去重、确认、等待和提交规则。 | 要求不同触点、第一对身份或一段时间内的近似同时按下时，用来源、候选和时间窗口另行表达。 |
| [结构化闭合计划与单一执行器](compiled-artifacts.md#从改谱到回放) | 作为首选工程候选。构造接口保留读取条件，后端与 Runtime 负责验证和推进。 | 若与独立预期对照时出现不同的首次提交或故障前缀，先查读取与提交顺序。若性能不达标，分别核对扫描、复查、重算和历史保留成本。 |

单点计数可以在[参考循环](language-execution.md#参考推进顺序)内求值，无需增加日程种类或开放未收齐的集合。具体触发能否及时提交，仍取决于实际输入进度和同一条规则更早的依赖。[四轨合奏](composition-cases.md#四轨合奏)把这三项放在同一张谱里。两次恢复的播放时间与确认边界相同，提示和消费进度不同。首版用 C++ 构建的产物核对独立预期、设备承诺、资源预算和实际恢复。双前端对照留待多语言接入。本次评估不冻结 IR 或产品格式。

## 工程简化的复审顺序

下面汇总本轮工程候选，按复审顺序列出取舍和能推翻它的检查。用同一张谱比较创作、构建、独立验证、播放和恢复的总成本。表内不划定产品批次。

| 主题 | 当前推荐 | 关键检查 |
| --- | --- | --- |
| [规则执行与调度](compiled-artifacts.md#如何执行一条会等待的规则) | 只在显式读取处等待，答案确定后从头尝试。 | 昂贵前缀的重复工作与定长规则帧的驻留成本；同刻故障前保留哪几次提示。 |
| [有界性与验证](language-delivery.md#有界性如何验证) | 用结构上界和输入承诺复算，构建与加载共用检查。 | 新增逐项路线后，单条突发、累计待决、查询复查和恢复分别核算。 |
| [状态与历史](language-delivery.md#按读者选择状态存储) | 只读、单规则当前值、跨规则有限版本表。 | 读者在 400 等待，写者推进到 410，恢复后能否取回 390 的版本。 |
| [函数与数据](language-delivery.md#函数值怎样通过验证) | 有限目标与按值捕获；沿显式数据流传播。 | 间接调用隐藏的递归、跨步环境增长，以及分支合流导致的误拒绝。 |
| [输入与时间](language-execution.md#捕获组与端口确认) | 组的旧边界判迟到，端口的相关组最小值判收齐。 | 相同端口进度能有不同接纳决定；断连、暂停和尾段仍需设备证据。 |
| [连续数学与几何](language-execution.md#连续数学的首条工程路径) | 按所求答案分别准入点值、有限曲线和特定存在性查询。 | 区分连续进入时刻、量化报告与首次采样命中。 |
| [IR 与编译产物](compiled-artifacts.md#哪些信息必须随计划交付) | 开放和闭合共用结构化计算，只交付执行和复核所需的信息。 | 移除源码和调试映射后能否独立拒绝错误计划、定位故障并复算回放。 |

## 从设计到核验

| 要防止的误判 | 可复查的对照 |
| --- | --- |
| 新作者必须先学求解器才能改谱 | [缩窗、换策略、改线](language-design.md#手算与回放对照)，解释左轨在哪个检查点失去交接。若做不到，先复查[库接口和学习成本](language-design.md#复杂性放在哪里)。 |
| 最终分数相同就算行为相同 | [只响一次的提示音](composition-cases.md#只响一次的提示音)与[投零和不投](composition-cases.md#传零与不传)，核对独立反馈、故障与恢复。 |
| 取最新状态或同步一份副本就足够 | [两次判门](language-execution.md#同一实例的两次判门)分别检查同刻读旧值、迟到确认和不读余额的分支。 |
| 当前触点足以还原全部反馈 | [两帧之间的一次短触](composition-cases.md#两帧之间的一次短触)检验同一设备槽先后两次接触留下的画面。 |
| 确定有动作就能拿到每个落点 | [同刻输入分批到达](composition-cases.md#同刻输入分批到达)区分一次提示、逐项反馈与收齐后读取。 |
| 确认边界没变就无需复查 | [同刻第二个键](language-execution.md#单点计数)在边界不变时确定两项计数条件。分别在其前后恢复，再核对重报、提示次数和故障前缀。 |
| 复用位置就能复用身份 | [同一格上的两个目标](language-execution.md#同一格上的两个目标)与[显式配对](language-reference.md#从两列事件得到所有可行配对)，区分旧目标、缺键、未分配和等待。 |
| 实现结构相同就算验证通过 | 首版用[参考库替换与独立预期](language-delivery.md#首版用例)比较事实、时机、状态和拒绝位置；[与现役路径的衔接](compiled-artifacts.md#与现役路径的衔接)优先保留 RR 理清的维护责任。 |

[研究索引](../README.md) · [Stage 7.5 计划](../../../stage_plans/active/stage-07-5/plan.md)
