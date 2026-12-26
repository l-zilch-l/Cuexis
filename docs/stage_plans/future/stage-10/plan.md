# Stage 10 计划（提纲）：Studio 与创作/发行工作流

状态：future；未启动，仅为方向提纲

更新日期：2026-12-21

<!-- cuexis-meta
id: PLAN-future.stage-10.plan
status: future
authority: none
-->

本文件是**未启动阶段的提纲**，不是执行计划。启动本阶段时，用 [plan.md](../../../templates/plan.md)（详细规划协议）重写，并在变更记录里注明替换关系。

归档来源：[ADR 0048](../../../adr/0048-latest-chart-gameplay-only.md)、[ADR 0049](../../../adr/0049-cpp-gameplay-authoring.md)、[旧 Stage 7 Studio 计划](../../completed/stage-07/plan.md)、[Chart v5 计划](../../active/chart-format-update-for-v5/plan.md)、[Stage 8 发行计划](../stage-08/plan.md) 与 [Stage 9.5 Motif 原生语言与 Partita 工具链](../stage-09-5/plan.md)。

## 阶段目标

候选，未承诺：建立面向启动/发行时已选定当前 Chart＋Gameplay 目标的独立 Cuexis Studio。Studio 是作者工具，不建立第二套 Chart 编译、Judgement、Runtime 或 Presentation 求值路径；首个发行版纳入的能力集合由启动时的发行范围决定，不并行维护多代格式。

## 范围与边界

