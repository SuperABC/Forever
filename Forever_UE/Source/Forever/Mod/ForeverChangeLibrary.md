# ForeverChangeLibrary.h / ForeverChangeLibrary.cpp

## 职责

`UForeverChangeLibrary`：给蓝图(主要是 mod 插件里的蓝图)用的脚本接口。任何 Actor 都能**直接执行任意 Change**，或者给它所属的脚本发事件。
不要求 Actor 挂任何组件，什么时候调(命中、重叠、定时器、按键……)写在蓝图自己的事件里。

## 关键设计

- **不给 Actor 加任何东西**：不需要组件，不替 Actor 绑碰撞或重叠。什么时候调(命中、重叠、定时器、按键……)写在蓝图自己的事件里。
- **六个函数**(都是 `BlueprintCallable` 静态函数，`caller` 引脚默认是 self)：

  | 函数 | 作用 |
  |---|---|
  | `ApplyChange(caller, change)` | 立即执行 Change。`change` 是 JSON 文本，写法和 `.script` 里 `"changes"` 的条目完全一样，可以是一个对象或一个数组，由 `Script::ParseChanges` 解析。 |
  | `SendScriptEvent(caller, name)` | 给 `caller` 所属的脚本发 `actor_event`(`Dependence/story/event.md`)，由 `.script` 的触发器决定做什么。 |
  | `SetLocalString/Number/Vector(caller, name, value)` | 登记 `caller` 的局部变量，之后在表达式或事件里用 `$$local.<name>` 读。向量同时有 `"(x, y, z)"` 字符串形式(可以直接填给 `position`/`direction`/`normal` 字段)和 `.x/.y/.z` 分量。 |
  | `ClearLocals(caller)` | 清掉 `caller` 的全部局部变量。 |

- **表达式里的变量**：`$$local` = `caller` 登记的局部变量(一直保留到再次设置、`ClearLocals` 或 Actor 销毁)；`$$self` = `caller` 所属的脚本的变量；不带前缀的是全局变量。
- 变量名不能叫 `name`：`$$local.name` 是事件名，登记了也读不到，所以打一条 Warning 并忽略；空名字也忽略。
  - 和事件字段互不影响：`.script` 处理事件时 `$$local` 只有那次事件的字段，蓝图 `ApplyChange` 时只有 `caller` 登记的值，同名也不会串，找不到也不会去另一边找；只有 `SendScriptEvent` 会把登记的值复制进它发出的事件。
- **`caller` 所属的脚本**：
  - `caller` 是 `spawn_actor`/`spawn_effect` 生成的 → 生成它的那个脚本(武器脚本放出的炮弹，`$$self.user.shooter` 就是武器脚本记的开火者)。
  - `caller` 本身是载具/物品 → 它自己的脚本。
  - 都不是 → 没有 `$$self`(读出来是空)；`SendScriptEvent` 返回 false。
- **写脚本变量**：`SetLocalXxx` 只登记 `$$local`；要改脚本的变量，用 `ApplyChange` 执行 `set_value`，和 `.script` 里一样只能写 `self.user.xxx` 和全局变量。
- **两条路怎么选**：`ApplyChange` 是蓝图自己决定做什么，数值写在蓝图里；`SendScriptEvent` 是蓝图只报告发生了什么，做什么、数值多少留在 `.script` 里。Sample mod 的坦克炮弹、火箭弹现在用的都是前者。
- **用法举例**(炮弹蓝图的命中事件里)：
  ```
  SetLocalVector(self, "position", 命中点)
  ApplyChange(self, '[ { "type": "spawn_effect", "effect": "\"/Sample/T-34-85/Effects/BP_ShellExplosion\"", "position": "$$local.position" },
                       { "type": "area_damage", "position": "$$local.position", "radius": "600", "damage": "200" } ]')
  DestroyActor(self)
  ```
- **出错**：JSON 写错、Change 类型不认识、缺必填字段 → 日志里一条 `ApplyChange(<Actor名>): ...` 的 Warning，返回 false，一个 Change 都不执行。编译蓝图时查不出来，只能运行时看日志。同一段写错的文本只在第一次报。
- 本类只是转发：真正的实现在 `UForeverStoryFrameworkComponent`(`ApplyActorChange`/`SendActorEvent`/`SetActorLocal`…，见 `Framework/ForeverStoryFrameworkComponent.md`"任意Actor直接执行Change / 发事件")。菜单关卡或编辑器预览里没有框架 Actor，所有函数都是空操作。
- **Change 的生命周期**：解析出的 Change 是宿主自己 `new` 的（类型来自链接进Forever模块的Core/Dependence），按JSON文本缓存在故事框架组件的`actorChangeCache`里；
  组件`EndPlay`（在`AForeverFrameworkActor::EndPlay`卸载mod dll、`Super::EndPlay`级联组件EndPlay之后）统一`delete`并清空缓存，不依赖mod dll的代码。

## 已知限制

- 脚本拿不到 `spawn_actor` 生成的 Actor 的句柄，之后不能从脚本里移动或销毁它；要销毁由蓝图自己调销毁节点，或在 `spawn_actor` 里写 `lifetime`。
- 立即在游戏线程执行，没有限流：蓝图在每帧事件里反复调重型 Change(比如 `jump_time`)是允许的，后果自负。
- 市民不在"自己有脚本"的范围里(市民的脚本是日程 Scheduler 的，不是每个 Actor 一份)，市民 Actor 调用时没有 `$$self`。

## 依赖关系

- 依赖：`Framework/ForeverFrameworkActor`、`Framework/ForeverStoryFrameworkComponent`。
- 被谁依赖：mod 蓝图；`Source/Test/UE` 的 components 套件(三项通用检查)。
