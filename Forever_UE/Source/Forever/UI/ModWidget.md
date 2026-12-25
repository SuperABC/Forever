# ModWidget.h / ModWidget.cpp

## 职责

mod 在自己的 UE 插件里提供界面蓝图（HUD、面板、准星……）的入口，2026-12-10 加。主程序自己的界面都是 `AForeverPlayerController` 上写死的，mod 的界面走这里：

- `UModWidget`：mod 界面蓝图的**父类**。能拿到打开它的 Actor、能直接执行 Change、能关掉自己。
- `UModWidgetLibrary`：给 mod 蓝图用的**显示/关闭函数**。
- 主程序不认识任何具体的界面，只管显示、关闭、鼠标和焦点。

## 四种打开方式

| 方式 | 谁来写 | 所有者 Actor | 什么时候关 |
|---|---|---|---|
| 载具蓝图默认值里填 `hudWidgetClass` | 不用写节点 | 那辆车 | 玩家开上车自动显示，下车自动关（`Element/VehicleElement.md`） |
| 蓝图调 `ShowWidget(owner, 类, bModal)` | mod 的蓝图 | `owner`（默认 self） | `HideWidget`、界面自己 `CloseSelf`、`owner` 销毁、`owner` 是载具时玩家下车 |
| 脚本里 `open_widget` | mod 的 `.script` | 没有 | `close_widget`、界面自己 `CloseSelf` |
| 武器 mod 的 `hudWidgetPath`(2026-12-11) | 武器 mod 的 C++ 里填路径，蓝图父类要是 `UWeaponHudWidget` | 拿着武器的角色 | 卸下/切换武器、角色不再被玩家操控(上车、换人)时由 `UForeverWeaponComponent` 关掉(`UI/WeaponHudWidget.md`) |

界面按"所有者 + 界面类"识别：同一个所有者的同一个类已经显示着，再开一次什么都不发生（返回已有的那个）。所以蓝图不用自己存引用，`HideWidget(owner, 类)` 就能关。

## UModWidget 给蓝图用的东西

| 名字 | 作用 |
|---|---|
| `GetOwnerActor()` | 打开这个界面的 Actor（载具 HUD 就是那辆车）。脚本打开的没有，返回空；Actor 已销毁也返回空。 |
| `ApplyChange(change)` | 立即执行 Change，写法同 `UForeverChangeLibrary::ApplyChange`（`.script` 里 `"changes"` 的一个条目或数组）。 |
| `EvaluateNumber(expression)` / `EvaluateString(expression)` / `EvaluateBool(expression)` | 读脚本里的值（2026-12-15），见下。 |
| `CloseSelf()` | 关掉自己。 |
| `initialFocus`（类默认值） | 控件名。以独占方式打开时，键盘焦点给这个控件。留空 = 不指定。 |

### 读脚本变量（`EvaluateXxx`）

- 参数是**脚本表达式**，写法同 Change 的字段：`$$self.hp / $$self.max_hp`（进度条）、`$$self.task_name`（文字）、`$$self.stage >= 3`（显示/隐藏）。不带前缀的是全局变量。
- 在界面的 `Tick` 里调就行：解析结果按文本缓存，每次都读当时的值。
- 变量归属和 `ApplyChange` 完全一样（见下一段）。`$$local` 是**所有者 Actor 用 `SetLocalXxx` 登记的值**，不是某次事件的字段：`.script` 里 `$$local` 指的是正在处理的那个事件，界面不在任何事件里，读不到；要显示事件带来的值，让脚本先 `set_value` 存进 `self.user.`。
- 不存在的变量按 0 算（`EvaluateString` 得 `"0"`）；字符串转数字得 0，不会去解析内容；`EvaluateBool` 对数字是"不等于 0"，对字符串是"不为空"。
- 表达式写错、除以零：得 0 / 空串 / false，日志里一条 `Evaluate(...)` 的 Warning，同一段文本只报一次。

### 变量归属

`$$self`（`ApplyChange` 和 `EvaluateXxx` 相同）：脚本用 `open_widget` 打开的 = 执行 `open_widget` 的那个脚本；武器 HUD = 那把武器的脚本；蓝图打开的 = 所有者 Actor 所属的脚本（规则同 `Mod/ForeverChangeLibrary.md`，载具就是它自己的脚本）。界面没有自己的 `$$local`，要用局部变量就对所有者 Actor 调 `UForeverChangeLibrary::SetLocalXxx`。