- 编辑、预览和发行使用当前目标的正式 Writer、CXT/Packed Chart 与已验证播放组合。按实际采用的 Stage 9 表现能力和 Stage 9.5 工具链补集成验证。
- 按 [RR §24](../../completed/stage-07-rr/findings.md#24-统一实施前设计裁定2026-11-23)承接已验收的 Chart 基础/codec/tools 分层、资源生命周期、公共类型边界和单一会话 owner。RR 仍承担 v3 实验实现与验证，Stage 8 承担正式验收；Studio 以启动/发行时已选定的当前 Chart＋Gameplay 目标为准，不承担旧 Writer、旧谱读取或通用迁移；现役旧路径测试缺口保持开放。必要样谱重制为当前目标。所选额外实验组合须有独立试用依据，接口是否公开仍按 SDK 成熟度决定。
- Studio 编辑当前 Chart 作者源和 CXT v2，Packed Chart 是确定性编译产物。若采用 [Stage 9](../stage-09/plan.md) 已接受的 Chart v6 二维渲染遮罩，Studio 整体使用 v6 Reader/Writer 保存轮廓、目标与拍位变换，不同时保留 v5 输出。
- 预览工作台、发行工作流和资源工作流都必须复用 Player 已验收的求值路径；本阶段不因 Studio 需要而修改 Chart、Input、Judgement、Replay 或 FrameSnapshot 语义。
- Studio 用 [Stage 9.5](../stage-09-5/plan.md) 的 Motif 编译器和 Partita 链接工具构建作品，通过公开接口读取第三方合规模块。内置玩法 IDE 只提供 Motif 语言支持，第三方编译器与语言适配由社区维护。
- 打开工程时，分别检查语言、编译器和模块产物。未知语言或缺少编译器要主动提示。输入和锁定依赖仍匹配、产物验证通过时可继续使用；缺少匹配产物时仍可编辑保存，但禁止预览和发布所有直接或间接依赖它的谱面。
- 与 Stage 11–14 的边界：本阶段不做曲线/高级表现、平台规模化、稳定 C ABI 或发行后的能力扩展。

## 入口条件

- Stage 7 已接受的 Gameplay 基线及所需 RR 交付有可定位的实现与验收记录；设计接受或历史受限退出不替代 Studio 所需能力的证据。
- Stage 7.5 中首个 Studio 发行所选能力已被接受。
- Stage 8 Chart v5 + Gameplay v3、CXT v2 / Packed Chart 正式验收完成，正式 Writer 与已验证播放组合有可定位证据。
- Stage 9 中首个 Studio 发行所需的 Presentation 扩展已交付并接受。
- 启动前须取得 Stage 9.5 原生工具链与公开模块链接的验收记录，以及临时 C++ 创作入口的迁移与封存记录。
- 若采用 PD 基线，[PD 细则 §12.3](../../completed/stage-07/04-pd/design.md) 的预览与控制合同已接受。

## 已确认约束

- Studio 是作者工具，不建立第二套 Chart 编译、Judgement、Runtime 或 Presentation 求值路径；不直接编辑 Packed Chart。
- Viewport、Timeline 和拖动时间预览必须复用 PlaybackSession；Studio 的判定结果必须与 Player 和 external consumer 一致。
- 拖动时间复用所选内容/玩法版本已接受且实际验证的 Seek；RR v3 实验完成或 Stage 8 格式正式化均不自动提供新 Seek，尚不支持的请求须明确拒绝。未接纳的 UI 请求可合并，已接纳的可靠控制必须有实际终态。
- 采用 PD 基线时遵守 [PD 细则 §12.3](../../completed/stage-07/04-pd/design.md)：Undo/Redo 不使用 Runtime mutation guard 实现；编辑后沿共同 compile/prepare 构建带文档 revision/请求身份的候选，编译/prepare 失败不替换旧软件预览；软件已提交后设备激活失败保留实际软件版本与回执并进入 Suspended；结果不明时沿原操作查询/收束，不能把超时或取消请求当作已回滚；不承诺跨设备原子回滚。
- 按 §12.3 收束设备阶段：旧编译结果在软件安装前复核请求身份，已产生副作用的旧操作必须收束，后续编辑不构成自动取消；恢复复用原合同允许的重试/重建/关闭，设备阶段重试不得重做软件提交；重新选择旧文档也须走合法新事务，不增加常驻第二套预览运行状态。
- 作者文档版本、已提交软件预览版本、最后成功画面来源和可用状态分别显示；旧 CPU 图不证明旧预览仍有设备许可。全域确认后物化或首次 present 失败，不撤回软件提交或作者编辑。
- 保存沿 [RR Writer 与显式迁移](../../completed/stage-07-rr/contracts/render-player-writer.md#p5内部-writer-与显式迁移)分离文本/损失报告与文件发布；编辑器决定告知、覆盖、另存或取消，自动保存也遵守该决定。RR 内部 Writer 的同版 Chart v3/v4 支持不等于 v5 保存已实现；Studio 接入启动/发行时已选定当前 Chart＋Gameplay 目标的正式 Reader/Writer，并在选中 v6 时整体使用 v6 保存流程，不同时保留 v5 输出；复用已有保真、损失和发布机制，不另建通用写回框架。保存只面向当前目标；旧内容不新增迁移或兼容回写义务。旧路径仍在构建或当前调用时，其专属 Writer/迁移回归测试和既有缺口继续按原门禁处理；只有实际退役并清理调用后才可撤除。离线编译/打包仍拒绝有损交付，通用 SDK API/ABI 过渡窗口按各自合同保留。
- 按 [D-19](../../completed/stage-07-rr/architecture-design.md#d-19-sdk-示例与宿主试用)区分官方应用内部工具和第三方 SDK：内部 Writer、应用支持库与控制器不因 Studio 使用而安装或成为编辑器 SDK；第三方只用已安装公开面，实际缺口沿独立实验包试用与成熟度接受处理。预览复用已有会话控制实现，文档/Undo 状态归 Studio，不复制普通/判定两套控制权。
- StudioPreferences、布局、最近项目、自动保存和本机路径不得写入 ProjectConfig、Chart 或 CXC 内容语义。
- 多视口不是本阶段隐含能力：若产品需要，另行比较独立 session 与共享 session 多端的运行状态、控制和资源成本；两者都使用同一求值实现，不能仅增加 ConsumerId 就宣称获得独立 Renderer。
- Studio 不暴露 World、EnTT、OpenGL、JSON DOM 或 Packed 内部实体给公共 SDK。

## 候选方向（非承诺）

启动时可能按以下工作线细化，均未承诺：

- 创作内核：当前 Chart authoring document、CXT v2 Template/Prototype/Pattern、参数编辑、Chart schema 校验、Undo/Redo、atomic save、样谱重制入口、resource reference diagnostics。
- [制谱与开发](../../../proposals/research/studio/authoring.md)共享工程和预览。谱师使用实体库、播放器和时间轴，开发者在原生 IDE 中查看公开接口、编写规则。按 [CXT 编辑元数据](../../../proposals/research/bounded-functional-calculus/entity-bindings.md#cxt-编辑元数据)映射实例属性。
- [玩法包](../../../proposals/research/studio/gameplay-packages.md)提供库、可编辑布局和资源。每张谱面选一个玩法包；导入另一包时提示保存并新建工程或取消。作者可显式配置社区工具或导入匹配的产物，打开工程不自动运行随包工具。
- 选入二维渲染遮罩时，提供画布轮廓、目标绑定与时间线编辑，沿 PlaybackSession 拖动预览。二维判定裁切留待 [Stage 11](../stage-11/plan.md) 验收后再扩展编辑器。
- 预览工作台：Playback、Input preview、Judgement preview、作者定义的事实和状态预览（按谱面声明显示分数、连击等）、Presentation Environment、Model/Geometry preview、FrameSnapshot。
- 发行工作流：Source Project validation、玩法包与第三方合规模块校验、依赖锁定、CXT 有限展开预览、Packed Chart compile、实体规模与 Packed entry 上限的门禁诊断（门禁值以 Stage 8 与格式合同为准）、CXC closure check、source/compiled identity inspection、playback entry validation。
- 资源工作流：Asset Browser、portable Model import、Skybox/Environment resource、Material/Shader diagnostics、resource closure、importer profile、capability profile。
- 若未来纳入分段重建，须先接受显式任务/取消合同，不能把同步 Seek 的成功改成"已开始"。

## 待决问题（启动前必须回答）

1. 首个 Studio 发行版纳入哪些 Stage 7.5、Stage 9 与 Stage 9.5 能力？由 owner 在启动时批准。
2. 是否需要多视口；若需要，选独立 session 还是共享 session 多端？由产品所有者在启动时决定。
3. Studio MVP 与正式产品的边界由谁定义、何时冻结？由 owner 决定。
4. 哪个实际交付基线提供首版所需的预览事务与 Seek；若包含 PD，由哪个已接受批次提供 §12.3 的实现与证据？未覆盖的内容版本能力须显式选择范围。
5. 设备阶段的重试/重建/关闭恢复策略采用哪种已接受形态？由 owner 与 Runtime owner 在启动时决定。

## 验收标准

启动时定义。当前只写方向性判据：

- Studio、Player 与 external consumer 使用同一 PlaybackSession/Runtime 路径，判定结果一致。若选入状态反馈，用 [Stage 8](../stage-08/plan.md) 的无分数样谱对照编辑预览、保存重开和打包播放后的事实、状态与后续判定。
- 若选入 CXT 编辑映射，用提前创建的下落音符对照：时间轴只标目标拍位，拖动只写回该实例的目标拍位，撤销和重开后预览一致。仅移除编辑声明、保留相同实参时，打包播放结果一致。
- 若首版选入 v6 视觉编辑，用移动圆窗样谱跑通编辑、保存重开、预览、编译与打包，对照同一拍位在 Studio 与 Player 中的裁切结果；该发行整体使用 v6 Reader/Writer。
- 新创作默认使用启动/发行时已选定的当前 Chart＋Gameplay 目标；采用 v6 时整体使用 v6 Reader/Writer，不同时保留 v5 输出。作者源与 CXT v2 可编辑、保存、校验和重新加载，Pattern 展开结果可预览且与 Packed 编译结果一致。
- CXC 打包产物可直接被 Player 播放；编译/打包在发布前失败保持上一份有效文件和软件预览，发布或恢复失败按实际文件状态报告，不虚报完成。
- 用一个含第三方模块的玩法包新建谱面并核对锁定依赖。在缺少编译器时先使用匹配产物，再修改依赖源码。确认提示准确，能保存工程，旧预览不会冒充新结果，受影响谱面无法预览或发布，独立谱面仍可使用。补齐通过验证的匹配产物后恢复。
- 同版保存重读及字段保真、用户拒绝/另存/覆盖均有对照；不新增旧谱迁移验收项；必要样谱重制为当前目标，现役旧路径既有测试缺口保持开放。发布前拒绝保持原文件，发布或恢复失败保留可用备份并报告实际阶段，不把恢复尝试记作已回滚。预览准备失败不替换旧软件状态，运行期故障按实际控制阶段恢复，不扩大作者事务的回滚范围。
- Studio 的正式 v3 组合及所选额外实验组合与 Player、独立安装消费者分别对照；Seek 按实际支持版本验证成功或明确拒绝。内部作者工具不进入 SDK 安装面；不新增旧谱兼容、旧 Writer 或迁移开发；现役旧路径仍按原测试门禁处理，缺证不得改记为通过或不阻塞。当前目标样谱绑定独立行为预期。构建、安装消费者和发布门禁保持完整。
- 若采用 PD 基线，预览替换按 §12.3 验证未提交失败、终态未生效、取消超时、SoftwareApplied 后设备失败、全域确认后首次构帧/呈现失败，且作者、软件与画面版本及许可分别正确。
- Studio 不通过公共 SDK 暴露 World、EnTT、OpenGL、JSON DOM 或 Packed 内部实体。

具体矩阵、命令、数值与证据形式在启动时由 owner 与规划模型制定，本提纲不承诺。

## 明确不包含

- 第二套 Runtime 或 Renderer。
- 直接修改 ChartRuntime/World/GPU 对象。
- 任意运行时脚本。
- 官方对第三方语言的适配、编译器、IDE 插件或语言服务器维护。
- 另建语言编译器、链接后端或玩法验证器。Player 只独立核验并执行闭合产物，不加载作者工具或动态库。
- 把编辑器本机配置写入项目内容。
