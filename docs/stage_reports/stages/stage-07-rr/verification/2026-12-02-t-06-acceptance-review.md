# T-06 验收专项复核

状态：evidence

更新日期：2026-12-02

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-06-acceptance-review
status: evidence
authority: none
date: 2026-12-02
-->

## 结论

- T-06 总体：**部分成立**。F207 正常资源路径、F427 局部生命周期验收与真实 Player smoke 已有新证据；非空作者画幅表的端到端验收仍跨 T-11/T-13，T-06 不能据此完成。
- F207 受验切片：**成立（仅限正常 ResourceScope 路径）**。七个选定 CTest 用例 7/7 通过，共 128 个断言；五类加载、闭包复用、fallback 策略、深度/类型拒绝、部分失败回滚和缓存 fallback 再请求均有运行证据。整体 finding 不关闭：动态分支证据仍缺失，登记册维持原处置。
- F207 两个防御分支：静态不可达判断继续**成立**，合法公开路径的运行命中仍为**无法核实**。owner guard 与建库拒环检查均保留，本轮没有删除防御分支或增加破坏不变量的测试钩子。
- F427：**成立（局部验收）**。两后端各 6 个断言通过；析构与 move-assign 两个错线程场景均 `exit=91` 且完整 marker 匹配，owner 控制路径 `exit=0`。范围仅为 Windows MSVC debug、真实 GL 的本次本地运行，不扩大为跨平台或阶段级接受。
- 真实 Player smoke：**成立（局部运行）**。修复前 shared-debug 在 reload 成功发布 Paused 后未生成第 5 帧的 625 ms 透明帧；仅修改 smoke 在 reload 后显式 Play，shared-debug、candidate-shared-debug 和 static debug 均完成 6 帧，Frame 5 恢复摘要 `18316288860163381829`，消费者摘要保持 `ea6dc57b97c837da`。
- 格式门禁：中途曾在 21:19 因 `player_smoke.cpp` 未格式化失败；格式化后整仓 `cuexis_format_check` 于 21:29 退出 0。历史失败保留为过程记录，最终代码状态通过格式门禁。

## 范围与方法

本次读取 owner 回传的 F427 两代理结果、`out/review/stage-07-rr/T-06/20261202-f427`、`out/review/stage-07-rr/T-06/20261202-smoke`，以及 `out/build/headless-debug/Testing/Temporary/LastTest.log` 中的 F207 选定运行。受验源快照为 HEAD `ef9793d78f293b95f7ee0a681e3adcce898d5f22`；F207/F427 的生产改动来自提交 `fd48ab09981627dd9ca23e2a5616305c433a174c`。最终代码证据集 SHA-256 为 `B008323570C5C9817735C14D71779DE3177FEDA97681674478DBF2589C3C354C`，逐文件哈希见证据清单。

`out/review/**` 与 `out/build/**` 不进入独立 checkout。本报告不直接链接这些运行时目录；关键结果已压缩为 `docs/stage_reports/stages/stage-07-rr/evidence/t-06/2026-12-02/` 下的简短结果摘要和脱敏后的格式回执摘要，来源回执与最终代码哈希见[证据清单](../evidence/t-06/2026-12-02/manifest.txt)。

本轮由两个 F427 实施代理执行产品运行，owner 于 2026-12-02 回传结果；文档代理只读取并复核日志，没有重跑 F427、F207 或 Player smoke，也没有修改其代码。

## 执行记录

