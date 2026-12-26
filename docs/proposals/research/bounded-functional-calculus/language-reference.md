# 语言参考：读一行就能确定它用的类型和依赖

<!-- cuexis-meta
id: PROPOSALS-research.bounded-functional-calculus.language-reference
status: candidate
authority: none
-->

状态：candidate（研究原型）

更新日期：2026-12-21

[双轨练习](language-design.md) · [执行语义](language-execution.md) · [构建与验证](language-delivery.md) · [设计推导](README.md)

Stage 7.5 已按 [ADR 0049](../../../adr/0049-cpp-gameplay-authoring.md) 暂缓原生玩法描述语言 Motif 的前端。下文的“首版”指 Motif 的候选版本。现阶段用 [C++ 构造接口](language-delivery.md#首版用例)验证相同的玩法语义。

这份参考定义原生前端的候选写法。`chart` 选定一张谱的输入、组合和公开结果，`template` 定义可再次组合的元件，具名函数提供可复用的纯计算。普通模块可以只公开一个类型或函数。对照[接线与封装算例](composition-cases.md)检查换库、复制和反向连接。

## 阅读一个声明

```c
module MyRules;
import Relay;
import Std.Set as S;

export bool returnToStart(Relay.Round r) {
    Relay.Fingers common = S.intersect[SourceId](r.a, r.d);
    return Relay.freeSwitch(r) && S.size[SourceId](common) > 0;
}
```

在练习中导入 `MyRules`，把左轨的 `Relay.overlapRelay` 换成 `MyRules.returnToStart`。四点依次为甲、乙、乙、甲时，每点都有人且首尾有共同触点，这个策略通过，交叠接力失败。此策略与练习共享 `Relay.Round` 的声明，编译器按 `fn bool(Relay.Round)` 检查。库作者无需增加一个“首尾同指”指令。

## 作者语法的书写方向

采用 C 风格的语句和分块。用 `;` 显式结束简单语句，条件写作 `if (条件) { ... }`。即使分支里只有一条语句也使用花括号，缩进和换行只负责排版。

变量在声明处写出类型，不用 `auto`。读者能就地识别中间结果，编译器也能按声明和固定签名局部检查。按[显式传递与转换](derivations/language/types.md#显式传递与转换)的约定，把参数、捕获、泛型实参和改变含义的转换写在源码中。编辑器可补全这些文字。

`fn` 只写在函数类型中。首版使用具名函数，临时判断可在块中定义局部函数，按名字传给调用者。以下链接供查阅写法的来由，推导中的整段代码可能沿用早期记号。

| 想表达的意思 | 读法与示例 |
| --- | --- |
| 给函数类型命名 | [区域类型](derivations/language/functions.md#从谱师实际改动的一行开始)用 `type Region = fn bool(Position, Time);` 描述输入和返回值。 |
| 固定创建时的值 | [显式捕获](derivations/language/functions.md#词法作用域与显式捕获)用 `capture(area, at)` 保存区域和时刻；位置仍由调用者提供。 |
| 跨类型复用算法 | [类型形参](derivations/language/generics.md#泛型函数的声明与使用)用 `generic (type T)` 声明；`reverse[Distance]` 取得指定类型的函数值，比较方法通过圆括号传入。 |
| 让点与差量保持配套 | [空间形参](derivations/language/generics.md#泛型如何保留空间含义)用 `generic (space S)` 声明，同时约束 `Point(S)` 与 `Delta(S)`。 |
| 提交结果、更新状态 | [能量槽](language-design.md#能量槽如何合并两次命中)在规则边界使用 `emit` 和 `next`；普通函数只返回值。 |

### 首版暂缓的简写

首版用 `if` 表达分支，用 `next` 写明下一状态。以下简写保留为后续候选。评估时先看真实谱例能否因此更易读，再检查能否沿用现有求值规则。

| 简写 | 首版写法 | 后续需要核对的语义 |
| --- | --- | --- |
| 三元条件 `?:` | 在函数内按条件返回值，见[半径选择](derivations/semantics/causality.md#同一时刻的能量例) | 优先复评。两支类型一致，只求值选中分支，避免在未选中的分支触发无效运算。 |
| 复合赋值 `+=`、`-=` 等 | 例如 `next score = score + reward;` | 先明确允许的写入目标，以及同一快照上多条更新怎样合并。 |
| 自增自减 `++`、`--` | 例如 `next count = count + 1;` | 独立计数语句和带返回值的前缀、后缀表达式分开评估，避免把写入顺序隐藏在表达式中。 |

## 词法和名称

- 源码为 UTF-8，可带起始 BOM。空格、制表、回车、换行和注释分隔词。`//` 到行末，`/* ... */` 不嵌套。换行不补分号。标识符首版用 ASCII 字母或下划线开头，后接字母、数字、下划线，区分大小写；注释、作品显示名和素材元数据可用中文。文法中的字母关键字保留，内建类型和类型构造名不可重定义。
- 整数为一串十进制数字；小数的小数点两边都要有数字。无前导符号，负号是运算。`1` 是 `int`，`1.0` 是 `Scalar`，`10ms` 是 `Duration`，`1beat` 是 `Beats`。紧邻的完整后缀构成单位字面量，先读完后缀再查单位。内建 `us`、`ms`、`s` 表示时间差，`beat` 表示节拍差；跨模块用 `3 * Tiles.tile`，每个单位名在表达式中也代表该单位的一份。没有隐式乘法、字符串求值和宏。
- 文件先声明一个模块，显式导入后再写声明。点路径由工程绑定的根引用与公开模块组成。`import Alice.Motion as AM;` 只引入 `AM`；省略 `as` 时用路径末段。禁止通配导入、隐式跨模块查找、同域重名和用户重载。外部只见 `export`，导出接口所引用的名义类型和模板须可公开解析。没有隐式再导出。
- 模块先收集类型、函数和模板签名，再检查定义，允许同模块向后引用。块内值先声明后使用，每个名字只绑定一次，内层不遮蔽可见局部名。字段、接口和分支名属于各自的类型或容器。声明顺序只影响词法可见性，不能规定同刻谁先抢到输入。名称先解析到唯一声明，再检查类型；不从目标类型挑重载、搜索转换或补实参。

## 原生文法

下列 EBNF 以 `file` 为起点。双引号内为固定词，方括号为可选，花括号为重复，圆括号为分组。`ID`、`INT`、`DEC`、`MEASURE` 是上述四类词。标点取最长合法词。词法分析先保留点分段，由解析器按模块、类型及值的作用域检查。类型位置的内建构造按下表检查参数类别。

```ebnf
file       = "module" path ";" {use} {decl} ;
path       = ID {"." ID} ;
use        = "import" path ["as" ID] ";" ;
decl       = ["export"] (definition | function | template) | chart ;
definition = "type" ID "=" typ ";" | "distinct" ID ":" typ ";"
           | "record" ID "{" {field} "}" ";"
           | "variant" ID "{" arm {arm} "}" ";"
           | "dimension" ID ";" | "unit" ID (":" path | "=" expr) ";"
           | "space" ID ":" typ ";" | "const" local ;
field      = typ ID ";" ;
arm        = ID ["(" typ ")"] ";" ;
typ        = "fn" typ "(" [types] ")" | path ["(" targs ")"] ;
types      = typ {"," typ} ;
targs      = targ {"," targ} ;
targ       = typ {("*" | "/") path} ;
function   = ["generic" "(" formal {"," formal} ")"] typ ID "(" [params] ")"
             ["capture" "(" names ")"] ["decreases" "(" names ")"] block ;
formal     = ("type" | "space") ID ;
params     = typ ID {"," typ ID} ;
names      = ID {"," ID} ;
chart      = "chart" ID "{" {"port" typ ID ";" | setup | outlet | wire} "}" ;
outlet     = "output" typ ID ";" ;
wire       = "connect" endpoint "->" endpoint ["via" path ["[" types "]"]] ";" ;
endpoint   = ID ["." ID] ;
setup      = local | "instance" path ID "(" [args] ")" ";" | "require" expr ";" ;
template   = "template" ID "(" [params] ")" "{" {setup | outlet | wire | member | rule} "}" ;
member     = "inbox" typ ID ";" | "state" typ ID ["limit" expr] "=" expr ";" ;
rule       = "rule" ID "(" typ ID "in" expr ")" block ;
local      = typ ID "=" expr ";" ;
block      = "{" {stmt} "}" ;
stmt       = local | function | "return" expr ";"
           | "if" "(" expr ")" block ["else" block]
           | "match" "(" expr ")" "{" branch {branch} "}"
           | "emit" ID "(" expr ")" ";" | "next" ID "=" expr ";" ;
branch     = "case" ID ["(" typ ID ")"] block ;
args       = expr {"," expr} ;
expr       = logicOr ;
logicOr    = logicAnd {"||" logicAnd} ;
logicAnd   = equality {"&&" equality} ;
equality   = compare [("==" | "!=") compare] ;
compare    = add [("<" | "<=" | ">" | ">=") add] ;
add        = mul {("+" | "-") mul} ;
mul        = unary {("*" | "/" | "%") unary} ;
unary      = ("!" | "-") unary | atom {suffix} ;
suffix     = "." ID | "[" types "]" | "(" [args] ")" ;
atom       = INT | DEC | MEASURE | "true" | "false" | "(" expr ")"
           | path ["{" {init} "}"] ;
init       = ID "=" expr ";" ;
```

内建类型名与其他类型名走相同的 `typ` 产生式，按预定义声明解析。规则形参必须显式给出类型，解析别名后必须为 `Time`；例如 `int t` 能解析但类型检查拒绝。预定义的类型名不得另行声明。`const` 只允许绑定期已知的纯值。局部声明只能使用先前可见的外层值。`capture` 只用于局部函数。`source`、`end`、`value` 等普通名字可以作字段名。`atom` 中点路径优先读到最后一段，后续 `.field` 适用于调用、特化或括号的结果。`typ` 中的括号只跟在已知类型构造名之后；`Quantity` 可接量纲积商，`Point`、`Delta` 的实参及对应泛型位置允许空间名。函数体中，`T x =` 唯一引入局部值，`T f(` 引入具名函数。花括号初始化只在显式类型名后使用。举例：`Relay.Round r = Relay.Round { a = x; b = x; c = y; d = y; };`。原型其他篇章用过的省略类型初始化、无触发域的规则和创建实例的普通调用在本稿分别写作名义构造、显式触发和 `instance`。

算术按左结合，逻辑从左到右短路，比较不连写；函数实参与初始化字段为严格求值，未选择的分支不求值。条件只接受 `bool`。记录初始化必须提供所有字段且各一次，构造顺序不改变字段身份。严格求值按源码从左至右进行，遇到第一处等待或故障就停止本次尝试。表达式不能丢弃结果。函数所有可达路径必须返回同类型的值，`return` 只用于函数体。`emit` 和 `next` 只用于规则体，嵌套函数仍遵循纯函数约束。`connect` 只写在组合处，不能放入运行期分支。没有 `auto`、匿名函数、三元、复合赋值、自增自减、缺省参数或运行时反射。

## 类型、空间与转换

| 写法 | 可依赖的意义 | 不允许偷偷做的事 |
| --- | --- | --- |
| `bool`、`int`、`Scalar` | 布尔、有界有符号整数、有界无量纲数；有限精度结果按已构造的值比较 | `1` 不充当真值或 `1.0`；除法规则见[数值段](language-execution.md#数值与量化)。 |
| `type A = B;`、`distinct A : B;` | 透明别名；新名义类型 | `distinct` 不继承底层的算术和顺序。仅声明模块能调用 `A.wrap(x)`、`A.unwrap(a)`，自行决定公开转换。 |
| `record`、`variant` | 名义积与带标签的和。每个变体分支有零或一个载荷。 | 独立声明即使字段相同也要显式重建；分支按标签穷尽，每支一次，不贯穿。 |
| `Maybe(T)`、`Result(T,E)` | `None / Some(T)`、`Ok(T) / Err(E)`。等待和执行拒绝在求值层处理。 | 未收齐不能冒充 `None`，失败不能变成空集。 |
| `Family(K,V)`、`Set(K)`、`Seq(T)` | 有限偏映射；键集；等价于索引连续、从零开始的整数族加长度约束。 | 族没有隐式顺序，序列必须具有明确的先后依据。重复观察用不同键保留。 |
| `Point(S)`、`Delta(S)`、`Quantity(D)` | 位置、差量和量纲值；`Time`、`Duration` 分别为 `MusicTime` 的点与差量，`BeatPos`、`Beats` 对应 `BeatTime`。 | 点不能相加，节拍不能直接赋给时间。 |
| `fn R(A,B)` | 给定类型的纯函数值；参数和返回类型逐项相同才可赋值。 | 函数无相等比较；签名相同仍需另验闭包大小、可达实现与代价。 |
| `Port(T)`、模板名 | 逻辑端口和已声明的类型化实例引用；只沿静态绑定传递。 | 引用不授予状态写权限。端口能力与身份须单独核对。 |
| `OriginId`、`DeliveryId` | 一次产生的身份、一次到达的身份，可作有限族的键。 | 不携带可读的先后次序，不得按身份大小裁决。 |

变体用 `variant Action { Idle; Move(Scalar); };` 声明，`Action.Idle()`、`Action.Move(0.5)` 构造，`match (a) { case Idle { ... } case Move(Scalar v) { ... } }` 读取。预定义变体由 `Std.Option.none[T] ()`、`some[T] (v)` 及 `Std.Result.ok[T,E] (v)`、`err[T,E] (e)` 同样显式构造，需导入对应模块。不存在隐式拆包和无定义的空指针。类型和别名的按值展开必须有限；递归数据可表示为带键节点表和有界深度的遍历。

结构类型按构造及全部实参相等。实例、来源和名义身份只按同类身份相等。具有确定相等关系的值可作为键；记录和变体要求其载荷均可比较；有限族按键值关系、集合按成员、序列按次序比较。复合键须验证比较和存储上界。函数、端口、查询计划、未封闭证据及包含它们的值不能作键。实例引用和部署对象不能通过数值伪造、序列化进事件或藏在动态容器里；动态目标用显式值键。比较身份不能推导时间顺序。`lookup` 缺键得到 `None`，添加已存在的键须显式选择替换或报告冲突。

`dimension Travel; unit tile : Travel; unit halfTile = 0.5tile;` 声明基准单位和比例单位，每个新量纲恰有一个基准。量纲按整数指数归一，比例必须是正的静态有理常数。`Quantity(Travel / TimeSpan)` 可以来自 `3tile / 0.5s`；同量纲相除得到 `Scalar`。同型数值可加减比较，量的乘除按量纲积商，量或差量可乘标量或整数、除以非零标量或整数。这些是固定签名。其余转换用具名函数，如 `Std.Number.scalar(int)`；有失败路径时给 `Maybe` 或 `Result`。不能证明安全的普通运算按[故障规则](language-execution.md#失败的可观察行为)处理。

`space Lane : Quantity(Travel);` 声明可平移空间及其差量表示，`Lane.origin` 是显式原点。空间与量纲分开检查。`Point(S) − Point(S) → Delta(S)`；点加减同轴差量得到点；同轴差量加减、乘 `Scalar` 得到差量。用户空间用 `Lane.delta(x)` 和 `Lane.value(d)` 在声明表示与该空间差量间显式转换。可用分量支持这些运算的定长记录作向量表示。只有声明了单轴有序表示的点可以比较先后。内建 `MusicTime`、`BeatTime` 都有单轴有序表示，同轴的点之间、同轴的差量之间均可比较。内建差量名是透明别名：`Duration`、`Delta(MusicTime)`、`Quantity(TimeSpan)` 指同一类型；`Beats`、`Delta(BeatTime)`、`Quantity(BeatSpan)` 同理。两组之间仍须用节拍映射。局部轨道在运行期还要核对实体键；`x`、`y` 轴、视口、投影和局部变换用具名映射传入。多解投影保留候选和深度，避免随意取首个平面。

库可以用普通记录和序列封装[有限曲线或场](derivations/signals/finite-representations.md#怎样交给作者)。例如一段运动可以传入原始 `fn Scalar(Time)`，也可以显式传入由节点和插值定义的同签名函数。后者的捕获值包括构造出的有限数据。选择会影响判定的数学函数、数值配置、分段或采样须经显式参数或库内明确声明，不能根据调用位置偷偷切换。构造未满足误差要求可返回有类型的 `Result`。这些选择沿用现有语法。

## 函数与有限计算

```c
generic (type T)
fn bool(T, T) reverse(fn bool(T, T) better) {
    bool swapped(T x, T y) capture(better) { return better(y, x); }
    return swapped;
}

generic (space S)
Point(S) interpolate(Point(S) a, Point(S) b, Scalar u) {
    return a + (b - a) * u;
}

int countToZero(int n) decreases(n) {
    if (n <= 0) { return 0; }
    return 1 + countToZero(n - 1);
}
```

`reverse[Duration]` 产生普通函数值，`reverse[Duration] (earlier)` 再调用。`[]` 只写静态实参，圆括号传值。`type T` 允许保存、传递、返回；比较策略作为函数参数。`Family(K,T)` 的构造把 `K` 可作键的条件写入泛型签名，实例化时核对。抽象类型不因调用点“恰好全是数字”获得算术。`space S` 只保证仿射运算。泛型在定义处检查一次抽象体，使用处核对实参种类和数量，代入后检查能力与资源。只接受完整特化，禁止静态实参递归增长。

局部函数只按值捕获显式列出的外部不可变值，未用或漏写捕获均诊断；模块名、常量、函数名和类型名无需捕获。局部闭包作为另一个闭包的值依赖时也要列出。要读取状态先在规则里取值再传参或捕获。跨步保存函数值须证明实现集合有限、环境大小与调用深度有界。层层包装旧闭包会在持久存储检查中暴露。若只观察持续更新的区域，可直接把[有限场](derivations/signals/finite-representations.md#永久挖洞与有界状态)作为状态，再把本批快照显式传给查询函数。

有限枚举优先使用库函数。需要顺序时对 `Seq` 做左折叠。结构递归允许 `decreases` 写出一个或多个参数，按字典序严格下降：整数取 `max(n,0)`，集合、族和序列取基数。互调环的每条回边都要能在同一良基顺序下验证；依赖实参的上界由调用点给出。无法静态证明时可显式调用带次数上限和耗尽分支的 `iterate`。额度和每步成本都要有界；算法是否收敛、耗尽时能否交付近似值另行判断。没有无条件跳转、可变局部变量或依赖执行耗时的退出条件。详见[验证器的责任](language-delivery.md#有界性如何验证)。

## 模板、实体与规则

### 实例与边界

`chart` 是可选取的根，拥有逻辑输入口和对外输出。`template` 可含规则、状态、子实例和接线，也可以只做组装。`instance M x(args);` 在根或外层实例内分配一份静态身份和独立状态。多次接到同一实例共享状态，两次声明即使实参相同也互相独立。`require` 检查绑定期已知的布尔条件；不满足时定位到实参和实例。

模板展开必须有限。可先收集实例、类型及接口的签名，再检查相互接线。传入已声明的实例只引用其公开接口，不递归创建副本；静态参数、初值和展开本身不能循环求值。常规做法是由两方的共同外层接线，这样两库都不必依赖对方的模板类型。

**Chart 如何绑定实体。** 作品中的直接实体和 CXT 实例[具有相同的玩法绑定能力](../studio/gameplay-packages.md#直接实体与-cxt-实例的绑定能力)。这里的 `chart` 与 `template` 是玩法源码里的根和组件声明。CXT 与 `template` 共用[静态实例化规则](../studio/gameplay-packages.md#构建时怎样处理嵌套)。编辑时选择嵌套 CXT 公开的成员，构建时解析其静态绑定；下文的接线仍受所在作用域限制。

例如谱师希望音符 A 与判定线 B 之间的距离决定判定。A 提供 `positionAt`，B 提供 `segmentAt`。把这两个函数值显式传给 `Geo.makeGap`，就得到一个 `fn Distance(Time)`。发出何种结果、何时查询距离由使用它的规则决定。A 与 B 仍可同时作为其他关系的实参。

`chart` 没有隐式形参。源码可以用根内局部声明构造实体记录；持久化的 Chart 则按稳定键、声明路径和带类型的实参还原等价绑定。例如绑定器生成 `instance Gap.Watch watch(A.positionAt, B.segmentAt);`，由 `Watch` 组合和调用上述函数。缺实体、类型不符或缺必需实参时，定位到具体引用。CXT 可以按实参展开一组声明，[复制范围](entity-bindings.md#按复制范围重建引用)决定内部与外部引用的归属。普通函数返回相同的值不会合并两个实例。

### 接线与转换

| 声明 | 从定义内部看 | 从外层看 |
| --- | --- | --- |
| `port T p;` | 根绑定一个 `Port(T)`。可以按时间查询，也可以从 `p.items` 逐项接线。 | 使用设备映射或记录的规范输入。 |
| `inbox T x;` | 读本时刻完整的 `Family(DeliveryId,T)`，或从 x 向内接线。 | `child.x` 是目的端。 |
| `output U y;` | 用 `emit y(value);` 产生值，或从其他源接入 y。 | `child.y` 是来源端；到达根输出的每项成为公开事实。 |
| `state T s = init;` | 初值来自绑定，`next s = value;` 仅更新本实例。 | 外层不能读写；需要对外提供的信息显式输出。 |

`connect source -> target;` 只允许表中的方向。无点的来源是当前模板的 `inbox`，无点的目的端是当前层的 `output`。实例端点的第一段须为直接子实例或显式传入的静态实例引用。只能看见它公开的端点，禁止穿过它访问孙实例。

**逻辑端口的逐项来源。** 在当前作用域绑定了 `Port(T)` 的名字 `p` 后，可在 `connect` 左侧写 `p.items`，包括模板显式接收的端口参数。每条新接纳的观察提供一份 `Entry(EventId, Observation(T))`。`key` 是事件身份，`value` 含发生时刻 `time`、来源 `source` 和载荷 `value`。可以同型直连，也可以经 `via` 转换到收件槽或本层输出。`items` 是本文暂用的端点名，沿用 `ID "." ID` 写法，按首段的绑定类型区分实例端点和端口来源。

`p.items` 不能作目的端，也不能在表达式中当作可遍历的半份输入族。线上只传可持久表示的有类型值，不传 `Port(T)` 本身、日程、实例或状态。逐项接线不消耗观察，原端口仍可供 `Clock.events`、`Input.at` 和窗口查询使用。见[逐项输入的接纳与投递](language-execution.md#逐项输入的接纳与投递)和[触摸反馈例](composition-cases.md#同刻输入分批到达)。

- **直连**要求两端载荷同型。独立库同名同字段的记录仍要显式转换。连接不按名字自动匹配，不在全局按类型订阅。
- **`via f`** 要求已绑定的具名纯函数或显式函数值名，签名恰为 `fn Maybe(U)(T)`。泛型函数须显式特化。每条到达分别调用一次；`Some(u)` 投递一个 u，`None` 不投递。可选值本身作为载荷时，外层的 `Maybe` 才控制是否投递。转换不读取端口、当前可变状态或其他消息。要累计次数、联合选择或延迟，使用带规则的普通模板。
- **多路接线**保留所有路径。每条声明都有身份；重复接同一目的端会有两份投递，工具可提示重复。一次传一个带键族仍是一项，其内键不展开为独立事件。一个输出可由多处产生，也可同时接到多个消费者。单纯转接不等同于重新 `emit`。
- **未接线**的收件槽始终是已知空族，例如练习的蓝槽。被连接的槽须有使用点：向内转接、显式输出、作为触发源或在规则中读取。只在固定节拍读取也合法；其他时刻的投递不会排队等到下一拍。想处理每个非空时刻时，把 `Clock.arrivals` 列为直接触发或并集成员。未使用的子输出允许留空，不能靠省略连线取消源规则的状态更新或可观察故障。根输出要能追溯到规则的产生点或显式接入的逻辑端口，不要求每局都产生值。

### 规则读写

触发表达式只用时钟、逻辑端口、收件槽和严格早于本次的状态构造日程。日程值的计算须[可证明不会发生运行期故障](language-execution.md#时间推进与旧状态)，不能在触发表达式中读取未收齐的载荷。规则形参 `t` 在触发表达式之后才可见。`Clock.arrivals(x)` 只问这一时刻是否有投递。首项已不可撤销且已排除遗漏更早触发时，可以尝试一次；再有同刻投递不会重开。本次执行路径真的读到 x 才须等[完整带键族](language-execution.md#收齐与确认无贡献)。普通传参、读取收件槽和检查触发都不消耗条目。

`emit` 写本模板声明的输出，`next` 写本模板的状态。两者都是语句，执行到该行尚未对外生效。一项状态由至多一条规则写入；同一路径只能写一次，未写则保留。`limit` 后接绑定期可确定的非负 `int`，约束状态最外层的族、集合或序列基数；初值与每次提交都须满足。嵌套载荷与临时结果另验资源界。见[逻辑批次](language-execution.md#逻辑批次)。

## 标准库的最小接口

下表是签名记法，`K,T,U,A` 为类型形参；`p` 是端口，`a,b,t` 为 `Time`。导入的模块允许显式别名。集合、输入和日程可由验证器识别并选用等价实现。库作者可继续用这些接口封装单态函数；用户不能注册任意宿主回调。

| 模块 | 调用及结果 | 限定条件 |
| --- | --- | --- |
| `Std.Option` | `some[T] (T) → Maybe(T)`、`none[T] () → Maybe(T)` | 显式构造；模式匹配分别写 `Some` 和 `None`。 |
| `Std.Flow` | `origin(DeliveryId) → OriginId` | 只取本次产生身份，供按来源去重；规则再次发出会产生新身份。 |
| `Std.Clock` | `zero: Time`；`at(t)`、`union(x,y)`、`arrivals(box)`、`events[T] (p)`、`every(a:Time,b:Time,step:Duration)` 返回 `Schedule` | `every` 取 `a + i·step < b`，`i` 从零起，步长为正。`events` 取有已接纳观察的发生时刻，`arrivals` 取有实际投递的时刻。日程只给时刻，每个时刻至多触发一次；读取同刻全体需另等封闭。 |
| `Std.Input` | `read[T] (Port(T),a,b) → Maybe(Family(EventId,Observation(T)))`；`at[T] (p,t)` 同型 | 半开窗口与单点。未确认时等待；封闭后存在缺口返回 `None`，完整观测但无事件返回 `Some(空族)`。`Observation(T)` 有 `time:Time, source:SourceId, value:T`，键为事件身份。 |
| `Std.Input` | `atLeast[T] (p,a,b,n)`、`exactly[T] (p,a,b,n)` 均返回 `Maybe(bool)` | 在半开窗口 `[a,b)` 计数，`a == b` 时为空。下列单点与窗口共用同一套[计数与缺失规则](language-execution.md#单点计数)。 |
| `Std.Input` | `atLeastAt[T] (p,u,n)`、`exactlyAt[T] (p,u,n)` 均返回 `Maybe(bool)` | 只计发生时刻等于 `u` 的观察。`u` 为不晚于规则时刻的 `Time`。两种范围都按端口内已接纳的不同 `EventId` 计数，`n` 是非负 `int`。 |
| `Std.Input` | `adjacent[T] (p,a,b) → Maybe(Family(Pair(EventId,EventId),Pair(Observation(T),Observation(T))))` | 相邻对取同源、两端都在窗内的连续观察，保持两个事件键，依赖来源的有效顺序。端口缺少所需次序保证则拒绝绑定。 |
| `Std.Family` | `filter[K,T] (Family(K,T),fn bool(T)) → Family(K,T)`；`map[K,T,U] (rows,fn U(T)) → Family(K,U)` | 保留来源键。`keys[K,T] (rows) → Set(K)`，`lookup[K,T] (rows,k) → Maybe(T)`。 |
| `Std.Family` | `image[K,T,U] (rows,fn U(T)) → Set(U)`；`any[K,T] (rows,fn bool(T))`、`all[K,T] (rows,fn bool(T)) → bool` | `image` 显式按结果去重。空族的 `any` 为假，`all` 为真。 |
| `Std.Family` | `empty[K,T] ()`、`put[K,T] (rows,k,v)`、`remove[K,T] (rows,k)` 返回族；`sumInt[K] (Family(K,int)) → int` | `put` 显式插入或替换，`remove` 对缺键保持原值。求和先算精确总和再检查范围。 |
| `Std.Set` | `intersect[K] (x,y)`、`union[K] (x,y)`、`difference[K] (x,y)`、`retain[K] (x,fn bool(K)) → Set(K)`；`size[K] (x) → int` | 有限集合按键相等；并集不保留重数。`only[K] (x) → Maybe(K)` 仅基数一时有值。 |
| `Std.Family` | `entries[K,T] (rows) → Set(Entry(K,T))`；`fromSet[K,T] (Set(K),fn T(K)) → Family(K,T)` | `Entry` 有 `key` 和 `value`。前者要求二者都可作键；后者逐键构造，无需确定先后。 |
| `Std.Set` | `empty[K] ()`、`insert[K] (s,k)`、`product[K,T] (Set(K),Set(T)) → Set(Pair(K,T))`、`image[K,U] (s,fn U(K)) → Set(U)` | 笛卡尔积元素有 `first`、`second`；投影按完整结果去重。 |
| `Std.Seq` | `empty[T] ()`、`append[T] (s,x)`、`at[T] (s,i) → Maybe(T)`；`ordered[K] (Set(K),fn bool(K,K)) → Result(Seq(K),OrderError)` | 越界索引返回 `None`。排序必须给出严格全序，否则显式返回 `Err`。不靠底层次序拆散并列。 |
| `Std.Seq` | `fold[T,A] (Seq(T),A,fn A(A,T)) → A`；`iterate[A] (int,A,fn Maybe(A)(A)) → Result(A,A)` | 左折叠按显式次序。迭代每步返回 `Some(nextValue)` 继续，`None` 则 `Ok(current)`；用完非负次数返回 `Err(last)`，零次直接耗尽。 |

无序集合和族没有“先试哪个成员”。`map`、`filter`、`image`、`any`、`all` 等按全域定义结果；任一必需的回调求值故障，整次库调用故障。`any` 仅在证明跳过的调用不会故障时才可遇真停止。要逐个尝试、遇到首个成功便结束，先提供有意义的次序，再显式写有界查找。详见[无序计算的故障](language-execution.md#失败的可观察行为)。

普通函数只调用纯接口。`Clock` 的日程构造和 `Input` 的观察读取属于规则边界；时钟原点、节拍换算、量化等是纯值和纯函数。库要包装它们可使用模板，或把已取得的观察传给纯函数。其他模块的签名按同一规则检查。连续时间的 `Std.TimeSet` 只在[查询支持范围](language-execution.md#连续查询的支持范围)内可用。

## 从两列事件得到所有可行配对

下面可以接在 `Relay` 模块内。左右两列是各自满足位置条件的事件，允许同一事件先进入两列。先按来源投影，随后要求两边使用不同的来源。同一玩家也可能提供两个来源，见[四轨合奏](composition-cases.md#合击怎样选择两个来源)。投影前，一个来源两次报告同一个值仍有两个事件键；若玩法按击打次数计分，就应继续使用事件键。同一事件的重复上报只接纳一次。接纳后若沿两条线到达，仍有两份投递。

```c
type Choice = Pair(SourceId, SourceId);
Set(Choice) distinctPairs(Rows leftRows, Rows rightRows) {
    SourceId who(Observation(Touch) o) { return o.source; }
    bool separate(Choice c) { return c.first != c.second; }
    Fingers a = F.image[EventId, Observation(Touch), SourceId](leftRows, who);
    Fingers b = F.image[EventId, Observation(Touch), SourceId](rightRows, who);
    Set(Choice) pairs = S.product[SourceId, SourceId](a, b);
    return S.retain[Choice](pairs, separate);
}
```

输入 `左={甲,乙}，右={甲}` 只留下 `(乙,甲)`。两边都能选甲乙时留下两种分配。若只需要能否完成，检验集合非空即可；若要选出唯一方案，库可以先保留所有最优解，再区分无解、唯一和并列。`only` 本身不能区分零个和多个。按玩家真实顺序结算时才转成 `Seq`，比较依据须来自明确的规则或输入顺序。

`Entry(K,T)` 和 `Pair(A,B)` 是标准积类型，字段按实参定型，可由 `Std.Product.entry[K,T] (k,v)` 与 `Std.Product.pair[A,B] (a,b)` 构造。`OrderError` 在首版只表示给定有限域上比较关系不构成严格全序：必须验证自反否定、任意不同两项恰有一个方向成立及传递性；可用受认可的顺序证明替代逐项验证。`ordered` 不会自动给只有身份的值附加顺序。

[下一章：执行与回放](language-execution.md)
