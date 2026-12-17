# T-13 真实设备结果包回填证据索引

状态：evidence

更新日期：2026-12-13

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-13-device-backfill
status: evidence
authority: none
date: 2026-12-13
-->

## 结论

- **部分成立。** 2026-12-12 owner 在 `336d8532` 的 `candidate-shared-debug` 上完成 T-13 真实设备结果包：自动套件 4/5 项判据成立（00 preflight、01 gl-smoke、03 r5-real-gl、04 gl-known-red），02 audio-smoke 命中已知签名、README 文档门禁不成立（KNOWN）；第二次人工会话（`stage1d-30s`）机器侧事实成立；两次 `observations.md` 九项逐栏空白，人工听感/交互无法核实；owner 口头“运行结果符合预期”单列。
- 本文件是随仓证据索引：只登记外部证据根、结果包与整理文件的路径、字节数与 SHA256，以及结论口径和边界；不复制日志、不做新验证、不改写任何历史报告结论。T-13 卡面回填见 [T-13 证据段](../../../../stage_plans/completed/stage-07-rr/tasks/T-13.md#2026-12-13-真实设备验证与回填部分成立)，卡级保持 active／部分成立。

## 范围与方法

- 受验产品：`336d85323d139a6d10ed29a372a6970417f1922c`（tree `875afb6c4d6dc833319cb58abe53122af87a1771`），构建 `E:\cx13close\out\build\candidate-shared-debug`（Debug SHARED、developer tools ON、Chart v5 candidate ON；版本 `26.12.11-1-exp.candidate`、canonical `26.12.11-1`、SDK `0.10.0`；Player SHA256 `18B249679D01056259014B2AF4E7CC93B810866CCDDAB7E34F2B10859AD99E6D`，13,599,232 B）。
- 运行：2026-12-12 21:58:15–22:13:07（+08:00），自动套件 `E:\cx13-device-tests\run-all.cmd`（00 → 01 → 03 → 04 → 02）与两次人工会话（21:59 空源、22:12 `stage1d-30s`）；自动套件与 manual #2 走真实 OpenGL（AMD Radeon 780M）；manual #1 为空源（D-16）外壳路径，未创建 OpenGL 后端。
- 证据根 `E:/cx13-evidence/t13-device-backfill-20261213/` 为证据整理产物；原始结果包为 `E:\cx13-device-tests\device-results-20261212-221329.zip`（167,983 B，31 个条目＝29 文件＋2 个空目录）。
- 本轮只做文档回填与索引：读取上述 5 份整理文件、复算其 SHA256，只读核对结果包、现场 `README.md`、`out\` 文件数与 `E:\cx13close` 的构建身份，并抽查 `E:\cx13-device-tests\out\` 的 `suite-summary.md`、audio-smoke 与 manual #2 的 `result.json`/`observations.md`；未解包重读 28 个原始文件全文、未重新逐文件比对包内外哈希、未重建、未重跑设备脚本、未改产品代码。逐文件 SHA256（包内 28/28 与现场一致）与运行判定以证据文件记录为准。

## 执行记录

```text
# 证据文件 SHA256 与字节数（2026-12-13，只读复核）
Get-FileHash -Algorithm SHA256 E:/cx13-evidence/t13-device-backfill-20261213/device-run-summary.md
  -> 5E892348FB17A5AE2702499C5694031E4D2D730747DD48ADAA4A1CA9B3D0623F，17,476 B
Get-FileHash -Algorithm SHA256 E:/cx13-evidence/t13-device-backfill-20261213/manual-observations-extract.md
  -> 9A96F6B3DCEC03514A9E88AB492E6AC514FA3C16EE67B734D6EBA801CDF8D998，16,203 B
Get-FileHash -Algorithm SHA256 E:/cx13-evidence/t13-device-backfill-20261213/t13-backfill-draft.md
  -> 01386912CDB3B6AFCA8DF8A5C062F7D020559C758FD400EF649C5F39E8B353C9，9,556 B
Get-FileHash -Algorithm SHA256 E:/cx13-evidence/t13-device-backfill-20261213/review-notes.md
  -> DA27EB44269377C418AB09BF1B736B057825C531F200EA8D0B44746DF2F51FAE，11,161 B
Get-FileHash -Algorithm SHA256 E:/cx13-evidence/t13-device-backfill-20261213/evidence-index.json
  -> BA4AEE6F09F6F0A175065040A53263C20D7025A09AA3E6E857F29EE5E2CB1D60，14,524 B（索引不登记自身，本值由本报告计算）

# 结果包与现场只读核对
Get-FileHash -Algorithm SHA256 E:/cx13-device-tests/device-results-20261212-221329.zip
  -> 551DB7F98A80DAA0734D7347EAEBE9FCABC9BF496F78034C05DB4C05ECF6E28B，167,983 B
Get-FileHash -Algorithm SHA256 E:/cx13-device-tests/README.md
  -> 50688A2A3C8A8032270135467534F970BB016A0A76BB2F9EF23638308C32C3F9，7,865 B
（现场 out\ 文件计数）-> 28
git -C E:/cx13close rev-parse HEAD -> 336d85323d139a6d10ed29a372a6970417f1922c；tracked 干净（0 行）
Get-FileHash -Algorithm SHA256 E:/cx13close/out/build/candidate-shared-debug/bin/cuexis_player.exe
  -> 18B249679D01056259014B2AF4E7CC93B810866CCDDAB7E34F2B10859AD99E6D，13,599,232 B，mtime 2026-12-11T08:42:11+08:00
CMakeCache 六项：CUEXIS_IMPLEMENTATION_SHA=336d8532…、CUEXIS_LIBRARY_TYPE=SHARED、CMAKE_BUILD_TYPE=Debug、
  CUEXIS_BUILD_DEVELOPER_TOOLS=ON、CUEXIS_ENABLE_CHART_V5_CANDIDATE=ON、VCPKG_TARGET_TRIPLET=x64-windows
```

## 结果与证据

### 自动套件（2026-12-12 21:58:15–21:58:40，`suite-summary.md` 记总耗时 25.1 秒）

| 运行 | 运行目录（结果包内 `out/`） | `result.json` 状态 | 退出码 | 索引结论 |
| --- | --- | --- | ---: | --- |
| 00 preflight | `preflight-20261212-215815/` | PASS | 0 | 成立：27 项检查全 ok、failure_count=0、warning_count=0，构建身份与 tracked 状态命中 |
| 01 gl-smoke | `gl-smoke-20261212-215818/` | PASS | 0 | 成立：6 帧 summary/pixel 全匹配，真实 OpenGL 3.3.0 Core（AMD Radeon 780M） |
| 03 r5-real-gl | `r5-real-gl-20261212-215819/` | PASS | 0 | 成立：20/20、0 失败、1,889 assertions |
| 04 gl-known-red | `gl-known-red-20261212-215832/` | PASS | 0 | 成立：6/6、570 assertions，hosted 已知红在真实 GPU 转绿 |
| 02 audio-smoke | `audio-smoke-20261212-215837/` | KNOWN | 1（run-all 汇总 2） | 不成立（README 文档门禁）：无 `Completed frames: 90`、sidecar 0/3，命中 `player.audio_smoke_test.failed_reload_mutated_state` |

### 人工会话

| 会话 | 运行目录（结果包内 `out/`） | `result.json` 状态 | 退出码 | 索引结论 |
| --- | --- | --- | ---: | --- |
| manual #1（空源） | `manual-player-20261212-215900/` | MANUAL | 0 | 成立（仅证明空源 D-16 预期行为；Empty 外壳路径，未创建 OpenGL 后端；发生在 fixture/05 脚本更新前，不构成人工验收证据） |
| manual #2（`stage1d-30s`） | `manual-player-20261212-221238/` | MANUAL | 0 | 机器侧事实成立（启动/音频设备/动作应用/退出码 0/sidecar 3/3/underruns 0/discontinuity 21/最终 playing）；人工听感与交互无法核实（`observations.md` 九项空白） |

### 证据文件索引

| 文件（证据根内） | 字节 | SHA256 | 内容 |
| --- | ---: | --- | --- |
| `device-run-summary.md` | 17,476 | `5E892348FB17A5AE2702499C5694031E4D2D730747DD48ADAA4A1CA9B3D0623F` | 逐次运行汇总：命令、构建、状态、关键计数、退出码与日志路径 |
| `manual-observations-extract.md` | 16,203 | `9A96F6B3DCEC03514A9E88AB492E6AC514FA3C16EE67B734D6EBA801CDF8D998` | 两次 manual 的日志/帧统计提取；逐项栏空白；owner 口头确认单列 |
| `t13-backfill-draft.md` | 9,556 | `01386912CDB3B6AFCA8DF8A5C062F7D020559C758FD400EF649C5F39E8B353C9` | 按 T-13 卡证据段格式的回填草稿（结论仅四档） |
| `review-notes.md` | 11,161 | `DA27EB44269377C418AB09BF1B736B057825C531F200EA8D0B44746DF2F51FAE` | 不一致、缺口、不可写说法与待 owner 决定项 |
| `evidence-index.json` | 14,524 | `BA4AEE6F09F6F0A175065040A53263C20D7025A09AA3E6E857F29EE5E2CB1D60` | 证据索引；源包、构建身份、7 次运行与 28 个包内文件的 SHA256 |

### 设备与构建边界

受验设备为 owner 本机：Windows 11 家庭版 10.0.26300；AMD Ryzen 7 8845H（8 核 / 16 逻辑核）；AMD Radeon 780M 与 NVIDIA GeForce RTX 4060 Laptop GPU；交互式 `Console` 会话；运行窗口 2026-12-12 21:58:15–22:13:07（+08:00）。自动套件与 manual #2 的实际 OpenGL 上下文为 AMD Radeon 780M；manual #1 为空源外壳路径，未创建 OpenGL 后端（`E:\cx13close\app\player\src\player_assembly.cpp` 的 `createPlayerShellWindow` 设 `openGl=false`）。本次未验证 RTX 4060 路径。zip 内 28 个 `out/` 文件与现场 `E:\cx13-device-tests\out\` 逐文件 SHA256 一致、无包外新增，包内 README 与现场 README 一致（证据文件记录；本轮复核现场为 28 个文件且 README 哈希一致）。

## 限制与未做

- 一台机器、一个构建、一次自动套件与两次人工会话；RTX 4060 路径、其它机器/Windows 版本、其它音频端点与发布/打包车道未覆盖。2026-12-11 方案 A 的 RTX 4060 R5-08 证据另列，不并入本次结果包。
- T-13 候选内容（Chart v5 / Gameplay v3）在真实设备上的端到端装载/播放未覆盖：自动套件是环境检查、内建 GL/frame 向量与音频门禁，manual #2 加载的是 `fixtures\stage1d-30s` 30 秒测试音 fixture，均不等同于候选内容装载。该缺口不因自动套件 4/5 项判据成立而关闭。
- 本次构建 `336d8532` 之后的构建未覆盖，包括 D-16 英文外壳合并 `5f71f4c7`；该合并之后的构建与外壳不由本次设备证据覆盖。
- 人工听感与交互项无法核实：两次 `observations.md` 九项均未填写（第 1–8 项为“结果: ____ 现象: ____”占位，第 9 项只有单独空白行），`result.json` 的人工观察项仍是占位（`ok=true`、`actual="待 owner 填写"`）。占位 ok 不是填写结果，owner 口头确认也不能替代逐项记录或 RR-F551 首帧前听感结论。
- “播放中 F5”无样本：两次 F5 均在 paused 状态发起，日志与帧统计只证明暂停态重载回到起点并保持 paused。30 秒连续播放未覆盖：会话整段 28.47 s、最长连续源播放约 11.4 s。
- audio-smoke 的 README 文档门禁不成立是已知问题 #1（脚本/文档与 2026-11-25 reload 合同不同步），本轮只记录现状，未修复，也不把它归为音频设备失败。
- 原始结果包与证据整理文件在仓库外；本索引不复制日志，不能替代外部证据根。历史报告结论不因本索引改写。

## 对登记册与合同的影响

- 登记册无状态变更。[RR-F551](../../../../stage_plans/completed/stage-07-rr/findings.md#55-t-15-暂停重载首帧前混入非零音频2026-12-11) 保持已核实／开放，责任任务 T-15；本次只补充暂停态重载的机器侧观察，首帧前听感与端点回录仍未验，不能据本索引关闭。端点回录的可听性另见[暂停重载 WASAPI 实测](2026-12-11-paused-reload-wasapi.md)的限制段。
- 合同无修订。[T-13 卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-13.md#2026-12-13-真实设备验证与回填部分成立)新增 2026-12-13 真实设备证据段并更新剩余清单；卡级保持 active／部分成立，不写 completed、不写阶段接受。
- 待 owner 决定：人工 observations 补填或书面接受、audio-smoke 已知问题 #1 的修复方向与承接、播放中 F5 与 30 秒连续播放是否补测。
