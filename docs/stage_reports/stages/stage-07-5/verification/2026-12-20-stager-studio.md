# Stager Studio：从四轨空白谱到可动舞台

状态：evidence

更新日期：2026-12-20

<!-- cuexis-meta
id: REPORT-stage-07-5-stager-studio-2026-12-20
status: evidence
authority: none
date: 2026-12-20
-->

[阶段报告索引](../README.md) · [Studio 初步设计](../../../../proposals/research/studio/authoring.md) · [Stage 7.5 计划](../../../../stage_plans/active/stage-07-5/plan.md)

## 结论

| 核查的问题 | 判断 | 依据 |
| --- | --- | --- |
| 能否让谱师选好四轨布局，直接从零个音符开始？ | 成立 | [Mania 模板](#工程模板如何生成第一张谱)已给出舞台和四轨，创建工程时写入首张谱。 |
| 该用例是否要求作品持续引用原场景模板？ | 不成立 | [创建与重开路径](#工程模板如何生成第一张谱)保存展开后的数据。模板升级是另一项需求。 |
| 舞台能否移动、旋转，带动轨道和音符，并在当前姿态下落笔？ | 成立 | [变换与运动](#从局部坐标到播放画面)和[写回路径](#如何在运动中的轨道上落笔)对应。仅指源码有这些路径。 |
| Gene 能否直接作为 Cuexis 的编辑元数据模型？ | 部分成立 | [Gene](#隐藏一个工具也可能改动谱面)既限制编辑范围，也能补轨、覆写值或清空运动。只借鉴前一类用途。 |
| 能否据此确认真人输入、判定和结算已形成完整链路？ | 无法核实 | [音效和灯效](#播放反馈的证据边界)可以由音乐时间触发，缺少真人输入决定命中的证据。 |

## 范围与方法

对照 Mo-enen/StagerStudio 的固定提交 [6a5a43b002adce38cc032475a40634513112fa2c](https://github.com/Mo-enen/StagerStudio/commit/6a5a43b002adce38cc032475a40634513112fa2c)。作者在 [README.md:132–161](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/README.md#L132-L161) 记载 2020 年 6 月 4 日发布重制版 v0.1.0，引入舞台、在主场景编辑运动、用 Timing 控制流速。该段提到更早版本，无法据此确定最初项目是否始于 2018 年。下文只描述固定提交。

按 Git 树和文件内容核对取得的 141 份 C# 文件，其中核心脚本目录有 90 份。重点跟读工程创建与读写、实例关系、变换与速度、编辑与撤销、反馈；另从创建界面的资源引用追到具体初始谱。两路独立核查分别检查模板持久化和视口编辑。对 Cuexis 只读本地源码与夹具，对照基线为 `62a7f0cd6939200e4b6aaba0424a738fa6eb864b`。

独立用 Python 读取模板，并用简化数学模型检查积分、反解及平面变换。未构建、未运行两个产品，未读 `out/`；没有把代码路径推断当作 Unity 实机操作结果。

## 执行记录

在固定提交的源码根目录，以 Python 运行[文末复算片段](#复算片段)。模板结果按舞台、轨道、音符、Timing 计数，详见下表。核心脚本中另检索 `Judge`、`Input`、`GetKey`、`Perfect`、`Miss`、`Combo` 等并沿调用点检查触发条件。

```text
python -B check_stager.py
Arcaea 2 5 0 0
Deemo 1 1 0 0
Dynamix 3 3 0 0
Mania 1 4 0 0
Phigros 0 0 0 0
SDVX 3 7 0 1
Stager 0 0 0 0
Voez 1 0 0 0
intervals 325 example 0.75
zone 0.8 0.6
roundtrips 48
```

## 结果与证据

### 工程模板如何生成第一张谱

[ProjectTemplateAsset.cs:22–29](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/ProjectTemplateAsset.cs#L22-L29) 将类型、谱面、调色板、缓动和 Gene 放在一起。[ProjectCreatorUI.cs:140–182](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/UI/ProjectCreatorUI.cs#L140-L182) 按类型选模板，读取调色板像素、解析曲线和谱面、给谱面分配新的 GUID，设置工程的 Gene，随即写出 `.stager`。

[Project.cs:344–374](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Project.cs#L344-L374) 和 [Project.cs:442–498](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Project.cs#L442-L498) 分别对应工程数据块的读回与写入。打开工程时有自己的谱面、调色板、曲线与 Gene，未见按原模板 GUID 回查内容的步骤。工程内另建谱面则调用 [StageProject.cs:425–431](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageProject.cs#L425-L431) 的 `Beatmap.NewBeatmap()`，不会再读一次初始布局；之后仍会受工程级 Gene 约束。**新建作品、给同一首歌增加难度、复制当前谱面是三条不同的操作。**

从 [ProjectCreator.prefab:2191–2199](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Prefab/Project%20Creator/ProjectCreator.prefab#L2191-L2199) 的八个引用出发，按 `.meta` 的 GUID 找到模板资产及其指向的 Beatmap。下表是初始文件中的记录数，尚未经过编辑器补轨或补默认速度点。

| 模板与初始数据 | 舞台 | 轨道 | 音符 | Timing |
| --- | ---: | ---: | ---: | ---: |
| [Arcaea Map.json](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/Arcaea%20Map.json) | 2 | 5 | 0 | 0 |
| [Deemo Map.json](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/Deemo%20Map.json) | 1 | 1 | 0 | 0 |
| [Dynamix Map.json:8–115](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/Dynamix%20Map.json#L8-L115) | 3 | 3 | 0 | 0 |
| [Mania Map.json:8–95](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/Mania%20Map.json#L8-L95) | 1 | 4 | 0 | 0 |
| [Phigros Map.json:8–11](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/Phigros%20Map.json#L8-L11) | 0 | 0 | 0 | 0 |
| [SDVX Map.json](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/SDVX%20Map.json) | 3 | 7 | 0 | 1 |
| [Stager Map.json](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/Stager%20Map.json) | 0 | 0 | 0 | 0 |
| [Voez Map.json](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Beatmap/Voez%20Map.json) | 1 | 0 | 0 | 0 |

Mania 四轨的局部中心为 `0.125、0.375、0.625、0.875`；Dynamix 三个舞台保存的角度为 `0°、−90°、90°`。八份初始谱都没有音符，也没有填入舞台或轨道的运动关键帧。Phigros 的初始谱甚至没有舞台。仅凭模板名称无法确认对应游戏的行为，也无法用这批初始谱验收舞台动画。

### 隐藏一个工具也可能改动谱面

作者在 [README.md:114–122](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/README.md#L114-L122) 说明 Gene 用来减少无关功能对创作的干扰。两套模板能看出这里有两种责任：

- [Mania.asset:19–24](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Mania.asset#L19-L24) 关闭舞台编辑，允许轨道与音符编辑。[StageGene.cs:183–193](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGene.cs#L183-L193) 控制画笔与锁定，[StageGene.cs:744–760](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGene.cs#L744-L760) 按配置显示音符属性。
- [Phigros.asset:19–24](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Phigros.asset#L19-L24) 开放舞台、关闭轨道编辑，同时启用 [Phigros.asset:67–69](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Data/Project%20Template/Phigros.asset#L67-L69) 的轨道配置。[StageGene.cs:110–165](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGene.cs#L110-L165) 在满足条件时为没有轨道的舞台补轨，也会按静态配置增减对象。换言之，谱师可以只画舞台，工程中仍会出现轨道。

影响还会持续到创建和修改之后。[StagerStudio.cs:805–827](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StagerStudio.cs#L805-L827) 在编辑回调里调用 Gene，[StagerStudio.cs:915–927](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StagerStudio.cs#L915-L927) 在命令结束后刷新缓存并重新应用配置。[StageGene.cs:503–558](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGene.cs#L503-L558) 依下标选配置，能改写舞台的固定值、清空位置或旋转曲线；[StageGene.cs:641–671](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGene.cs#L641-L671) 可以改写音符时长、位置和时间组。

**给 Cuexis 的对照试验：** 用模板生成带一条默认轨道的舞台。保持实例数据、模板展开与玩法规则相同，仅移除“隐藏轨道工具”的显示声明。两次构建的轨道、判定和反馈应相同。若隐藏工具就会增删轨道，播放器、无界面构建和 Studio 都得重复执行编辑器逻辑，更新 UI 也可能改变旧谱。

### 从局部坐标到播放画面

存储关系是 `Stage ← Track ← Note`。[Beatmap.cs:241–267](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L241-L267) 按千分单位保存时间、横坐标和速度等值。[Beatmap.cs:281–341](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L281-L341) 描述舞台，[Beatmap.cs:391–442](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L391-L442) 的轨道用 `stageIndex` 找舞台，[Beatmap.cs:489–545](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L489-L545) 的音符用 `trackIndex` 找轨道，另可带深度、时间组与音符链接。[StageGame.cs:249–327](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGame.cs#L249-L327) 分层更新活动范围与倍率。

1. **舞台**定义局部下落区域。按音乐时间减去舞台起点采样位置、尺寸和旋转，平面旋转绕 Z 轴，取存储角与运动角之和的反向。宽高和纵向枢轴参与变换。见 [Stage.cs:174–210](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Stage.cs#L174-L210)、[Stage.cs:227–283](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Stage.cs#L227-L283)。
2. **轨道**在舞台内部决定横向中心和宽度，另可绕自身 X 轴倾斜。轨道倾斜与舞台在画面内转向是不同自由度。见 [Track.cs:219–276](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Track.cs#L219-L276)。
3. **音符**先算局部下落量，再从轨道变到舞台、从舞台变到显示区域。见 [Note.cs:201–230](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Note.cs#L201-L230)。运动曲线采样和修改关键帧的入口分别见 [StageObject.cs:135–202](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/StageObject.cs#L135-L202)、[MotionPainterUI.cs:184–202](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/UI%20Inspector/MotionPainterUI.cs#L184-L202)。

例如让一组四轨整体向侧面转动，只需改变父舞台的旋转；所有音符仍保存原轨道和目标时间。要让第三轨单独在画面内转向，沿这条路径仅改轨道的 X 轴倾角达不到效果。可另分舞台或在 Cuexis 中使用独立变换。能否判中还取决于玩法是否读取同一空间关系。

### 变速如何影响一颗音符

[StagerStudio.cs:1439–1441](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StagerStudio.cs#L1439-L1441) 用 BPM 与偏移构造编辑拍网格。[Beatmap.cs:556–590](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L556-L590) 的 Timing 用另一组数据保存流速值与分组。[StageGame.cs:365–403](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGame.cs#L365-L403) 分组建立分段常数曲线，空表会补默认速度；同组同刻撞键时将建曲线的局部时间逐次加 `0.0001 s`。这项实现细节不适合作为 Cuexis 的同刻规则。

[StageGame.cs:556–576](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGame.cs#L556-L576) 将求位移与反求时间连接到 [ConstantFloat.cs:54–146](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Standard%20Assets/Curve/ConstantFloat.cs#L54-L146)、[ConstantFloat.cs:247–282](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Standard%20Assets/Curve/ConstantFloat.cs#L247-L282)。[Note.cs:158–189](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Note.cs#L158-L189) 从目标时间反求出现时间，并分别缓存头尾的累计位移。[Note.cs:211–213](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Note.cs#L211-L213) 在到达目标后把头部位置停在零。

取正流速、倍率为 1、正常播放且尚未到达目标，令 `D(t)` 为从零到 `t` 的速度积分。局部纵坐标为 `D(目标时间) − D(当前时间)`。若 2 秒前速度为 1，之后为 2，当前 1.75 秒，目标 2.25 秒，则距离为 `0.25 × 1 + 0.25 × 2 = 0.75`。直接拿当前速度乘剩余时间只得到 0.5。长条尾部用结束时刻另算。

复算在 0 到 3 秒间每隔 1/8 秒取一点，枚举含零长度的 325 个有序区间。逐段相加与积分差一致，按累计距离反求终点也一致。零速平台上多个时间可能对应同一位置，折返时还会有多支解。这组复算没有验证这些情形。

### 如何在运动中的轨道上落笔

[StageEditor.cs:899–912](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageEditor.cs#L899-L912) 用鼠标射线求轨道平面上的点，让落笔预览吸附网格。[StageEditor.cs:548–580](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageEditor.cs#L548-L580) 取得当前舞台和轨道的姿态，做逆变换，局部横坐标写入音符，纵向距离反求目标时间。新建笔刷走 0 号速度曲线；[StageEditor.cs:1615–1639](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageEditor.cs#L1615-L1639) 拖动已有音符时使用自身的 TimingID。[StageEditor.cs:1248–1278](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageEditor.cs#L1248-L1278) 按层和同层对象下标为重叠项排序，拾取优先级不取决于射线距离。

把上一例的距离 0.75 放到合成四轨舞台。取舞台枢轴位置 (0.5, 0.5)，宽 0.8、高 0.4，纵向枢轴 0，世界旋转 −90°。轨宽为舞台的 1/4，无轨道倾角或深度偏移。第二轨的横向中心为 0.375。轨内点 (0.5, 0.75) 转到显示区域为 (0.8, 0.6)，选中第二轨后可逆回原点，再按上例反求 2.25 秒。四条轨道各取三个横向点、四个纵向点，48 组精确分数计算均能往返。这里给定了所属轨道，未模拟屏幕射线、遮挡与吸附。

**另一个选择是先把舞台排开再编谱。** [StageGame.cs:82–85](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageGame.cs#L82-L85) 在 Abreast 模式关闭动态速度，[Stage.cs:174–245](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Stage.cs#L174-L245) 排开并拉直舞台，[Track.cs:238–242](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Track.cs#L238-L242) 淡出轨道倾角，[Note.cs:448](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Note.cs#L448) 将音符深度拉回零，[StageEditor.cs:1042–1048](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageEditor.cs#L1042-L1048) 限制选择舞台。平铺能减少遮挡，同时失去部分真实运动信息。Cuexis 可以用同一份拍位与轨道数据提供平铺编辑及真实播放两种视图；对折返或重叠导致的多解，允许选定轨道后直接在时间轴改拍位。

### 复制与删除时怎样保持引用

| 操作 | 源码依据 | 需要区别的结果 |
| --- | --- | --- |
| 复制单项 | [StageEditor.cs:309–388](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageEditor.cs#L309-L388) | 只序列化选中项。粘贴轨道时可绑定所选舞台，音符可绑定所选轨道并解除旧链接。复制舞台不会自动带上后代。 |
| 换序与删除 | [Beatmap.cs:739–761](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L739-L761)、[Beatmap.cs:863–917](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L863-L917)、[Beatmap.cs:1066–1123](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L1066-L1123) | 重排时需要改写相关下标；删除舞台会级联删除轨道和音符，后续下标前移。 |
| 复制整张谱 | [StageProject.cs:506–518](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StageProject.cs#L506-L518)、[Beatmap.cs:640–655](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L640-L655)、[Beatmap.cs:721–735](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Data/Beatmap.cs#L721-L735) | 该调用直接赋四个列表的引用。静态上有浅复制风险，是否会在后续流程中隔离，需要实际操作验证。 |
| 撤销和重做 | [StagerStudio.cs:319–329](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StagerStudio.cs#L319-L329)、[StagerStudio.cs:856–895](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Stage/StagerStudio.cs#L856-L895)、[UndoRedo.cs:93–152](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Standard%20Assets/UndoRedo/UndoRedo.cs#L93-L152) | 在无按键且有改动时登记快照，恢复谱面、调色板、曲线、选择与可见状态等。仅凭此路径无法确认一次拖动对应几步撤销。 |

一个适合 Cuexis 的反例：只有舞台 A、B，复制 B 下的一条轨道，删除 A，再清空选择并粘贴。B 在活动列表里的下标从 1 变为 0，剪贴板若仍保存旧下标 1，粘贴时就可能找不到 B。这是从上述路径提出的静态风险。Cuexis 应检查按身份保留 B，或在目标失效时明确要求重选；整组复制时还需检查哪些状态和输入连接应当随组重建。

### 播放反馈的证据边界

[Note.cs:321–349](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Note.cs#L321-L349) 的音效可在音乐播放越过音符目标时间时触发，[Luminous.cs:156–163](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Luminous.cs#L156-L163) 的灯效取决于音乐时间和音符时长，[Stage.cs:97–128](https://github.com/Mo-enen/StagerStudio/blob/6a5a43b002adce38cc032475a40634513112fa2c/Assets/Stager%20Studio/Script/Object/Map/Stage.cs#L97-L128) 处理判定线绘制。编辑器的拾取输入也有明确用途。上述路径都不能证明玩家的实际操作改变了成绩。

在本次查阅的实现中，未找到从真人输入、候选选择、判定窗口到结果提交的完整路径。Cuexis 要另外比较同谱无输入、窗内输入、窗外输入和回放时的结果与反馈时机。只看画面按时发光会把自动演出误当作真人命中。

### Cuexis 要覆盖哪些能力

下表给出可区分成败的**候选对照任务**。前四项参考 Stager 的创作与播放路径，并加入 Cuexis 自己的编辑要求；第五项独立核验。表中各项均未作产品验收。

| 层次 | 谱师的操作与可观察结果 | Cuexis 已有依据和待核对处 |
| --- | --- | --- |
| 基础制谱 | 从空白四轨开始，新增第三个同型音符，再删除第二个；谱师只改位置与目标拍位。 | [graph_twins.cxt.json:351–359](../../../../../tests/fixtures/chart_format_update/graph_twins.cxt.json#L351-L359) 与 [graph_twins.cxt.json:473–481](../../../../../tests/fixtures/chart_format_update/graph_twins.cxt.json#L473-L481) 预列两个调用。需检验增删能否同步生成或移除判定要求。 |
| 空间编排 | 把两组轨道排成不同方向；旋转 A，B 的轨道和音符不动。 | [transform_system.cpp:255–264](../../../../../engine/world/src/transform_system.cpp#L255-L264) 已做父子矩阵相乘。[chart_v5_core_reader.cpp:163–177](../../../../../engine/chart/src/chart_v5_core_reader.cpp#L163-L177) 校验显式父对象；还需检查模板生成的内部轨道如何接受新音符。 |
| 动态表现 | 跨变速点放长条，给舞台加关键帧。流速影响间距，目标拍位不动。 | [animation_sampler.cpp:23–34](../../../../../engine/animation/src/animation_sampler.cpp#L23-L34) 有插值，[chart_v5_timing.cpp:15–34](../../../../../engine/chart/src/chart_v5_timing.cpp#L15-L34) 处理拍速和停止。要另检验按组积分、反求时间与编辑视图的一致性。 |
| 完整创作 | 平铺落笔、切回预览、复制整组、删除原组、撤销、保存重开。核对动画、身份和外部共享目标。 | [复制范围](../../../../proposals/research/bounded-functional-calculus/entity-bindings.md#按复制范围重建引用)与 [Studio 操作](../../../../proposals/research/studio/authoring.md#第一次制谱)是设计依据，仍需完整操作验证。 |
| 真人判定 | 同一音符分别输入与不输入，比较事实、计分目标与回放。两组独立，除非作者显式共享。 | [compiled_chart_graph.cpp:180–226](../../../../../engine/gameplay_packed/src/compiled_chart_graph.cpp#L180-L226) 为已声明的要求查找对应实体。能找到已有目标，仍不足以确认新实例也获得完整判定。 |

首轮可用同一个反例比较两种实现：把四轨布局一次性写入 Chart，与保留场景引用分别试做“第三个音符”和“复制后删原组”。若两种写法都能维持正确绑定，只凭首次制谱体验无法证明持续引用有必要。再要求多张旧谱选择性接收原作者修复、保留各自第三轨动画，才能比较升级的收益和维护成本。

### 复算片段

在该提交的仓库根目录把以下内容保存为 `check_stager.py`，用 Python 3 运行。前半段检查原始资产引用并打印计数，后半段是独立的合成算例。模板计数与上表逐行对照。

```python
from pathlib import Path
import json, re

root = Path("Assets/Stager Studio")
folder = root / "Data/Project Template"
read = lambda f: f.read_text(encoding="utf-8-sig")
def guid(f):
    return re.search(r"(?m)^guid: (\w+)", read(f.with_suffix(f.suffix + ".meta")))[1]

prefab = read(root / "Prefab/Project Creator/ProjectCreator.prefab")
refs = re.findall(r"guid: (\w+)", prefab.split("m_Templates:", 1)[1].split("m_ContentRoot:", 1)[0])
assets = {guid(f): f for f in folder.glob("*.asset")}
assert len(refs) == len(assets) == 8 and set(refs) == set(assets)
maps = {guid(f): f for f in (folder / "Beatmap").glob("*.json")}
for f in sorted(assets.values()):
    key = re.search(r"Beatmap: .*?guid: (\w+)", read(f))[1]
    data = json.loads(read(maps[key]))
    assert maps[key].stem == f.stem + " Map"
    assert all(0 <= tr["stageIndex"] < len(data["stages"]) for tr in data["tracks"])
    assert not data["notes"]
    for group, keys in (("stages", ("positions", "widths", "heights", "rotations", "colors")),
                        ("tracks", ("xs", "angles", "colors", "widths"))):
        for item in data[group]:
            assert all(not item.get(k) for k in keys)
    print(f.stem, *(len(data[k]) for k in ("stages", "tracks", "notes", "timings")))
    if f.stem == "Mania":
        assert [tr["x"] for tr in data["tracks"]] == [125, 375, 625, 875]
    if f.stem == "Dynamix":
        assert [s["rotation"] for s in data["stages"]] == [0, -90, 90]

def area(t):
    return min(t, 2) + 2 * max(0, t - 2)
def inverse(a):
    return a if a <= 2 else 2 + (a - 2) / 2
for i in range(25):
    for j in range(i, 25):
        a, b = i / 8, j / 8
        distance = sum((1 if k < 16 else 2) / 8 for k in range(i, j))
        assert distance == area(b) - area(a)
        assert inverse(area(a) + distance) == b
print("intervals", 25 * 26 // 2, "example", area(2.25) - area(1.75))

from fractions import Fraction as F
for x in (F(1,8), F(3,8), F(5,8), F(7,8)):
    for u in (F(0), F(1,2), F(1)):
        for v in (F(0), F(1,4), F(3,4), F(1)):
            a = (x + (u - F(1,2))/4 - F(1,2)) * F(4,5)
            b = v * F(2,5)
            X, Y = F(1,2)+b, F(1,2)-a
            back = (F(1,2)-Y)/F(4,5)+F(1,2)
            assert ((back-x)*4+F(1,2), (X-F(1,2))/F(2,5)) == (u,v)
            if x == F(3,8) and u == F(1,2) and v == F(3,4):
                print("zone",float(X),float(Y))
print("roundtrips",4*3*4)
```

## 限制与未做

本轮核对固定提交的源码、初始资源和上述数学算例。没有在 Unity 中操作工程，复制后的列表共享、旧下标和编辑手感均待实际验证。复算未覆盖浮点量化、非单调逆解和三维拾取。未评估作品格式互转、运行性能或社区中其他分支，也不能从一个版本推断所有历史版本的判定能力。

## 对登记册与合同的影响

当前阶段登记册与正式合同：无变更。参考项目中的行为和风险不构成 Cuexis 现役缺陷。设计取舍及待评审条件记录在 [Studio 初步设计](../../../../proposals/research/studio/authoring.md#首个覆盖目标)。发行范围与玩法语义仍按各自流程评审。
