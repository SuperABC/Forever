# ForeverPlayerController

## 职责
游玩关卡的PlayerController。常驻创建全部游玩期UI Widget(MeetOption对话选项/SectionSpeaking/SectionOption/BackgroundSpeaking剧情对话/Puzzle/Shop/Phone/Inventory/Map/PausePanel/ThrowList/DialogHistory),承载不跟随被占有Pawn变化的全局热键(`P`开手机、`B`开背包、`M`开地图、`Esc`关地图、`Tab`开暂停界面、`H`开对话历史、鼠标中键识别模式、按住左`Alt`显示鼠标),并登记开局黑屏。

## 关键设计
- **初始化时机(`InitializeOnce`)**:输入模式重置、Mapping Context、全部常驻Widget的创建、黑屏登记都在幂等的`InitializeOnce()`里。打包版里`AForeverFrameworkActor::BeginPlay`(含game_start广播)先于Controller的`BeginPlay`,所以FrameworkActor在生成世界之前先调一次,`BeginPlay`里再调一次(已初始化就跳过)——否则game_start里的`start_puzzle`/对话拿到的Widget是空的被静默跳过,迟到的"输入重置成Game Only"还会盖掉谜题设的UI Only。
- **输入模式重置**:`InitializeOnce`显式`SetInputMode(FInputModeGameOnly())`+`bShowMouseCursor = false`——不能假设这是空白状态:主菜单关卡的`AForeverMenuController`会把输入模式设成UI Only+显示鼠标,这个状态挂在ViewportClient/LocalPlayer身上,不会因为旧Controller被`OpenLevel`销毁就自动还原。
- **全局热键放在Controller**:`UForeverKeyBindingSubsystem`的动态Mapping Context在这里常驻添加一次,热键在`SetupInputComponent`里绑定,按键走`Resource/Config/KeyBindings.ini`配置。玩家会通过`ChangeControlChange`换人操控、换乘载具,Controller是整局游戏唯一不随换Pawn而变的宿主,所以"任何时候都要生效"的热键(包括开局还操控着`ADefaultPawn`的那几帧)放在这里;Pawn侧(`AForeverCharacter`/`AVehicleElement`)只保留各自专属的移动/视角Context增删。
- **Widget创建**:统一`CreateWidget`+`AddToViewport`常驻创建;`xxxWidgetClass`(`EditDefaultsOnly`,在`BP_ForeverPlayerController`类默认值里指定)未配置时只跳过该Widget并打警告,不影响其余,不崩溃。显示/隐藏由各自业务驱动(SectionSpeaking/BackgroundSpeaking/SectionOption创建后手动`Hide*`,其余自己默认不显示)。`PausePanel`的ZOrder是10,`ThrowList`是5,其余默认,保证暂停界面盖在最上面。
- `TogglePhone`/`ToggleInventory`/`ToggleMap`/`TogglePause`/`ToggleDialogHistory`只是到对应Widget方法的一行转发；打开条件由界面栈的 `CanOpen` 检查（后来统一界面栈后 `HandleCloseMap` 已移除，关闭键由界面栈的 `ClosePanel` 处理）。
- `TestNavigate`(T键，测试):在所有有活动圆的绿化区(不看是哪个绿化mod)里随机取一个(UE层用`FMath`，不走Core确定性随机)，设成Core的导航目标(`Player::SetNavigationTarget`+`SyncNavigationTarget`，圆和圆内终点由交通组件随机)；没有这样的绿化区就跳过(只打一条警告日志)。走到终点附近(`guideArriveDistance`)导航线消失。`OnPossess`覆写：换人/上下车后调`RefreshGuide`刷新导航线(没有活动导航时无操作)，再调`ABuildingElement::SyncElevatorOptionsForPlayer`按新Pawn重判电梯触发盒选项(下车后留在电梯里的车弹的选项要收起)。
- **mod界面**(`modWidgets`，2026-12-10)：mod插件里的界面蓝图(`UModWidget`，`UI/ModWidget.md`)不是常驻的，按需创建。`ShowModWidget(owner, 类, bModal, scriptKey)`按"所有者+类"查重后`CreateWidget`+`AddToViewport`(不独占的ZOrder -20、独占的-10，都压在主程序自己的界面下面)，记进`modWidgets`；独占的同时显示鼠标、切`FInputModeGameAndUI`、把焦点给界面的`initialFocus`控件。关闭有四个入口：`HideModWidget(owner, 类)`、`HideModWidgetsOfClass(类)`(`close_widget`)、`HideModWidgetsOwnedBy(owner)`(载具在玩家下车时调)、`CloseModWidget(widget)`(界面自己`CloseSelf`)，都走`RemoveModWidgets`：关掉了独占的且已经没有独占的了，就`RestoreGameInput()`——但主程序自己的面板开着时(`IsPanelShown`)不动输入，归它们管。`Tick`里把所有者Actor已经销毁的界面关掉；`CloseGameplayPanels`(玩家死亡)关掉独占的。
- **恢复游戏输入**(`RestoreGameInput`，2026-12-14)：主程序面板关闭、对话结束、小游戏结束、死亡界面收起等"把输入还给游戏"的地方都调它(控件用静态的`RestoreGameInputOf(APlayerController*)`，不是本类时退回隐藏鼠标+GameOnly)。还有独占mod界面时回到最后打开的那个的输入(`ApplyModalModInput`：显示鼠标+`FInputModeGameAndUI`+焦点给`initialFocus`，`ShowModWidget`也用它)，没有时隐藏鼠标+`GameOnly`+`SetFocusToGameViewport()`。这样独占mod界面开着时开关手机等面板，关掉后鼠标还在。
- **Alt显示鼠标**(`ShowCursor`，默认左Alt，2026-12-14)：兜底，任何时候鼠标被吞了都能叫出来。`BeginShowCursor`：鼠标已经显示着(面板/对话/独占mod界面)就不管；否则记`bAltCursor`、显示鼠标、切`FInputModeGameAndUI`(不指定焦点控件，键盘仍走游戏，能边按边走路开车；鼠标没被视口捕获，视角不转)。`EndShowCursor`：只有`bAltCursor`时才处理，按住期间打开了面板或玩家死了就不动，否则`RestoreGameInput()`。按住Alt时打开面板(UIOnly)后松开收不到，`bAltCursor`由面板关闭时的`RestoreGameInput`清掉。
- **对话历史**(`dialogHistoryWidget`,`dialogHistoryWidgetClass`=WBP_DialogHistory,2026-12-13):`H`(`ToggleDialogHistory`)开关。死亡时、有别的面板(`IsPanelShown()`)或独占mod界面开着时不打开;打开后的关闭(Esc/H)由`UDialogHistoryWidget`自己的`NativeOnKeyDown`处理。算进`IsPanelShown()`,`CloseGameplayPanels()`会关掉它(它也暂停世界)。见`UI/DialogHistoryWidget.md`。
- `TogglePause`:有独占的mod界面时也不打开；地图/手机/背包/谜题/商店/剧情对话/投掷物列表/对话历史任何一个可见时不打开暂停界面(它们各自占着UI Only输入和键盘焦点);暂停界面打开后的关闭由`UPausePanelWidget`自己的`NativeOnKeyDown`处理,见`UI/PausePanelWidget.md`。
- **投掷物选择列表**(`throwListWidget`,长按3):由`AForeverCharacter`在长按时`Open`,见`UI/ThrowListWidget.md`。
- **开局黑屏**:控件由`UFadeSubsystem`持有(跨关卡),Controller只在`InitializeOnce`最后把`fadeWidgetClass`(`WBP_Fade`)登记给它并`EnsureBlack()`;没指定会警告。见`UI/FadeWidget.md`。
- **死亡界面**(`deathWidget`,`deathWidgetClass`=WBP_Death,ZOrder 9):由`UForeverDeathFrameworkComponent`驱动,见`UI/DeathWidget.md`。玩家死亡流程中(`IsPlayerDead()`)手机/背包/地图/暂停/识别热键都不响应;
  死亡时`CloseGameplayPanels()`关掉开着的手机/背包/地图/投掷物列表/识别模式/商店，取消正在进行的小游戏(`UPuzzleWidget::CancelPuzzle`，不发`puzzle_result`)；商店、地图和小游戏在这一步撤销各自的暂停请求，不关掉的话世界一直停着，死亡慢镜头看不到。
