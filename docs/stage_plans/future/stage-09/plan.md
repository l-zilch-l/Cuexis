# Stage 9 计划（提纲）：Presentation Foundation 与 Chart v6

状态：future；未启动，仅为方向提纲

更新日期：2026-12-21

<!-- cuexis-meta
id: PLAN-future.stage-09.plan
status: future
authority: none
-->

本文件是**未启动阶段的提纲**，不是执行计划。启动本阶段时，用 [plan.md](../../../templates/plan.md)（详细规划协议）重写，并在变更记录里注明替换关系。

归档来源：[ADR 0048](../../../adr/0048-latest-chart-gameplay-only.md)、[Chart v6 历史设计输入](../../historical-inputs/chart-format-update-for-v6/plan.md)、[Portable Presentation v1](../../../formats/PORTABLE_PRESENTATION.md) 与 [Material/Shader v1](../../../formats/MATERIAL_SHADER.md)。原 Stage 9 的环境/模型目标已收敛为同一条 Presentation Foundation。

## 阶段目标

候选，未承诺：以一条 Presentation Foundation 承载三项交付——Presentation Environment（solid/equirectangular/cubemap skybox、fog、环境参数）、Model v1（静态 glTF 2.0 离线导入为 portable Model/Mesh/Material/Texture）和 Chart v6（内置基础网格、默认扁平片、submesh 材质槽）。Chart v6 另引入二维渲染遮罩，作者可对指定对象开窗或挖洞。Chart v6 采用后替换 Chart v5 成为当前维护目标。

## 范围与边界

- 前置基线为 Stage 8 正式验收的 Chart v5＋Gameplay v3 / CXT v2 / 成品 baseline，以及 Portable Presentation v1 与 Material/Shader v1。本阶段不新增旧谱持续兼容与通用迁移开发，但既有构建、测试和安装消费者门禁不因此放宽；现役旧路径的测试缺口保持开放。
- 消费 Stage 8 承接的 [RR 架构与结构清理成果](../../completed/stage-07-rr/plan.md)：离线 importer 接入工具侧，成品读取保持独立；表现接入已有会话、资源生命周期和帧提交入口，不增加模型专用播放控制链。
- 继承 Stage 8 接受的 Gameplay v3；只有在某个表现批次确实需要时才消费已按 Stage 7.5 当前计划验收的 capability。Chart v6 替换 Chart v5 作为最新目标，不新增旧 Reader/Writer 或跨代迁移承诺；旧版本与未知组合稳定拒绝。
- 环境是独立 Presentation 资源，不是普通 Chart Object 或 Renderable Mesh；Model/Submesh 资源进入 CXC closure，能力缺失时稳定拒绝。
- 将当前格式下可复现的作者工程、资源绑定和播放结果交给 [Stage 9.5](../stage-09-5/plan.md)作迁移到 Motif 的对照。[Stage 10 Studio](../stage-10/plan.md) 复用已验收的表现能力。曲线形变、line 和 shader 执行留到 Stage 11 评审。

## 入口条件

- Stage 8 关闭并交付 Chart v5＋Gameplay v3 production baseline。
- Portable Presentation v1 与 Material/Shader v1 合同冻结。
- Stage 8 正式玩法与当前目标拒绝边界已接受；若某表现批次需要 Stage 7.5 能力，该能力已按 Stage 7.5 当前计划完成真实验收。
- 若采用 PD 基线，PD 有类型表现域边界已接受。

## 已确认约束

