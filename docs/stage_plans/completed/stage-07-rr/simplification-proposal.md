# Stage 7-RR 架构精简方案基线索引

状态：candidate；2026-11-22 技术设计基线，未实施、未发布

更新日期：2026-11-29

<!-- cuexis-meta
id: PLAN-active.stage-07-rr.simplification-proposal
status: candidate
authority: summarizes
-->

本页只作索引：边界见[架构设计附页](architecture-design.md)，可测规则见三份候选合同，任务见[任务索引](plan.md#任务索引)。附页保存 owner 共识。四组冷启动及差量审查见[首轮设计报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-design-readiness-review.md)，九项修订复验见[Astra 报告](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-astra-review-resolution.md)；后续独立 checkout 发现的缺口及当前修订见[本轮处置](../../../stage_reports/stages/stage-07-rr/verification/2026-11-22-checkout-review-resolution.md)和[可实施性索引](design-readiness.md)。`candidate` 标记未实施、未发布。[计划](plan.md#唯一派单授权入口)管实施范围与采用；A-01 阶段 owner 接受和产品运行证据见[验收](acceptance.md)。

## 整体设计基线（2026-11-22）

### P1 数据与 SDK

隔离默认与候选消费者的构建，分窗口迁移候选公开面，运行时直接交付当次结果。见[运行合同](contracts/runtime-timing.md)、[R1](tasks/T-04.md)、[RR-4](tasks/T-08.md)、[运行内核](tasks/T-10.md)与[成品](tasks/T-13.md)。

### P2 渲染与兼容迁移

同次提取交付布局、快照和资源身份，验证当前 Chart v5 呈现路径。现役旧谱投影及旧入口测试在代码仍编译或被调用时保留；ADR 0048 不要求继续新增旧谱兼容，通用 SDK API 窗口仍独立管理。

### P3 时间与会话时钟

新作者编译共享离散边界，验证当前 Chart v5＋Gameplay v3 的源/成品一致性、显式版本识别和不支持拒绝。现役旧规则与旧成品测试在代码仍服务时继续执行；未来不再新增旧兼容或通用迁移能力。

### P4 Player 与旧控制权

保留启动显式请求和单一会话控制者。见[Player 合同](contracts/render-player-writer.md#p4player-生命周期)、[会话替代](tasks/T-14.md)与[启动和交互](tasks/T-15.md)。

### P5 写回与诊断

T-16 保留现役 Writer 的 round-trip、结构化损失、输出预算、失败原子性和恢复门禁，不新造完整最新 Writer 或通用迁移接口。旧实现实际退役并清理调用后，专属测试才可按证据不适用。

### P6 迁移与验收

按[任务索引](plan.md#任务索引)、[调度](schedule.md)和[阶段验收](acceptance.md)交付；ADR 0048 只撤销未来旧兼容、旧 Writer 新接口和通用迁移开发义务，不放宽调度、构建配置、测试强度、安装消费者或当前目标正确性门禁。
