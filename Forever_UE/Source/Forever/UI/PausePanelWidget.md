# PausePanelWidget

## 职责
游戏内暂停界面：`Tab`(按键绑定`TogglePause`，可在设置界面改)打开/关闭，打开时暂停世界(全局时间缩放0)，提供"保存""加载"两个按钮，各自弹出文件对话框，实际读写交给`UForeverSaveSubsystem`。存档系统总说明见`Source/Core/common/save.md`。

## 关键设计
- `SettingsButton`(可选绑定，2026-12-17)：弹出设置界面(`USettingsWidget::Open`，见`UI/Settings/SettingsWidget.md`)，游戏保持暂停，关掉后`RefocusSelf`把键盘焦点拿回来；
  类默认值`SettingsWidgetClass`为空时用`/Game/Blueprint/UI/Settings/WBP_Settings`。
- 由`AForeverPlayerController::InitializeOnce`常驻创建(`pauseWidgetClass`，`AddToViewport(10)`盖在其它常驻Widget上面)，`NativeConstruct`里默认`Collapsed`。
- 暂停向`UForeverTimeDilationSubsystem`登记(`Pause`)，关闭时撤销，见`Framework/ForeverTimeDilationSubsystem.md`。世界已经被别的系统停住时(`IsPaused`：近处细节冻结、小游戏、地图、死亡结算等)不打开暂停界面。
- 输入模式切换照抄`UMapWidget`：打开时UI Only+显示鼠标+`SetKeyboardFocus`，关闭时`AForeverPlayerController::RestoreGameInputOf`(Game Only+`SetFocusToGameViewport`，有独占mod界面时回到它)。UI Only下Enhanced Input收不到按键，关闭键要在`NativeOnKeyDown`里自己拦：比对`UForeverKeyBindingSubsystem::GetKey("TogglePause")`(按配置，不写死Tab)，`Esc`固定也能关。
- 文件对话框关掉后键盘焦点不一定回到界面上，`RefocusSelf`重新抢一次，Tab/Esc才能继续关。
- 加载成功时`RequestLoad`已经发起`OpenLevel`，关卡连同暂停状态和这个Widget一起销毁，新关卡的`AForeverPlayerController::InitializeOnce`重置输入模式，这里不收尾。
- 打开前由Controller检查地图/手机/背包/谜题/商店/剧情对话/投掷物列表都没开着(见`AForeverPlayerController::TogglePause`)，避免两个UI Only界面抢焦点。

## 蓝图约定
- `WBP_PausePanel`，父类`UPausePanelWidget`。
- 必须有：`SaveButton`、`LoadButton`、`CloseButton`(`UButton`)。继续游戏有三种方式：`Tab`、`Esc`、点`CloseButton`。
- 可选：`ExitButton`(退出游戏，见下)、`StatusText`(见下)、`MessageText`(`UTextBlock`，显示保存成功/失败原因；没有时结果打在屏幕左上角的调试信息里)。
- 在`BP_ForeverPlayerController`的Class Defaults里把`pauseWidgetClass`设成它。

## 依赖关系
- 依赖：`Framework/ForeverTimeDilationSubsystem`、`Mod/ForeverSaveSubsystem`(`SaveWithDialog`/`LoadWithDialog`)、`Input/ForeverKeyBindingSubsystem`(`GetKey`)。
- 被谁依赖：`Player/ForeverPlayerController`。

## 补充说明
- 保存前的UE侧状态同步、对话/谜题进行中拒绝保存已经在`UForeverSaveSubsystem::SaveToFile`里做了，见`ForeverSaveSubsystem.md`。

## 退出游戏按钮
`ExitButton`（`BindWidgetOptional`）：`HandleExitClicked` 先 `ClosePanel()` 撤销暂停、还原输入模式，再 `OpenLevel("/Game/Levels/Menu.Menu")`。关卡切换会销毁当前世界的所有 Actor，`AForeverFrameworkActor::EndPlay` 同步 delete Core 侧的 map/populace/society/story/industry/traffic/player。没有存档确认，没保存的进度直接丢弃。回菜单后 `AForeverMenuController` 强制 GC 并打一行内存快照，见 `Framework/ForeverMemoryReport.md`。
编辑器手工步骤：`WBP_PausePanel` 里加一个 Button，变量名必须叫 `ExitButton`（文字"退出游戏"）。没加的话不影响编译，只是没有这个按钮。

退出本身是静态函数`ExitToMainMenu(worldContext)`(`UForeverTimeDilationSubsystem`的`Reset`清掉全部暂停/慢放请求+`OpenLevel(Menu)`)，死亡界面的"退出游戏"(`UForeverDeathFrameworkComponent::ExitToMenu`)调的是同一个。命令行带了配置文件启动的进程不回菜单，这里直接退出程序(`UForeverModSubsystem::QuitCommandLineSession`，见`Mod/ForeverModSubsystem.md`"命令行配置文件")。

## 状态文本
可选`StatusText`(BindWidgetOptional)：打开期间每帧写，一行一项(2026-12-11)：先"现金""存款""国债""股票"四行(玩家扮演的市民自己的资产，单位元，`Society::AccountOf`，股票按当前股价折算)，再"清醒度：xx%"(特例，不和service挂钩)，然后每个服务大类一行"<显示名>：xx%"(`Society::GetServiceCategories`，按大类id排序，显示名由service mod的`statusName`声明，百分数取`Society::GetPlayerServicePercent`)。都取`GetPlayerCitizen()`(开车坐车时也算)，取不到的显示"--"。蓝图里加一个名为`StatusText`的TextBlock(Is Variable)。

**当前目标**(2026-11-29)：可选`GoalText`(BindWidgetOptional，`WBP_PausePanel`里名为`GoalText`的TextBlock，和`StatusText`分开放)。`OpenPanel`时`RefreshGoals`调一次`UForeverStoryFrameworkComponent::GetActiveTasks()`，把所有脚本(主线在最前)active里程碑的`goal`/`description`(`Script::GetTask()`的"目标：…/详细内容：…")写进去；没有任何目标时`GoalText`收起(Collapsed)。暂停期间世界不走，里程碑不会变，所以不每帧收集(要遍历全部脚本)。`goal`为空的里程碑不显示，所以一般只有主线(比如新手教学)写了目标的才会出现。文字可能很长，`GoalText`最好放进ScrollBox、勾Auto Wrap。
