# T-06 F207 受控动态复核

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-06-f207-controlled-dynamic
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

- F207 生产去重：**成立**。五类 typed load/登记与 fallback 共用实现、原有索引、回滚边界和诊断路径保留；普通套件 28 个 test cases、357 assertions 全过，ResourceScope/ResourceManager 筛选 21/21 通过。
- F207 受控动态复核：**成立**。专用测试 target `cuexis_assets_scope_injected_tests` 从完整公开 scope `request()` 事务触发，生成对象只替换输入与旁路观察；注入套件 2 个 test cases、110 assertions 全过。
- 五类 fallback：**成立**。65 assertions 覆盖 Mesh、Material、Texture、AudioSource、Shader 的 fallback 获取失败、诊断、零新增活动资源、既有 lease 保持与后续恢复。
- cycle 因果链与恢复：**成立**。45 assertions 验证三层 `assets.resource.dependency_failed` 逐层指向 `assets.resource.dependency_cycle`，完整检查 code、message、context 顺序、scope 回滚和恢复。
- 两项局部验收：**成立**。owner guard 14 assertions、真实 `AssetDatabase::create` 建库拒环 6 assertions；manager expiration 9 assertions 与 manager fallback failure 46 assertions 同时通过。
- Runtime/Portable：**成立**。Kuhn 的独立验证记录 4/4 通过，保持了 Portable 严格拒绝 fallback 的边界。
- F207 登记处置：`已核实 / 已修`。该结论只关闭 F207，T-06 总体仍为部分成立，非空作者画幅表端到端继续跨 T-11/T-13；本轮不构成阶段接受或发布声明。

## 范围与方法

