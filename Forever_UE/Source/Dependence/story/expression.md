# expression.h / expression.cpp

## 职责

剧情作者的顶层原则是"只编辑json就能表达全部逻辑"（见`Core/story/script.md`），落到表达式层
就是：**理论上json里所有的值都是字符串表达式**，统一由这里的`Expression`门面类解析+求值，
不区分"条件"和"普通值"两种类型。

这是一套通用、domain-agnostic的规则引擎，不只服务于story域——`condition`/`change`/`event`
这几层是可以被其它domain复用的基础设施，不是story专属概念。

## 关键设计

- 变量名里可以内嵌`$$(expr)`动态拼名字，见文末"变量名里的内嵌表达式"。
- **变量寻址**：`ResolveVariableName`给读`$$x`和写入定位所属变量池(四个槽位见下表)；能不能写另由Core的`FindWritableVariable`判断(只允许`self.user.xxx`和全局变量，见下)。

  | 写法 | 变量池 | 槽位 | 脚本能不能写 |
  |---|---|---|---|
  | `self.x` | 当前脚本自己的变量 | `Container* self` | 只能写`self.user.x`(2026-12-15)，其余由程序维护、只读 |
  | `system.x` | 系统变量(Story的`systemScript`) | `Container* system` | 不能，只由C++写 |
  | `local.x` | `for_range` 的循环变量(`LocalScope`链)，没命中再查当前事件字段(`GetLocalValue`) | `const LocalScope* localScope` → `const Event* local` | 不能 |
  | **没有这三个前缀** | 全局变量(Story的`globalScript`) | `Container* global` | 能 |

  只有点号是分隔符，去掉前缀剩下的是变量名；没有前缀时整个名字(含下划线)就是变量名：`$$test`、
  `$$fuck_mona`、`$$self_x`读的都是全局变量。
  读（`$$x`）直接用`ResolveVariableName`路由；写（`set_value`/`remove_value`/`request_get`·`request_post`/`record_object`/`for_range`的变量名）先经`ResolveVariableName`分前缀，再由Core的`FindWritableVariable`只放行`self.user.`开头和全局变量，其余打Warning并忽略。读写都会先调用`ExpandVariableName`展开名字里的`$$(表达式)`(2026-12-29修：以前只有读展开，写会静默写进带`$$(...)`的字面key)。
- **`self`的写入限制**(2026-12-15)：`self.name`/`self.address`/`self.task`……这些由程序写入，脚本拿它们按名字、地址找对象，被改掉会找不到自己或作用到别人身上。所以Change只能写`self.user.xxx`(脚本自己用的变量都放在这下面)和全局变量，
  写`self.`下其它名字、`system.`、`local.`都打一条Warning并忽略(读不受限)。五类会写变量的Change(`set_value`/`remove_value`/`request_get`·`request_post`/`record_object`/`for_range`)都用Core的`FindWritableVariable`(`Core/story/script.h`)判断；
  蓝图的`SetLocalXxx`只写`$$local`，要写`self`只能经`ApplyChange`执行这些Change，限制相同。C++(Core和mod)直接调`Script::SetValue`不受限。
- **`.`点号本身不参与分词**——`.`落在"既不是空白/引号/运算符/括号"的默认分支，和字母数字
  下划线一样被当成标识符的一部分，`$$self.name`会被分词成一个完整token`"self.name"`，不需要
  为点号写任何特判逻辑。`VariableExpression::Evaluate`按`ResolveVariableName`
  只认`self`/`system`/`local`后面紧跟的那一个`.`，切出的剩余部分原样保留、不做任何字符
  替换（`self.job.title`切出的变量名是`"job.title"`，不是`"job_title"`）。
- **求值语义**：空表达式`EvaluateValue`得空串、`EvaluateBool`得true（所以空`condition`=恒成立）；`EvaluateBool`按`ToBool`把任意值转成布尔：bool不变，数字非0，字符串非空(2026-12-29，以前只接受bool，数字/字符串会抛`DataException`)；
  `Parse`失败返回false并`debugf`警告、`root`保持空；`EvaluateExpressionBool`解析失败时按**false**处理（并`debugf`警告，语法错误的condition不会被当成恒成立），`EvaluateExpression`解析失败时得空串（并`debugf`警告）。
  `$$`后第一个字符必须是字母/下划线/非ASCII才算变量，否则当字符串常量。
- **隐式字符串拼接**：相邻两个操作数之间自动插入`+`；`+`任一侧是字符串即拼接。整数运算保持int，含double则转double；除零/模零抛异常。**整数溢出(含一元负号、幂)抛`DataException`**；超出int的整数字面量在求值时抛`DataException`(2026-12-29，以前会静默变成别的数)。数字转字符串统一用最短、能无损读回同一个double的十进制写法(`5.0`→`5`，`2.5`→`2.5`)，数组和变量名展开也一样。
  `-`出现在表达式开头、运算符或`(`之后时是一元负号（中缀转后缀时改写成内部前缀运算符token，入栈不弹栈），所以`1 + -5`、`a * -5`、`(-3)`都能正确求值；优先级比`^`低、不高于`*`，即`-2^2 == -4`。**数组元素现在可以是完整表达式**(2026-12-29)：`[-5, a+b, 3*3]`合法，逗号分隔，不支持嵌套数组(内层`[`报错)。数组求值成`[元素, ...]`字符串，主要用于`in`的右操作数和显示。
  纯数字、带前导0的号码作为字符串保留(`00123`→`"00123"`，2026-12-29)，不再被改成`123`。