```text
git rev-parse HEAD
ef9793d78f293b95f7ee0a681e3adcce898d5f22

git rev-parse fd48ab09
fd48ab09981627dd9ca23e2a5616305c433a174c

final worktree code evidence set SHA-256
B008323570C5C9817735C14D71779DE3177FEDA97681674478DBF2589C3C354C
20/20 files recomputed and matched the manifest

Get-Content -Raw out/review/stage-07-rr/T-06/20261202-f427/f427-presentation-success.log
exit 0；6 assertions，错线程析构/move-assign 均 exit=91，owner exit=0

Get-Content -Raw out/review/stage-07-rr/T-06/20261202-f427/f427-opengl-success.log
exit 0；6 assertions，错线程析构/move-assign 均 exit=91，owner exit=0

Get-Content -Raw out/review/stage-07-rr/T-06/20261202-f427/f427-and-adjacent-final.log
exit 0；F427 与相邻生命周期 4/4 通过

Get-Content -Raw out/build/headless-debug/Testing/Temporary/LastTest.log
exit 0；7 个 ResourceScope 用例逐项通过，合计 128 assertions

Get-Content -Raw out/review/stage-07-rr/T-06/20261202-smoke/shared-debug-rr_frame_layout_shared-post-rebuild.log
exit 0；确认修复前 transparent_frame_invalid

Get-Content -Raw out/review/stage-07-rr/T-06/20261202-smoke/shared-debug-rr_frame_layout_shared-shared-gate-verbose.log
Get-Content -Raw out/review/stage-07-rr/T-06/20261202-smoke/candidate-shared-debug-rr_frame_layout_shared-shared-gate-verbose.log
Get-Content -Raw out/review/stage-07-rr/T-06/20261202-smoke/debug-rr_frame_layout_shared-static-preserved-verbose.log
exit 0；三配置均 Completed frames: 6，Frame 5 digest 一致

Get-Content -Raw out/review/stage-07-rr/T-06/20261202-smoke/cuexis_format_check.log
exit 0；格式化后整仓 cuexis_format_check 通过

python -B tools/check_docs.py
exit 0；805 个 Markdown 文件与 20 个 candidate JSON/CXT 文件通过

python -B tools/verification/check_docs_facts.py
exit 0；SDK 0.10.0、build 26.11.24-2，版本漂移 0

python -B tools/verification/check_plan_schedule.py --stage-dir docs/stage_plans/active/stage-07-rr
exit 0；17 个 active 任务卡、1 个 completed 任务卡通过

python -B tools/verification/check_findings.py --base-ref HEAD
exit 0；对 ef9793d 的 149 条定义历史保护通过

python -B tools/verification/gen_docs_map.py --check
exit 0；786 个文档的生成页新鲜度通过

git diff --check
exit 0；无空白错误
```

## 结果与证据

