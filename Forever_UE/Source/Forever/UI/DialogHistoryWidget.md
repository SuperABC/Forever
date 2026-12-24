# DialogHistoryWidget

## 职责
对话历史面板（2026-12-13），按 H 开关，显示这一局的全部对话记录（跟随存档）。
- 分左右两栏：前景对话按组，背景对话按条。
- 每栏上方一个搜索框，输入时实时刷新下面的结果。
- 数据和搜索都在 Core 的 `Story::GetDialogHistory()`（`Core/story/dialog_history.md`），这里只负责显示。

逻辑全在 C++，外观由 Blueprint 子类设计（C++ 基类 + `BindWidget` + 手工 WBP，和其它面板一样）。同一个头文件里还有列表项类 `UDialogHistoryItem`。

## Blueprint 需要的控件
**`WBP_DialogHistory`**（父类 `UDialogHistoryWidget`）：
- `ForegroundSearchBox`、`BackgroundSearchBox`（`EditableTextBox`，必须）：两栏的搜索框。
- `ForegroundList`、`BackgroundList`（`ListView`，必须）：两栏的列表。
  - 在 Details 里把 `ForegroundList` 的 **Entry Widget Class** 设成 `WBP_DialogHistoryGroup`，`BackgroundList` 的设成 `WBP_DialogHistoryLine`。
  - ListView 是虚拟化的，只为看得见的几行建控件，记录再多也不卡。
- `CloseButton`（`Button`，可选）：关闭。
- `ForegroundEmptyText`、`BackgroundEmptyText`（`TextBlock`，可选）：这一栏没有内容（还没有记录或搜不到）时显示，比如"没有匹配的对话"。
- 其余装饰（底板、标题、两栏的布局）随便设计。

条目蓝图见 `DialogHistoryGroupWidget.md` 和 `DialogHistoryLineWidget.md`。

**`BP_ForeverPlayerController`**：类默认值里把 `dialogHistoryWidgetClass` 设成 `WBP_DialogHistory`。没设会在日志里警告，H 键不会打开面板。

## 关键设计
- **打开和关闭**：`AForeverPlayerController::ToggleDialogHistory`（H，`ForeverKeyBindingSubsystem` 的 `ToggleDialogHistory`）调 `OpenPanel`。
  - 死亡时、已有别的面板开着时（`IsPanelShown()`）、有独占的 mod 界面时不打开。
  - 打开时和商店一样：向 `UForeverTimeDilationSubsystem` 登记暂停（`DialogHistory`），UI Only 输入，显示鼠标，焦点给面板。
  - 关闭时撤销暂停、还原输入模式，并调 `ReclaimDialogFocus`（同背包：前景对话还在时把焦点还给对话）。
  - 打开期间 Enhanced Input 不触发，Esc 和 H 由 `NativeOnKeyDown` 自己判断（H 用 `GetKey("ToggleDialogHistory")` 取配置后的按键）。**搜索框有焦点时 H 不关面板**：输入框没吃掉的字母键会冒泡上来，否则打字打到 h 面板就关了。
  - `CloseGameplayPanels`（玩家死亡）会关掉它。
- **刷新**：
  - 两个搜索框的 `OnTextChanged` 各自调 Core 的 `SearchGroups`/`SearchBackground`（空查询=全部），按结果下标取缓存的 `UDialogHistoryItem`，`SetListItems`。
  - 每条记录一个 Item（`EnsureItems` 只增不减），所以换了搜索结果，前景组的展开状态还在。
  - 结果按时间从早到晚排。打开面板时按两个搜索框现在的文字重新搜一遍，把上次关掉以后的新记录带进来，然后两栏都滚到最新。
  - 面板开着时世界暂停，不会来新对话，所以不用实时追加。
- **显示格式**（条目共用的静态函数）：`FormatTime` 显示游戏时间"YYYY-MM-DD HH:mm"；`SourceKindLabel` 把来源种类 id 换成中文：市民、载具、门、电梯、电梯门口、物品。

## 依赖关系
- 依赖：Core `Story::GetDialogHistory()`（`DialogHistory`）、`UForeverTimeDilationSubsystem`、`UForeverKeyBindingSubsystem`、`UForeverStoryFrameworkComponent::ReclaimDialogFocus`、条目控件 `UDialogHistoryGroupWidget`/`UDialogHistoryLineWidget`（由 ListView 按 Entry Widget Class 生成）。
- 被谁依赖：`AForeverPlayerController`（创建并常驻，H 键开关，`IsPanelShown`/`CloseGameplayPanels`）。
