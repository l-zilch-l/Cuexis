# Cuexis 玩法语言设计原型：从一张双轨谱面到可组合的玩法

<!-- cuexis-meta
id: PROPOSALS-research.bounded-functional-calculus.language-design
status: candidate
authority: none
-->

状态：candidate（研究原型）

更新日期：2026-12-21

[原型与推导](README.md) · [对照谱](composition-cases.md) · [语法和类型](language-reference.md) · [执行与回放](language-execution.md) · [库、构建与一致性](language-delivery.md) · [编译、存储与调试](compiled-artifacts.md)

[Stage 7.5 首版](../../../stage_plans/active/stage-07-5/plan.md#首版玩法构建与播放)用 [C++ 构造接口](language-delivery.md#首版用例)表达 Partita 玩法。本稿保留原生玩法描述语言 Motif 的候选写法，供推演规则与比较后续前端。

**把右轨从金槽改接到蓝槽，只动一根线。** 轨道库不知道能量槽的存在，能量槽只认识整数。作品决定一次命中值多少、谁能看见它、它还要参与什么计算。给左轨接一个需要等右轨的计分器，也不能拖迟左轨原本能给出的反馈。

这是供评审的设计原型。它把[设计原则](../../../architecture/gameplay-design-principles.md)落实成可以逐条反驳的选择；[设计进度](README.md#读者可以依赖哪些结论)区分已认可方向与本稿的具体推断。语法、提交边界和交付形式都还在研究阶段。[产品现状](../../../CURRENT_STATUS.md)和[准入条件](../../../stage_plans/active/stage-07-5/plan.md#5-stage-75-能力线的统一规则)另有记录。

| 想核对什么 | 直接看这里 |
| --- | --- |
| 复用成熟玩法，第一次制谱 | [从玩法包开始](../studio/authoring.md#第一次制谱) → [修改实例属性](entity-bindings.md#cxt-编辑元数据) |
| 修改玩法源码，从哪里开始 | [一个模板](#从一个模板开始) → [双轨接线](#谱师写的整张练习) |
| 用别人的库做出另一种游戏 | [封装成对战玩家](composition-cases.md#把单人判定接成双人对战) |
| 两次命中、延迟确认和故障先后出现 | [独立端口的三次推进](composition-cases.md#独立端口的三次推进) |
| 不预先写音符，能否由玩家的演奏出题 | [只用标准库的三小节回声](composition-cases.md#没有预置音符的三小节) |
| 哪些语义保留了，哪些撤掉了 | [内核和作者的分工](#语言为何只需要这些构造) → [逻辑批次](language-execution.md#逻辑批次) |
| 同一套函数能否编译成更便宜的查询 | [从四个集合到每个来源的四位覆盖记录](compiled-artifacts.md#一次可以手算的编译优化) |
| 第三方实现怎样交付、校验和回放 | [开放模块](language-delivery.md#让两种语言合作) → [播放计划](compiled-artifacts.md) |

## 读这份原型只需抓住三件事

1. **先保留选择，再给答案。** 「有手指」和「有同一根手指」需要的信息不同。库可以把候选触点交给策略选择；过早返回一个布尔值，会让另一位作者再也写不出同指接力。
2. **组件说自己产生什么，组装者决定谁来接。** 一条轨道只给出结果。可以用一条线把结果公开，再用另一条线把成功换成一格能量。计分、对战和显示可以复用同一条轨道。
3. **只等待作出这次决定所必需的证据。** 计分器还在等第二位玩家时，第一位已经确定的命中应能反馈。两人争用同一格能量时，能量的所有者要看完相关申请才能决定谁获准。游戏里听见的「命中」和「获准发动」应当对应两个不同的决定。

**复用成熟玩法写新谱，可以从实体库开始。** 在已经组装好玩法的空白谱面中，谱师放置实体、拖动拍位并预览，无需打开玩法源码。模板作者通过 [CXT 编辑元数据](entity-bindings.md#cxt-编辑元数据)指定哪些属性可编辑。下文从修改玩法的第一份源码讲起；实现执行器时才需要区分投递身份、确认边界和旧状态版本。

## 从一个模板开始

先做一个左侧目标。谱师准备一个符合 `Relay.Touch` 约定的触摸端口，把四个取样窗口的宽度定成 20 ms，在 400 ms 结算，允许通过交叠换指。使用者要认识库名、参数、单位和需要显示的两个结果。库里的集合求交和触点身份稍后再读。

```c
module Start;
import Std.Clock as Clock;
import Relay;

chart Solo {
    port Relay.Touch pad;
    instance Relay.Track note(pad, -0.5, Clock.zero + 400ms,
                              20ms, Relay.overlapRelay);
    output Relay.Verdict verdict;
    output Relay.Missing gap;
    connect note.result -> verdict;
    connect note.gap -> gap;
}
```

在 `Relay.` 后由 Studio 补全公开成员。修改宽度只改 `20ms`，改成全程同指只换 `Relay.sameFinger`。所有参数都在源码里。`verdict` 带有成功与否，`gap` 表示观察缺失，两者均已确定；仍在等待证据时这两条线都没有结果。这里列出完整玩法源码，作品另行提供音频、实体及显示绑定。

## 谱师写的整张练习

给上述练习加右轨、两个能量槽和中央的门。左轨允许交叠换指，右轨允许任意换指。金槽开始有三格，蓝槽从零开始，阈值均为四格。400 ms 结算两轨，500 ms 用同一次中央按下检查两道门。此谱允许重复观察同一输入，没有规定分数、连击或独占触点。

```c
module Lesson;
import Std.Clock as Clock;
import Relay;

chart Duet {
    port Relay.Touch pad;
    Time end = Clock.zero + 400ms;
    Duration width = 20ms;
    instance Relay.Track left(pad, -0.5, end, width, Relay.overlapRelay);
    instance Relay.Track right(pad, 0.5, end, width, Relay.freeSwitch);
    instance Relay.Meter gold(3, 4, pad, end + 100ms);
    instance Relay.Meter blue(0, 4, pad, end + 100ms);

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
    connect blue.gap -> gap;
    connect gold.burst -> burst;
    connect blue.burst -> burst;
    connect gold.check -> gate;
    connect blue.check -> gate;
}
```

```text
                   ┌── 直接公开 verdict（轨道判定）
left.result  ──────┤
                   └── asGain ─┐
                               ├── gold.gain ── Settle ── burst / gate / gap
                   ┌── asGain ─┘
right.result ──────┤
                   └── 直接公开 verdict（保留另一份身份）
                                   blue.gain 为空，仍按自己的日程判门
```

图中省略两轨的缺失线。上下两条 `verdict` 连接到同一个根输出，按各自的提交时机送达。金槽需要完整的同刻贡献族才求和。**公开一次结果和把它用于计算可以同时发生。** 无需播放端遍历公开历史来触发计分。

| 创作者想改变的行为 | 只改这里 | 直接后果 |
| --- | --- | --- |
| 收窄每次取样的窗口 | `20ms` 改为 `10ms` | 每次检查左闭右开，四个窗口一起改变。 |
| 左轨要求同一触点 | `Relay.overlapRelay` 改为 `Relay.sameFinger` | 四点都有人仍可能失败。 |
| 左右分开蓄能 | 第二条 `via` 连线的 `gold.gain` 改为 `blue.gain` | 换目标，保留轨道实现和两道门。 |
| 成功额外奖励一格 | 只给目标连线换上返回两格的具名函数 | 不修改 `Track` 或 `Meter`。 |
| 只把左轨判定交给表现 | 移除 `connect right.result -> verdict;` | 右轨仍按时判定、贡献，右轨的缺失仍可报告。 |

实例可以继续封装。[双向攻击谱例](composition-cases.md#把单人判定接成双人对战)把同一个 `Track` 放进两个独立玩家，让两人互相造成伤害。

## 从触点到一次接力

以下三个源码块依次拼成同一个 `Relay` 模块。`Start` 和 `Lesson` 是各自可选的根模块，只依赖它和[标准库](language-reference.md#标准库的最小接口)。`Touch` 约定每条观察属于一段持续触摸，`x` 是游玩平面横坐标，中心为零，左右边缘为 −1、1。适配器按作品显示变换的逆映射给出坐标。按下样本的 `down` 为真，继续接触的样本为假。离开后不发覆盖样本。

```c
module Relay;
import Std.Clock as Clock;
import Std.Input as Input;
import Std.Family as F;
import Std.Set as S;
import Std.Option as O;

export record Touch { Scalar x; bool down; };
export type Fingers = Set(SourceId);
type Rows = Family(EventId, Observation(Touch));
export record Round { Fingers a; Fingers b; Fingers c; Fingers d; };
export type Policy = fn bool(Round);

Fingers atPoint(Rows rows, Scalar center, Time end, Duration width) {
    bool covers(Observation(Touch) o) capture(center, end, width) {
        return end - width <= o.time && o.time < end &&
               center - 0.1 <= o.value.x && o.value.x <= center + 0.1;
    }
    SourceId finger(Observation(Touch) o) { return o.source; }
    Rows hits = F.filter[EventId, Observation(Touch)](rows, covers);
    return F.image[EventId, Observation(Touch), SourceId](hits, finger);
}

bool present(Fingers a) { return S.size[SourceId](a) > 0; }
Fingers common(Fingers a, Fingers b) { return S.intersect[SourceId](a, b); }

export bool sameFinger(Round r) {
    return present(common(common(r.a, r.b), common(r.c, r.d)));
}
export bool freeSwitch(Round r) {
    return present(r.a) && present(r.b) && present(r.c) && present(r.d);
}
export bool overlapRelay(Round r) {
    return present(common(r.a, r.b)) && present(common(r.b, r.c)) &&
           present(common(r.c, r.d));
}
```

这份模板把窗口里出现过的触点视为覆盖该检查点。允许在一个检查点内由旧指交给新指。可分别给三段选择一个覆盖两端的触点：如果两段选了不同的人，两人必在中间检查点同时属于该点的集合；反过来，任何合法路径也给出三段的见证。因此本例可用相邻集合求交，连完整路径都无需构造。**同一窗口内出现过两人不证明物理时间上同时接触。** 要求真实交叠时，改查两条有效接触时间集合的交集；要求正时长时再比较长度。这种替换会改变行为，优化器不能擅做。

这里把四个位置命名，便于完整展示固定四点的函数。改变检查点数量的模板改用[有显式顺序的一轮](derivations/language/modules.md#为什么给回调一份有序的输入)与有界遍历。`Round` 是本例库的记录，语言没有内置四点或换指概念。

## 轨道何时提交结果

```c
export record Verdict { Time target; bool passed; };
export record Missing { Time target; };

export template Track(Port(Touch) pad, Scalar center, Time end,
                      Duration width, Policy policy) {
    output Verdict result;
    output Missing gap;
    require width > 0ms && width <= 100ms;
    require end >= Clock.zero + 300ms + width;
    rule Finish(Time t in Clock.at(end)) {
        Maybe(Rows) data = Input.read[Touch](pad, t - 300ms - width, t);
        match (data) {
            case None { emit gap(Missing { target = t; }); }
            case Some(Rows rows) {
                Round r = Round {
                    a = atPoint(rows, center, t - 300ms, width);
                    b = atPoint(rows, center, t - 200ms, width);
                    c = atPoint(rows, center, t - 100ms, width);
                    d = atPoint(rows, center, t, width);
                };
                emit result(Verdict { target = t; passed = policy(r); });
            }
        }
    }
}

export Maybe(int) asGain(Verdict v) {
    if (v.passed) { return O.some[int](1); }
    return O.none[int]();
}
```

模板显式要求从第一个窗口开始到本轮末尾的整段记录有效，包括点间的空档。记录齐全而窗口无人覆盖，策略收到空集；整段中有已知观测缺口，模板发出 `Missing`；仍有输入可能补入时，规则等待。想容忍点间断连，可以分别读取四个小窗口。

`asGain` 的参数是一个 `Verdict`，其返回值解释为是否投递一项贡献。失败给 `None`，不会唤醒只等蓄能的规则；改成 `O.some[int] (0)` 会唤醒。原本的失败判定在两种写法下都会抵达 `verdict`。输入缺失走 `gap`，不会调用 `asGain`。三处对“空”的解释见[接线与转换](language-reference.md#接线与转换)。

## 能量槽如何合并两次命中

```c
export record Burst { int value; };
export record Gate { bool passed; int before; };

bool through(Rows rows, Scalar radius) {
    bool inside(Observation(Touch) o) capture(radius) {
        return o.value.down && -radius <= o.value.x && o.value.x <= radius;
    }
    return F.any[EventId, Observation(Touch)](rows, inside);
}
Scalar radiusFor(bool full) {
    if (full) { return 0.15; }
    return 0.10;
}

export template Meter(int initial, int threshold, Port(Touch) pad, Time gate) {
    require initial >= 0 && threshold > 0;
    require gate >= Clock.zero + 10ms;
    inbox int gain;
    output Burst burst;
    output Gate check;
    output Missing gap;
    state int charge = initial;
    rule Settle(Time t in Clock.union(Clock.arrivals(gain), Clock.at(gate))) {
        int total = charge + F.sumInt[DeliveryId](gain);
        if (charge < threshold && total >= threshold) {
            emit burst(Burst { value = total; });
        }
        if (t == gate) {
            Maybe(Rows) data = Input.read[Touch](pad, t - 10ms, t);
            match (data) {
                case None {
                    emit gap(Missing { target = t; });
                    next charge = total;
                }
                case Some(Rows rows) {
                    bool pass = through(rows, radiusFor(charge >= threshold));
                    emit check(Gate { passed = pass; before = charge; });
                    if (pass) { next charge = 0; }
                    else { next charge = total; }
                }
            }
        } else { next charge = total; }
    }
}
```

每个槽只有一条规则写入自己的 `charge`。初值达到阈值时半径已经扩大，初始化不触发 `Burst`。只有从阈值下方跨到阈值或以上才触发。两轨送来的两个 `1` 保留两份投递身份。按目标收齐后，`gain` 是本批次的有限族；空族求和为零。`Clock.union` 合并同一时刻的唤醒，保留全部贡献。即使判门和蓄能同刻，也只执行一次 `Settle`。本例在过门时清空本批计算出的全部能量，半径读取严格早于本时刻的状态。若同刻得到的能量应当立刻扩大半径，只把 `radiusFor` 的实参改成 `total >= threshold`。事实中的 `before` 仍记录旧值。

**手算表里能看见余额，作品的表现层并不能直接读到它。** 这张谱公开 `verdict`、`gap`、`burst`、`gate`。要持续显示能量，库作者可以加 `output int balance;`，在每个写入分支里把拟写的值也发到 `balance`。例如通过时同一分支写 `emit balance(0); next charge = 0;`。初值可由共同绑定提供，或另在起点公开。谱师决定将这个输出接到哪里。这样调试器可以解释私有状态，画面仍只依赖公开接口。

## 手算与回放对照

时间单位为毫秒。这是一份完整的规范化观察夹具，事件键为表内各个英文编号。三个来源 A、B、C 分别在一段有效生命周期内；第四个 D 在中央新按下。所有窗口都有可靠记录。表中没有列出的时刻无样本。符号 `+` 表示这段触摸的首次按下，其余为继续接触。

| 来源 | x | 样本键与发生时间 |
| --- | ---: | --- |
| A | −0.5 | a1:90+，a2:190 |
| B | −0.5 | b1:190+，b2:290，b3:390 |
| C | 0.5 | c1:85+，c2:185，c3:285，c4:385 |
| D | 0.14 | d1:495+ |

本例的时间原点为零。第一次推进接纳发生时间小于 400 的九条观察，令 `H = W[pad] = 400`；第二次接纳 d1，令 `H = W[pad] = 500`，随后封闭作品。两次读取均为左闭右开区间。这里的两行按触发时刻合并展示，实际按规则分别提交。每次输出有自己的产生与投递身份。

| 规则时刻 | 可观察的结果 | 提交后金槽、蓝槽 |
| --- | --- | --- |
| 400 | 左轨得到 `{A},{A,B},{B},{B}`，右轨四次都是 `{C}`。各发一次真 `Verdict`。金槽收到两份贡献，从 3 到 5，发一次 `Burst(5)`。 | 5、0 |
| 500 | 金槽半径 0.15 通过，蓝槽半径 0.10 失败，各发一次 `Gate`，旧值分别为 5 和 0。 | 0、0 |

| 从原谱独立改一处 | 400 后金、蓝 | 500 时通过的门 | 能区分的错误 |
| --- | --- | --- | --- |
| 左轨用 `sameFinger` | 4、0 | 金 | 提前抹掉触点身份会误得 5。 |
| 窗口缩至 10 ms | 4、0 | 金 | 左轨恰在窗口起点，右轨全部落在窗外。两轨的 `Verdict` 与上一行恰好相反。 |
| 右轨接 `blue.gain` | 4、1 | 金 | 蓝槽保留一格。按库名共享状态会误得 5、0。 |
| 从原始观察中只去掉 a2 | 4、0 | 金 | 左轨每点都有人，第一、二点之间却没有交接。 |
| 在 [240,241) 确认缺失 | 3、0 | 都不过 | 两条 `gap`、无 `verdict`、无 `burst`。只查四个小窗会算错。 |

原谱、只换左轨策略、只缩窗这三种轨迹最后都回到两个零。只比较末尾的两个槽会漏掉哪条轨道通过、阈值跨越时的读数和判门前的能量。回放要比较每个结果的来源、载荷、重数、逻辑提交位置和状态变化。[执行章](language-execution.md)还给出迟到改变接纳结果时的对照。

这张练习的两轨可以共享整段输入读取，两个槽可以共用计算代码。[播放计划](compiled-artifacts.md#用双轨练习划分编译期与运行期)展示哪些值在构建时确定，以及为什么即使只检查四个小窗，也要保留窗间缺失的信息。

## 语言为何只需要这些构造

```text
输入证据（含进度） ──► 在逻辑时刻 t 求值一条规则 ──► 具名输出 ──► 根：可观察事实
                        ▲                │            └──► 其他规则：显式贡献
                        └── 严格更早的状态 ◄── next
```

一次规则可写成 `step(旧状态, 已确定的输入与收件族, 静态参数) → (有限的带键输出, 状态写入)`。域保留可以选择的对象，纯函数计算关系，归约显式消去区别，状态保存未来还要读的信息。这层模型允许作者把覆盖换成几何关系，把一组观察换成一组候选分配，或用上一小节的结果生成下一小节的要求。

把这张谱压缩成数学关系，`C(i,c)` 表示第 i 个检查点的触点集合包含 c。三种策略只改变谁可以随 i 一起变化：

| 策略 | 条件 | 触点身份要保留多久 |
| --- | --- | --- |
| 全程同指 | `∃c ∀i C(i,c)` | 必须找得到一根贯穿所有检查点的手指。 |
| 任意换指 | `∀i ∃c C(i,c)` | 每个点可以各找一根。 |
| 交叠接力 | `∀i < 3, ∃c : C(i,c) ∧ C(i+1,c)` | 每段可以换人，段内的两个点要有共同触点。 |

i 从 0 起。把 `C` 换成「触点在区域内且不在洞内」，上述策略照常工作。把 c 换成一份满足资源约束的[联合分配](language-execution.md#候选与分配)，仍然可以先保留所有可行解，再决定要哪一个。这个例子也说明，库要让别人选择“保留什么”，才有重组空间。

**有界性只在会失控的地方施加约束。** 一次计算可用有限遍历、可验证下降的递归或有耗尽结果的迭代；有限时间内不能留下无限次内部唤醒；跨轮保存的数据须有界。[小节回声](composition-cases.md#没有预置音符的三小节)每一轮只留下一份题目，可以随输入继续出题。某个验证器看不懂递减依据、某台设备装不下候选集合，与算法本身无限运行是三种不同的诊断，见[有界性验证](language-delivery.md#有界性如何验证)。

**这次复审的取舍。** “足够小”同时看创作者要掌握多少、能否局部修改、执行器要维护几套规则。以下选择接受反例修订。

| 组织方案 | 得到什么 | 为什么采用或放弃 |
| --- | --- | --- |
| 内置玩法指令 | 现成玩法容易优化 | 新玩法反复要求修改内核，保留给标准库、示例或等价快速路径。 |
| 只给函数与状态表 | 原语少 | 每个作者都要重做身份、时间和共享状态的接线。 |
| 上游直接 `send` 给下游实例 | 调用短，目标明确 | 给第三方轨道新增一个消费者可能要改轨道库；撤掉这条并行的数据通路。 |
| 依据事实类型全局订阅 | 追加消费者方便 | 两个同型玩家容易串线，隐式依赖、私有流量和回放范围难以核实。 |
| **具名输出，外层显式接线** | 结果可分流、合并、过滤、嵌套；只需一套产生和投递规则 | 选择此方案。代价是显式列出端口与接线。用封装好的模板承接常用组合，暂不引入自动接线。 |

`template` 同时容纳规则和子实例。`connect` 描述谁需要什么，`via` 只做无状态的逐项转换。通过同一输出的各分支可以独立推进。`next` 仍然单列，因为它改变的是后续时刻可读的状态。**Fact 保留为观察语义**：值抵达根输出才形成公开事实；不再需要第二种事实构造语句或可被玩法任意查询的全局事件仓库。详见[事实与回放](language-execution.md#回放暂停与自动演奏)。

与上一稿相比，静态请求连通分量也退出提交语义。一个组件的故障不能抹掉已经成立的上游命中。这个选择增加了有界缓冲、状态版本与恢复成本；[三次推进](composition-cases.md#独立端口的三次推进)给出可区分的输入。[只响一次的提示音](composition-cases.md#只响一次的提示音)还区分首项已到与全体已到。需要一起成败的结果由同一规则写出，消费同一资源的请求交给拥有它的规则裁决。

### 复杂性放在哪里

| 要做的事 | 由谁负责 | 这样分工的代价 |
| --- | --- | --- |
| 改窗口、换策略、把结果接给另一个组件 | 谱师显式改实参或接线 | 看得见依赖，但大型作品逐条写线很长；由模板封装一组常用连接。 |
| 自定义触点关系、胜负、数值精度和失败行为 | 玩法库组合函数、记录、集合、有限族和规则 | 库要公开足够的信息。若只给 `bool`，下游不能再挑触点。 |
| 把同一组件再封装、多次使用、跨语言复用 | 编译器展开静态绑定，保留名义类型、来源与状态归属 | 需要界定可移植表示，并能把错误定位回具体实例。 |
| 确认输入、收齐同刻投递、读取旧状态、兑现反馈 | 执行器统一处理 | 不同规则进度不一致，必须核算待决投递和旧版本，准备阶段不能只看单步开销。 |

**保留 `via`，限制它只做逐项转换。** 去掉它时，转换要么移回上游库，要么新增一个按时刻收齐的规则。前者把消费者的需求写进了生产者，后者可能把本来可以逐项公开的结果拖到最后一项才发布。只做同型转接时连 `via` 也不用。需要累计或重新安排时间时用普通规则。

**最强的竞争方案是让整组组件一起提交。** 统一进度可能减少跨批保留的版本，也容易保证跨组件回滚。在两个轨道始终共用一个端口、用户只关心合计结果时，当前主谱无法证明局部提交更好。把右轨的证据推迟到 420 ms，才看得到左轨在 400、410 ms 两次本可保留的反馈。需要整体生效时，应将同一决策交给一个所有者。如果真实作品经常因此被迫拆开多个第三方库、复制它们的私有状态，应重新评审联合提交能力。

**可推翻本稿的另一个信号是学习成本。** 让没有读过执行章的作者完成三步：缩窗、改为同指、把右轨的贡献接到蓝槽。如果题目需要讲解 `DeliveryId` 或确认边界才能完成，先改模板界面和示例。若换一个普通消费者仍需改生产者，才回到组合语义。这里给出评审办法，尚无新手试用数据。

## 创作者如何选择精度

假设把左轨中心从常量换成余弦运动。模板作者可以直接在检查时刻调用函数；若规则要查两个观察之间是否穿过一条线，还可以先把运动构造成有明确节点和插值方式的连续轨迹。后续判定共同使用这条轨迹。改变轨迹精度有可能改变一次相切，编辑和回放时都要保留这个选择。

[有限表示算例](derivations/signals/finite-representations.md#余弦怎样进入连续查询)中，每 10 ms 构造一个节点，首次进入时间按最近毫秒报告为 1445 ms；若每毫秒才检查一次，首次命中为 1446 ms。构造间隔、查询方式和结果精度可以独立选择。库作者可用具名函数和模板封装它们，普通谱师仍然只改显式实参。编译器只在下游行为等价时才能替换算法。

## 跨玩法检查

| 想表达的玩法 | 作者组合的量 | 需要保留的差别 |
| --- | --- | --- |
| 落键、长按与尾判 | 时间窗、边沿、同一来源的有效区间、末端释放 | 断连没有产生释放；全程同指和逐刻换指的量词不同。 |
| 划动、两指和弦、滑轨 | 有序样本差量、联合分配、时变区域与占用表 | 瞬移与线性连接不同；一指是否可供两项使用由规则指定。 |
| 永久挖洞 | 有界洞库、固定点开关或共享的有限场 | 只查询当前形状可省去部分历史；若须单独撤销一次开洞，要保留对应的信息。 |
| 移动遮罩 | `outer(p,t) && !hole(p,t)` | 对同一触点先测试两条件。甲在洞内不能覆盖乙在洞外的有效结果。 |
| 炸弹擦过 | 近区曾接触且整窗从未进入内区 | 瞬时相切与正时长不同；负条件通常要等到窗口关闭。 |
| 双指驱动高速往返 | 两端点、显式相位和分段运动函数 | 端点相同不代表中途未穿越。能确定往返相位时可定义它，凭两个样本不能还原未知真实路径。 |
| 旋转单键节奏 | 点列、转向、角度到时刻的映射、有限进度状态 | 预定时刻表和依赖上次命中的运动使用不同的快照。 |
| 鼠标切方块、扫掠体 | 同源相邻线段、命中处方向、共享几何定义 | 只移动显示网格不改变判定；任意三维布尔与重新剖分受独立能力约束。 |
| [上一节生成下一节](composition-cases.md#没有预置音符的三小节) | 有限记录反转、镜像、替换目标域和延迟结算 | 自演奏也必须生成真实端口观察；没有初始题的玩法可以保持空奏。 |

[继续读语法与类型](language-reference.md) · [查一条规则何时生效](language-execution.md) · [检查第三方库能否交付](language-delivery.md)
