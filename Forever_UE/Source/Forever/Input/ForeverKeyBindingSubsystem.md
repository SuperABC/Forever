# ForeverKeyBindingSubsystem

## 职责
全部键盘/鼠标单键动作的按键：移动(前后左右)、跳跃/视角切换/冲刺/载具手刹&下车/MeetOption对话选项/武器/手机/背包/地图等。
默认键写在本类的表里(`GetBindingDefinitions`，带中文名和分组，表的顺序=设置界面"操控"页的顺序)，玩家改过的存在玩家设置(`Settings/ForeverGameUserSettings.md`)里，
设置界面(`UI/Settings/SettingsWidget.md`)用`GetBindings`/`SetKey`/`ResetKey`/`ResetAllKeys`改，改完马上写盘、重建映射，不用重启。
2026-12-17之前读`Resource/Config/KeyBindings.ini`，已删。

## 关键设计
- **移动**拆成`MoveForward`/`MoveBackward`/`MoveLeft`/`MoveRight`四个单键动作，映射到`/Game/Blueprint/Player/Input/Actions/IA_Move`(步行角色和载具都绑它)，
  带和原来`IMC_Default`里WASD一样的修饰：前后`SwizzleAxis`(值放到Y轴)，后退/左移`Negate`。`IMC_Default`里键盘的移动映射(WASD、方向键)已删，只剩手柄
  (`Tools/Internal/make_settings_assets.py`)。**视角**(鼠标XY)仍在`IMC_MouseLook`里，不能改键，灵敏度和Y轴反转在玩家设置里。
- 动作(`UInputAction`)和映射(`UInputMappingContext`)都是`NewObject`出来的**运行时对象**,不对应内容浏览器里的任何`.uasset`,只能通过`GetAction(FName)`按名字取(移动键没有自己的动作，映射到`IA_Move`)。`GetKey(FName)`返回某个绑定现在生效的按键,给UI Only模式下自己处理按键的Widget用。
- **改键**(`RebuildMappings`)：`bindingContext->UnmapAll()`后按"默认键+玩家设置里的改动"整个重新`MapKey`，再让每个本地玩家的`UEnhancedInputLocalPlayerSubsystem::RequestRebuildControlMappings`。
  改回默认键时不在设置里留改动。
- 同一个物理键可以映射到多个不同的`UInputAction`而不冲突(如`Jump`和`Handbrake`都默认绑空格键,分别只在`AForeverCharacter`/`AVehicleElement`各自的`SetupPlayerInputComponent`里绑定消费)。

- `ThrowItem`(默认数字键3)：投掷物。动态Boolean Action没有Hold触发器，短按/长按由`AForeverCharacter`自己判断：`Started`记真实时间，`Tick`里按住超过`longPressThreshold`就弹出选择列表(长按)，没到就松开算短按切换(松开才触发，有一点延迟)。
- `ShowCursor`(默认左Alt，2026-12-14)：按住显示鼠标、松开恢复，兜底防止鼠标被吞，绑在`AForeverPlayerController`上(`BeginShowCursor`/`EndShowCursor`)。
- `Identify`(默认鼠标中键)：识别模式，按住进入、松开退出，绑在`AForeverPlayerController`上，见`Player/ForeverIdentifyComponent.md`。

## 依赖关系
- 依赖:`Settings/ForeverGameUserSettings`(键位改动)、`IA_Move`资产(移动键)。
- 被谁依赖:
  - `AForeverCharacter::SetupPlayerInputComponent`(`Jump`/`ToggleView`/`Sprint`/`MeetOptionUp`/`MeetOptionDown`/`MeetOptionSelect`/`FireWeapon`/`ReloadWeapon`/`SwitchWeapon1`/`SwitchWeapon2`/`AimWeapon`/`ThrowItem`)。
  - `AForeverPlayerController::BeginPlay`/`SetupInputComponent`(整份`GetBindingContext()`常驻加入Enhanced Input子系统;`TogglePhone`/`ToggleInventory`/`ToggleMap`/`TogglePause`/`ToggleDialogHistory`(H，2026-12-13)/`ShowCursor`(左Alt)绑定,见`Player/ForeverPlayerController.md`)。`ClosePanel`(默认Esc)是所有可关闭界面共用的返回/关闭键，由界面栈在UI Only模式下按当前绑定匹配。
  - `UPausePanelWidget::NativeOnKeyDown`(用`GetKey("TogglePause")`取配置后的实际按键——UI Only模式下Enhanced Input不触发,只能自己比对按键)。
  - `UDialogHistoryWidget::NativeOnKeyDown`(同上用`GetKey("ToggleDialogHistory")`；搜索框有焦点时不算，免得输入h关掉面板)。
  - `AVehicleElement::SetupPlayerInputComponent`(`Handbrake`/`ExitVehicle`/`VehiclePrimary`/`VehicleSecondary`/`ThrottleUp`/`ThrottleDown`/`FreeLook`/`MeetOption*`)：所有载具的按键只在这里绑一次，转成 `ControlXxx` 事件，见 `Element/VehicleElement.md`"统一操控"。车/船/飞机/mod 蓝图都不再自己绑键。
- Mod可扩展点:"可绑定动作"注册表(`GetBindingDefinitions()`)是硬编码在本类里的静态列表,新增数字按键动作时在这里加一条`{名字, 默认键}`即可,不需要改配置文件解析逻辑。

## 载具动作

都绑在`AVehicleElement`上(2026-12-10统一)，每个动作对应一个可重写的操控事件，具体载具决定用不用：

- `ThrottleUp`/`ThrottleDown`：默认`MouseScrollUp/MouseScrollDown`，和`MeetOptionUp/Down`共用滚轮键。绑`Triggered`(连续滚动每帧都触发；`Started`只有第一格生效)，转成`ControlWheel(±1)`。飞机用来增减动力。
- `FreeLook`(默认C)：转成`ControlFreeLook`。飞机用来自由环视(按住时视角不自动回正)。
- `VehiclePrimary`/`VehicleSecondary`(默认鼠标左键/右键)：转成`ControlPrimary`/`ControlSecondary`，默认什么都不做。和步行角色的`FireWeapon`/`AimWeapon`共用鼠标键，各自只在自己的Pawn上绑。