本次以 [ResourceScope 合同](../../../../stage_plans/completed/stage-07-rr/contracts/render-player-writer.md#resourcescope-实现去重f207)第 187–193 行为验收基线，逐项对照 [T-06 卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-06.md)、[登记册 §40 与 §49](../../../../stage_plans/completed/stage-07-rr/findings.md#40-t-06-第三轮诊断资源去重与-retained-用例2026-11-24)、[较早 F207 结果](../evidence/t-06/2026-12-02/f207-results.txt)和[较早验收专项复核](2026-12-02-t-06-acceptance-review.md)。

事实执行发生在 2026-12-02；本报告于 2026-12-03 归档。Kuhn 完成最终独立验证并由 owner 回传结果，文档代理读取了 `tests/assets` 专用对象、生成器、注册代码与 `out/review/stage-07-rr/T-06/20261202-f207` 回执，没有重跑构建、CTest 或产品测试。

当前工作树 HEAD 为 `ef9793d78f293b95f7ee0a681e3adcce898d5f22`。F207 的测试域补充位于 `tests/assets`，普通 `cuexis_assets_tests` 仍直接链接产品库；生产源与安装头未因该补充改动。最终 fresh `debug` target facts 包含 82 targets，`cuexis_assets_scope_injected_tests` 位于第 49 行，已用于刷新 `docs/guides/BUILDING.md` 的生成块。

## 执行记录

```text
Kuhn independent final validation（2026-12-02，owner 回传）

out/build/headless-debug/bin/cuexis_assets_tests.exe --colour-mode none
28 test cases, 357 assertions passed

out/build/headless-debug/bin/cuexis_assets_scope_injected_tests.exe --colour-mode none
2 test cases, 110 assertions passed
five-kind fallback transaction: 65 assertions
three-layer dependency_failed -> dependency_cycle: 45 assertions

ctest --test-dir out/build/headless-debug --no-tests=error -R "(ResourceScope|ResourceManager|Resource policies|Lease release)" --output-on-failure --timeout 60
21/21 passed

focused real-library cases
owner guard: 14 assertions
AssetDatabase dependency cycle: 6 assertions
manager expiration: 9 assertions
manager fallback failure: 46 assertions

Runtime/Portable
4/4 passed

generate_f207_scope.cmake
generated source differs at exactly 1 fallback point and 2 record lookup points
negative control with a second fallback marker: expected exit 1

cuexis_architecture_tests
1/1 passed

cuexis_format_check
exit 0

check_header_self_containment.py
27 headers, 0 failures

git diff --check
exit 0

fresh debug target facts
82 targets; cuexis_assets_scope_injected_tests at line 49

documentation gates with CUEXIS_TARGETS_FILE=fresh-debug/generated/cuexis-targets.txt
python -B tools/check_docs.py: exit 0; 806 Markdown files and 20 candidate JSON/CXT files
python -B tools/check_docs_facts.py: exit 0; version drift 0
check_findings.py --base-ref HEAD: exit 0
check_plan_schedule.py: exit 0; 17 active and 1 completed task cards
gen_docs_map.py --check: exit 0; 787 generated documents
git diff --check: exit 0
```

## 结果与证据

| 合同项 | 证据 | 状态 |
| --- | --- | --- |
| 五类 typed load/登记与 fallback 共用实现 | §40 记录原 394 行重复已合并；当前普通套件 28/357 与筛选 21/21 | 成立 |
| 五类成功、Required/Optional/Fallback 及 fallback 自身失败 | §49 三策略、缓存 fallback、Required 不复用证据；注入套件 65 assertions 覆盖五类 fallback 失败与恢复 | 成立 |
| 同键 Loaded 复用、闭包去重及缓存 fallback 规则 | §40、§49 的 key index、closure、fallback policy 与 required dependency 用例；当前回归 21/21 | 成立 |
| 部分依赖失败只回滚本次新增项，已有 lease 保持 | fallback 与 cycle 事务均检查 scope 内容和 manager metrics；既有 handle 仍可取得 | 成立 |
| cycle/depth/type 次序、完整因果链与诊断 context | 真实建库拒环 6 assertions；scope cycle 45 assertions 校验三层 dependency_failed 到 dependency_cycle | 成立 |
| manager/owner 守卫 | owner guard 14、manager expiration 9、manager fallback failure 46 assertions | 成立 |
| 诊断 severity/code/context/cause 与顺序 | 五类 fallback 与 cycle 测试逐层检查；专用头旁路捕获 owning Error，不改变产品诊断路径 | 成立 |
| move/clear/释放与 generation | §40、§49 的 key index、move/clear、lease release 证据；当前资源套件全过 | 成立 |
| Portable Presentation 严格拒绝 fallback | Kuhn 独立验证 Runtime/Portable 4/4 | 成立 |
| 测试域不扩散公共 API、产品实现和旧门禁 | 普通套件仍链接 `cuexis::assets`；生产/安装头无 F207 diff；专用对象只在测试 target 编译；两项 allowlist 已登记最终 target | 成立 |
| 构建 target 生成事实 | fresh `debug` 82 targets，专用 target 第 49 行；`BUILDING.md` 生成块同步 | 成立 |

完整来源、代码哈希和 target 事实见[F207 controlled results](../evidence/t-06/2026-12-02/f207-controlled-results.txt)。§40、§49 与原验收报告保留原时点文字，本报告只追加最终复核结果。

## 限制与未做

- 最终动态验证为本地 Windows MSVC `headless-debug` 与 Kuhn 回传的 Runtime/Portable 切片；不扩大为跨平台、Release、shared 或阶段级接受。
- T-06 仍为部分成立，非空作者画幅表端到端继续由 T-11/T-13 承接。
- 文档代理没有重跑产品构建、CTest、Runtime/Portable 或格式检查；这些结果来自 Kuhn 回执及现有日志。
- 实现与测试文件处于共享未提交工作树；最终取证绑定于本报告所列代码集哈希，不把该快照外推到后续树。

## 对登记册与合同的影响

登记册 RR-F207 因生产去重和最终动态复核均成立，更新为 `已核实 / 已修`；§50 记录测试域、两入口、五类 fallback、cycle 因果链和最终独立验证。§40、§49 与旧报告不改写。未修改 ResourceScope、ResourceManager、AssetDatabase 合同、公共/安装头或产品范围；`BUILDING.md` 只同步 fresh debug target 生成块。