- Chart v6 承载模型、默认网格和二维渲染遮罩。视觉裁切只作用于作者指定的绘制目标。玩法保留既有输入、判定、计分和回放语义。二维基础判定裁切由 [Stage 11](../stage-11/plan.md) 承接。
- 只接受静态 glTF 2.0；拒绝 animation、skin、morph target、camera、light 和运行时扩展。离线 importer 生成 portable Model v1，Playback/prepare 不解析 glTF；CXC 只打包 portable payload，source glTF 只能保留为 Source Project/source entry。
- 环境是独立 Presentation 资源，不是普通 Chart Object 或 Renderable Mesh。
- 非相机、带 renderable 且省略 mesh 的对象默认使用 sheet；相机永不获得默认网格。
- 沿用 `transform.scale` 与既有 Behavior/AnimationClip 白名单，复用 RR 提前承担、Stage 8 正式收敛的 CXT2 Animation 导入和 Animator 绑定；只新增模型所需资源适配，不建立另一套动画运行时或 morph/骨骼系统。
- Chart v6 自己冻结 FrameDigest、Snapshot、capability 与预算版本；旧 v4/v5 digest 等价不是新增维护义务，但旧路径仍在构建或当前调用时，其专属回归测试必须继续运行。
- 采用 PD 基线时，Environment 与 Model/Submesh 接入 [PD 有类型表现域边界](../../completed/stage-07/04-pd/design.md) §12.2，复用单一求值与 Snapshot 物化协调入口；环境不能被硬塞成普通对象，也不建立动态 provider 或另一套 Renderer 求值；新增 submesh/资源字段同步更新 Snapshot/Digest/capability 与单帧/峰值预算。
- Stage 11 仅在本阶段关闭后接收曲线表现扩展。

## 候选方向（非承诺）

启动时可能按以下工作线细化，均未承诺：

- Presentation Environment：solid/equirectangular/cubemap skybox、fog 与环境参数；冻结相机平移、时间驱动、有限 Behavior、纹理/内存预算、移动端降级和 Snapshot/Digest 影响。
- Model v1 与导入：节点 TRS 在导入阶段处理为 portable submesh 数据；importer 只产出 portable payload，不把 glTF 语义带入 Playback。
- 内置网格与 Chart v6：triangle、quad、sheet、cube、uv-sphere、prism、cylinder 的 bytes、identity 和分段常数；默认网格规则与对象/相机区别。
- 二维渲染遮罩首批按矩形与椭圆硬边设计。作者在谱面画幅内指定目标、保留轮廓内或外的画面，并按拍位启停、平移、缩放或旋转。按绝对谱面时间采样，通过后端无关的绘制命令呈现。启动时细化目标绑定、边缘取样与每帧预算，核对哪些轮廓和拍位变换描述可供 Stage 11 引用。共用轮廓不隐含判定绑定。
- Submesh 与观察面：有序 submesh 槽和静态材质覆盖，未覆盖槽使用 Model 默认材质；digest、capability 与预算随字段扩展同步版本化。

- 评审[共享几何定义与多种派生表示](../../../proposals/research/bounded-functional-calculus/derivations/signals/shared-geometry.md)时，核对模型的表面属性与判定轮廓各自的来源；用同一圆截面的不同显示细分检验判定独立性。

## 待决问题（启动前必须回答）

1. Chart v6 / Model v1 交付 candidate 还是正式 capability？由 owner 在启动时决定。
2. 内置网格目录是否只包含上述七种基础网格，还是按首批内容扩展？由 owner 与格式 owner 决定。
3. 移动端降级以及纹理/内存预算阈值由谁定，是否进入本阶段硬门禁？
4. 发行基线是否包含 PD；若包含，由哪个已接受批次提供 §12.2 的接入合同与证据？

## 验收标准

启动时定义。当前只写方向性判据：

- Chart v6 ADR、Model v1 Spec、Schema、Reader/Writer 和 importer 合同先于生产实现被接受。当前目标保留显式版本识别，未知/旧输入稳定拒绝，必要样谱重制为 v6。
- 非法 glTF、缺资源、错误拓扑、缺 capability 和超预算均稳定失败。
- 用移动圆窗显示背景，用斜带裁切指定前景。核对其他对象的画面、黑边和宽高比映射，并对照连续播放与 Seek/Reload 到同拍的结果。视觉开关应给出相同的输入判定与计分结果。
- portable Model、内置网格和 submesh closure 可跨平台复现，且 Snapshot/Digest 变化经版本门禁。
- 对支持的 Seek/Reload，表现从该内容版本的既有时间映射重建，不依赖上一帧或 GPU 状态；缺失操作按版本稳定拒绝，不能为新表现域私建时钟。
- Player、headless、external consumer 与 CXC package gates 通过，owner acceptance 完整。

具体矩阵、命令、数值和证据形式在启动时由 owner 与规划模型制定，本提纲不承诺。

## 明确不包含

- 曲线形变、line 和包级后处理（Stage 11/13）。
- 骨骼、morph、PBR、Shader Graph。
- Studio 完整产品；Studio MVP 由 Stage 10 负责。
- 任意运行时脚本，或把表现几何当作 Judgement 几何。
