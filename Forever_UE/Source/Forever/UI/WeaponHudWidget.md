# WeaponHudWidget.h / WeaponHudWidget.cpp

## 职责

`UWeaponHudWidget`(2026-12-11)：武器HUD界面蓝图的父类，继承`UModWidget`。武器mod在`WeaponMod::hudWidgetPath`里填这样一个蓝图，玩家操控的角色装备这把武器时显示，卸下、切换武器、上车、换人时关掉。准星、弹药数、换弹进度条怎么画全在蓝图里，这个类只提供读数。

## 关键设计

- **只读接口**(都是`BlueprintPure`，所有者=`GetOwnerActor()`=拿着武器的`AForeverCharacter`，所有者没了都返回0/false)：
  - `IsAiming()`：正在用武器瞄准(按住右键)，投掷物瞄准不算；
  - `GetCurrentAmmo()`、`GetMagazineCapacity()`(0=不用弹药，相机)、`GetReserveAmmo()`(背包里这把武器的备弹，按`ammoType`数)；
  - `IsReloading()`、`GetReloadProgress()`(0~1)。
- **读武器脚本的变量**(2026-12-15)：HUD里的`$$self`(`EvaluateNumber`等、`ApplyChange`，见`UI/ModWidget.md`)是这把武器自己的脚本。拿枪的角色没有所属脚本，所以由`UForeverWeaponComponent::UpdateHud`把武器脚本的键传给`ShowModWidget`；武器没有脚本时`$$self`为空。
- **开火回调`OnFire()`**(`BlueprintImplementableEvent`，基类空实现)：`UForeverWeaponComponent::Fire()`通过瞄准/冷却/弹药检查后、射线或截屏之前调一次(霰弹枪一次开火多颗弹丸也只一次)，在同一帧的游戏线程里，所以蓝图在这里改画面能赶上这一帧的渲染和截图。蓝图按需重写。
- **蓝图自己拉数据**：同载具HUD(`WBP_TankHud`)，在Tick里调上面的函数更新控件，不做数据绑定。
- **谁来开关**：`UForeverWeaponComponent`(见`Player/ForeverWeaponComponent.md`"HUD")。装备时按路径加载类(`UModWidgetLibrary::LoadWidgetClass`)，每帧看"有武器且角色正被玩家操控"决定显示还是关掉，经`AForeverPlayerController::ShowModWidget`/`CloseModWidget`，所有者是角色、非独占(不碰输入)。路径对应的蓝图不是`UWeaponHudWidget`子类时照样显示，只打一条Warning(读数函数用不了)。
- **准星不再由`AForeverHUD`画**：原来的固定白十字删了，没配HUD的武器瞄准时没有准星。
- **现有的HUD**：Basic五把(`/Game/Blueprint/UI/Weapon/WBP_{Pistol,Rifle,Shotgun,Sniper,Camera}Hud`)由`Forever_UE/Tools/Internal/make_weapon_huds.py`生成；Sample mod的火箭筒(`/Sample/RPG7/UI/WBP_RpgHud`)由`Forever_Mod/Sample/UE/Sample/Scripts/make_rpg_hud.py`生成(复用前者)。布局约定：弹药文字在右上角(右下角是手机)，换弹进度条在屏幕中心下方，准星层铺满屏幕、只在瞄准时显示。
- **相机HUD重写`OnFire`**(2026-12-11)：瞄准时相机模型正常显示，**开火那一帧隐藏手上的相机模型**(照片里没有它)，并让屏幕全白再渐隐(快门闪白)。
  - 找手上那件：手上的武器是挂在角色根组件上的独立Actor，背着的挂在骨骼上(`ForeverWeaponVisualComponent`)，所以遍历`GetAttachedActors`，挂接父组件是根组件的那件`SetActorHiddenInGame(true)`。武器Actor的Actor级隐藏别处不用，不会冲突。
  - 恢复：`OnFire`把`HideFrames`设成2，Tick每帧减1，减到0那一帧把挂着的全部取消隐藏；界面关掉(Destruct，切武器、上车)时也全部取消隐藏。截屏读的是开火那一帧的画面，场景在界面Tick之前就提交渲染了，所以同一帧恢复本来也拍不到，2帧是留余量，相机只消失1~2帧。
  - 快门闪白：根画布最上层一个铺满屏幕的纯白`Flash`(不挡鼠标)，`OnFire`把`FlashAlpha`设成1，Tick里按`InDeltaTime/0.5秒`线性减到0并`SetRenderOpacity`。它是UMG，不会进照片；只盖住HUD这一层，层级更高的界面(手机等)在它上面。帧数和时长在`make_weapon_huds.py`顶部(`HIDE_FRAMES`、`FLASH_SECONDS`)。
- **狙击放大不在这里**：视野由`WeaponMod::aimFov`驱动，`AForeverCharacter`的瞄准插值里改两个相机的FOV并按比例放慢转视角(`Player/ForeverCharacter.md`)，HUD只画瞄准镜。
- 新增类，`UModWidget`的已有接口没变，按`CONVENTIONS.md`不升`FOREVER_BLUEPRINT_VERSION`。

## 依赖关系

- 依赖：`UI/ModWidget.h`、`Player/ForeverCharacter.h`、`Player/ForeverWeaponComponent.h`。
- 被谁依赖：`UForeverWeaponComponent`(显示/关闭)；武器HUD蓝图(父类)。
