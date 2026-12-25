# 组合原型的对照谱：双向攻击、错时确认与故障

<!-- cuexis-meta
id: PROPOSALS-research.bounded-functional-calculus.composition-cases
status: candidate
authority: none
-->

状态：candidate（研究原型）

更新日期：2026-12-21

[原型索引](README.md) · [主谱与 Relay 库](language-design.md) · [端点方向](language-reference.md#接线与转换) · [提交位置](language-execution.md#逻辑批次) · [资源验证](language-delivery.md#按执行计划验证资源)

从[四轨合奏](#四轨合奏)可以沿谱师、玩法作者和玩家的操作核对整条路径。后面的短谱分别检查双人对战、错时确认、触摸反馈与回声。表中的时间均为毫秒，结果可手算，产品支持范围见[当前状态](../../../CURRENT_STATUS.md)。

## 四轨合奏

**谱师放两颗单音，再放一组合击并复制一次，就能做出一首八秒的四轨练习。** 玩家先在两条外轨轮流按下，再合奏中间两轨。每次按下都有落点和短音。合击看两个不同来源能否分担两个目标，双手可以略有先后。每次成功点亮舞台上的一盏灯，四盏全亮后展开金色光环。漏掉一组仍可继续，宿主自行决定是否展示成绩。

这首练习用同一组输入核对制谱、换库、构建、执行、反馈和恢复。下文的时长、位置、窗口、灯数、模板名和输入进度都是样例选择。表中时刻以毫秒计，保留[原有的时间、接纳和提交语义](language-execution.md#逻辑批次)。这里的合作要求两个可区分的控制来源，一人双手也能完成。若要限定两名玩家，还要有玩家归属的证据。

[首版 C++ 构建](language-delivery.md#首版用例)直接使用本曲的实体、规则和输入对照。后文的 Studio 选包、嵌套模板、第三方换库和两档导出属于跨阶段创作设想，核对判定不要求先实现这些工具。

### 从空舞台到四次判定

在 [Studio](../studio/authoring.md#第一次制谱) 用一个四轨玩法包的 `Classic` 新建。导入一段 120 BPM 的节拍音轨，第 0 拍对齐起点，结束标记放在第 16 拍（`T = 8000`）。包内已有相机、判定线、灯、音色和输入绑定。模板逐层公开 `Classic → FourKey → Lane` 的四个可选成员。谱师从实体库放置下列四项即可。

| Chart 实例 | 在时间轴上的操作 | 玩法包已接好的行为 |
| --- | --- | --- |
| `a1`、`a2` | 第 4 拍选第一轨，第 6 拍选第四轨，各放一个 `Tap` | 两次独立判定，目标时刻 2000、3000 |
| `c1` | 第 8 拍放 `Chord`，选第二、第三轨 | 两个落点共用一次合击判定，目标时刻 4000 |
| `c2` | 复制 `c1` 到第 12 拍 | 新实例仍引用原舞台的两轨和同一灯组，目标时刻 6000 |

时间轴只画目标拍位。包内约定提前两拍出现。拖动 `c2` 时只改它的目标拍位，出现时间、窗口和提示随之重算。撤销、保存再打开，核对两组仍各判一次。只将 `c2` 的半窗从 40 ms 改成 15 ms，后文第二组合击会失败，`c1` 仍然成功。谱师不用维护另一份判定表。

需要定制时，在 Chart 里直接建一个方块，绑定同一个公开的 `burst` 让它旋转。把方块封装成本地 `Halo` 再复用时，保留[原来的引用和绑定](../studio/gameplay-packages.md#如何核对封装前后的行为)。多一项画面消费不增加判定、写者或音效。换另一个玩法包仍走[保存并新建工程或取消](../studio/authoring.md#编辑时导入另一个玩法包)。

### 由玩法包接好的规则

以下是展开后的数据关系。作者用普通模板、函数和连接完成。`Tap`、`Chord`、灯组都由这个包定义。`p` 只报按下边沿，载荷 `Press` 包含已映射的横坐标 `x`（本例取 0 至 80 的整数）。样例用一个捕获组，四轨中心为 `10、30、50、70`，每个目标半径为 12。触屏按[显示视口的逆变换](language-execution.md#端口与进度)取位置。用四个键映射到轨道中心也能玩，但重现交界落点须使用能提供该坐标的输入。

| 路线 | 何时产生根事实 | 玩家看到或听到的内容 |
| --- | --- | --- |
| `p.items → pressed` | 每个新接纳的键直达一次 | 落点涟漪按发生时刻起算 |
| `p.items → voice via tone` | 纯转换逐项提交。`x < 40` 给低音，其余给高音 | 每键一声，表示接收到按下，空按也有声音 |
| 每个合击的 `Accent(u)` | 固定在目标时刻 u 查 `Input.atLeastAt[Press] (p,u,2)`，只有 `Some(true)` 发一次 `accent` | 拍线闪一下，表示在这一拍的精确时刻收到了至少两个不同事件键。落点在外轨也计入 |
| 每个实例的 `Judge(u+d)` | 在窗口右端读 `Input.read[Press] (p,u-d,u+d)`。覆盖完整才判，发布带实例和目标时刻的 `verdict`，通过时同次提交一份 `gain(1)` 给灯组 | 显示成功、未命中或输入缺失。结果动画从首次公开起算 |
| 舞台唯一的 `Settle` | 按 `Clock.arrivals(gain)` 触发，收齐本刻贡献，用严格早于该刻的旧值求和。提交新值并公开 `level`，`旧值 < 4` 且 `新值 ≥ 4` 时一起发 `burst` | 从全灭开始，每次成功点亮一盏，满四盏时展开光环 |

本曲四组的半窗 `d` 都设为 40 ms。窗口 `[u-d,u+d)` 包含左端，不含右端。缺口导致完整读取返回 `None` 时，`verdict` 标明缺失，不送贡献。灯组的初始画面由模板提供。本谱四个判定窗互不重叠，独占仅限同一对目标。若作者要求跨组独占，须把相互竞争的目标放到同一次选择中。

**双手不必同毫秒按下。** 单点提示与合击各用一条规则。合击可以等整个窗口，涟漪和短音可以先交给 Player。这样做的代价是正式判定最早要到 `u+d`，还可能等输入确认。若某玩法要求有效按下时立即发出**命中音**，这套空按也发声的绑定就不合适，须另按[已足以确定命中的条件](#同刻输入分批到达)接线。公开位置也不能作为设备出声延迟的测量结果。

### 合击怎样选择两个来源

对每条观察分别测试离两个目标的距离。单音只问有没有合格来源。合击把通过位置条件的观察投影为左右两个 `SourceId` 集合 L、R。玩法只授予一次成功，无需向玩家指定谁负责哪一边。五种写法在重叠区域有可核对的差别。

| 写法 | 好处 | 代价或反例 |
| --- | --- | --- |
| 各自检查非空 | 允许同一来源同时覆盖两边 | 只有甲且甲在重叠区时也会成功 |
| 左边先占一个再查右边 | 符合明确规定先手的玩法 | `L={甲,乙}、R={甲}` 时先占甲会丢掉合法解 |
| 找齐所有[独占配对](language-reference.md#从两列事件得到所有可行配对) | 能告诉作者有哪些分法，适合作对照 | 每边至多 N 个来源时，乘积至多 N² 项 |
| 按距离选出最佳配对 | 可以给指定落点发专属奖励 | 要定义距离代价和并列处理，本曲没有这种奖励 |
| **两边非空且并集至少有两个来源** | **本曲采用。** 保留合击能否完成的准确答案，普通集合操作就够用 | 不能从这个布尔结果还原具体赢家 |

若两边各取一个来源恰好相同，并集中的第二个来源必能替换至少一边。反过来，成功的独占配对一定满足这三个条件。于是本曲的库作者可以直接写出下列纯函数。这个等价关系只用于两个目标，增加到三个目标时，前两个都只有甲可用，即使第三个能用乙、丙，仍分不开。

```c
bool canShareBeat(Set(SourceId) left, Set(SourceId) right) {
    return S.size[SourceId](left) > 0 && S.size[SourceId](right) > 0
        && S.size[SourceId](S.union[SourceId](left, right)) >= 2;
}
```

这里 `S` 为 `Std.Set` 的导入别名。若端口合同能证明每个窗口最多接纳 N 项，投影前观察族、两侧来源集和并集各至多 N 项。按通用并集上界保守预留 2N 也可。无需编译器自行发现上述等价式。只问[单点计数](language-execution.md#单点计数)的读者可以数到二就停，接纳侧仍需去重，合击读者仍需保留来源与位置或等价证据。真实预算另计同刻累计、原始记录、重报、确认滞后、逐项路线、等待复查与恢复。

### 同一张谱如何换库和交付

**Stage 7.5 的对照。** 用参考库的 C++ 函数构造 `distance <= radius`，再由作者在工程内直接构造同一条件。两份产物都应复现下面的记录。另做两次独立改动：改函数为 `<` 后重编构建程序，或只改 `c2` 半窗后重跑原程序。两次都重新生成本曲产物，分别用相同的输入与进度复算。最终都亮三盏灯，失败的合击却不同，见[单项改动](#恢复和单项改动)。每次回放仍须匹配各自产物。

**后续跨语言与分发对照。** 在具备相应工具后再验证以下流程。

1. 玩法作者给位置条件传入一个具名的 `fn bool(int, int)`，实参是已取绝对值的距离与半径。先用原生 `Local.inside`，再显式绑定另一种语言实现的 `Community.inside`。两者都写 `distance <= radius` 时按下面的同一组记录比较。再单独把后者改成 `<`，预期只影响踩在边界上的第一组合击及后续灯数。普通谱师使用包里已经接好的版本。
2. 两个前端各自读取源码与统一接口，交付[类型化开放模块](language-delivery.md#让两种语言合作)。统一后端展开有限实例，把 Chart 与 CXT 的公开引用接到同一个玩法根，绑定谓词、四次判定和唯一灯组。无内联、无自动推导摘要时也要能沿上述路线执行。实例身份、函数调用和收件路径需可核对。
3. [完整和精简 CXC](../studio/gameplay-packages.md#一份-cxc-里有什么)共用这次构建的编译后 Chart、闭合玩法计划、验证依据和运行资源。Player 从成品独立复核后播放。剥离源码与调试映射后，损坏的函数签名、无依据的窗口容量或无法按期封闭终点的配置都应在开局前被拒绝。
4. 完整包能继续铺谱。只改不参与模块编译的 `c2` 半窗时可以复用有效模块，重新绑定和验证本曲。改过外语源码却找不到编译器时，Studio [提示模块与恢复办法](entity-bindings.md#编译输入变更后禁止沿用旧产物)，允许保存草稿，禁止受影响的预览和发布。精简包仅供播放。

同一次构建的两种导出应保留相同的事实身份、提交顺序和拒绝依据。换库属于重新构建，先核对实际锁定的依赖，再按相同实例、产生点和路线对应结果。只换等价纯函数时，应得到相同的判定和反馈时机。回放仍绑定原产物，不能凭两次灯数相同就混用记录。

### 十六条进度记录

下表给出一次完整的设计对照。`H` 为播放进度，`W` 为端口独占确认边界，初值均为零。单值表示两者相同。各新键在本例也各有一个不同的来源，标记相同只为便于手算。`甲(4000,40)` 表示键甲，发生在 4000，横坐标 40。假设输入端能按表封闭时间前缀，覆盖完整，无其他观察。表中列出根输出和必要的等待，默认每条排空后正常消费音效。

| j | H / W | 本条上报 | 新结果与表现 |
| ---: | ---: | --- | --- |
| 1 | 2000 | a(2000,10) | a 涟漪、低音 |
| 2 | 2040 | — | 第一轨成功，第 1 盏灯亮 |
| 3 | 3000 | b(3000,70) | b 涟漪、高音 |
| 4 | 3040 | — | 第四轨成功，第 2 盏灯亮 |
| 5 | 4000 | 甲(4000,40) | 甲涟漪、高音。计数等待 |
| 6 | 4000 | 甲原样重报、乙(4000,18) | 乙直达，拍线闪一次，再提交乙低音。甲不重发 |
| 7 | 4003 / 4000 | 丙(4000,70) | 丙涟漪、高音。拍线不再闪 |
| 8 | 4008 | — | 单点封闭，合击窗口仍开放 |
| 9 | 4040 / 4036 | — | `Judge(4040)` 到期，窗口尚未收齐 |
| 10 | 4046 / 4040 | — | `L={甲,乙}、R={甲}`。唯一分配为左乙右甲，`c1` 成功，第 3 盏灯亮 |
| 11 | 5982 | 丁(5982,30) | 丁涟漪、低音 |
| 12 | 6000 | — | 6000 这一个点仍可补入，计数等待 |
| 13 | 6014 | 戊(6014,50) | 6000 处没有按下，提示规则完成且不闪。戊涟漪、高音 |
| 14 | 6040 | — | 丁、戊相差 32 ms，均在窗内。`c2` 成功，第 4 盏灯亮并展开光环 |
| 15 | 8000 | — | Player 停止全部作品音画。逐项路线仍可能收到终点的按下 |
| 16 | 8008 | 尾(8000,40) | 按旧边界合法，`pressed` 与 `voice` 仍交付宿主，作品不再出声或绘制。新边界越过终点，最后结果可读后正常结束 |

**核对三个时刻。** 第一组合击的目标为 4000，判定规则的逻辑时刻为 4040，首次公开在 `j=10`、`H=4046`。令涟漪和成功动画各持续 300 ms。若到 4050 才绘制，三圈同刻涟漪都已过 50 ms，成功动画才过 4 ms。全曲有 `pressed` 和 `voice` 各八项，`accent` 一项，`verdict` 和 `level` 各四项，`burst` 一项，共 26 项根事实。音效只在截止前投递七次。最后一项用来验证[有限尾段](runtime-player.md#作品截止与结果交付)，玩家无需在结束那一刻按键。

### 恢复和单项改动

在第 5 条和第 6 条各自排空后分别保存，再从各自的下一条继续。两个位置的 `H、W` 都是 4000，灯都亮了两盏。前者必须认出甲的重报，后者必须记得已经提示、乙的低音已消费，并能找回甲乙的原始判定证据。仅凭播放时间定位会混淆这两个进度。按[参考推进顺序](language-execution.md#参考推进顺序)复核回执、根事实键与载荷、首次公开的 `(t,j)`、同条内顺序、状态、停止点和消费位置。这是[回放复算](runtime-player.md#回放和定位)的保存点。普通游玩不开放拖动进度条。

每行从原谱独立开始。诊断注入只用于对照，不要求给玩法作者开放故障开关。

| 改动 | 必须能看见的区别 |
| --- | --- |
| 谓词从 `≤12` 改为 `<12` | 乙距左目标正好 12，失去资格。两边都只剩甲，拍线仍闪，`c1` 失败，最后三盏灯 |
| 只把 `c2` 半窗缩至 15 ms | 丁在窗口外，戊在窗内。`c2` 于逻辑时刻 6015 判失败，本组记录中仍到第 14 条才公开。最后同样三盏灯，失败对象不同 |
| 交换乙和丙的横坐标 | 第 6 条仍闪，但此时只有甲合格。第 7 条补入的丙使左丙右甲成立。第 10 条仍成功 |
| 第 8 条确认 `[4001,4002)` 缺失 | 第 6 条的提示保留。第 10 条完整读取给出缺失，不算玩家失误，灯数不增加 |
| 乙延至第 9 条才上报，仍发生在 4000 | 旧边界 4008 已越过它，拒绝并记录。第 7 条甲丙使提示成立，乙无涟漪或声音，`c1` 失败 |
| 乙改为第 9 条上报，发生在 4040 | 合法，乙有涟漪和声音。发生时刻落在半开窗右端，`c1` 仍失败 |
| 在第 6 条的 `tone(乙)` 提交前注入故障 | 保留两盏灯、乙的 `pressed` 和已提交的 `accent`，没有乙的 `voice`、合击结果或正常结束。只从第 5 条后恢复对照，第 6 条没有正常保存点 |

**采用范围。** 这张谱可作为候选设计共同使用的对照。若某条工程路线要靠全局等待才能实现它，先看第 6 条是否被推迟。若重算只保留了计数，检查交换乙丙后能否正确完成合击。若构建过度依赖语言前端，检查换掉纯谓词是否还要求实现一套新的调度。需要在实际前端、成品、播放器和受验设备上分别核对这些结果，才有依据裁定实施范围。

## 把单人判定接成双人对战

玩家的攻击取决于自己是否完成接力，生命值取决于对方送来的伤害。谱师只需要连接两位玩家的公开端点。`Side` 不写规则；它把 `Track` 和 `Life` 组合在一起。这里每方只有一个目标，伤害至多一，初始生命为三。

```c
module Arena;
import Relay;
import Std.Clock as Clock;
import Std.Family as F;

template Life(int initial) {
    require initial > 0;
    inbox int loss;
    output int remaining;
    state int hp = initial;

    rule Apply(Time t in Clock.arrivals(loss)) {
        int after = hp - F.sumInt[DeliveryId](loss);
        emit remaining(after);
        next hp = after;
    }
}

export template Side(Port(Relay.Touch) pad, Duration width) {
    inbox int damage;
    output int attack;
    output int remaining;
    output Relay.Missing gap;

    instance Relay.Track lane(pad, -0.5, Clock.zero + 400ms,
                              width, Relay.overlapRelay);
    instance Life life(3);
    connect lane.result -> attack via Relay.asGain;
    connect damage -> life.loss;
    connect life.remaining -> remaining;
    connect lane.gap -> gap;
}

chart Duel {
    port Relay.Touch padA;
    port Relay.Touch padB;
    instance Side alice(padA, 20ms);
    instance Side bob(padB, 20ms);

    connect alice.attack -> bob.damage;
    connect bob.attack -> alice.damage;

    output int aliceHp;
    output int bobHp;
    output Relay.Missing gap;
    connect alice.remaining -> aliceHp;
    connect bob.remaining -> bobHp;
    connect alice.gap -> gap;
    connect bob.gap -> gap;
}
```

使用[原始夹具](language-design.md#手算与回放对照)的 A、B 两个触点，分别复制到两个独立端口，身份按端口分开。令两口 `W = H = 400`。双方各公开一次剩余生命 2。若只删 padB 的 a2，Bob 缺少交接，只有 `bobHp = 2`；Alice 保持初值 3，没有新的 `aliceHp`。若把删样本换成 padB 在 [240,241) 的确认缺失，还会有一份 `gap`。这张谱只送出受伤后的读数。需要画出完整血条时，表现绑定须共享初值 3，或者由 `Life` 加一条 `Clock.at(Clock.zero)` 规则显式公开初值，并把它计入回放。私有初值不会自动产生公开事实。

```text
alice.lane.Finish → asGain → bob.life.Apply   → bobHp
bob.lane.Finish   → asGain → alice.life.Apply → aliceHp
```

按玩家名检查会看到 `alice ↔ bob`，按规则检查则是两条独立链。只让 Alice 在受到攻击的当刻额外反伤一次，依赖增加 `alice.life.Apply → bob.life.Apply`，仍无环。若双方都在同一时刻对每份伤害再反伤，就出现真正的同刻环，须拒绝。想要的是有限连击时，可在一个规则里显式限定次数并归约；想要下一拍报复时，可保存状态并安排严格更晚的触发。

**封装试验。** 将 `Side` 的内部声明直接平铺到根；再试一次在外面套一层只转接接口的模板。映射同一来源和接线后，核对成功轨迹的载荷、重数、`(t,j)` 和两个独立余额。边界不会新增规则、写入或等待。编译器内联同一份作品时必须保留全部逻辑键和故障次序；作者重写实例路径会产生另一份构建，不能据此声称旧回放可以无条件互换。

## 独立端口的三次推进

主谱的两条轨道读同一端口，无法单独拖慢右轨。下例换成两个独立的布尔端口。观察值 `true` 表示一次有效动作，检查各自截止前十毫秒内是否至少出现一次。为固定本例的确认时机，使用完整窗口读取，不偷换成允许提前结束的计数查询。

```c
module Timing;
import Relay;
import Std.Clock as Clock;
import Std.Input as Input;
import Std.Family as F;

type Rows = Family(EventId, Observation(bool));

bool active(Observation(bool) o) { return o.value; }

template Pulse(Port(bool) pad, Time start, Time stop) {
    require start >= Clock.zero + 10ms && stop > start;
    output Relay.Verdict result;
    output Relay.Missing gap;

    rule Judge(Time t in Clock.every(start, stop, 10ms)) {
        Maybe(Rows) data = Input.read[bool](pad, t - 10ms, t);
        match (data) {
            case None { emit gap(Relay.Missing { target = t; }); }
            case Some(Rows rows) {
                bool ok = F.any[EventId, Observation(bool)](rows, active);
                emit result(Relay.Verdict { target = t; passed = ok; });
            }
        }
    }
}

chart Split {
    port bool padL;
    port bool padR;
    port Relay.Touch center;
    Time end = Clock.zero + 400ms;
    instance Pulse left(padL, end, end + 20ms);
    instance Pulse right(padR, end, end + 10ms);
    instance Relay.Meter gold(3, 4, center, end + 100ms);

    connect left.result -> gold.gain via Relay.asGain;
    connect right.result -> gold.gain via Relay.asGain;

    output Relay.Verdict verdict;
    output Relay.Missing gap;
    output Relay.Burst burst;
    output Relay.Gate gate;
    connect left.result -> verdict;
    connect right.result -> verdict;
    connect left.gap -> gap;
    connect right.gap -> gap;
    connect gold.gap -> gap;
    connect gold.burst -> burst;
    connect gold.check -> gate;
}
```

`Clock.every` 不含终点。左轨在 400 和 410 各判一次，右轨只在 400 判。让 center 完整无按下、始终 `W = H`。各列按先接纳观察、再推进 W 的顺序处理；各事件使用不同键，来源有效，无关时段无事件。

| j | H | 本条接纳的观察：端口、发生时间、值 | W 左 / 右 | 达到稳定时已新增的事实 | 金槽与仍需保留的贡献 |
| --- | ---: | --- | --- | --- | --- |
| 1 | 400 | L，395，真 | 400 / 390 | 左轨命中，t=400 | 3；左 400 的一格待结算 |
| 2 | 410 | L，405，真 | 410 / 390 | 左轨命中，t=410 | 3；左 400 与左 410 各一格 |
| 3 | 420 | R，395，真 | 420 / 420 | 右轨命中，t=400；随后 `Burst(5)`，t=400 | 先 3→5，再 5→6；无待结算 |
| 4 | 500 | 无 | 500 / 500 | `Gate(false, before=6)` | 6；判门未通过 |

右轨的 395 在第三次接纳时仍不早于上一条右边界 390，合法。`verdict` 中出现的 t 顺序为 **400、410、400**。公开根允许这样的顺序；金槽是同一个状态所有者，只能先结算 400 再结算 410。若先处理左轨 410，可能过早给出 `Burst(4)`；若静态关联组阻塞到 j=3，又会拖迟两个左轨判定。

**真依赖对照。** 把初值改为 2，让 410 的判门明确读取 400 结算后的余额。左轨已经贡献 1，右轨的结果决定旧余额为 3 或 4。按主谱半径，令 405 的中央按下为 `x=0.14`。410 的独立判定依然可在 j=2 公开，门的通过与否要等 j=3。即使 410 还有新贡献，半径读取旧值。这项变体须同时把 `gate` 实参改为 410；不能用原谱 500 的门替它做试验。

**故障对照。** 在 j=3 的 `Settle(400)` 完成求值但尚未提交时注入故障。公开历史保留三次轨道命中，包括逻辑时刻 410 那一次；没有 `Burst` 或 `Gate`，余额仍为 3。该次运行停止。若改在右轨 `Judge(400)` 自身提交前故障，应只保留两次左轨命中。若在右轨的 `via` 转换中故障，右轨的直达命中也已经成立。故障注入只用于比较执行前缀，源码没有相应开关。

**恢复对照。** 在 j=2 末保存，恢复后只喂 j=3、4。可重算或显式保存两笔未消费贡献、右轨未确认窗口、各自日程、源身份与已公开位置。既不能重播两次左轨音效，也不能把已有两格再加一次。另做一次对照：把 R 的 395 观察移至 j=1，右口在四次推进后的 W 分别改成 400、410、420、500。最终余额仍为 6，`Burst` 从 j=3 移到了 j=1；这两份进度记录不等价。

## 只响一次的提示音

现在有两个需求：每个时刻**只要有一份贡献就提示一次**；此外，**按该时刻所有贡献之和蓄能**。如果把两件事都塞进金槽的 `Settle`，提示也会等到 j=3。给出一份只有日程、没有状态的独立组件：

```c
module Notice;
import Std.Clock as Clock;

export template Bell() {
    inbox int gain;
    output Time tick;
    rule Ring(Time t in Clock.arrivals(gain)) {
        emit tick(t);
    }
}
```

给 `Timing` 加上 `import Notice;`，在 `Split` 里声明 `instance Notice.Bell bell();` 和 `output Time tick;`。复制左右两条带 `via` 的连线，副本的目的地改为 `bell.gain`，再写 `connect bell.tick -> tick;`。保留原有金槽连接。显示、声音如何消费 `tick` 由表现绑定决定。

| 读者 | j=1，左 400 投递 1 | j=2，左 410 投递 1 | j=3，右 400 再投递 1 |
| --- | --- | --- | --- |
| `Bell.Ring` | 400 已非空，发 `tick(400)` | 410 也已非空，发 `tick(410)` | 400 已处理，不再发声 |
| `Meter.Settle` | 读 `gain` 要等收齐 | 400 的余额还未确定 | 400 收到两格，随后处理 410 |

触发只需要确认有一项。读取族才需要确认共有几项。要保留“等齐再响”的效果，可以导入 `Std.Family as F` 与 `Std.Set as S`，把产生语句放入 `if (S.size[DeliveryId] (F.keys[DeliveryId, int] (gain)) > 0) { ... }`。即使非空已经确定，显式读取 `gain` 仍规定了反馈时机。两种需求不需要两套调度器。

**这改变了早期候选的结论。** 当时把“本刻有无投递”和“全体已收齐”一起等到封闭，会让提示多等两次推进。代价是保存已经提前触发的信息。如果恢复点在 j=2，之后的右 400 不能重响；若 j=3 的右轨自身故障，两次提示仍已成立，金槽仍是 3。如果 400 是否触发还未确定，提示规则也不能越过它，见下一节的 FT 行。

直接用端口可得到同样的区别：j=1 接纳一项发生在 400 的观察，`W = H = 400`；j=2 再接纳另一键的 400，`W = H = 410`。只用 `Clock.events` 报告有动作的规则在 j=1 触发一次，读取 `Input.at` 的规则到 j=2 才拿到两项。两者都不需要读取半份未确认的族。

## 传零与不传

在 `Timing.Split` 中把 400 的左右结果独立取为成功 T、已知失败 F、确认缺失 M。T 采用表内真值，F 去掉该观察且保证覆盖，M 去掉该观察并在该口封闭时声明 [395,396) 缺失。保持左轨 410 成功。比较 `asGain` 与只把失败分支改为 `O.some[int] (0)` 的版本。M 走 `gap`，两种写法都不调用转换。

下表只检查 400 这一次。`—` 为空族；两列按左、右标注来源方便人读，没有遍历顺序。门仍在 500。最后一列是两种写法共同得到的余额。

| 左右 | 正常贡献 | 失败投递零 | `arrivals` 是否从不触发变为触发 | 余额 |
| --- | --- | --- | --- | ---: |
| TT | L:1 R:1 | L:1 R:1 | 否 | 5 |
| TF | L:1 | L:1 R:0 | 否 | 4 |
| TM | L:1 | L:1 | 否 | 4 |
| FT | R:1 | L:0 R:1 | 否 | 4 |
| FF | — | L:0 R:0 | 是 | 3 |
| FM | — | L:0 | 是 | 3 |
| MT | R:1 | R:1 | 否 | 4 |
| MF | — | R:0 | 是 | 3 |
| MM | — | — | 否 | 3 |

九组余额都相同，五组投递族不同，三组从不唤醒变成唤醒。即使当前消费者只求和，通用的连线优化也不能擅自把 `None` 换为零。

**FT 还暴露了只看唤醒次数会漏掉的差别。** 左轨 400 失败、右轨 400 命中。正常转换下，j=2 虽有左 410 的贡献，提示规则还不能排除右 400 先触发，因此两次提示都在 j=3 按 400、410 的次序发出。失败投零时，左 400 的零在 j=1 就足以触发，左 410 在 j=2 也能立即触发。两种写法都是两次提示，金槽都是 j=3 才结算，玩家听见的节奏却不同。

**同一收件槽，三个读者。** 仍取 FT、失败不投。把提示规则放入金槽实例，与结算规则共用 `gain`。再加一条只在 410 读取该槽并求和的固定日程规则。右轨没有 410 的判定，所以 j=2 时 410 已收齐，固定规则可以交付 1。另两条规则仍在等 400。若此时恢复，j=3 要补完提示和结算对 400、410 的处理，不能再发一次固定规则的结果。

## 两帧之间的一次短触

检验[属性绑定与事件绑定](entity-bindings.md#属性绑定与事件绑定)时，设按下在原地生成持续 300 ms 的涟漪，接触期间有跟手光环，正常抬起在最后位置留下 100 ms 的收缩动画。这个例子假定每项事件在发生时就已提交，以便单独检查绘制频率和身份复用。

| 时间（ms） | 操作 | 此后仍有用的数据 |
| --- | --- | --- |
| 0 | 绘制空画面 | 无触点、无余波 |
| 2 | 在 A 按下 | 第一次接触的当前位置和 A 处涟漪的起点 |
| 6 | 移至 B | 跟手位置改为 B，涟漪仍在 A |
| 9 | 在 B 抬起 | 第一次接触结束，A 处涟漪和 B 处收缩仍在 |
| 12 | 同一设备槽在 C 重新按下 | 新的接触身份、C 处的跟手位置和新涟漪，前两项余波仍在 |
| 16 | 再次绘制 | A、C 各一圈涟漪，B 处有收缩，C 处有跟手光环 |

在 16 ms 比较每 4 ms 和每 16 ms 绘制一次的结果。两圈涟漪应分别推进 14 ms、4 ms，收缩推进 7 ms。即使从未画出第一次接触的光环，也不能漏掉它留下的两项动画。只取最新触点会漏掉 A 和 B，按设备槽续接会错误地把 B 连到 C。

## 同刻输入分批到达

两次按下分别位于 A、B，发生时刻都是 400 ms，事件键不同。玩家希望每个落点各有一圈涟漪，同一时刻只响一声提示，最后再比较两个落点。三种反馈各自需要哪些证据，可以用同一端口对照。

下面只写逐项公开落点的部分。沿用 `Relay.Touch` 的一维坐标。本例约定每次按下只报告一条 `down = true` 的观察。若设备持续报告按住状态，须先按端口约定区分按下边沿。

```c
module Feedback;
import Relay;
import Std.Option as O;

type Sample = Entry(EventId, Observation(Relay.Touch));

Maybe(Sample) press(Sample item) {
    if (item.value.value.down) { return O.some[Sample](item); }
    return O.none[Sample]();
}

chart EchoTouch {
    port Relay.Touch screen;
    output Sample pressed;
    connect screen.items -> pressed via press;
}
```

将涟漪绑定到根输出 `pressed`，取 `item.value.value.x` 作为圆心坐标。若每项都需要反馈，可去掉 `via press` 同型直连。[逐项接线](language-reference.md#接线与转换)保留每次观察的身份和发生时刻，不消耗原输入。

下表另列两条对照规则。假设更早的触发已排除，400 ms 只有这两条按下，覆盖完整。提示规则只确认是否有动作，比较落点的规则在同一日程上读取完整观察族。时间单位为毫秒。

| 进度 | H | 推进后的 W | 新接纳 | `pressed` 新公开的落点 | 一次提示 | 完整读取 |
| --- | ---: | ---: | --- | --- | --- | --- |
| j=1 | 400 | 400 | A | A | 发出 | 等待 |
| j=2 | 403 | 400 | B | B | 不重发 | 等待 |
| j=3 | 408 | 408 | 无 | 无 | 不重发 | 取得 A、B |

若端口还报告移动或抬起，提示只应在按下时发出，可以仿照[提示音组件](#只响一次的提示音)声明一个 `Sample` 类型的收件槽。同样从 `screen.items` 经 `via press` 接入该槽，用 `Clock.arrivals` 判断有无投递。表中记录的是公开时机，B 的发生时刻仍为 400。[动画起点](runtime-player.md#动画年龄与未曾显示的反馈)默认取发生时刻，也可选首次公开时刻。若在 416 ms 绘制 B，分别已过 16 ms 和 13 ms。

**恢复和缺失。** 若在 j=1 后保存，恢复时不重发 A 和已响过的提示，j=2 仍投递 B。另做一次对照，去掉 B，改在 j=3 确认另一来源在 400 缺失。A 的反馈保留。接收按下的槽收齐后仅有 A，`Input.at` 却返回 `None`，不能断言恰好按了一次。

**只提示是否命中。** 令目标静止或沿预定轨迹运动，纯转换按观察的发生时刻计算距离 d。沿用[两层半径](language-execution.md#同一实例的两次判门)，`d ≤ 0.10` 的项直接送到提示槽。`0.10 < d ≤ 0.15` 的项送给普通规则，确认先前能量至少四格时才向同一提示槽发出贡献。提示规则只看 `Clock.arrivals`，不读槽内全体。

假设 A 距离 0.14，B 距离 0.08。即使旧能量还未确定，B 也能在 j=2 触发提示。随后 A 即使获准，也不会重响。这里仅回答是否至少有一次命中。若目标只奖励最近的一个落点，就要等到 j=3 比较，不能先把 A 判为赢家。纯 `via` 也不能读取旧能量来逐项裁决。

## 哪些结果可以合并

- **同值不同来源。** 两轨各给 1。金槽要加 2；把载荷放进 `Set(int)` 会只剩 1。
- **同一产生，两条路径。** 同一个 `left.result` 经两条连接到达一槽。按投递数是 2，按 `Std.Flow.origin` 投影成集合是 1。该谱若只想算一次，作者可以删掉重复接线，或显式按产生身份归约。只看两个 `1` 无法区分这两种任务。
- **同一产生，多种用途。** 一条直达根、另一条进入金槽。公开一次判定与计算一格同时成立；增加一个只读表现消费者不再产生一份玩法事实。
- **主动转发与透明透传。** 通过边界端点转接可追到原始产生点；用另一条规则读取后再次 `emit`，可能等待收齐并取得新身份。两种写法只在下游无法区分这些信息时才允许等价优化。

## 没有预置音符的三小节

这次移除 `Relay`、能量、判定等级和分数。玩家每小节弹出的节奏反向、左右镜像后，就是下一小节要回答的题。空题允许自由演奏；有题时比较归约后的完整节奏，答错也能继续出题。这个版本只在每小节结束时判整节，适合检查[动态域](derivations/semantics/dynamic-domains.md)的跨轮替换与边界，不承诺玩家能在零提前量下回应新题。

每小节四格，每格只看左右是否出现过。`keys` 的每条观察都是一次按下，真表示左、假表示右。同侧重复只留一次，双侧同格相消。求出每个按下的「格、侧」后，用全集减掉自身的左右对换，恰好留下单侧的格。若要允许和弦，保留全集即可，同时要把题目容量从四项改为八项。

```c
module Echo;
import Std.Clock as Clock;
import Std.Input as Input;
import Std.Family as F;
import Std.Set as S;

export record Hit { int slot; bool left; };
export type Phrase = Set(Hit);
type Taps = Family(EventId, Observation(bool));

Hit flip(Hit p) { return Hit { slot = p.slot; left = !p.left; }; }
Hit reflect(Hit p) { return Hit { slot = 3 - p.slot; left = !p.left; }; }

Phrase collect(Taps rows, Time begin, Duration step) {
    int index(Duration d) capture(step) {
        if (d < step) { return 0; }
        if (d < step * 2) { return 1; }
        if (d < step * 3) { return 2; }
        return 3;
    }
    Hit tag(Observation(bool) o) capture(begin, index) {
        return Hit { slot = index(o.time - begin); left = o.value; };
    }
    Phrase raw = F.image[EventId, Observation(bool), Hit](rows, tag);
    return S.difference[Hit](raw, S.image[Hit, Hit](raw, flip));
}

template Exchange(Port(bool) keys, Duration step) {
    require step > 0ms;
    Duration bar = step * 4;
    output Phrase question;
    output bool matched;
    output Time gap;
    state Phrase expected limit 4 = S.empty[Hit]();

    rule Close(Time t in Clock.every(Clock.zero + bar, Clock.zero + bar * 4, bar)) {
        Maybe(Taps) data = Input.read[bool](keys, t - bar, t);
        match (data) {
            case None {
                emit gap(t);
                next expected = S.empty[Hit]();
            }
            case Some(Taps rows) {
                Phrase got = collect(rows, t - bar, step);
                if (S.size[Hit](expected) > 0) { emit matched(got == expected); }
                if (t < Clock.zero + bar * 3) {
                    Phrase following = S.image[Hit, Hit](got, reflect);
                    emit question(following);
                    next expected = following;
                } else { next expected = S.empty[Hit](); }
            }
        }
    }
}

chart ThreeBars {
    port bool keys;
    instance Exchange echo(keys, 100ms);
    output Phrase question;
    output bool matched;
    output Time gap;
    connect echo.question -> question;
    connect echo.matched -> matched;
    connect echo.gap -> gap;
}
```

每格起点后 25 ms 按下对应的键，各条事件身份不同。`·` 表示没有按下，端口在每节末推进到该边界。输入恰在 400 时属于第二节。题内的格号只在本轮有效，跨小节展示再用产生题目的事实身份区分轮次。

| t | 读到的旧题 | 本节输入 | 本次发出的结果 | 后续读到的题 |
| ---: | --- | --- | --- | --- |
| 400 | 空 | 左 · 右 右 | `question(左 左 · 右)` | 左 左 · 右 |
| 800 | 左 左 · 右 | · 右 · · | `matched(false)` 和 `question(· · 左 ·)` | · · 左 · |
| 1200 | · · 左 · | · · · · | `matched(false)`，末节不出题 | 空 |

若第二节确认缺失，800 只发 `gap`，此谱显式取消下一题；第三节自由演奏。不应把它记成玩家答错。若第二节完整但无人按键，则发 `matched(false)` 和一份空题。若保留第一节的输入，第二节直接回答「左 左 · 右」，将通过并出题「左 · 右 右」。实时自动演奏从空题出发只回答已知要求时，三节可始终静默，两次产生空题，从不报告通过。

这张谱的每个非空格有两种选择，另有空格。两小节合计 `3⁸ = 6,561` 种归约后输入。可以用按格判断左右是否异或、再逐格反向的独立算法核对。在发布时还要验证每节原始输入的接纳和读取代价：归约后至多四项，不能据此推断输入也只有四条。

## 从诊断找到要改的一处

| 改动 | 预期行为 | 给作者的定位与修正 |
| --- | --- | --- |
| 把 `via Relay.asGain` 从结果到金槽的线删除 | 静态拒绝 | 在连线的两端列出 `Relay.Verdict` 和 `int`，提示显式转换的签名。 |
| 导入另一个库的同字段 `Verdict` 直接替换 | 静态拒绝 | 展示两个声明所属模块与实际锁定的实现，重新构造目标类型。 |
| 把 `alice.life.hp` 当作连线端点 | 静态拒绝 | 指向公开的 `alice.remaining`，内部状态不穿透。 |
| 把 `screen.items` 当作目的端或在规则里遍历 | 静态拒绝 | 指明它只能作 `connect` 来源。需要完整观察族时用 `Input.at` 或窗口查询。 |
| 两条规则都能写 `hp` | 静态拒绝 | 同列两处写点，先归约后交给同一写规则。 |
| 双方都在同一时刻反伤 | 静态拒绝 | 报出经过两条 `Apply` 的回路；仅指向玩家名不足以诊断。 |
| 右口已确认到 400 后才收到 395 | 拒绝迟到项并记录 | 展示发生时间、原边界和接纳位置，不重开 400 的窗口。 |
| 保留整窗却无法界定观察数或滞后 | 准备时拒绝对应计划 | 指向端口和持有数据的消费者；可改用有上界的等价摘要或提供所需合同。 |

## 怎样复算

**同一份作品的对照。** 给一种实现喂规范进度记录，让它逐项推进。另一种实现可以预先列出动作和依赖，按每个前驱允许的最早进度、已就绪动作的优先级逐步删除已完成节点。比较轨道判定、投递、每步的余额、公开顺序及故障前缀。不要只比最后的余额。

错时确认用以下维度做笛卡尔积，未注明的输入取正文原例。左右各选 T、F、M。右 400 的证据可在第 1、2、3 次推进时接纳，在此之前右 W 保持 390，此后令它等于 H。其余选择如下：

- 失败不投或投零；金槽接双轨、只接左轨或两轨都不接。
- 初值 3、500 判门且中央无按下；或初值 2、410 判门且有 405 的中央按下。
- 正常运行，或分别在右轨判定、右轨到金槽的转换、金槽 400 结算提交前故障。相应动作不存在时故障点也不会被执行。
- 提示线关或开。开启时另接两轨，新增的两条转换线声明在原连线之后。每个未停止且仍有后续进度的稳定点都可以保存再恢复。

**两份源码的对照。** 上述组合共 `3² × 3 × 2 × 3 × 2 × 4 × 2 = 2,592` 组。另将仅差提示线的两次运行配成一对，保留原实例与输出的对应关系。加线后应看原有事实的内容、重数和 `(t,j)`，以及金槽的逐次结算；新增动作会改变同一进度内的步骤号 k。不要把这种主动改谱等同于同一构建的内部优化或检查点恢复。

[返回原型](language-design.md)。
