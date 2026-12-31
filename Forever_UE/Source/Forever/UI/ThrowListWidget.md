# ThrowListWidget

## 职责
长按 `ThrowItem` 绑定（默认数字键 3）弹出的投掷物选择列表：每组可投掷的物品一个按钮（显示名 + 数量），点击按钮激活该投掷物并关闭列表；松开该键时列表还在（没点任何按钮）就只关闭，什么都不发生。打开期间世界慢放到 0.1 倍。逻辑全在 C++，外观由 Blueprint 子类设计（和项目里其它控件同一模式：C++ 基类 + `BindWidget` + 手工 WBP）。

## Blueprint 需要的控件
**`WBP_ThrowList`**(父类 `UThrowListWidget`)：
- `ListContainer`(`ScrollBox`，必须，名字一字不差)：放按钮行，行多了自己滚动。
- `EmptyText`(`TextBlock`，可选)：没有投掷物时显示，比如"没有投掷物"；不摆则列表为空时什么都不显示。
- 类默认值里把 `buttonClass` 设成 `WBP_ThrowListButton`。
- 按钮行之间的间距由C++设(每行上下各 `Row Vertical Padding`，默认6)，在类默认值里调，不需要在蓝图里给行加边距。
- 其余装饰(底板、标题、`ScrollBox` 的最大高度/位置)随便设计。

**`WBP_ThrowListButton`**(父类 `UThrowListButtonWidget`)：
- `Button`(`Button`，必须)、`Label`(`TextBlock`，必须)：文字由C++设成 `显示名  x数量`(显示名取`AssetMod::GetDisplay()`，经`Asset::GetDisplayName()`，空时退回资产id)。
- 当前激活项的按钮底色由C++设置，在类默认值里调 `Active Color` / `Inactive Color` 即可，不需要写蓝图逻辑。

**`BP_ForeverPlayerController`**：类默认值里把 `throwListWidgetClass` 设成 `WBP_ThrowList`。没设会在日志里警告，长按 `ThrowItem` 不会弹出列表。

## 关键设计
- **打开和慢放**：`Open()`先向 `UForeverUISubsystem::CanOpen(this, policy)` 申请许可（`bBlockWhenPaused=true`，默认独占），被别的面板/暂停/死亡/跳时间拒绝就不打开。许可后向 `UForeverTimeDilationSubsystem` 登记 0.1 倍慢放（`ThrowList`），把列表以 UIOnly 压入界面栈（层级 15），并 `BindPanelKeys` 把 `ThrowItem` 设为释放关闭键。`Close()` 只撤掉自己的慢放、隐藏并 `RemovePanel`，别的系统的暂停/慢放不受影响；重复调用无副作用。
- **输入由界面栈管理**：打开时由 `UForeverUISubsystem` 设置 UIOnly、显示鼠标并把焦点给本控件，视角和移动因此收不到输入。UIOnly 下 Enhanced Input 不触发，`NativeOnKeyUp` 把按键交给 `HandleInputReleased`，松开 `ThrowItem` 就关闭；若绑定到鼠标键，`NativeTick` 通过 `HandleInputReleasedByMouseState` 在真实鼠标抬起后关闭。`NativeOnKeyUp` 还保留 Esc 直接关闭的兜底。
- **点击按钮后界面栈项保留到按键真正松开**：点击时触发键通常还按着，此时注销面板会切回游戏并清空按键状态，系统的按键重复随后让 Pawn 收到假的"按下"，又触发长按、再弹出列表。所以 `Select` 只隐藏列表（透明度 0 + `HitTestInvisible`，不能设 Collapsed——Collapsed 会让界面栈的 `Prune` 把它移除，收不到后续键盘事件）、撤掉慢放并激活投掷物，`bAwaitingRelease` 期间仍占着 UIOnly 栈顶，等 `ThrowItem` 松开才 `Close()` 并注销；这期间按键重复都被控件吃掉。代价是点击后到松开之前不能移动/转视角。`NativeTick` 有 10 秒保险，一直收不到松开就 `Close()`，免得卡死。`IsOpen()` 在显示和等待松开两个阶段都为 true。
- **切输入模式会清空按键状态**：Pawn会收到假的"松开"，键还按着时系统的按键重复又会让它收到假的"按下"。所以`AForeverCharacter::ThrowKeyReleased`和`ThrowKeyPressed`在`IsOpen()`时都忽略，否则会反复触发长按、列表闪烁。不用"关闭后一段时间内忽略按下"的时间窗口：会让松开3后紧接着再按3按不出来。
- 行的点击回调是C++原生委托(`FOnThrowListButtonSelected`，带type)，列表控件在创建每一行时绑定到`Select(type)`；不需要给蓝图暴露。
- 名称显示`AssetMod::GetDisplay()`(`手雷  x10`)；mod没重写GetDisplay时退回物品名。短按切换时左上角那行提示不走这里，由`UForeverThrowableComponent::ShowActiveMessage`打印，显示的是类型id。

## 依赖关系
- 依赖：`UForeverTimeDilationSubsystem`、`UForeverUISubsystem`（打开许可、输入/焦点/键位、栈）、`UForeverThrowableComponent`（`ActivateByType`，列表数据 `FThrowListItem`）、`UThrowListButtonWidget`。
- 被谁依赖：`AForeverPlayerController`(创建并常驻，ZOrder 5)、`AForeverCharacter`(长按时`Open`、松开/换人时`Close`)。
