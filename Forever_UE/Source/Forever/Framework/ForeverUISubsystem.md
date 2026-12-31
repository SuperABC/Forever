# ForeverUISubsystem

## 职责

游玩期会抢输入的界面(WBP)在栈上的唯一管理者。面板只登记/注销自己，栈顶决定输入模式、鼠标光标和键盘焦点；关闭栈顶后面板后自动恢复下一层，没有面板时恢复游戏输入或Alt临时鼠标模式。

## 关键设计

- 面板通过 `PushPanel(Widget, InputMode, PauseReason, FocusWidget)` 登记，`RemovePanel(Widget)` 注销。同一个 Widget 重复登记只更新策略并移到栈顶。只登记可见且 `AddToViewport` 过的 Widget；面板隐藏后 `Prune` 自动移除。
- `InputMode` 只有 `UIOnly`(给焦点Widget，游戏输入停)和 `GameAndUI`(独占mod界面的方式)。后台对话、MeetOption、HUD 等不抢输入的 Widget 不进栈。条目另有 `Layer`(越大越靠上)：普通面板0、前台对话10、投掷列表15、商店/小游戏20、死亡菜单40；同层按最近登记的顺序。这样从对话选项里开商店后，重新显示下一句对话不会盖过商店。
- 暂停/慢放的数值计算仍由 `UForeverTimeDilationSubsystem` 负责；带 `PauseReason` 的面板入栈时登记一次暂停、出栈时撤销。慢放(投掷列表等)由自己的登记留着。
- 只有本子系统写 `bShowMouseCursor`、`SetInputMode`、`SetKeyboardFocus`。`AForeverPlayerController` 的旧输入函数改为转调本子系统；菜单关卡的 `AForeverMenuController` 和设置对话框不在游玩期栈内。
- Alt 显示鼠标是"没有面板"时的临时基态，保存在本子系统。任何面板都在栈顶时，Alt 不改变栈顶的输入策略。
- 前台剧情对话由 Story 在开始/切换台词时把当前 `SectionSpeakingWidget`/`SectionOptionWidget` 压到栈顶，结束或死亡/跳时间清空时弹出；所以对话里打开商店/小游戏后关闭会回到原对话，不会把焦点还给已经关掉的背包/手机。
- 打开许可由 `CanOpen(Policy)` 统一判断：默认不允许玩家死亡、跳时间、已有别的面板时打开；需要叠在别的面板上(商店、小游戏、mod界面)传 `bExclusive=false`，暂停/地图/投掷列表另传 `bBlockWhenPaused=true`。面板的 `Open*` 先过这道许可，Controller 热键不再各自写互斥条件。
- 关闭键由 `BindPanelKeys` 注册：`ToggleBinding` 按 `UForeverKeyBindingSubsystem` 的当前键关闭(背包 B、手机 P、地图 ToggleMap、暂停 TogglePause、历史 ToggleDialogHistory)；`bCloseOnEscape` 匹配统一的 `ClosePanel` 键位(默认 Esc，背包/手机/地图/暂停/历史/商店/投掷列表共用，可在设置里改键)，`ReleaseBinding` 用于投掷列表的按住键松开关闭。面板只在 `NativeOnKeyDown/KeyUp` 里转发给 `HandleKeyDown/HandleInputReleased`；绑成鼠标键的投掷列表在 `NativeTick` 用 `HandleInputReleasedByMouseState` 按 Slate 真实按键状态收尾，空列表也能关。历史界面的搜索框有焦点时 `bAllowToggle=false`，字母不会误关面板。

## 依赖关系

- 依赖：`Framework/ForeverTimeDilationSubsystem`、`GameFramework/PlayerController`、UMG `UWidget`。
- 被谁依赖：`Player/ForeverPlayerController`、`Framework/ForeverStoryFrameworkComponent`、`UI/{Inventory,Phone,Shop,Puzzle,Map,PausePanel,ThrowList,DialogHistory,Death}Widget`。
