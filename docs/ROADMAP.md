# Cuexis Roadmap

<!-- cuexis-meta
id: GUIDE-ROADMAP
status: active
authority: owns
-->

状态：现行路线图

更新日期：2026-12-21

产品边界由 [ADR 0027](adr/0027-playback-sdk-product-boundary.md) 冻结；格式与 Gameplay 维护范围见 [ADR 0048](adr/0048-latest-chart-gameplay-only.md)。
本文只维护阶段顺序、依赖关系、格式演进和交接规则，不记录当前实现状态、逐批次证据或
完整字段合同。当前状态唯一以 [CURRENT_STATUS.md](CURRENT_STATUS.md) 为准；阶段目标、
批次和门禁以对应 [Stage Plan](stage_plans/README.md) 为准。

## 路线原则

Cuexis 的路线围绕两个相互约束的目标展开：

- 先建立可玩的 Input / Judgement / Score / Replay 闭环，再扩大格式和表现能力。
- 让 Chart、CXT、Packed Chart、CXC 和 Presentation 按版本化合同演进，不把候选格式
  误当成生产格式。只维护当前选定的 Chart 与 Gameplay；后继版本替换前任，必要旧样谱按当前目标重制。

总路线如下：

```text
Playback SDK 基线与历史 Chart v4 输入
  -> Stage 7（内核、诊断、RPA／PD 及统一收尾）
      Stage 7A：既有Gameplay内核与7/8集成
        -> 诊断码正式化独立前置N0–N3（不新增阶段编号）
        -> Stage 7-RPA：实时架构、设备验收及原S7A-9统一收尾
  -> Stage 7-RR：Review and Refactoring After Stage-7（架构减重、完整结构清理与 Gameplay v3 实验验证）
  -> Stage 7.5：Partita Foundation（GE-A 最小可用玩法引擎 → GE-B 完整候选玩法引擎）
  => 当前计划完成并接受后冻结旧开发线
  -> Stage 8：Chart v5＋Gameplay v3正式发行
          -> Stage 9：Presentation Foundation、Chart v6 / Model v1 与二维渲染遮罩
          -> Stage 9.5：Motif 原生语言与 Partita 工具链
          -> Stage 10：Studio 创作与发行工作流
          -> Stage 11：Chart v7 几何表现与二维基础判定遮罩
          -> Stage 12：规模化、桌面性能、Android 与 Vulkan
          -> Stage 13：Chart v8、高级表现与确定性粒子
          -> Stage 14：稳定 ABI 与 Playback SDK v1
```

Stage 7.5 在 GE-A5 试用复审后确定 GE-B 的实施范围。完成 GE-B7 独立验收并获 owner 接受后才能进入 Stage 8。Stage 13 是可选的高级表现线，Stage 14 不必
等待 Stage 13 的全部能力。
ADR 0048 只解除后续新增旧兼容与通用跨代迁移开发义务，不放宽构建配置、测试强度、安装消费者或通用 SDK API/ABI。旧代码仍在役时，原测试缺口保持，既有路径专属测试继续运行；只有代码真正退役且调用清理后，才可删除只覆盖退役路径的测试。运行时脚本、逐帧脚本回调和任意宿主字节码不在这条路线中。
**稳定 C ABI 的唯一归属阶段是 Stage 14**：Stage 7A／7.5／8 只交付 C++ typed preview，稳定 C ABI 不在
Stage 12 落地（`AGENTS.md` 的 Stage 12 表述已于 2026-11-17 随 AGENTS 精简删除；
阶段号以 [Stage 14 计划](stage_plans/future/stage-14/plan.md) 与 [CURRENT_STATUS.md](CURRENT_STATUS.md) 为准）。

## 主实施路线

