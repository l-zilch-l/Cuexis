# 候选 Player 暂停重载的 WASAPI 实测

状态：evidence

更新日期：2026-12-11

<!-- cuexis-meta
id: REPORT-stage-07-rr.paused-reload-wasapi
status: evidence
authority: none
date: 2026-12-11
-->

## 结论

**成立。** 三次暂停 F5 重载均在窗口恢复后、首次正式呈现前向 SDL 的 WASAPI 播放流混入非零样本，重载最终暂停。零 target 等待期间，旧 owner 退出后才恢复窗口，期间未建立替代流。[P4-02 的静音要求](../../../../stage_plans/completed/stage-07-rr/contracts/render-player-writer.md#所有权暂停与收尾)在本候选设备路径上仍有缺口。

## 范围与方法

Wegener 实测 `c36d01d4` 加隔离探针的 Windows MSVC Candidate Debug，使用真实 SDL 窗口、OpenGL 3.3 和 Senary Audio WASAPI 端点。Lead 复核原始输出、时间线和 ZIP 哈希。测点是端点播放流的 SDL postmix buffer，探针另记录窗口、正式呈现和暂停的时间。

## 执行记录

```text
python -B run-device.py run-05
python -B run-device.py run-06
python -B run-device.py run-07
三个 Player 进程均退出 0。完整 argv、输入哈希和进程设置见归档的 run-05 至 run-07/run.json。
```

## 结果与证据

### 暂停 F5 重载的设备观测

Wegener 在 Windows MSVC Candidate Debug、RTX 4060 OpenGL 3.3、Senary Audio WASAPI 端点上实测三次。基于 `c36d01d4f77e3a2e932535c5e9a97b1dd12cb9fc`，另加隔离树临时探针，探针 SHA-256 为 `0936d02170b9fa400486eb86d825892ed2065fd08e6884c626157e3182d4acc5`，实测 Player SHA-256 为 `ad1644b1863af3f23bd4bb4b1e6b81ffd235e8b8415f1a2d46e97464e6928469`。设备归档 `E:/cx13-evidence/wave11-closeout/paused-reload/paused-reload-c36d01d4.zip` 的 SHA-256 为 `d864787dc0da64386fccba693bac9a264aab8082b8ee4831127bd7a7065e49d8`，内含 69 个文件的校验清单及精确 argv。

三次运行均经探针向真实 SDL 事件队列注入的按键事件（`SDL_PushEvent`）暂停旧局，并经 `SDL_MinimizeWindow`/`SDL_RestoreWindow` 真实最小化与恢复窗口，在零 target 接受 F5；按键不是 OS 级真实键盘输入。旧 owner 退出后至少等待 750 ms，再恢复窗口。三次均完成正式呈现，最终状态为 paused，退出 0。旧流是同夹具的音频正对照。替代流在窗口恢复后才打开并 resume，其首个非零 postmix 缓冲早于首次正式 present 调用 6.349–8.536 ms，早于成功回执 6.993–9.106 ms。暂停确认在首个非零缓冲之后 7.691–9.866 ms。见归档内 `timelines.json` 和 `run-05` 至 `run-07` 的原始日志与运行参数。

测点是 SDL 为真实 WASAPI 播放流准备的 postmix buffer，峰值约 −120 dBFS。独立端点回录与可听性无法核实。本次使用显式选择 Capsule5 的 `--execution-test-only`，复用了同一磁盘夹具。正式 `--judge`、磁盘 A/B 替换、失败恢复及临界时刻设备回执仍由各自向量验证。静音 F5 轨迹对应 [T-15 P4-02](../../../../stage_plans/completed/stage-07-rr/tasks/T-15.md#任务级验收)，T-14 P4-07 的 Retry 双 Pause 仍有独立验收条件。方案 A 的 [R5-07/08 主回执](2026-12-11-t-13-r5-option-a.md)保留原受验快照。

## 限制与未做

实测使用候选测试入口和同一磁盘夹具。正式 `--judge`、磁盘 A/B、失败恢复、独立 Windows 端点回录和可听性待各自验证。P4-07 继续使用运行中 Retry、挂起设备回执和双 Pause 的验收向量。

## 对登记册与合同的影响

[RR-F551](../../../../stage_plans/completed/stage-07-rr/findings.md#55-t-15-暂停重载首帧前混入非零音频2026-12-11) 登记为已核实／开放，责任任务为 T-15。T-13 引用 R5-07 的真实零 target 恢复轨迹，T-14 引用设备时间线作为后续控制事务复验输入。合同无修订。