- **识别模式**(`identifyComponent`,按住鼠标中键):`Identify`热键的`Started`/`Completed`绑在这里转给`UForeverIdentifyComponent`(挂在Controller上)。Controller因此有构造函数(`CreateDefaultSubobject`)。见`ForeverIdentifyComponent.md`。
- **不在这个Controller的热键**:滚轮上下(`MeetOptionUp/Down`)+`F`(`MeetOptionSelect`)对话选项,由`AForeverCharacter::SetupPlayerInputComponent`转发给这里持有的`MeetOptionWidget`;`Q`下车是`AVehicleElement`自己的`ExitVehicle`。

## 第一/第三视角(2026-12-20)

`IsFirstPersonView()`/`SetFirstPersonView()`：玩家选的视角，V键改它(步行在`AForeverCharacter::ToggleCameraView`，驾驶在`AVehicleElement`)。记在Controller上是因为它是唯一不随换Pawn而变的宿主，上下车、换人操控之后新的Pawn按它摆视角。没有第一视角的载具和搭乘时临时用第三视角，不改它。不存档(读档后是第三视角)。

## 依赖关系
- 被`AForeverPlayerGameMode`的`PlayerControllerClass`引用。
- 依赖`Input/ForeverKeyBindingSubsystem`(动态Action)、`UFadeSubsystem`、`UForeverIdentifyComponent`。
- 依赖`UI/`下各常驻Widget(`MeetOptionWidget`/`SectionSpeakingWidget`/`BackgroundSpeakingWidget`/`SectionOptionWidget`/`PuzzleWidget`/`ShopWidget`/`PhoneWidget`/`InventoryWidget`/`MapWidget`/`PausePanelWidget`/`ThrowListWidget`/`FadeWidget`)。
- 被`AForeverCharacter::MeetOptionFocusUp/Down/Select`(取`GetMeetOptionWidget()`)、`UForeverStoryFrameworkComponent`(取各对话/谜题/商店Widget)等依赖。

## 统一界面栈(2026-12-25)

所有会抢输入的游玩期界面(暂停/地图/背包/手机/商店/小游戏/投掷列表/对话历史/死亡菜单/前台对话/独占mod界面)都向 `UForeverUISubsystem` 登记；栈顶唯一决定输入模式、鼠标光标和焦点，暂停理由也随入栈/出栈登记到 `UForeverTimeDilationSubsystem`。旧的 `RestoreGameInput`/`RestoreGameInputOf` 已删除，`bAltCursor` 移入界面栈，`IsPanelShown` 改为 `HasPanels`。各面板不再自己写 `SetInputMode`/`bShowMouseCursor`/`SetKeyboardFocus`。打开许可(`CanOpen`)和关闭/切换键(`BindPanelKeys`，读当前键位)也由界面栈统一处理；Controller 的 Toggle* 只转发给对应面板。跳时间时所有界面默认不允许打开，存档 `CheckCanSave` 也直接拒绝。