| 阶段 | 目标 | 前置条件 | 主要交付 |
| --- | --- | --- | --- |
| [Stage 7A](stage_plans/completed/stage-07/01-a/plan.md) | 冻结 Gameplay v2 最小可玩闭环和 Judgement Kernel | Stage 6 交接边界；Gameplay v2 contract | Input、Judgement、Score、Replay、Tap/Hold/Release-tail、单一 capacity=1 exclusive resource、early/late bridge、Graph/Packed 双入口，以及四项 Stage 6 遗留收口 |
| [Stage 7-RPA](stage_plans/completed/stage-07/03-rpa-legacy/plan.md) | 实时架构及原S7A-9统一收尾 | S7A-7/8受限基线；独立诊断前置N3退出先于新原型/A4–A6；首用合同裁定 | 时间/输入/音频/判定/表现解耦、资源与快照协议、设备与平台验收 |
| [Stage 7-RR](stage_plans/completed/stage-07-rr/plan.md) | Stage 7 后复核与重构：把复核发现收敛为可复核的处置 | Stage 7 受限关闭交接与 owner 接受；复核基线 `aac83e5e` | 合同与正确性修正、单一会话与共享时间、Chart/应用/公共类型结构清理、v3 成品与 Player 实验闭环（详见[发现登记册](stage_plans/completed/stage-07-rr/findings.md)） |
| [Stage 7.5：Partita Foundation](stage_plans/active/stage-07-5/plan.md) | 通用玩法基础，分两次交付 | Stage 7-RR 当前范围完成并接受；RR 实际交接 | GE-A 贯通 C++ 构建、独立预检、游玩和回放；GE-B 完善规则、输入、编译和游玩，验证表达能力、性能与容量 |
| [Stage 8](stage_plans/future/stage-08/plan.md) | 当前目标 Chart v5＋Gameplay v3 正式发行 | Stage 7 受限交接后，Stage 7-RR 与 Stage 7.5 依次完成并接受 | v5/Gameplay v3 Spec、CXT v2、Canonical Graph、Packed Chart、CXC Graph/Packed playback entries、当前目标样谱与默认 Writer；不新增旧谱兼容或通用迁移开发 |
| [Stage 9](stage_plans/future/stage-09/plan.md) | Presentation Foundation 与 Chart v6 | Chart v5 语义和资源边界 | Environment、静态 glTF、Model v1、内置网格、submesh 和二维渲染遮罩 |
| [Stage 9.5](stage_plans/future/stage-09-5/plan.md) | Motif 原生语言与 Partita 工具链 | Stage 9 接受的当前目标、既有编译后端和可复核样例 | 原生前端、最小标准库、公开模块规范、链接与验证；验收后封存临时 C++ 玩法构造入口 |
| [Stage 10](stage_plans/future/stage-10/plan.md) | Studio 创作与发行工作流 | Stage 8 的正式创作与发行基础、Stage 9 所需表现能力和 Stage 9.5 工具链 | 编辑、预览、编译、玩法包、第三方合规模块、依赖锁定和打包 |
| [Stage 11](stage_plans/future/stage-11/plan.md) | Chart v7 几何表现与二维判定遮罩 | Chart v6 / Model v1、已验收的区域采样 | 单轴 Bézier、line、`shader.json` 声明接口与显式判定域裁切 |
| [Stage 12](stage_plans/future/stage-12/plan.md) | 规模化与目标平台 | 可测量的运行时和资源合同 | 桌面性能、40k 压测、Android 和 Vulkan |
| [Stage 13](stage_plans/future/stage-13/plan.md) | Chart v8 与高级表现 | Chart v7 能力和独立表现合同 | 双轴 Bézier、模型动画、内置后处理和确定性粒子 |
| [Stage 14](stage_plans/future/stage-14/plan.md) | 稳定 SDK v1 | 已接受的核心与平台边界 | 稳定 C ABI、公共生命周期和发布政策 |

Stage 7.5 和 Stage 9.5 均为独立阶段，其他阶段沿用原编号。Stage 7-RR 是位于 Stage 7 与 Stage 7.5 之间的独立阶段。Stage 7.5 内部按 GE-A、GE-B 安排工作，原 S7B/S7C ID 用于追踪验收责任。
阶段计划索引同时列出已完成计划、复核整改计划和历史输入；路线图不复制它们的关闭证据。

## 阶段依赖

```text
Stage 6 交接
  -> Stage 7A既有成果
  -> 诊断码正式化独立前置N0–N3
  -> Stage 7-RPA（实时架构/设备及原S7A-9收尾）
  -> Stage 7-RR（架构与结构清理、v3 实验闭环）
  -> Stage 7.5（GE-A5 试用复审 → GE-B7 独立验收与阶段接受）
  -> Stage 8（发行矩阵与正式格式收敛）
            -> Stage 9 -> Stage 9.5 -> Stage 10
            -> Stage 11 -> Stage 12
                             +-> Stage 13（可选）
                             +-> Stage 14（稳定ABI，不等待全部Stage13）
```