- **`EvaluateExpression`/`EvaluateExpressionBool`**：把DSL源码就地`Parse`成一次性`Expression`再求值，Parse和Evaluate在同一次调用、同一个模块里完成，
  `Expression`树从不跨模块存活（原因见`change.md`"字段类型是`std::string`"）。所有Change/Event/Dialog字段都存源码字符串，统一用这两个函数求值。
- **表达式树节点抽象基类叫`ExpressionNode`**，`Expression`这个名字留给对外门面类用。树节点层
  的实现（`VariableExpression`/`ConstantExpression`/`ArrayExpression`/`UnaryExpression`/
  `BinaryExpression`）、分词器、中缀转后缀、运算符优先级、隐式字符串拼接，属于纯粹的表达式
  语法层，和"变量从哪来"无关。

## ScriptContext

```cpp
struct ScriptContext {
    Container* self = nullptr;   // self.前缀路由目标：拥有当前表达式的Script自己的变量池
    Container* system = nullptr; // system.前缀路由目标：Story挂载的系统变量池(脚本只读)
    Container* global = nullptr; // 没有前缀的变量的路由目标：Story挂载的全局变量池(脚本可读可写)
    const Event* local = nullptr; // local.前缀路由目标：触发本次匹配/求值的运行时Event
    const LocalScope* localScope = nullptr; // for_range的临时局部变量作用域链，优先于Event字段
};
```

`self`/`system`都是`Container*`（`common/utility.h`已有的键值接口），`Script`类本身实现
`Container`，因此`self`直接指向当前Script、`system`指向`Story`挂载的一个"无逻辑只有变量表"的
`Script`（见`Core/story/story.md`）。`$$local.x`查两处：先沿`localScope`链找`for_range`的循环变量（`LocalScope`是栈上的临时单变量节点，`parent`串起外层循环，内层同名变量优先），没命中再读`context.local`指向的运行时`Event`字段。`localScope`在`ScriptContext`里和`local`分开，循环变量不会伪装成事件；`Event`仍通过`Event::GetLocalValue(name, receive)`按需暴露自己的字段（见`event.md`）。这些指针任意一个为`nullptr`（或前缀路由不到）时，对应的`$$xxx`求值到默认值（0），不额外报错。

## 依赖关系

- 依赖：`common/utility.h`（`ValueType`/`Container`）、`common/error.h`（`THROW_EXCEPTION`）、
  `event.h`（`Event::GetLocalValue`，仅`expression.cpp`里`VariableExpression::Evaluate`需要，
  `expression.h`只前置声明`class Event;`，避免头文件循环——`event.h`反过来要include
  `expression.h`拿`Expression`类型）。
- 被谁依赖：`event.h`（`Event::condition`）、`change.h`（`Change::condition`）、`dialog.h`
  （`Dialog`/`Option`的`condition`、`Section`的四个台词字段）、`Core/story/milestone.h`
  （`Milestone::drop`）、`Core/story/script.cpp`（把json里的字符串原样交给Event/Change/Dialog，执行时由`EvaluateExpression`求值）。

## 变量名里的内嵌表达式 `$$(...)`（2026-11-16）

变量名的任意一段可以写成`$$(表达式)`：求值前先对括号内的表达式求值、转成字符串(整数不带小数)再替换回名字，然后按普通变量查。
括号按配平匹配(可嵌套，跳过引号里的括号)。例：`$$self.delivery[$$($$local.i)].address`、`$$self.stock.$$($$self.kind)`。
实现：`Tokenize`在以`$$`开头的变量token里遇到`$$(`/`[$$(`时把整段并进同一个token，`VariableExpression::Evaluate`先`ExpandVariableName`再`ResolveVariableName`(写变量用同一个函数)。`$$(表达式)`直接打头的变量名以前会在`ParseOperand`剥掉前缀`$$`后失去展开标记、永远读到0，2026-12-29已修。
字面数字下标`[0]`的旧行为不变。改了Dependence，外部mod需要重编。

## FlattenJson(2026-11-28)
`FlattenJson(name, value, setter)`把一个json值按脚本变量名的写法展平，每个标量叶子调一次`setter(展平名, ValueType)`：
对象成员`name.member`，数组项`name[i]`，**数组名本身的值是长度**(展平后数组名原本没有值，不会撞名)，null跳过。`name`为空时根对象的成员直接用成员名、根本身不写。整数超出32位时写成double(脚本的整数是`int`，以分为单位的大额资金会超过)。
用的地方：`puzzle_result`事件把小游戏结果展平进`$$local.*`；`request_get`/`request_post`把响应展平进接收变量(见`change.md`)。展平出来的名字正好是`$$x.a`、`$$x.items[0]`能读的形式。
