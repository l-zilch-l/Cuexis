# Stage 11 计划（提纲）：Chart v7 几何表现与二维判定遮罩

状态：future；未启动，仅为方向提纲

更新日期：2026-12-21

<!-- cuexis-meta
id: PLAN-future.stage-11.plan
status: future
authority: none
-->

本文件是**未启动阶段的提纲**，不是执行计划。启动本阶段时，用 [plan.md](../../../templates/plan.md)（详细规划协议）重写，并在变更记录里注明替换关系。

归档来源：[ADR 0048](../../../adr/0048-latest-chart-gameplay-only.md)、[Chart v7 历史设计输入](../../historical-inputs/chart-format-update-for-v7/plan.md)、[Chart v6 历史设计输入](../../historical-inputs/chart-format-update-for-v6/plan.md)、[Portable Presentation v1](../../../formats/PORTABLE_PRESENTATION.md) 与 [Material/Shader v1](../../../formats/MATERIAL_SHADER.md)。本阶段吸收原 `chart-format-update-for-v7` 延期计划。

## 阶段目标

候选，未承诺：建立 Chart v7 的几何表现合同——单轴分段三次 Bézier 曲线形变、内置 line 与更多常见模型、line 的粗细/棱柱表现，以及 CXC 根 `shader.json` 的声明式接口。

本阶段以二维基础判定遮罩检验玩法语言的组合能力：作者在指定判定域内裁出随拍位移动的非判定区。谱面须显式声明判定裁切所需的玩法能力。

## 范围与边界

- 前置基线为 Stage 8 正式验收的 Chart v5＋Gameplay v3、Stage 9 的 Chart v6 / Model v1 / Presentation Foundation，以及 Stage 10 Studio MVP 中预览或创作所需能力。
- 继承 Stage 8/9 对 [RR 架构](../../completed/stage-07-rr/plan.md)的实际交接，曲线与 line 接入已有会话、求值和帧提交边界；离线几何准备放在工具侧，Player 不增加第二条控制链。
- Chart v7 采用后替换 Chart v6 成为最新目标，不自动提高 Gameplay 版本；不新增旧 Reader/Writer、旧谱直读或跨代迁移开发；现役旧路径测试缺口仍按原门禁处理。
- 曲线形变和几何资源归 Presentation。二维判定遮罩由 Gameplay 在既有空间检查时求值，可独立于视觉遮罩使用。
- 与 Stage 13 的边界：双轴形变和内置后处理执行归 Stage 13，且保持 v7 identity 不变；本阶段冻结的表现接口涵盖单轴形变与 `shader.json` 声明。
- 平台规模化（Android、Vulkan、整机性能矩阵）归 Stage 12。

## 入口条件

- Stage 8 关闭，Chart v5＋Gameplay v3 production baseline 被接受。
- Stage 9 关闭，Chart v6 / Model v1 / Presentation Foundation 交付。
- 判定遮罩依赖 [Stage 7.5 的区域采样与坐标量化](../../active/stage-07-5/plan.md)中实际通过验收的能力。
- Stage 10 的 Studio MVP 在需要预览或创作支持的部分可用。
- 若采用 PD 基线，[PD 细则 §12.2](../../completed/stage-07/04-pd/design.md) 的表现域接入合同已接受。

## 已确认约束

- 有效判定域取原域减去该时刻所有作用于它的活动遮罩的并集。首批按矩形、椭圆硬边设计，支持拍位启停和变换。作者可让视觉与判定引用同一轮廓，也可分别指定。
- 判定在既有输入或持续检查的谱面时刻使用量化画幅坐标，独立于相机、渲染帧率与像素。按下、移动、抬起照常进入触点生命周期，长按沿用既有位置检查和离区规则。
- 判定所需能力与视觉能力分开声明，活动区域与绑定须反映在玩法身份和 Replay 兼容性检查中。播放器在准备阶段拒绝缺少所需能力的谱面，并给出诊断。
- `mappingAxes` 只允许一条 X/Y/Z 轴；两轴留给 Stage 13，三轴永久拒绝。
- 只使用分段三次 Bézier；不支持公式、表达式字符串或运行时生成曲线。
- 采样使用内容所属版本既有时间映射提供的绝对 Beat 与当前局部 TRS 一次完成，不另行换算或推进时钟；Seek、Reload、不同帧率必须得到相同结果；使用稳定的平行移动标架，C0/C1 边界和拐点必须有 golden。
- line 的视觉轨迹不是 Judgement 轨迹；对象/子对象共享既有 Transform 层级，line 与 Stage 9 的 Model/Submesh、材质和资源闭包保持独立、可组合。
- CXC 根可包含空或省略的 `shader.json`，空值表示 SDK 默认；本阶段只定义 schema、identity、capability、参数类型和拒绝路径，不执行用户 shader；不接受 GLSL/HLSL 源、Shader Graph 或任意全屏 pass 图。
- Chart v7 自己冻结 FrameDigest、Judgement、Score 和 Replay 版本；旧 v4–v6 结果等价不新增维护义务，但旧路径仍被构建或当前调用时，其专属测试和既有缺证继续按原门禁处理。
- 若采用 PD 基线，沿 [PD 细则 §12.2](../../completed/stage-07/04-pd/design.md) 接入曲线/几何表现域：唯一 evaluator 产生该采样点的值或 Spec 冻结的 portable 参数，提帧不推进曲线时间或寿命；Snapshot、FrameDigest、资源/capability 和预算分别走版本门禁，不把未来几何塞进未知属性包。
- Stage 13 可在保持 v7 identity 不变的前提下增加双轴形变和内置后处理执行。