Stage 7-RPA属于Stage 7，基于7A既有内核和7/8受限集成基线实施。诊断码审计及正式命名
由[独立前置N0–N3](stage_plans/completed/stage-07/02-diagnostics/plan.md)管理，
不再属于RPA内部工作线，其N3在新架构原型及A4–A6前退出；原S7A-9全部剩余矩阵、预算、交接和关闭
归RPA-F1–F4，不再安排RPA结束后返回7A。实体设备与实时同步的整改和最终验收也归RPA。
Stage 7 受限交接后，Stage 7-RR 已完成约定范围内的架构调整、结构清理与 v3 实验验证。
Stage 7.5 在统一会话和共享时间基础上验证自定义玩法，完成性能处置和阶段接受后冻结旧开发线。Stage 8 的发行矩阵只决定已验收能力的正式选入范围。
旧谱持续兼容、旧规则运行和跨代迁移不再新增为后续阶段必交项；旧代码仍在役时，其原有测试、缺口和门禁保持。
范围迁移不将旧设备失败标通过；它们作为RPA待办和基线证据保留。

允许并行研究，但不得越过主链直接形成生产承诺：

- Stage 7A 的最小 Judgement 合同和实现准备。
- Stage 7.5 的玩法执行和高级输入设计。
- Stage 8 发行格式的候选验证。
- Stage 12/13 的性能和高级表现研究。

研究、候选合同和阶段计划都不能单独授权公共 API、默认发行格式、发布或合并。

## RR 成果与后续阶段的衔接

