# 域与关系的类型和语法：保留每一行的来源

<!-- cuexis-meta
id: PROPOSALS-research.bounded-functional-calculus.relations
status: candidate
authority: none
-->

[原型索引](../../README.md) · 模型推导 · [联合选择](selection.md) · [当前集合写法](../../language-reference.md#从两列事件得到所有可行配对)

**候选写法：用记录描述一次完整绑定，用集合列出允许的绑定，用带键的有限族保存每个绑定算出的值。** 这篇检验能否用现有类型和具名函数表达[已经认可的联合选择语义](selection.md#五条组合规则)。下文保留推导时的记录构造与库函数记号。查当前候选的显式类型和库调用，见[完整配对例](../../language-reference.md#从两列事件得到所有可行配对)。

## 先确定一行代表什么

同一时刻的 A、B 各需要一个触点。作者已经从输入中得到两个有效触点集合 `forA`、`forB`。用字段名标出触点承担的角色：

```c
type Fingers = Set(ContactId);

record Assignment {
    ContactId a;
    ContactId b;
}

type Plans = Set(Assignment);

Assignment bind(ContactId a, ContactId b) {
    return Assignment(a, b);
}

bool exclusive(Assignment plan) {
    return plan.a != plan.b;
}

Plans pairs = crossWith[ContactId, ContactId, Assignment](forA, forB, bind);
Plans legal = retain[Assignment](pairs, exclusive);
bool canFinish = nonempty[Assignment](legal);
```

这里暂用 `Assignment(a, b)` 表示按字段声明顺序显式构造记录。两个字段分别属于 A 和 B。记录各字段都是可比较的身份，两个绑定相同当且仅当对应字段都相同。交换两个不同的身份会改变绑定；改变枚举次序不会改变集合。可用作键的类型需要确定的相等判据，无须提供大小顺序。函数值可以作为普通载荷，不能据此假设任意两个函数可判等。

`crossWith` 对来自两侧的每一对成员调用 `bind`，按返回的完整记录组成集合。任一侧为空就没有配对。`retain` 只留下通过条件的成员。两侧均为 {甲, 乙} 时，四个组合经过独占筛选留下 (甲,乙) 和 (乙,甲)。把 `exclusive` 换成检查相等的具名函数即可要求同指；允许共享时直接使用 `pairs`。

## 算一列与只看这一列

设 `forA = {甲}`、`forB = {乙, 丙}`。两条合法绑定都让 A 使用甲。现在要判断“有几种完整分配”和“A 有几种可能的触点”。

```c
ContactId ownerA(Assignment plan) {
    return plan.a;
}

Family(Assignment, Assignment) rows = members[Assignment](legal);
Family(Assignment, ContactId) owners = map[Assignment, Assignment, ContactId](rows, ownerA);
Fingers possibleA = image[Assignment, ContactId](legal, ownerA);
```

| 表达式 | 可观察的结果 | 还可以回答什么 |
| --- | --- | --- |
| `legal` | {(甲,乙), (甲,丙)} | 有两个完整方案。 |
| `owners` | (甲,乙) ↦ 甲；(甲,丙) ↦ 甲 | 可以按原绑定查回 B 是谁，也能为每个方案分别算代价。 |
| `possibleA` | {甲} | A 的身份唯一；无法由它恢复 B 的两个选择。 |

`members` 把集合的每个成员同时用作键和值，因而普通 `map` 和 `filter` 可以读取它。`map` 改变值并保留原键，即使两个值相同也有两行。`image` 收集函数返回值形成集合，相同结果只出现一次。它需要返回类型能作键。作者若要数事件或计算按次奖励，即使内容完全相同，也要保留事件身份到计数完成。

这一区别还适用于[一格能量](selection.md#一格能量与跨时刻占用)。把两种最优分配映射到余量，去重后只剩 0；映射到获准目标，仍有 B、C 两个答案。对前者应用 `only` 可以成功，后者仍需作者决定。若承诺了 A 用甲，后续选择 B 时应从原关系中筛出 A 为甲的行，不能把独立投影出的两列重新配对。

## 用现有构造推导库函数

本稿为集合操作起不同的名字，以区分“遍历成员”和“遍历有限族的值”。[类型篇](../language/types.md#由一个构造派生常用容器)用每键一个空记录解释集合，直接把集合传给按值筛选的 `filter`，回调只会收到空记录。显式的 `members` 完成从键到值的转换，避免靠重载猜测作者的意图。

```c
generic (type K)
Set(K) retain(Set(K) source, fn bool(K) keep) {
    Family(K, K) rows = members[K](source);
    Family(K, K) kept = filter[K, K](rows, keep);
    return keys[K, K](kept);
}

generic (type K, type R)
Set(R) expand(Set(K) source, fn Set(R)(K) choices) {
    Family(K, K) rows = members[K](source);
    Family(K, Set(R)) groups = map[K, K, Set(R)](rows, choices);
    return unionAll[K, R](groups);
}

generic (type K, type R)
Set(R) image(Set(K) source, fn R(K) project) {
    Set(R) one(K item) capture(project) {
        return singleton[R](project(item));
    }

    return expand[K, R](source, one);
}
```

`unionAll` 按集合并集归约，空输入得到空集；`singleton` 生成只含给定成员的集合。`expand` 允许后一项的候选域依赖前一项，例如按 A 的触点查找实际允许的交接对象。若后面仍要知道原来的 A，回调返回的每个成员都要带上它。只返回后继身份会把多条路径合并到同一个终点，这仅在后续只看终点时适用。

两侧互相独立的组合可以由上述函数派生：

```c
generic (type A, type B, type R)
Set(R) crossWith(Set(A) left, Set(B) right, fn R(A, B) make) {
    Set(R) partners(A a) capture(right, make) {
        R build(B b) capture(a, make) {
            return make(a, b);
        }

        return image[B, R](right, build);
    }

    return expand[A, R](left, partners);
}
```

`crossWith` 输出的是构造结果的集合。若 `make` 只返回总距离，相同总距离会合并。要保留并列身份，先构造包含完整身份的记录，再用 `map` 为每项算代价，最后用[显式偏好函数](../language/generics.md#用同一个筛选器表达最近最远和互相克制)保留所有最优键。

这些定义依赖有限域能枚举键、集合能构造单元素、有限族能逐值变换和按并集归约。它们是候选库所需的语义基础。若现有遍历只能取值，就还需要向遍历开放键；单靠读取空记录无法从集合恢复成员。这个缺口也会影响按谱面事件身份分组和按轨道身份查表。这里暂时无需为联合选择增加专用语句。

## 显式域的边界

在本篇中，域指当前快照可枚举的有限成员。`ContactId` 规定身份的类型，`forA` 才规定本次允许哪些身份。一个 `fn bool(ContactId)` 能判断给定身份是否合格，单独拿到它无法枚举所有真实存在的触点。[连续区间和解析轨迹](execution.md#时间域需要什么保证)另有求值条件，不能为了套用集合操作就擅自采样。

固定两个目标时，`Assignment` 足以描述一行。若目标数量由谱面或当前状态决定，候选表示可以是 `Family(PlanId, Family(TargetId, ContactId))`，外层键标识一个方案，内层表记录目标到触点的分配。还需检查必选目标是否齐全、是否允许空缺，以及方案身份来自哪里。两个不同生成路径到达同一个分配时，作者可能想数路径，也可能只想数分配。容器序号不能自动充当稳定身份。[动态域篇](dynamic-domains.md#数分配还是数路径)给出只计算分配数时的消重方法，并保留外层方案键的设计问题。

对大小为 `m` 和 `n` 的两个域，直接组合至多调用 `make` 共 `m × n` 次，结果数可能更小。按依赖域展开时，调用次数取决于各外层成员的实际候选数之和。求值成本还包括构造、比较与存储。数学上相等的写法可以采用不同执行计划，前提见[编译与验证边界](selection.md#编译与验证边界)。

## 五种写法的代价

| 路线 | 好处 | 代价 |
| --- | --- | --- |
| 用嵌套遍历手工累积 | 逐步执行易于跟踪 | 要反复声明如何保留身份、处理重复和空输入。 |
| 只用真假谓词表示关系 | 组合条件简短，也能描述连续区域 | 求解和计数还需要独立的域与求值方法。 |
| 引入关系类型与列名驱动的连接 | 多列查询紧凑 | 需要新的列作用域、重名和键冲突规则。 |
| 用集合推导式绑定变量 | 公式与源码相近 | 增加绑定、捕获和结果去重的语法；可在有真实长例后复评。 |
| 本稿推荐：记录、集合、带键有限族和具名函数 | 直接复用现有类型与函数规则，保留来源和去重的位置可见 | 泛型实参偏长；动态目标的身份、组合规模与诊断还需验证。 |

[继续：可配置的玩法模块](../language/modules.md) · [回到原型总览](../../README.md)
