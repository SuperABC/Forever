# CoreGuard.h / CoreGuard.cpp

## 职责

Core/mod抛出的C++异常在UE这一层的"会话边界"：保证异常不会穿出Forever模块进到UE引擎的栈帧里，并且在接住之后把这一局
干净地结束——回到菜单，把原因显示出来。异常体系本身（三类异常、`ErrorScope`、`ErrorReport`）见
`Source/Dependence/common/error.md`。

## 关键设计

### 为什么必须在Forever模块里接住

UE引擎自己的代码编译时没开异常。异常一旦穿进引擎的栈帧，那些栈帧的清理代码不会执行（锁不释放、计数不回退），引擎状态就坏了；
在编辑器里是整个编辑器崩。所以每个"引擎直接调进来、里面会调Core"的函数，都要在自己的函数体里把异常接住。

### 接住之后：这一局结束

Core里大量用裸`new`/`delete`，异常从中间抛出时世界停在半更新状态（比如账本记了一半），不能再Tick。所以：

1. `FailSession`把这一局标记为失败（只有第一次生效），打一条Error日志（类别`LogForeverGuard`，内容是
   `ErrorReport::ToText()`：类别、消息、抛出位置、当时在哪个阶段/mod/文件）。
2. 之后所有`CoreGuard::Run`/`CORE_GUARD_BEGIN`看到失败标记直接跳过，不再碰世界。
3. 回到游戏线程后（`AsyncTask(GameThread)`，所以线程池里接到的异常也走这条路）：撤掉黑屏遮罩、取消暂停、`OpenLevel(Menu)`。
   关卡销毁时`AForeverFrameworkActor::EndPlay`照常释放Core各域、卸载mod dll。
4. 菜单的`UConfigMenuWidget::NativeConstruct`用`ConsumePendingMessage()`取走错误文字，显示在`FailureMessage`上。

命令行带了配置文件启动的进程(`UForeverModSubsystem::IsCommandLineSession`)不回菜单：第3步撤完黑屏后改成取走错误文字，`UForeverModSubsystem::QuitCommandLineSession`弹框显示(`-unattended`时不弹)、以退出码1退出程序。见`Mod/ForeverModSubsystem.md`"命令行配置文件"。

想要"跳过这一步继续玩"，不能靠这一层：要在更靠里的地方用`GuardData`接（一条脚本指令、一个里程碑的触发条件），见`error.md`。

### 入口

- `CoreGuard::Run` / `CORE_GUARD_BEGIN("Class::Func")`…`CORE_GUARD_END`：项目内部会调Core的代码。可以嵌套，里层遇到异常
  原样往外抛，交给最近的边界 guard 或最外层，避免外层带着半更新状态继续跑。`CORE_GUARD_END`就是它的结束宏；也用于把
  返回`void`或直接在保护段里`return`的函数整体包起来。
- `CoreGuard::RunBoundary` / `CORE_BOUNDARY_GUARD_BEGIN`…`CORE_BOUNDARY_GUARD_END`：**引擎、蓝图或别的模块直接调回项目的
  入口**用。最顶层被回调时直接接住；在`RunEngineCall`包着的引擎调用里被同步回调时，即使`GuardDepth>1`也在这里接住，
  不让异常穿过引擎帧。若是项目代码自己嵌套调用（不在引擎调用里），仍原样上抛，不提前吞错。
- `CoreGuard::RunEngineCall`：包住可能同步回调项目的引擎API（`Possess`、会触发蓝图`BeginPlay`的`SpawnActor`等）。它用线程
  局部的`EngineCallDepth`标记“当前在引擎调用里”。回调边界接住原异常并返回引擎后，如果这一局已失败，引擎调用回到项目栈
  时抛`FSessionAbort`；它是只在项目栈里传递的中止信号，外层guard收到后直接停手，不重复记日志。
- `CoreGuard::RunAlways`：这一局已经失败也照样跑。收尾函数用（`EndPlay`、`NativeDestruct`）。
- 父类调用（`Super::Tick`、`Super::BeginPlay`……）放在保护**外面**：引擎要求它们必须被调到。

### 现在包了哪些地方

- `AForeverFrameworkActor`的`BeginPlay`、`Tick`（`CORE_GUARD_BEGIN/END`）；`EndPlay`用`CoreGuard::RunAlways`。世界生成的各个阶段、时间步进、跳时间都在`Tick`里。
- 引擎每帧直接回调的入口：`ACitizenController`/`AVehicleCommandController`的`Tick`；`ABoatElement`/`ABuildingElement`/`ACitizenElement`/`ADoorElement`/`AVehicleElement`的`Tick`；
  `AForeverCharacter`的`Tick`和`UForeverIdentifyComponent`/`UForeverThrowableComponent`/`UForeverWeaponComponent`/`UForeverWeaponVisualComponent`的`TickComponent`；
  `UForeverAssetFrameworkComponent`/`UForeverBuildingFrameworkComponent`/`UForeverDeathFrameworkComponent`/`UForeverDoorFrameworkComponent`/`UForeverMusicFrameworkComponent`/
  `UForeverPopulaceFrameworkComponent`/`UForeverPropFrameworkComponent`/`UForeverTerrainFrameworkComponent`/`UForeverTrafficFrameworkComponent`/
  `UForeverTrafficLightFrameworkComponent`/`UForeverWaterFrameworkComponent`的`TickComponent`。