2026-12-17，owner 接受 [Stage 7-RR 交接](stage_reports/stages/stage-07-rr/handoffs/2026-12-17-final-acceptance.md)。Stage 7.5 的 RR 入场前置已满足，其自身准入要求继续适用。
已接受的范围裁定见[登记册 §24](stage_plans/completed/stage-07-rr/findings.md#24-统一实施前设计裁定2026-11-23)；
设计接受不代表实现或发布已经完成。

| 后续阶段 | 消费 RR 成果后的职责 |
| --- | --- |
| Stage 7.5 | 复用会话、时间、版本派发及结构清理成果；先用一张谱验证构建与游玩，再补齐高级输入、规则、复制与保活成本及 S3 容量实测 |
| Stage 8 | 以 Chart v5＋Gameplay v3 为当前目标，复用 RR 源导入与成品链路，完成默认 Writer、正式编码与发行门禁；不新增旧谱兼容/直读或通用迁移开发 |
| Stage 9/11/13 | 将新表现域接入已有求值、时间和帧提交边界；各阶段版本替换前任并重制必要样谱，Stage 11 另接入二维判定裁切 |
| Stage 9.5 | 用 Motif 与独立的第三方 C++ 工具链分别编译 Partita 模块，验证公开模块规范和跨语言链接。官方维护 Motif 与接入标准，第三方语言的编译器和适配由社区提供 |
| Stage 10 | Studio 接入已有预览、Writer 和 Stage 9.5 工具链；编辑器承担损失提示与覆盖决定 |
| Stage 12 | 在既有模块和会话边界上做性能及平台适配；各平台 Player 自行实现设备等待超时 |
| Stage 14 | 消费公共类型分类、替代 API 与消费者证据，按实际发布过渡收敛稳定 ABI 和 SDK v1；通用 SDK API/ABI 窗口不由格式政策取消 |

RR 已按约定范围完成 Chart 构建隔离、资源加载去重、公共类型分类与清理及应用分层验收，
后续阶段承接实际交付并验证新增依赖，不再将这些整体安排为未来首次清理。
2026-11-23 owner 续议已将 Stage 8 正式目标改为 Gameplay v3，替代先前的 v2 正式目标。
RR 实验验收仍不等于正式发行或默认 SDK 晋升；
[RR 直接迁移裁决](stage_plans/completed/stage-07-rr/acceptance.md#发布与迁移门禁)允许在仓内宿主和消费者迁移、替代接口与安装导出验证通过后移除对应旧接口，无需过渡发布。后续公共 API 变更按适用的版本政策核验。

ADR 0048 部分替代历史 ADR 中的持续跨代兼容、旧 Reader/Writer 保留与旧谱迁移必交要求；历史原文和失败保留。政策撤项不等于既有旧语料缺证转为通过或不阻塞，旧路径退役前仍按现有构建、测试、安装消费者和阶段门禁处理。后续阶段绑定自己的实现、内容和平台证据，
不能把 RR 实验结果直接写成正式发行或新平台认证。

## 格式路线

```text
Chart v4 / CXT v1 / CXC v1
  -> 作为历史输入与现存实现证据，不新增持续兼容承诺

Chart v5 Foundation
  -> CXT/Packed 候选、容量测量和 CXC entry 语义

Stage 7A
  -> 冻结 Chart v5 所需的 Gameplay v2 / Canonical Graph / Judgement / Input / Replay 合同

Stage 7-RR
  -> Chart v5 / Gameplay v3 实验实现与验证，提前承担 CXT v2 Animation 导入及既有 Animator 绑定

Stage 7.5
  -> 核验 Chart 与 CXT 绑定、候选播放产物、独立验证和回放身份

Stage 8
  -> 复用已验收成果，正式发行 Chart v5 / Gameplay v3 / CXT v2 / Canonical Graph / Packed Chart

Stage 9+
  -> 在既有判定语义之外扩展 Model、Geometry 和 Presentation，Stage 11 为新谱引入二维基础判定遮罩
```

Chart v5 的正式主线采用 Gameplay v3 的判定等级、计分与共享时间规则，并承接已选入的 phases/resources、有限 Behavior / Effect Schedule、
CXT 模板和参数、Packed 物理编码、分 entry 容量门禁以及 CXC 中的 Graph/Packed playback entry。作者 JSON、CXT source 和原始
导入资源只能作为 Source Project 或显式 source entry，不能冒充 v5 发行入口。

Chart v6、v7、v8 已纳入连续主路线，不再作为脱离阶段路线的独立计划：

| 能力 | 归属 |
| --- | --- |
| CXT 模板、Pattern、Packed Chart | RR 承担已纳入的实验实现；Stage 8 / Chart v5 负责正式格式、默认 Writer 与发行收敛 |
| Environment、天空盒、静态 glTF、Model、Mesh、submesh | Stage 9 |
| 二维遮罩 | Stage 9 交付视觉裁切，Stage 11 再按独立玩法能力引入判定域裁切 |
| 曲线形变、line 表现和 `shader.json` 接口 | Stage 11 |
| 桌面性能、40k 压测、Android、Vulkan | Stage 12 |
| 双轴形变、后处理、模型动画、粒子 | Stage 13 |
| 对已交付能力的编辑和打包 | Stage 10 首版消费 Stage 8/9 已接受子集及 Stage 9.5 创作工具；后续能力按实际支持再扩展 |

Chart 的版本表示谱面数据与表现能力；Gameplay 版本表示判定、计分和玩法时间规则，两者独立演进。版本号各自递增不产生多版本支持义务；按 ADR 0048，每次只维护当前一份 Chart 和一份 Gameplay，不建立跨代组合兼容矩阵。
本次选择将 v3 作为 Stage 8 的当前玩法目标；后继 Chart v6/v7/v8 替换前任，不自动提升 Gameplay 版本、重算旧谱或新增跨代直读承诺。
CXT 是作者模板语言，Packed/Graph 是编译成品，CXC 是发行包容器；它们也不随 Chart 版本同步改号。

| 阶段 | Chart 路线与更新内容 |
| --- | --- |
| Stage 7-RR / 7.5 | 在 Chart v5 候选上实现 Gameplay v3，随后扩展高级输入能力；实际验收后交给 Stage 8 |
| Stage 8：Chart v5 | 正式 Gameplay v3、作者判定等级与计分模式、共享拍位时间与 Stop、画幅声明；CXT2 模板与有限展开、Clip2/Event2/alpha、编译成品、当前目标重制样谱、默认 Writer 与未知/旧输入拒绝 |
| Stage 9：Chart v6 | 环境/天空盒/雾、静态 glTF 离线导入、Model v1、基础网格、默认平面及子网格材质槽，二维渲染遮罩只裁指定目标的画面；Chart v6 替换 v5 作为最新目标 |
| Stage 9.5 | 公开模块用于构建期链接，Player 只消费已验证的闭合成品；创作语言的更换不自动提高 Chart 或玩法格式的版本 |
| Stage 10 | Studio 编辑、预览、保存、编译与打包；本阶段不单独提高 Chart 版本，只消费当前目标能力，不新增旧 Writer 或迁移链 |
| Stage 11：Chart v7 | 单轴 Bézier 曲线形变、line 几何及粗细/棱柱表现、声明式 shader.json 接口，以及由作者显式绑定、随拍位移动的二维基础判定遮罩；Chart v7 替换 v6 |
| Stage 12 | 桌面规模与性能、Android、Vulkan 评估/适配；只验证当前目标与具名 profile，不因平台变化单独提高 Chart 版本 |
| Stage 13：Chart v8（可选） | 双轴 Bézier 形变、模型基本动画预设、SDK 内置后处理及确定性粒子；Chart v8 替换 v7，必要样谱按需重制 |
| Stage 14 | 稳定 C ABI 与 SDK v1；不单独提高 Chart 版本，也不等待 Stage 13 全部可选能力；通用 SDK API/ABI 过渡窗口保留 |

以上是规划归属；v6/v7/v8 的首批目录、预算和正式支持范围在各阶段启动时细化。必要样谱按当前目标重制，
旧文件、旧成绩与旧 Replay 不再新增逐代直读、等价或迁移验收义务；旧路径代码仍在役时，其专属测试和既有缺口继续按原门禁处理。

旧格式计划仍保留为历史输入，集中见 [historical-inputs](stage_plans/historical-inputs/)；
它们不能被解释为独立阶段或已实施能力。

## CXC 路线

```text
Foundation
  -> entry 映射、Packed 验证原型和容量门禁

Stage 6 交接
  -> 验证 v5 candidate playback entry，不新增旧容器兼容承诺

Stage 8
  -> 在 CXC v1 内正式发行已验证的 Chart v5 `packed-chart` 或独立 `gameplay-graph` playback entry；
     二者共享 Canonical Graph、prepared identity 和 Judgement kernel

Stage 9 / 9.5 / 10
  -> Stage 9 扩展表现资源，Stage 9.5 提供原生编译与模块链接，Stage 10 接入 Studio 打包工作流

Stage 11/13
  -> 以版本化 capability 扩展几何和高级表现
```

CXC v1 不因 Chart v5 自动升级容器版本。容器版本、entry kind、resource closure、identity
和发行校验必须分别遵循其 ADR、Spec 与阶段计划。旧 CXC 内容不新增持续维护承诺；对应代码仍在役时，其解析、校验和安装消费者测试及既有缺口继续执行。

## 脚本边界

当前路线只实现有固定类型、确定性采样、资源闭包和安全预算的声明式能力：

```text
Behavior Event
Animation
Step Track
Judgement Result Binding
有限 Effect Schedule
```

任意运行时脚本、逐帧回调、字节码、宿主函数调用和动态对象生成无限期延后。重新启动
脚本议题必须先建立独立 ADR、威胁模型、ABI、预算和阶段计划；任何现有格式或 Playback
文档都不为它们预留隐式执行入口。

## 阶段退出规则

每个阶段要同时具备：

```text
接受的合同
实现和 focused tests
失败与回滚路径
公共边界和架构检查
跨平台或目标平台证据
文档、状态和交接更新
owner acceptance
```

未满足退出条件时，只能使用 `candidate`、`future` 或 `deferred` 等状态词，不能称为生产支持。
退出证据归档在 [stage_reports/README.md](stage_reports/README.md)；路线图只保留依赖和入口。

## 历史输入与延期方向

- [Chart v6 历史输入](stage_plans/historical-inputs/chart-format-update-for-v6/plan.md)
- [Chart v7 历史输入](stage_plans/historical-inputs/chart-format-update-for-v7/plan.md)
- [Chart v8 历史输入](stage_plans/historical-inputs/chart-format-update-for-v8/plan.md)
- [桌面性能历史输入](stage_plans/historical-inputs/stage-09a/plan.md)
- [Android 历史输入](stage_plans/historical-inputs/stage-09b/plan.md)
- [Vulkan 历史输入](stage_plans/historical-inputs/stage-10/plan.md)
- [延期设计索引](proposals/deferred/README.md)

这些材料用于追溯设计来源或等待恢复条件，不改变主路线顺序，也不构成当前实现声明。

## 维护规则

- 当前实现状态只更新 [CURRENT_STATUS.md](CURRENT_STATUS.md)。
- 阶段目标、批次、依赖和门禁只更新对应 Stage Plan。
- 格式字段和运行语义只更新对应 Spec 或 ADR。
- 完成、审查和 hosted 结果只写入 Stage Report。
- 路线变化需要同步路线图、阶段索引、相关计划和当前状态，但不把状态快照复制回路线图。
- 文档移动后运行 `python -B tools/check_docs.py` 和 `git diff --check`。
