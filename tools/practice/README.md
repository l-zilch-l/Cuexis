# tools/practice

状态：current

更新日期：2026-12-17

维护者手工脚本，**不属于 CI / CTest / 预推送门禁**。用途：生成与校验 v5 练习 fixture、
RPA Gameplay V2 capsule 和设备验收包。产物默认写入 `out/` 或参数指定的目录，不提交。

## Stage 7-RR 真机验证

在 Windows 上双击 [Start-RR-Device.cmd](Start-RR-Device.cmd)。需要 Python 3 和本轮已构建的 Player，默认使用 `out/build/candidate-debug/bin/cuexis_player.exe`。从仓库根目录运行 `tools\practice\Start-RR-Device.cmd --check` 可调用同目录的包校验器预检 A/B，不打开播放窗口。`--player` 可指定其他构建，`--output` 可换记录根目录。

1. 先调低系统音量，确认默认音频输出。输入设备、显示器和缩放比，选择[六项清单](../../docs/stage_plans/completed/stage-07-rr/acceptance.md#真实设备与主观体验复核)中的一项，按提示回车启动。普通播放使用 30 秒本地合成节拍和移动方块，不启用判定或模拟按键。
2. 先让 Player 窗口获得焦点。空格暂停或继续，`R` 重开，`F5` 重载，左右方向键定位，`S` 停止，`Esc` 退出。最小化时收不到后台 `F5` 属于正常；恢复窗口并重新获得焦点后再按 `F5` 验证。偏好设置只写入当次记录子目录。
   - 第 3 项保持 Player 打开，切回脚本按提示替换当前副本。换为 B 后先按 `R`，观察是否仍为青色 A（日志应记录 `retry`），再按 `F5`。无效包重载应以错误页替换旧帧，并显示 `F5` 重试和 `Esc` 退出提示；继续按 `F5` 重试仍显示提示。换回有效 A 后按 `F5`，应静音暂停，再按空格继续。
   - 第 4 项断开正在出声的系统默认设备。切换音频设备时的短暂停顿已由 owner 接受，无需优化；若进程异常退出，先恢复设备，再启动下一轮。
   - 第 4、5 项分别启动窗口和全屏进程，不覆盖进程内全屏切换。
3. 每项结束后选择通过、异常或未测，填写备注。未能执行的操作写明原因，设备异常记下发生时间和现象。`O` 打开记录目录，`Q` 退出。再次启动可以继续最近一次相同构建和样本的记录。换设备可按 `N` 新建一轮。

记录位于 `out/review/stage-07-rr/device/<时间>/`。`report.md` 汇总最近结果和重测历史，`record.json` 保存构建、样本哈希、命令和时间，每次启动均有独立的 `player.log`。所有判断都由操作者给出，阶段接受另行记录。

## 练习与候选包

| 脚本 | 用途 | 主要参数 |
| --- | --- | --- |
| `make_entity_practice_chart.py` | 生成自包含的 v5 Behavior candidate entity practice | `--output`、`--compiler`、`--fixture` |
| `make_judgement_practice.py` | 给已生成的 v5 practice 附加显式 RPA Gameplay V2 capsule | `--directory`、`--fixture`、`--assembler` |
| `compile_entity_practice.cpp` | 离线 fixture 编译 helper 的源码 | 由 `build_entity_practice_compiler.py` 编译 |
| `build_entity_practice_compiler.py` | 在已有 Windows MSVC 配置上构建上述 helper | `--build`、`--output`、`--vcvars` |
| `make_device_acceptance_chart.py` | 用真实 candidate assembler 生成 test-only 设备 fixture（音频本地合成，无网络资产） | `--tool`、`--fixture`、`--output` |
| `check_device_acceptance_chart.py` | 用独立 ZIP/hash 校验与手工 host golden 检查设备包 | `--directory`、`--host` |

典型顺序：

```text
make_entity_practice_chart.py -> make_judgement_practice.py
build_entity_practice_compiler.py + compile_entity_practice.cpp
make_device_acceptance_chart.py -> check_device_acceptance_chart.py
```

这些脚本的产物只用于人工练习/验收复现，不构成发布证据；需要进入证据链的结论必须按
`docs/templates/report.md` 写入 `docs/stage_reports/`。