- `UForeverStoryFrameworkComponent`的大部分入口（各类广播、`Apply*`、对话框/计时器/系统变量）：脚本事件的总入口，UI点选项、输入、触发盒最终都从这里进脚本。
  简单的取值/状态helper（如`SetActorLocal`、`BeginPlay`、`StopVoice`）没有包。
- Widget里会调Core/mod的入口：`UMapWidget`的`NativeTick`/`WarmUp`/几个点击和鼠标回调；`UPausePanelWidget`的`NativeTick`/`RefreshGoals`；`UDeathWidget`的两个按钮回调；
  `UPhoneWidget`和`UPuzzleWidget`的全部/大部分`void`入口（它们每帧直接跑mod的界面代码，如`NativeTick`、`NativeConstruct`/`NativeDestruct`、`TogglePhone`/`OpenPhone`/`ClosePhone`、
  `StartPuzzle`/`EndPuzzle`/`AbortPuzzle`/`CancelPuzzle`）。
- 线程池里的行人寻路任务（`UForeverPopulaceFrameworkComponent`里的`CoreGuard::Run("pathfinding task", ...)`）。
- 菜单里的几个操作不走"这一局结束"，而是用函数级try块把异常变成一条错误提示：`UForeverSaveSubsystem::SaveToFile`/
  `RequestLoad`、`UForeverConfigBridgeSubsystem::StartGame`（`ValidateAndStartGame`和`StartGameWithCommandLineConfig`都调它）/`SaveConfigWithDialog`/`LoadConfigWithDialog`。
- 引擎回调入口改用边界guard：`AForeverCharacter`/`ACitizenElement`/`AVehicleElement`的`PossessedBy`/`UnPossessed`，
  `AForeverPlayerController`的`OnPossess`/`Tick`，`UInventoryWidget`/`UShopWidget`/`UDialogHistoryWidget`/`UMapWidget`的
  操作入口，`UForeverPlacementComponent`的摆放/拾取入口，`UForeverSplashFrameworkComponent`/`UForeverWeatherFrameworkComponent`
  的`TickComponent`，以及`ForeverZoneFrameworkComponent`、`BuildingElement`、`AssetElement`、`CitizenElement`、`DoorElement`、
  `VehicleElement`的重叠回调。`UForeverChangeLibrary`和`UModWidget`的蓝图入口也由`RunBoundary`保护。
- 会同步回调项目的引擎调用由`CoreGuard::RunEngineCall`包住：现有的`Possess`调用、`ModProp::SpawnActor`和脚本
  `spawn_actor`的`SpawnActorDeferred`/`FinishSpawning`。外层guard收到`FSessionAbort`后立即退出，不继续执行半更新逻辑。

### 新写入口时

**新写一个引擎或蓝图直接调用的函数、里面又调了可能抛异常的Core接口（脚本、表达式、layout、mod）时，要自己加
`CORE_BOUNDARY_GUARD_BEGIN`/`CORE_BOUNDARY_GUARD_END`（或在函数里用`CoreGuard::RunBoundary`）。** 如果它在项目代码里又被
另一条项目调用链直接调用，边界宏在非引擎嵌套时仍会原样上抛。项目代码若调用可能同步回调项目的引擎API，要包
`CoreGuard::RunEngineCall`；否则回调边界只能保证不穿引擎帧，不能保证外层当前调用立即停手。`UForeverRippleFrameworkComponent`
只碰渲染和材质，不依赖Core，不需要为了这条规则加守卫。

### 接不住的

空指针解引用、除零、栈溢出不是C++异常，这套东西接不住，也不打算接。

### 静态量

失败标记、待显示的文字、指向本局`AForeverFrameworkActor`的弱引用是模块级静态量，活得比关卡久——所以只存文字和弱引用，
不存任何Core/mod指针（`AGENTS.md`"mod dll的生命周期"）。

## 依赖关系

- 依赖：`common/error.h`、`UFadeSubsystem::Dismiss`、`GameplayStatics::OpenLevel`/`SetGamePaused`、`AForeverFrameworkActor`（取`GetWorld`）、`UForeverModSubsystem`（命令行会话退出）。
- 被谁依赖：上面"现在包了哪些地方"列的所有文件；`UConfigMenuWidget`（显示错误文字）。
