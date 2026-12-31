# ForeverPlayerController

## 职责

游玩关卡的 PlayerController。常驻创建并持有全部游玩期 UI Widget、承载不跟随被占有 Pawn 变化的全局热键、持有识别组件、按需创建和关闭 mod 界面，并在换 Pawn 时刷新导航和电梯选项。它会抢输入的界面统一登记到 `UForeverUISubsystem`；输入模式、鼠标光标、键盘焦点、打开许可和关闭键由界面栈管理，Controller 的 `Toggle*` 只转发给对应 Widget。

## 初始化、输入和 Widget

- **初始化时机**：`InitializeOnce()` 幂等，是输入环境、Mapping Context、全部常驻 Widget 和开局黑屏的集中初始化点。打包版里 `AForeverFrameworkActor::BeginPlay`（其中会广播 `game_start`）先于 Controller 的 `BeginPlay`，所以前者在生成世界前先调用一次，后者再调用一次（已初始化就跳过）。这样 `game_start` 里的 `start_puzzle`/对话能拿到 Widget。
- **复位界面栈**：`InitializeOnce` 调 `UForeverUISubsystem::SetAltCursor(false)` 和 `Refresh()`，按栈顶（此时为空）把菜单关卡留下的鼠标显示/UI Only 状态复位成 GameOnly 并隐藏光标。主菜单的 `AForeverMenuController` 不会因为旧 Controller 被 `OpenLevel` 销毁就自动还原 ViewportClient/LocalPlayer 上的输入状态。
- **热键**：`InitializeOnce` 把 `UForeverKeyBindingSubsystem::GetBindingContext()` 常驻加入本地玩家的 Enhanced Input 子系统；`SetupInputComponent` 绑定 `TogglePhone`（默认 P）、`ToggleInventory`（B）、`ToggleMap`（M）、`TogglePause`（Tab）、`ToggleDialogHistory`（H）、`TestNavigate`（T）、`Identify`（Started/Completed，默认鼠标中键）和 `ShowCursor`（Started/Completed，默认左 Alt）。键位值在 `UForeverGameUserSettings` 里，由键位子系统读取/改写，不在 `.ini` 里；Controller 是整局不随换人/上下车变化的热键宿主，Pawn 只保留自己的移动/视角绑定。
- **输入转发**：`Toggle*` 一行转发给对应 Widget；各 Widget 的打开方法用界面栈的 `CanOpen`/`PushPanel`/`BindPanelKeys` 决定能否打开、如何关闭及输入策略。`IsPanelShown()` 等价于 `UForeverUISubsystem::HasPanels()`。`BeginShowCursor` 在已有面板或玩家死亡时不管，否则 `ui->SetAltCursor(true)`；`EndShowCursor` 只在 Alt 标记仍为真时清除。界面栈保证“有面板时按栈顶策略，无面板时按 Alt 临时显示鼠标，否则 GameOnly”。
- **常驻 Widget 创建**：`InitializeOnce` 用 `CreateWidget`+`AddToViewport` 创建；各类的 `EditDefaultsOnly` `xxxWidgetClass` 为空时只跳过该 Widget 并打警告。暂停界面 ZOrder 10、死亡界面 9、投掷物列表 5，其余默认 0。`SectionSpeaking`/`BackgroundSpeaking`/`SectionOption` 创建后先隐藏；其余 Widget 自己默认不显示。`Puzzle`、`Shop`、`Phone`、`Inventory`、`Map`、`DialogHistory` 等都在这里常驻创建。
- **黑屏**：Controller 把 `fadeWidgetClass`（默认对应 `WBP_Fade`）登记给 `UFadeSubsystem` 并 `EnsureBlack()`；该类不归 Controller 所有，控件由跨关卡的 Fade 子系统持有。

## 玩法交互

