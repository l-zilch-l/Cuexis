# Chart v5 / Gameplay v3 示例 · 脉织

原曲：《Pulse Weave / 脉织》。

64 秒，120 BPM，四轨 **D F J K**。用两小节数拍，接着把一条玻璃音色的旋律拆成单击、长音和双键。左右两对梭子跟着乐句交叉，下面的细线标出段落和进度。

![23.825 秒处的静态投影示意，蓝色长按与粉色单击即将同时到线](preview.png)

上图按源包里的网格、材质、相机和 Behavior 离线投影，未模拟打击反馈。实机画面以候选 Player 为准。

## 从哪里开始

- [完整谱面](chart_examples_Chart_v5_Gameplay_v3.cuexis.chart.json)：Chart v5 / Gameplay v3 候选源。共 129 个 Tap、12 个 Hold，包含 18 组同刻双键。可从 [music.py](music.py) 的 `BARS` 阅读或改谱：每格半拍，`-` 休止，大写单击，小写按住两拍，同格字母一起按。
- [生成器](generate.py)：以同一份节拍表生成谱面和本地 `chart_examples_Chart_v5_Gameplay_v3.source.cxc`。源包内含网格、材质和原创 WAV（`assets/audio/weave.wav`），不依赖网络。源包和编译包均由本目录的 Git 忽略规则排除；只拿到源码时先重建。
- [候选入口](candidate.py)：参考 Player 拒绝直接播放 `source-json`。脚本调用候选 assembler 生成 `chart_examples_Chart_v5_Gameplay_v3.cxc`，再从项目目录读取实际的 `capsule.5` 条目。只有加 `--play` 才请求开窗出声。

在仓库根目录运行。第一步只需 Python 3.10+ 和当前仓库。后两步需要已有的匹配候选构建，默认取 `out/build/candidate-debug/bin`；可用 `--bin 目录` 指定包含可执行文件的目录。

```powershell
python -B examples/chart_examples_Chart_v5_Gameplay_v3/generate.py
# 只编译；需要 cuexis_gameplay_assemble.exe
python -B examples/chart_examples_Chart_v5_Gameplay_v3/candidate.py
# 人工体验：先调低音量。此命令会重新编译，再启动 cuexis_player.exe
python -B examples/chart_examples_Chart_v5_Gameplay_v3/candidate.py --play
```

使用 `beat-us --publish cxc --encoding capsule.5 --test-only true`，Player 使用 `--mode audio --execution-test-only`、[仓内键盘配置](../../tests/player/fixtures/realtime-carrier/frozen-resume-configuration.json) 和显式四键映射。音频校正按该配置为零，偏好目录隔离在 `local/`。这条路径只供候选体验，正式支持表仍为空。编译或准入报错时保留诊断并停止。

## 怎么打

白线是判定线。按同色字母接住彩色块；长条从彩头按到白尾，听见高一组的短铃声时松开。底鼓和两侧白色短条提示正拍。背景音乐预先合成，漏按也会继续响。

| 秒 | 乐句 | 操作 |
| --- | --- | --- |
| 0–4 | 起针 | 八拍预备；4.00 秒从 D 开始，每半秒换一键，依次 D、F、J、K。 |
| 4–16 | 主题 | 从顺阶过渡到反拍和双键，10 秒起加入切分。 |
| 16–28 | 拉线 | 16 秒按住 D，16.5 秒点 J，17 秒松 D。24 秒同时按 D 和 K，只有 D 保持到 25 秒。 |
| 28–40 | 交织 | 两手交替，连续八分音符间隔 250 ms；梭子加快，谱速保持不变。 |
| 40–44 | 留白 | 低音托住两个单独的长音，先 D 后 K。 |
| 44–56 | 主题复现 | 与 4–16 秒按键、时值、音频 PCM 相同，便于对照手感。 |
| 56–64 | 收束 | 长按中穿插另一手的单击；62 秒 D、K 同时按住，63 秒同时松开。 |

**反馈对照**：尝试在第一颗 D 正拍按下、晚约 70 ms 按下、完全漏按。按谱内规则，分别应出现同色方括号加键下白点、只有同色方括号、红叉。这三种标记默认隐藏，由 tap/head/tail 的命中、Exact 命中或失误 Fact 在指定时间内显示。16 秒的长音若在 16.5 秒就松 D，将早于持续段终点，尾判也会失去命中机会。反馈按绝对时间窗显示，提前失败的尾判标记要到尾部附近才能看见。

**判定与计分**：单击、头、尾的成功窗是 `[-105,105)` ms，内圈 `[-45,45)` 为 Great（3 点），外圈为 Good（2 点）。Exact 方向带独立取 `[-25,25)`。持续段从头后 125 ms 到尾前 125 ms，保持成功得 1 点。各阶段独立计分，合格项加连击，耗尽未合格时重置。谱内总分 100 万，判定与连击权重为 90:10。分数属于规则数据，此谱未绘制实时分数 HUD。

## 复核与边界

```powershell
# 只读重建比对：先按上文生成源包
python -B examples/chart_examples_Chart_v5_Gameplay_v3/generate.py --check
# 额外核对仓内六份 schema；本机 Node 需要能解析 Ajv 8（可用 NODE_PATH 指向已有 node_modules）
python -B examples/chart_examples_Chart_v5_Gameplay_v3/generate.py --check --schema
```

本次通过 Chart、Gameplay author、Gameplay entry、Project、CXC manifest、Asset index 六份 schema。静态检查覆盖同键间隔、显式排序与声明引用、长按释放和窗口、判定线交点、反馈目标、计分规则、资源与包内哈希、音频时长和主题复现。重建与本地包逐字节一致。8 kHz、16 位单声道 PCM 共 1,024,044 字节，适配当前 [assembler 单资源上限](../../tools/gameplay/gameplay_assembler/src/beat_us_publish.cpp)。

生成器沿用 [Hold 夹具](../../tests/playback/fixtures/compiled_hold_units.chart.json) 的外壳、域和求解器，以及 [练习工具](../../tools/practice/make_entity_practice_chart.py) 的网格、材质编码和部分字模。封包参照 [CLI 测试](../../tests/cxc/compile_pack_cli.py)，释放按 [运行时判定](../../engine/judgement/src/advance_kernel.cpp) 单列，反馈沿 [Fact 投影](../../engine/playback/src/presentation_projection.cpp) 写显隐。视觉采用 224 个实体、184 个 Behavior Event v2 定义和 459 条反馈绑定。

当前工作区缺匹配的候选工具。编译预检在缺少 `cuexis_gameplay_assemble.exe` 处退出；C++ 编译加载、实际出声、按键、画面与结算仍待实机核对。此例只供手动体验，不提供 RR 性能或容量结论。
