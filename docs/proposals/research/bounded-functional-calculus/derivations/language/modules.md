# 可配置的玩法模块：谱师改一行，作者提供完整规则

<!-- cuexis-meta
id: PROPOSALS-research.bounded-functional-calculus.modules
status: candidate
authority: none
-->

[原型索引](../../README.md) · 语言推导 · [当前接力源码](../../language-design.md#从触点到一次接力) · [Studio 制谱](../../../studio/authoring.md#第一次制谱)

**修改玩法源码时，作者用显式实参选择策略。** 只想复用成熟玩法制谱时，可以直接[在时间轴编辑实例](../../../studio/authoring.md#第一次制谱)。

基础标准库提供数学与集合运算，玩法基础库提供时间窗口、轨迹和覆盖计算，模板库把这些操作组合成玩法。三层共用同一套类型和函数规则，社区作者也可以提供模板。

模板作者自行决定怎样说明参数含义和用法，是否附带示例也由作者决定。Studio 在源码区提供 IDE 成员补全：输入 `Relay.` 即可看到该模块公开的函数。

> 下文用早期的 `Options` 记录讨论参数和取值时机，保留了省略构造类型等示意写法。查完整源码请看[双轨练习](../../language-design.md#谱师写的整张练习)；当前[原生文法](../../language-reference.md#原生文法)要求显式记录构造和实例声明。

## 谱师看到的一页

假设谱师安排了四个检查点，要求全程由同一根手指覆盖。他在谱面源码中写出这两项选择：

```c
import Relay;

Relay.Options practice = {
    requiredChecks = 4;
    coverage = Relay.sameFinger;
};
```

`requiredChecks` 表示这一轮安排的检查点数。`coverage` 决定怎样使用这些检查点的触点记录。要允许自由换指，谱师只改一行：

```diff
-    coverage = Relay.sameFinger;
+    coverage = Relay.freeSwitch;
```

若只允许交叠时换指，就填 `Relay.overlapRelay`。这里传递函数值，所以名字后面没有圆括号。

### 输入模块名和点号

在已导入 `Relay` 的源码中，谱师打到 `coverage = Relay.`，Studio 就从该模块的公开声明列出成员。下面只展示其中的函数，签名来自声明：

```text
sameFinger     bool(Round)
freeSwitch     bool(Round)
overlapRelay   bool(Round)
valid          bool(Options)
passed         bool(Options, Round)
```

选择 `freeSwitch` 只补入这个标识符，得到 `Relay.freeSwitch`。需要调用函数时，作者自己写圆括号和实参。模块内部的私有辅助函数不出现在外部补全中。库作者新增公开函数后，补全沿用同一套可见性规则，无需为 Studio 另行登记。

同名模块可用[本地别名](libraries.md#显式选择模块与跨库传值)区分。输入 `AG.` 时，Studio 只列出 `AG` 指向的模块公开的成员；另一个模块的同名函数通过 `BG.` 访问。

对于第三方语言编写的模块，Studio 可从有效产物的公开声明中读取签名。[源码与编译产物](../../entity-bindings.md#玩法源码与编译产物)一节说明缺少编译器时哪些修改会阻止预览和发布。

补全只帮助找到名字。上例中 `coverage` 需要 `fn bool(Round)`。若填入 `Relay.valid`，编译器根据参数类型指出不匹配。手写和补全得到的相同源码具有相同含义。

### 三种覆盖规则的手算对照

下面用同一组输入检验三种函数的差异：

| 依次经过的检查点 | 全程同指 | 自由换指 | 交叠换指 |
| --- | --- | --- | --- |
| 甲、甲、甲、甲 | 通过 | 通过 | 通过 |
| 甲、甲乙、乙、乙 | 失败 | 通过 | 通过 |
| 甲、乙、甲乙、乙 | 失败 | 通过 | 失败 |
| 甲、空、甲乙、乙 | 失败 | 失败 | 失败 |

“甲乙”指两指同时覆盖，空行指已检查且无人覆盖。最后两条交叠失败的原因不同：第三行换指时旧触点已经离开，第四行第二个检查点无人覆盖。

## 模块作者声明什么

下面展示 `Relay` 中与模板相关的公开声明。示例沿用[类型篇](types.md#从带键的关系推导接力)中同一来源的 `CheckId`、`ContactId`、`Coverage` 和基础函数；省略它们的导入路径。`module` 声明名字空间，`import` 引入限定名，`export` 标记公开声明。其他名字只在模块内部可见。

```c
module Relay;

export record Round {
    Family(int, CheckId) order;
    Coverage coverage;
}

export type CoverageRule = fn bool(Round);

export record Options {
    int requiredChecks;
    CoverageRule coverage;
}

export bool sameFinger(Round round) {
    return Basic.sameFinger(round.coverage);
}

export bool freeSwitch(Round round) {
    return Basic.anyFinger(round.coverage);
}

export bool overlapRelay(Round round) {
    return Basic.canRelay(round.order, round.coverage);
}

export bool valid(Options options) {
    return options.requiredChecks > 0;
}

export bool passed(Options options, Round round) {
    return options.coverage(round);
}
```

`Basic` 代表玩法基础库。前两个函数沿用已有的同指和逐点检查；`canRelay` 按[交接发生时新旧两指同时有效](../semantics/model.md#第三种玩法只有交叠才能换指)的定义计算。上述函数只判断本轮覆盖。模板在规则边界使用 `passed` 的结果决定是否发出一次蓄能事实，状态写入遵循[快照与显式值依赖](../semantics/causality.md#快照与显式值依赖)。

`requiredChecks` 在构造本轮检查计划时使用。例中采用谱面预先安排检查点的方式：每轮声明的检查点数必须与它一致。若改成 5 而某轮只安排了 4 个，诊断定位到该轮和配置项，不补点或截断。配置检查确认参数为正；检查计划再核对实际数目与身份。运行时按计划收齐这一轮的观察并关闭后，才把完整的 `Round` 交给 `passed`。缺少观察时不能把本轮当成已完成，观察到空集则正常交给规则处理。这些条件由模板负责，普通函数调用仍只遵循其显式参数。

### 为什么给回调一份有序的输入

[原有覆盖表](types.md#从带键的关系推导接力)按检查点身份索引。假设 `p` 覆盖甲，`q` 覆盖甲乙，`r` 和 `s` 都覆盖乙。按 `p,q,r,s` 可以在 `q` 交接，按 `p,r,q,s` 则在 `r` 已经失败。两份记录的覆盖表完全相同。单独传入覆盖表的回调无法区分这两个结果。

因此 `Round.order` 使用从 0 开始、无缺口的下标表示谱面声明的顺序，每个检查点身份恰好出现一次，身份集合与覆盖表的键完全一致。序号只代表本轮顺序，不能拿设备编号、散列表遍历顺序或声明排列猜测时间。同刻检查点若玩法需要先后，模板必须给出相应依据。该接口适用于有明确次序的一轮检查；其他模板可声明不同的输入类型。

这里把顺序和覆盖表放在同一个记录里，简单规则只读需要的字段。这样保留了作者替换规则时仍可能需要的信息。若未来规则要求观察两检查点之间的连续轨迹，现有记录就不够，必须显式提供轨迹或使用另一个接口。

## 显式填写参数

本例的 `Relay.Options` 是普通记录。谱师在定义 `practice` 时为每个字段提供一次值，顺序不影响含义。若漏写 `coverage`，编译器指出缺少这个字段，不能替谱师决定是否允许换指。重复或未知字段也在初始化处报告。

多个段落可以显式传入同一份 `practice`，也可以各自构造记录。复用参数不会自动共享跨次状态，作者仍需声明有界状态及其共享范围。具名函数的行为依赖具体实现，复现旧谱面时需要固定实际使用的模块内容与依赖。[第三方库与跨语言构建](libraries.md)说明依赖锁定、跨语言传递具名函数和重新链接的边界。

## 配置怎样连接到玩法

模板在准备练习段时显式调用 `Relay.valid(practice)`，再核对检查点安排。只有配置和检查计划都有效，才进入本轮求值。收齐观察后，规则显式调用 `Relay.passed(practice, round)`，按返回值决定是否产生蓄能事实。

`valid` 和 `passed` 都是普通具名函数。由调用它们的模板负责处理结果。另一个时间窗口模板可自行检查 `0ms <= perfectWindow` 和 `perfectWindow <= goodWindow`。编译器按声明检查类型，验证器检查实际使用的函数是否满足[捕获和计算上界](functions.md#高阶函数怎样保持有界)。这些判断都能从源码及其依赖得到。

## 传入自定义规则

假设谱师希望开头与结尾至少有一个共同触点，中间可以自由换指。下面用基础库的 `endsShareFinger` 表示按顺序取首末两行后检查交集非空。该辅助函数与 `freeSwitch` 共用同一个已关闭且非空的输入。

```c
bool returnToStart(Relay.Round round) {
    return Relay.freeSwitch(round) && Basic.endsShareFinger(round);
}

Relay.Options custom = {
    requiredChecks = 4;
    coverage = returnToStart;
};
```

输入“甲、乙、乙、甲”时，自定义规则通过，全程同指和交叠换指都失败。输入“甲、乙、乙、乙”时，自由换指通过，自定义规则失败。这两条输入可以区分自定义函数和原有规则。此处假定作者已显式导入 `Relay` 和 `Basic`。

## 普通记录的适用范围

参数少时，模板作者可以直接公开一个接收这些参数的普通函数。若多个函数都需要同一组参数，像 `valid` 和 `passed` 这样接收一份具名记录，谱师就能在一处写明取值。代价是新增必填字段时需要修改已有的记录初始化代码。

普通记录可以保存[有类型的实例引用](../../entity-bindings.md#类型化实例与状态绑定)。例如 `Track.Options` 的 `meter` 字段选择轨道使用的槽，模板负责把命中交给相应的更新规则。谱师改变字段绑定即可切换共享关系。

## 固定参数怎样产生动态效果

接力完成后，作者希望能量扩大下一目标的有效半径。这里有两件可以独立改变的事：给定能量时半径多大，检查目标时又取哪一次能量。**把前者写成普通函数，把后者写在调用点。** 只有跨次需要保留的信息进入有界状态。沿用[同刻能量例](../semantics/causality.md#同一时刻的能量例)，本节讨论已分到同一次逻辑求值中的输入。

### 谱师改哪一行

假定 `baseRadius` 和 `expandedRadius` 是作者已经提供的两个 `Distance` 值。下列片段分别展示谱面声明与规则体内的调用。`Gate` 是这个例子中的库名。

```c
import Gate;

Gate.RadiusRule radiusForGate = Gate.byEnergy(baseRadius, expandedRadius);
```

```c
bool available = energy || gained;
Distance radius = radiusForGate(energy);
bool passed = pressed && distance <= radius;
next energy = available && !passed;
```

`energy` 来自本轮求值开始时的快照。`gained` 是本次已确定的蓄能结果。若希望刚获得的能量立即扩大判定区，只有调用处改变：

```diff
- Distance radius = radiusForGate(energy);
+ Distance radius = radiusForGate(available);
```

若希望半径始终为作者给定的值，只替换声明：

```c
Gate.RadiusRule radiusForGate = Gate.fixed(baseRadius);
```

固定半径的规则仍然按原式结算能量。若只需要一个固定数值，直接声明 `Distance` 就够了。`Gate.fixed` 用于需要让固定和变化两种策略共用同一函数签名的库。若希望锁定开局时的实际半径，作者可以在初始化时把 `Gate.byEnergy` 返回的函数作用于显式传入的初始能量，再把所得距离交给 `Gate.fixed`。开局已有能量时，这与固定基础半径会有区别。

### 两次按下区分三种取值方式

基础半径 10，扩大后 15，初始能量为 0。两次按下的距离均为 12。第一次与蓄能同批，第二次发生在严格更晚的逻辑时刻，期间没有其他变化。蓄能产生一次 `Charged`；按下通过时产生一次 `Passed` 并清空现有能量。下表格内依次是半径、是否通过和结算后的能量。

| 半径依赖 | 第一次：得到能量并按下 | 第二次：仅按下 | 通过事实 |
| --- | --- | --- | --- |
| 固定开局半径 | 10，否，1 | 10，否，1 | 无 |
| 每次读取 `energy` | 10，否，1 | 15，是，0 | 第二次一次 |
| 每次传入 `available` | 15，是，0 | 10，否，0 | 第一次一次 |

只看第一步区分不了前两行。只看结束时的能量和通过总次数，又区分不了后两行。回放及等价性验证还要对照事实发生的时机。若蓄能的逻辑时刻严格早于第一次按下，第一次按下就能读到新快照。若只是同刻分两步求值，仍须像第三行那样[显式传入新值](../signals/time.md#同刻输入和资源复用)。

### 库作者如何表达固定值和变化量

```c
module Gate;

export type RadiusRule = fn Distance(bool);

export RadiusRule fixed(Distance value) {
    Distance read(bool charged) capture(value) {
        return value;
    }
    return read;
}

export RadiusRule byEnergy(Distance base, Distance expanded) {
    Distance read(bool charged) capture(base, expanded) {
        if (charged) {
            return expanded;
        }
        return base;
    }
    return read;
}
```

创建函数时按值捕获两个半径，调用时才取得 `charged`。两段练习可以复用同一个 `radiusForGate`，分别传 `energyA` 和 `energyB`；若两者为真、假，结果依次为 15、10，交换调用顺序也不会交换归属。若作者选择共享一格能量，两个调用即使都看到真，也须按[联合选择](../semantics/selection.md#一格能量与跨时刻占用)决定消耗权。

若规则还取决于音乐时刻，可以把函数签名写成 `fn Distance(Time, bool)`，在检查处同时传入指定的时刻和能量。若只需时刻，使用 `fn Distance(Time)` 即可。函数可见哪些量由参数与显式捕获决定，库不能自行取得调用者的当前时钟或最新状态。另一个规则的结果也可直接传入，前提是依赖能确定求值次序。例如本次 `gained` 又依赖本次 `passed` 时，沿 `passed → gained → available → radius → passed` 形成环；单靠更改声明顺序无法确定起点。

### 改变检查计划与改变半径的区别

若能量还决定一轮有几个检查点，作者要明确何时确定本轮计划。设开局无能量时要求四点，有能量时要求三点。前三点覆盖都通过，第三点刚获得能量，第四点无人覆盖。开局锁定四点的规则失败；若作者明确允许第三点后立即缩短计划，这一轮可以提前完成。两种规则提交事实的时机与内容都不同。

本章的 `Relay.Round` 使用预先安排好的检查点，因此只在建立计划时核对一次 `requiredChecks`。对于按轮生成的另一种模板，可以在开轮时计算并保留本轮计划，下一轮再重新计算。对于轮中允许改计划的玩法，还要显式定义剩余检查点、已完成的观察和关轮条件怎样变化，并证明有限时间内不会无限改写计划。半径的逐次求值规则不能自动推广成改变检查点集合的规则。

### 五种表达方式的取舍

| 路线 | 适用之处 | 代价 |
| --- | --- | --- |
| 只传固定数值 | 恒定半径最简短 | 若每次都要变化，调用者需要在外面重算。 |
| 直接在规则体中写条件 | 一处计算可以就地读完 | 多种模板反复替换同一段判断时容易复制代码。 |
| 让库自动读取当前状态 | 调用短 | 从调用点无法判断使用哪份能量，多实例还要约定隐式来源。 |
| 给参数增加自动更新的绑定语法 | 批量表达变化方便 | 需要额外定义刷新时机、循环依赖和捕获语义。 |
| 推荐：按需传具名纯函数，调用处显式给值 | 同一接口接受固定策略与变化策略，取值时机可追踪 | 可替换位置需要声明函数签名和调用点。 |

固定值、函数、捕获和快照已经足以区分上述三种半径行为。需要跨次保留某次计算结果时，作者再声明状态或把它纳入已有的有界计划。这里没有给每个参数统一增加运行时包装。

[继续：动态域](../semantics/dynamic-domains.md) · [回到原型总览](../../README.md)