- **OnPossess**：换人/上下车后 Controller 不变但 Pawn 变了。先调 `UForeverTrafficFrameworkComponent::RefreshGuide()`（有活动导航时按新 Pawn 重画，没有则无操作），再调 `ABuildingElement::SyncElevatorOptionsForPlayer()`，并遍历场景里的 `ADoorElement`/`AAssetElement` 调 `SyncOptionsForPlayer()`：换 Pawn 不产生新的 Begin/EndOverlap，门、物品、电梯的选项都要按新 Pawn 重判，旧 Pawn（例如留在电梯里的车）弹的选项要收起、新 Pawn 已在触发盒里的要弹出(2026-12-27)。
- **TestNavigate**：测试入口，从所有拥有活动圆的绿化区中随机取一个（`Green::GetCircles()` 非空，不看具体绿化 mod；UE 层用 `FMath::RandRange`，不走 Core 的确定性随机），调 Core `Player::SetNavigationTarget` 和交通组件的 `SyncNavigationTarget()`；没有候选只打警告。
- **识别模式**：`EnterIdentify`/`ExitIdentify` 仅在玩家未死亡时进入 `UForeverIdentifyComponent`；该组件由 Controller 的构造函数创建并持有。
- **第一/第三视角**：`IsFirstPersonView`/`SetFirstPersonView` 记录玩家选择，V 键由步行角色和载具分别改它。选择挂在跨 Pawn 的 Controller 上，换人/上下车后新 Pawn 按它摆视角；没有第一视角的载具和搭乘中临时用第三视角，不改选择；不存档，读档后为第三视角。
- **死亡时关闭游玩面板**：`CloseGameplayPanels()` 依次关闭可见的手机（`TogglePhone`）、背包（`TogglePanel`）、地图（`CloseMap`）、投掷列表（`Close`）、对话历史（`ClosePanel`）、识别模式（`Exit`）、商店（`CloseShop`）；小游戏调用 `CancelPuzzle()`（不发 `puzzle_result`），独占 mod 界面用 `RemoveModWidgets(IsModal)` 关闭。HUD 这类非独占 mod 界面跟随所有者，不在这里关。死亡界面本身由死亡组件驱动，不在这里关闭。
- **Tick**：每帧用真实帧时长 `FApp::GetDeltaTime()` 调 `phoneWidget->TickHidden`，暂停/跳时间时后台 app 仍运行；同时移除所有者 Actor 已销毁（`HadOwner()` 且 `GetOwnerActor()` 为空）的 mod 界面。

## mod 界面

`UModWidget`（见 `UI/ModWidget.md`）不常驻，按需创建。`ShowModWidget(owner, widgetClass, bModal, scriptKey)` 先按“所有者 + 类”查重，已有则直接返回；否则 `CreateWidget`，调 `SetupModWidget`，再 `AddToViewport`（非独占 `-20`，独占 `-10`，都在主程序界面之下），记进 `modWidgets`。独占界面还会以 `GameAndUI` 压入界面栈，并把焦点交给 `initialFocus`；非独占界面不抢输入。空类或非本地 Controller 返回空。

关闭入口有 `HideModWidget(owner, class)`、`HideModWidgetsOfClass(class)`（`close_widget`）、`HideModWidgetsOwnedBy(owner)`（载具在玩家下车时用）、`CloseModWidget(widget)`（`CloseSelf`）；前三者及死亡时的清理都走 `RemoveModWidgets`。它把匹配项从 `modWidgets` 移除，独占项先从界面栈 `RemovePanel`，再 `RemoveFromParent`；输入和暂停状态由界面栈自动回到底层。`CloseModWidget` 还会处理不在 `modWidgets` 表里的界面。`HasModalModWidget()` 遍历当前表判断是否有独占界面。

## 依赖关系

- 被 `AForeverPlayerGameMode::PlayerControllerClass` 引用。
- 依赖 `Input/ForeverKeyBindingSubsystem`（`GetBindingContext`/`GetAction`）、`UForeverUISubsystem`（输入和界面栈）、`UFadeSubsystem`、`UForeverIdentifyComponent`、`UForeverTrafficFrameworkComponent`、`ABuildingElement`。
- 持有并驱动 `UI/` 下各常驻 Widget（`MeetOptionWidget`/`SectionSpeakingWidget`/`BackgroundSpeakingWidget`/`SectionOptionWidget`/`PuzzleWidget`/`ShopWidget`/`PhoneWidget`/`InventoryWidget`/`MapWidget`/`PausePanelWidget`/`ThrowListWidget`/`DialogHistoryWidget`/`DeathWidget`）及按需创建的 `UModWidget`。
- 被 `AForeverFrameworkActor::BeginPlay` 提前调用 `InitializeOnce`；被 `UForeverStoryFrameworkComponent`、`AForeverCharacter` 等取各 Widget 或调用 `CloseGameplayPanels`。