发事件、读写局部变量这些没有包在界面类上：界面蓝图可以直接对 `GetOwnerActor()` 调 `UForeverChangeLibrary` 的函数。

## 独占（bModal）

- **独占**（面板）：由 `UForeverUISubsystem` 以 `GameAndUI` 登记，显示鼠标并把键盘焦点给 `initialFocus` 指的控件；最后一个独占界面关掉时由界面栈恢复下一层或游戏输入。
- 独占界面开着时玩家又打开了主程序的面板（手机等），那个面板关闭后界面栈自动回到独占界面（显示鼠标、游戏+界面，焦点仍由该界面登记的 `initialFocus`/面板本身决定）。栈规则见 `Framework/ForeverUISubsystem.md`。
- **不独占**（HUD、准星）：只是叠在画面上，不碰输入。
- 独占界面开着时**游戏输入不屏蔽**：键盘照样能开车，只是鼠标点击和有焦点的控件先拿到输入（焦点在按钮上时空格/回车会触发按钮）。想要"开着面板时世界停住"的效果，由面板自己用 Change 做。
- 独占界面开着时暂停键不弹暂停页（同主程序自己的面板）；玩家死亡时独占界面一起关掉，不独占的留着。
- 层次：不独占的在最下面，独占的在它们上面，主程序自己的面板（手机、背包、地图、对话……）在最上面。

## 实现

- 显示/关闭的实现和"正显示着的 mod 界面"表都在 `AForeverPlayerController`（`ShowModWidget`/`HideModWidget`/`HideModWidgetsOfClass`/`HideModWidgetsOwnedBy`/`CloseModWidget`，见 `Player/ForeverPlayerController.md`）。本文件的两个类只是转发。
- `UModWidgetLibrary::LoadWidgetClass(路径, 调用方名)`(只给 C++)：按资产路径加载界面类，路径不带 `.名字_C` 时自动补；`open_widget` 和武器 HUD 共用。
- `open_widget`/`close_widget` 的执行在 `UForeverStoryFrameworkComponent::ApplyOpenWidget/ApplyCloseWidget`（求值路径、加载类、交给控制器）；字段见 `Dependence/story/change.md`。
- 界面里的 `ApplyChange` 走 `UForeverStoryFrameworkComponent::ApplyChangeAs(所有者Actor, 脚本键, json)`，`EvaluateXxx` 走 `EvaluateAs(所有者Actor, 脚本键, 表达式, 结果)`。界面只存脚本的稳定键（字符串），不存脚本指针。
- 菜单关卡里没有 `AForeverPlayerController`，所有函数都是空操作。

## 怎么做一个界面蓝图

- 父类选 `ModWidget`（在迷你工程或 SDK 工程里都能选到，它在预编译的 `Forever` 模块里）。
- 自己的 mod 可以用脚本生成：主工程的 `unreal.ForeverWidgetTools`（`Source/Editor/ForeverTools.md`"界面蓝图"），例子是 `Forever_Mod/Sample/UE/Sample/Scripts/make_tank_blueprints.py` 的 `make_widgets`。
- 例子（Sample mod 的坦克）：`/Sample/T-34-85/UI/WBP_TankHud`（HUD，每帧读所有者的速度）、`WBP_TankCrosshair`（准星，没有逻辑）。独占界面(`bModal`、`initialFocus`)、`open_widget`/`close_widget` 目前没有 mod 在用(开发时用一个测试面板验证过，已删)。

## 已知限制

- 脚本打开的界面没有所有者 Actor：`GetOwnerActor()` 为空，也不会跟着谁自动关，要靠 `close_widget` 或界面自己 `CloseSelf`。
- 独占界面开着时在界面以外的地方点鼠标，点击会落到游戏里（比如开火），焦点也会离开界面的控件。
- 每次读值都要按脚本键找一次脚本。界面属于房间里物品的脚本时这一步要遍历房间找物品，别在每帧里读很多个。
- 界面不进存档：读档后 HUD 会在玩家再次上车时显示，脚本打开的面板不会恢复。
- 只支持单人（用的是第一个玩家控制器）。

## 依赖关系

- 依赖：`Player/ForeverPlayerController`、`Framework/ForeverFrameworkActor`、`Framework/ForeverStoryFrameworkComponent`。
- 被谁依赖：`Element/VehicleElement`（`hudWidgetClass`）、`Framework/ForeverStoryFrameworkComponent`（`open_widget`/`close_widget`）、mod 蓝图、`Source/Test/UE` 的 changes 套件(`open_widget`/`close_widget` 走一遍加载失败的路径)。