| 结论 | 证据 | 状态 |
| --- | --- | --- |
| F427 在 presentation renderer 的 owner guard 位于任何 pending/outstanding 修改之前 | `engine/presentation_renderer/src/presentation_renderer.cpp:527-535`；[F427 results](../evidence/t-06/2026-12-02/f427-results.txt) | 成立 |
| F427 在 OpenGL 后端同时检查 SDL 主线程与 owner，先于候选资源释放 | `engine/render_opengl/src/open_gl_presentation_frame.cpp:498-506`；[F427 results](../evidence/t-06/2026-12-02/f427-results.txt) | 成立 |
| presentation renderer：6 assertions；析构 marker `candidate-ready / before destruct-foreign / worker-start destruct`，move marker `candidate-ready / before move-assign-foreign / worker-start move`，两者 exit=91；owner marker `candidate-ready / owner-complete`，exit=0 | [F427 results](../evidence/t-06/2026-12-02/f427-results.txt) | 成立 |
| OpenGL：6 assertions；错线程析构与 move-assign 均 exit=91 且 marker 完整，owner 控制 exit=0 | [F427 results](../evidence/t-06/2026-12-02/f427-results.txt) | 成立 |
| F427 两测试与相邻 owner-only 生命周期用例合计 4/4 通过；两后端测试各由 CTest 单例列表确认 | [F427 results](../evidence/t-06/2026-12-02/f427-results.txt) | 成立 |
| F207 的 7 个 ResourceScope 用例全部通过：key index、五类共享加载、传递闭包、缓存 fallback、depth/type、部分失败回滚、缓存 fallback 不得被 Required 复用；合计 128 assertions | [F207 results](../evidence/t-06/2026-12-02/f207-results.txt) | 成立 |
| F207 原有静态边界保留：ResourceScope 入口 owner guard、manager fallback owner guard、`AssetDatabase::create` 建库 DFS 拒环仍存在 | `engine/assets/src/resource_scope.cpp:81-94,167-176,218-230`; `engine/assets/src/resource_manager_state_internal.hpp:240-247`; `engine/assets/src/asset_database.cpp:470-510,527-530`; `tests/assets/resource_manager_tests.cpp:614-629` | 成立 |
| reload 成功事务发布 Paused，smoke 的确定性时钟只在 Playing 前进；修复前 shared-debug 在 Frame 4 后报 `player.smoke_test.transparent_frame_invalid`，未到 Frame 5 | [smoke results](../evidence/t-06/2026-12-02/smoke-results.txt)；`app/player/src/player_control_transaction.cpp:69-72`; `app/player/src/player_control_frame_loop.cpp:115-118,27` | 成立 |
| 修复只在 smoke reload 后发送显式 Play，再让下一帧按既有时序采样；未改断言、像素容差、摘要或产品帧循环 | `app/player/src/player_smoke.cpp:323-330`；SHA-256 `A43BB5CD30451576E118BA45DDF61F44A7C140046DDBB92CDF5CB05F169598F0` | 成立 |
| shared-debug 修复后完成 6 帧，Frame 5 digest `18316288860163381829`，消费者 digest `ea6dc57b97c837da` | [smoke results](../evidence/t-06/2026-12-02/smoke-results.txt) | 成立 |
| candidate-shared-debug 修复后完成 6 帧，Frame 5 与消费者摘要同 shared 一致 | [smoke results](../evidence/t-06/2026-12-02/smoke-results.txt) | 成立 |
| static debug 仍注册并执行一个 `rr_frame_layout_shared`，完成 6 帧，原有运行检查保留 | [smoke results](../evidence/t-06/2026-12-02/smoke-results.txt) | 成立 |
| F427 本地架构与 `git diff --check` 通过；中段格式失败经格式化后，整仓 `cuexis_format_check` 最终退出 0 | [F427 results](../evidence/t-06/2026-12-02/f427-results.txt)、[format summary](../evidence/t-06/2026-12-02/format-check-summary.txt) | 成立 |

## 限制与未做

- F427 只覆盖 Windows MSVC debug、真实 OpenGL 的本地运行；其他平台、Release、shared 与设备矩阵未取得新证据。
- 两个 F427 后端各 6 个断言是局部任务验收，不表示 T-06 或 Stage 7-RR 已完成。
- F207 的登记册处置维持原状态，不把本次正常路径 7/7 写成整体已修；动态 `fallback_failed` 与 scope 级 `dependency_cycle` 命中仍缺证，也没有代 owner 接受例外。
- F207 的 7/7 是选定正常 ResourceScope 用例；两处防御分支仍无法由合法公开路径动态命中，静态判断保留，动态命中无法核实，整体 finding 保持开放。
- 本轮没有由文档代理重跑产品构建、CTest、F427 子进程或 Player smoke；产品结果均来自实施代理回执及本次读到的原始日志；档案只保留脱敏摘要。
- 非空作者画幅表端到端仍依赖 T-11/T-13；T-06 总体保持部分成立。
- 本机 `out/review` 与 `out/build` 路径不保证存在于独立 checkout；持久证据以本目录摘要和清单为准，原始目录只作为采集来源。

## 对登记册与合同的影响

RR-F207 的定义行保持 HEAD 原“未复核 / 开放”，只在 §49 记录 7/7 正常路径受验切片和动态分支缺证，不升级为整体已修。RR-F427 保持“已核实 / 已修”，写入 `fd48ab09`、两后端 6-assertion 局部验证和 Windows MSVC/真实 GL 边界。其他历史章节与旧报告不改写。

本次没有修改产品合同、公共 API、schema、预算或构建合同，也没有据此完成 T-06。F207 整体保持开放且不代 owner 接受例外，F427 的局部验收不提升为阶段接受。