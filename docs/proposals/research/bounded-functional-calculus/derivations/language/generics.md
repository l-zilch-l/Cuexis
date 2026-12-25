# 泛型函数：把类型、空间和运算分开

<!-- cuexis-meta
id: PROPOSALS-research.bounded-functional-calculus.generics
status: candidate
authority: none
-->

[原型索引](../../README.md) · 语言推导 · [函数组合](functions.md) · [当前函数与有限计算](../../language-reference.md#函数与有限计算)

[函数组合例](functions.md#从谱师实际改动的一行开始)的 `filter` 按位置筛选触点。换成按距离筛选，保留的仍是触点身份。再把触点换成检查点，筛选的步骤依然相同。把会变的类型写成参数，作者就能复用同一段逻辑。至于什么算合格、什么算更好，作者把判断函数作为普通值传入。

## 泛型函数的声明与使用

**方括号写全类型或空间实参，得到普通函数值；圆括号给这个函数传值。** 在[具名函数](functions.md#首版只定义具名函数)定义前加一行 `generic (...)`，编译器在读到返回类型之前就能认识所有静态形参。

```c
generic (type T)
T identity(T value) {
    return value;
}

Distance sameGap = identity[Distance](gap);
```

假设 `gap` 的类型为 `Distance`。`identity` 是泛型声明名；`identity[Distance]` 是类型为 `fn Distance(Distance)` 的函数值；最后一行将 `gap` 传给它，得到同类型的结果。

多个类型可以独立变化。例如，`apply` 只要求传入的函数能把 `A` 映射为 `B`。给定位置 `point` 和类型为 `fn Distance(Position)` 的 `measure`：

```c
generic (type A, type B)
B apply(A value, fn B(A) transform) {
    return transform(value);
}

Distance measured = apply[Position, Distance](point, measure);
```

### 书写规则

```text
泛型定义   = "generic" "(" 静态形参 { "," 静态形参 } ")" 具名函数定义
静态形参   = "type" 名字 | "space" 名字
泛型取值   = 函数名 "[" 静态实参 { "," 静态实参 } "]"
```

- `type T` 接受完整的类型表达式，例如 `Distance`、`Maybe(Distance)` 或一个函数类型。`space S` 接受可平移空间名，例如 `MusicTime`，可以据此写出 `Point(S)` 和 `Delta(S)`。同一列表可混用两类形参，各自写明类别。形参名在该声明内唯一，局部定义不得遮蔽外层静态形参。
- 按声明顺序一次写全静态实参。实参也可以用当前作用域的静态形参。解析器先读名字和类型表达式的结构，按声明逐项核对类别。首版把表达式中名字之后的 `[]` 留给泛型取值；按键访问可以写成具名查询，避免让解析器根据 `x` 的类型猜测 `f[x]` 的含义。
- 取值后沿用普通函数类型和调用规则。泛型名本身不能直接赋值、返回或传给回调。普通函数可以接收已选定类型的函数值；若要让同一算法处理两种类型，分别给出两次静态实参。首版不引入可在函数体内任意换型的多态函数参数。
- 普通实参、捕获值和字面量走现有的值规则。阈值、曲线和比较方法都可以传值。没有默认静态实参、部分填充或从上下文补齐的步骤。编辑器可将完整的参数列表写回源码。

## 把比较方法作为普通参数

假设一条规则需要从两个值中选一个。把比较方法写入参数表，作者就能直接读出这段代码依赖的运算。

```c
generic (type T)
T selectBetter(T a, T b, fn bool(T, T) better) {
    if (better(a, b)) {
        return a;
    }
    return b;
}
```

只有 `a` 胜过 `b` 时，这个函数才返回 `a`。如果两者并列或互不可比，它会返回第二项。这个选择适合明确偏向第二项的规则；需要保留多个身份时，见[保留全部未被击败的候选](#用同一个筛选器表达最近最远和互相克制)。

### 交换两个输入得到反向偏好

谱师给出了「更近」的判断。把它的两个输入对调，就能得到「更远」。这件事与距离的单位、数据表示和比较方法都无关。

```c
generic (type T)
fn bool(T, T) reverse(fn bool(T, T) better) {
    bool reversed(T a, T b) capture(better) {
        return better(b, a);
    }

    return reversed;
}

bool nearer(Distance a, Distance b) {
    return a < b;
}

type GapOrder = fn bool(Distance, Distance);
GapOrder farther = reverse[Distance](nearer);
bool preferA = farther(gapA, gapB);
```

读这段代码可以分三步。`reverse[Distance]` 是接受一个 `GapOrder`、返回一个 `GapOrder` 的函数值。给它传入 `nearer` 才得到 `farther`。最后一行才比较两段距离。交换参数与取反的差异在并列时最清楚：距离相等时，两个方向的严格比较都为假，取反却会得到真。

`T` 在声明中代表一个完整的值类型。它在返回类型、参数表和函数体的类型位置都可见，包括内层的 `reversed`。`better` 是这次调用传进来的函数值，内层函数用 `capture(better)` 保存它。`T` 在编译期已经确定，不能写进捕获表。每次调用可以传入不同的 `better`，即使它们共用同一个 `T`。

给中间结果起一个名字，可以分别查看类型选择和函数调用：

```c
type OrderTransform = fn GapOrder(GapOrder);
OrderTransform reverseGaps = reverse[Distance];
GapOrder farFirst = reverseGaps(nearer);
```

## 用同一个筛选器表达最近、最远和互相克制

沿用[距离表](types.md#让身份穿过一次计算)中已经通过范围筛选的 `eligible`，它的类型是 `Family(ContactId, Distance)`。`Fingers` 是 `Set(ContactId)` 的别名。用 `filter`、`all` 和 `keys` 可以把比较方法应用到整张表，留下所有没有被任何一项击败的键。

```c
generic (type K, type T)
Set(K) unbeaten(Family(K, T) items, fn bool(T, T) better) {
    bool keep(T x) capture(items, better) {
        bool noWin(T y) capture(x, better) {
            return !better(y, x);
        }

        return all[K, T](items, noWin);
    }

    Family(K, T) survivors = filter[K, T](items, keep);
    return keys[K, T](survivors);
}

Fingers nearest = unbeaten[ContactId, Distance](eligible, nearer);
Fingers farthest = unbeaten[ContactId, Distance](eligible, farther);
```

`filter` 逐值调用 `keep`，保留原键。`all` 对同一份有限快照里的每个值 `y` 检查 `!better(y, x)`，包括 `x` 自身。若要让身份参与比较，可以把身份和值组成记录传给比较函数。这里没有把遍历次序当作优先级。

| 输入与规则 | 留下的键 | 能检验的差异 |
| --- | --- | --- |
| 空表 | 空集 | 没有候选可供筛选。 |
| 甲、乙、丙的距离为 2、2、5，传 `nearer` | 甲、乙 | 相同距离保留两个身份。 |
| 同一张表，传 `farther` | 丙 | 同一类型可以有不同的偏好。 |
| 只有甲，用 `a <= b` 判断胜出 | 空集 | 甲也胜过自身；函数签名无法保证严格性。 |
| 甲胜乙、乙胜丙、丙胜甲 | 空集 | 每一项都有对手胜过它。逐对淘汰后强留一项会改变结果。 |

这个定义允许不具传递性的关系。输入有 `n` 项时，直接计算至多要做 `n²` 次比较，还要计入捕获、访问和结果存储。已知按距离严格比较时，可以一次扫描保留全部并列极值；仅凭 `fn bool(T, T)` 就替换成单遍擂台算法，会在循环克制的例子上出错。若后续规则关心空输入与互相克制的区别，可继续使用原表和结果这两个值。

## 泛型如何保留空间含义

调用处写明空间。假设 `a`、`b` 是音乐时刻，`ratio` 是无量纲比例：

```c
Time result = interpolate[MusicTime](a, b, ratio);
```

库作者需要一种方式表达「两个点来自同一空间，运算只依赖这个空间提供的差量」。候选写法将空间作为编译期参数，从它得到点类型和差量类型。

```c
generic (space S)
Point(S) interpolate(Point(S) a, Point(S) b, Scalar ratio) {
    Delta(S) gap = b - a;
    return a + gap * ratio;
}
```

`space S` 在这里沿用[可平移空间的运算](types.md#位置与差量组成一对)。使用这个定义需要 `点 − 点 → 差量`、`差量 × Scalar → 差量`、`点 + 差量 → 点` 三个操作。它不要求长度、排序或原点。`S` 由调用者显式传入，编译器把它代入参数、局部类型 `Delta(S)` 和返回类型，再逐项核对。若某个点不属于指定空间，诊断指向该实参，要求作者选择映射。若空间只在运行时确定，还需像[类型篇](types.md)所述检查空间实例。

即使两个操作都能写成减法，角度沿顺时针还是最短弧插值也可能取决于本次玩法。对有多种合理解释的运算，作者可以传入一个具名策略函数，不让引入另一个库悄悄改变已有调用。下面的 `Curve` 只改变插值进度，和空间的加减法独立。

```c
type Curve = fn Scalar(Scalar);

Scalar accelerate(Scalar u) {
    return u * u;
}

generic (space S)
Point(S) follow(Point(S) a, Point(S) b, Scalar u, Curve ease) {
    Scalar ratio = ease(u);
    return interpolate[S](a, b, ratio);
}
```

若 `a = 0`、`b = 100`、`u = 0.5`，原样传递进度得到 50，传入 `accelerate` 得到 25。作者可以在保持 `follow` 不变的情况下替换曲线。`Scalar` 只说明类型，没有承诺输出限制在单位区间；想允许越过终点的玩法可以直接使用，要求不越界的玩法需要明确限制或证明。插值点先映射再计算与先计算再映射也未必相同。

类型与空间实参必须完整提供。给另一个函数传递泛型回调时先显式特化，例如 `nonempty[ContactId]`。常用组合可在库中写一次具名封装：

```c
Time blendTime(Time a, Time b, Scalar ratio) {
    return interpolate[MusicTime](a, b, ratio);
}
```

这里 `MusicTime` 是 `Time` 所在的示例空间。谱师调用 `blendTime` 时直接使用固定签名。若缺少泛型实参，编译器报告缺项；不从参数、预期返回值或同名重载中搜索可行解。对用户自定义的运算，除非额外证明，不能假定它满足交换律、结合律或可逆性。按名称解析到某个函数，只能说明选择了哪次计算。

## 编译器如何检查泛型函数

### 先检查定义，再检查使用处

定义时，编译器把每个 `type` 形参当成独立的未知类型。可以保存、传递、返回该类型的值，按已知结构组合它们，也可以调用签名已知的函数。单凭 `type T` 不能比较两个 `T`、取字段或做算术；即使目前所有调用都填了 `Distance`，直接写 `a < b` 仍在定义处报错。若需要某项操作，就把它写进参数表。`nearer` 的两段距离已有具体类型，可以直接使用该类型定义的比较。

使用时，先解析唯一声明，核对静态实参数量与类别，将它们代入签名并检查所得类型能否构成，再按普通函数规则检查值。例如，`Family(K,T)` 要求 `K` 能作键；转交已有的族可以沿用其键，不能据此假设键有大小顺序。`type T` 也不承诺每个 `T` 都能作键。类型别名展开后再比较。具体空间实例、求值方式和资源上界仍须单独验证。

| 写法或情形 | 诊断位置和依据 |
| --- | --- |
| `GapOrder farther = reverse(nearer);` | 指向 `reverse`：缺少一个类型实参，示例写法为 `reverse[Distance]`。 |
| `interpolate[Time]` | 指向 `Time`：需要空间，收到点类型。若要在音乐时间轴插值，填 `MusicTime`。 |
| 给 `reverse[Time]` 传 `nearer` | 指向 `nearer`：需要 `fn bool(Time, Time)`，收到 `fn bool(Distance, Distance)`。 |
| 在 `reversed` 里漏写 `capture(better)` | 指向 `better` 的引用和外层参数；`T` 无需捕获。 |

### 编译期展开与运行期递归

若从 `f[T]` 递归引用 `f[Maybe(T)]`，就可能产生无限多种静态签名，即使运行时有递减计数。首版可在生成实例前检查静态参数的传递关系：对每个函数的每个静态形参建一个节点，沿取用其他泛型函数的实参连边，标出被新类型构造包裹的边。别名先展开，局部函数依赖的外层静态形参也计入。若一条包裹边能沿依赖回到原节点，指出增长链并拒绝该展开。固定的具体实参不依赖旧形参，单次包装和只交换形参的循环都不会因此被拒绝。

这是一种候选检查方法。传回原类型只能说明签名没有继续增长；调用本身仍需[证明终止并核算捕获成本](functions.md#高阶函数怎样保持有界)。编译器可以共享实现或按类型生成代码，验证时分别核算可达实例、回调成本和存储。前面的 `reverse[Distance]` 可用于许多不同的比较函数，函数值的捕获成本也可能各不相同。

## 泛型写法的取舍

| 路线 | 好处 | 代价 |
| --- | --- | --- |
| 每种类型各写一个普通函数 | 阅读时没有抽象形参 | 每种键和数据都得复制筛选逻辑，修正并列行为要改多份。 |
| 在函数名后声明静态形参，调用用尖括号 | 声明和使用外观接近 | 解析返回类型时尚未读到声明；表达式中的尖括号还兼作比较。 |
| 根据普通实参推导类型 | 调用更短 | 取函数值和只出现在返回位置的类型仍需补充规则。 |
| 代入具体类型后才检查函数体 | 作者能直接写任何候选运算 | 错误可能延迟到另一位谱师第一次传入某个类型，诊断依赖实例化路径。 |
| 用约束声明及实现查找提供运算 | 同一组运算可集中复用 | 要定义候选冲突、作用域和选择规则；同一类型有多种偏好时仍要指明使用哪种。 |
| 本稿：前置声明、显式取值、普通函数传操作 | 定义可以独立检查，同一类型允许替换规则 | 静态实参和操作都要写出来；高频组合可起别名或封装成固定签名。 |

若移去 `space`，插值也能用两个类型参数和三个函数参数描述，调用者还要反复说明哪一组点、差量与运算配套。保留 `space` 可以直接复用类型系统已有的对应关系。若几项自定义操作经常一起传递，先试用含有函数值的普通记录。要增加新的约束语法，需给出这两种做法无法合理表达的实例。

## 从筛选到联合选择

A 可以用甲或乙，两者离 A 一样近；B 只能用甲。把 A 的两项传给 `selectBetter`，参数顺序就可能决定 B 能否完成。`unbeaten` 留下了甲、乙，可供两条要求共同选择。

即使保留全部并列者也有边界。若甲比乙更近，先取 A 的最近者会删掉乙，而 A 用乙、B 用甲仍然是一个可行的独占分配。是否允许先锁定最近者，需要作者明确规定。

[继续：联合选择与资源归属](../semantics/selection.md) · [回到原型总览](../../README.md)