## 候选方向（非承诺）

启动时可能按以下工作线细化，均未承诺：

- 用 [Stage 9.5 的原生工具链](../stage-09-5/plan.md)核对已验收构造能否组合区域采样、时间变换与条件判断，表达移动空洞，并让点按和持续检查共用同一空间条件。若表达不足，按 [Stage 7.5](../../active/stage-07-5/plan.md) §5.3 登记通用能力缺口并稳定拒绝，避免为判定遮罩引入专用语义。
- 高级二维视觉遮罩可单独评估闭合多边形、布尔组合、Bézier 轮廓与羽化，形状目录与预算在启动时选择。判定采用自己的硬边轮廓。
- 单轴曲线形变：单轴 `mappingAxes`、分段三次 Bézier、绝对 Beat 采样、平行移动标架、C0/C1 边界与拐点 golden。
- line 与几何资源：line 的 portable 表示、粗细和棱柱挤出方式由 ADR/Spec 冻结；与 Stage 9 的资源闭包、材质和 submesh 合同独立组合。
- `shader.json` 声明接口：schema、identity、capability、参数类型和拒绝路径；只声明不执行。

- 结合[共享几何定义与多种派生表示](../../../proposals/research/bounded-functional-calculus/derivations/signals/shared-geometry.md)评审路径、截面与标架。用圆截面扭转检验纹理信息的保留，用显示细分变化检验判定结果的稳定性。

## 待决问题（启动前必须回答）

1. line 的 portable 表示、粗细和棱柱挤出方式由哪个 ADR/Spec 冻结？由格式 owner 决定。
2. Chart v7 交付 candidate 还是正式 capability？由 owner 在启动时决定。
3. "更多常见模型"是纳入本阶段，还是留在 Stage 9 的 Model v1 目录？由 owner 决定。
4. 发行基线是否包含 PD；若包含，由哪个已接受批次提供 §12.2 的接入合同与证据？
5. 曲线采样的每帧/每对象预算由谁定、进入哪类门禁？
6. 在已接受的输入采样合同下，如何规定遮罩边缘归属、启停同刻的采样顺序及活动轮廓预算？

## 验收标准

启动时定义。当前只写方向性判据：

- V7 ADR、Chart v7 Spec、曲线形变 Spec、line 资源合同、`shader.json` 接口与二维判定遮罩的玩法合同先于生产实现被接受。
- 单轴轨迹、标架、Seek/Reload、跨平台 identity 和预算有 deterministic golden。
- 用全屏判定域上的移动空洞验收：同拍两次点按分落洞内、洞外，目标域仅接受洞外点按。与它重叠的其他判定域仍按各自的规则处理。验证洞内抬手、洞移开时仍按住，以及长按原有的持续检查点，核对完整输入、判定和计分结果。
- 同一段规范化输入在 headless、Player、不同渲染帧率和 Replay/Seek 恢复后产生相同判定结果。仅绑定视觉遮罩的对照谱沿用原有判定。
- v6 对象、v7 单轴对象和无曲线对象的语义边界清晰；不支持能力稳定拒绝。
- 当前目标保留显式版本与能力识别，未知/旧输入稳定拒绝；必要样谱重制为 v7，旧谱不再作为新增兼容验收语料。构建、测试、安装消费者与阶段门禁保持完整。
- CXC、Player、headless、external consumer 与 owner acceptance 完整；通用 SDK API/ABI 过渡窗口不因格式维护范围收窄而取消。

具体矩阵、命令、数值与证据形式在启动时由 owner 与规划模型制定，本提纲不承诺。

## 明确不包含

- 双轴曲线、公式曲线、用户后处理绘制、骨骼、morph、任意脚本。
- 修改 Chart v5/v6 的字段含义或判定语义。三维遮罩、入区惩罚、触点作废及遮罩自行触发的 Miss 或扣分均在本阶段范围外。
- Android、Vulkan 和整机性能矩阵；它们归 Stage 12。
