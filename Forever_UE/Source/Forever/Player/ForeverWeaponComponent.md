# ForeverWeaponComponent

## 职责

挂在`AForeverCharacter`上的武器组件，玩家角色与任何被`ChangeControlChange`切换过去操控的citizen共用同一基类，因此都天然带一份。负责手上这把武器的开火判定与分派、弹药/换弹、后坐力、HUD显示；瞄准、肩膀槽位、模型摆放不在本组件(`ForeverCharacter`/`ForeverWeaponVisualComponent`)。

## 关键设计

### 开火路径
**`FireHitscan`**：`Fire()`通过瞄准/冷却/弹药闸门后，对每颗弹丸(`pelletCount`)从**摄像机位置**打一条`LineTraceSingleByChannel(ECC_Pawn)`射线，方向在`baseSpread`圆锥内随机；先把所有弹丸的结果算好(只读场景)，再逐颗交给`UForeverStoryFrameworkComponent::NotifyWeaponFire`，变成`weapon_fire`事件发给**这把武器自己的脚本**。`FWeaponFireInfo`：`shooter`=开火市民姓名，`sufferer`只填被打中的**活着的**`ACitizenElement`姓名，`part`=`FForeverDamage::ClassifyPart`，`distance`=摄像机到命中点，`pellet`=这一发第几颗(从0)，`asset`=`GetActiveWeaponWorldLocation`(没有模型退回角色位置)，`fire`=`GetActiveMuzzleWorldLocation`(没有模型退回摄像机位置)，`hit`=交点(没打中为射程终点)，`normal`=命中面法线(没打中朝上)，`direction`=枪口→命中点的单位方向(命中点几乎贴着枪口时退回摄像机射线方向)。伤害/击杀、枪口特效都由脚本里的Change完成，UE层不再按命中结果直接扣血或放特效。
**UE层在Hitscan里直接做的通用规则**：打中窗就调用窗组件打碎(`ForeverWindowFrameworkComponent`)，射线经过水面时由碰水组件另算交点出水花；两者都只对`Hitscan`生效(见`WeaponMod::fireMode`)。每颗弹丸的`weapon_fire`事件后都检查当前武器是否仍是同一把(脚本里的Change可能换枪/销毁)。
**`Launch`**：流程和Hitscan完全一样(同一条射线用于算瞄准点并逐颗发`weapon_fire`)，但主程序不把它当子弹结算——不打碎窗、不出水面水花，伤害由脚本生成并飞出的弹体自己结算。
**`Custom`**(相机等)：`FireCustom()`现场构造`RequestImplement`并注入截屏handler，调`Weapon::FireCustom(&request)`→`WeaponMod::OnFire`，mod自己通过`request`向Core发请求。之后也发一次`weapon_fire`(命中对象/部位为空，`hit`=镜头正前方`maxRange`处，方向=镜头朝向)，让脚本能知道开过火。

### 为什么`WeaponMod`里没有`Fire()`/`ApplyRecoil()`
`WeaponMod`只留纯数据字段(`maxRange`/`baseSpread`/`fireRate`/`magazineCapacity`/`reloadDuration`等，没有伤害)，真正的开火判定/相机取值/碰撞查询都放在这个UE侧组件里——避免发明一套"Dependence层声明、Forever层实现"的跨层虚方法签名。唯一例外是`OnFire(RequestHandle*)`：`Custom`开火方式的武器(相机)开火后回调，mod只能通过`RequestHandle`向Core发请求，不碰UE类型。

### 命中判定用`ECC_Pawn`，不是`ECC_Visibility`
这个项目的`Pawn`碰撞预设对`Visibility`通道是`Ignore`(见`CONVENTIONS.md`第11节)，用`ECC_Visibility`做射线检测会打墙正常、打citizen直接穿过去。`FireHitscan`用`ECC_Pawn`通道，`BlockAll`/`BlockAllDynamic`对未覆盖通道默认Block(挡墙)，`Pawn`预设对`Pawn`通道也是默认Block(挡citizen)，两者都正常命中。开火射线忽略开火者自己。

### 必须瞄准中才能开火
`Fire()`最前面(比冷却/弹药检查更早)判断`if (!currentWeapon || bReloading)`以及`if (!character || !character->IsAiming()) return;`——不瞄准时按开火键完全是空操作，不消耗弹药、不触发冷却、不打印任何消息。全自动武器持续按住开火键但未瞄准时，`TickComponent()`每帧调`Fire()`都会在这里直接返回，一旦开始瞄准会立刻恢复开火。

### 按住左键连续开火
`StartFire()`先把`bWantsToFire`置真并立刻`Fire()`一次(仍受`fireRate`冷却)，`StopFire()`清标记；`TickComponent()`在标记为真且`Weapon::IsFullAuto()`时持续调`Fire()`。Basic 的武器里只有步枪`fullAuto=true`，手枪/霰弹枪/狙击枪/相机为false(由各自的`WeaponMod`决定，mod可设)。弹药数、准星、换弹进度由各武器的HUD界面蓝图显示。

### 换弹
`Reload()`检查有武器、不在换弹中、`Weapon::UsesAmmo()`、弹匣未满后启动计时(`reloadDuration`)，备弹检查/扣减放在计时结束的`TickComponent()`里。无论弹匣里剩多少发，一次换弹都按`WeaponMod::GetAmmoType()`扣除**整个弹匣容量**的备弹(`Player::ConsumeByType`)，不是"补齐差额"；备弹不够就不扣减、不填满，`currentAmmo`保持原值。`!UsesAmmo()`的武器`Reload()`直接返回，HUD的`GetMagazineCapacity()==0`。
- 弹匣余量跟着肩膀上的`Asset`走：`Asset::magazineAmmo`(-1=没用过，装备给满)；`ActivateShoulderWeapon`装备后`SetSourceSlot(slot)`并按Asset记着的余量`SetCurrentAmmo`；开火扣弹、换弹完成、`SetCurrentAmmo`都调`SyncAmmoToAsset()`把`currentAmmo`写回槽位上的Asset(只存槽位、写回时现取Asset，不缓存指针)。所以切肩膀/拖走再装上不会重新满弹匣；`EquipWeapon`返回bool表示是否装备成功。

### 武器装备：肩膀Asset与“活的”WeaponMod分开维护
`EquipWeapon(weaponId)`从Core的`Player::FindWeapon(weaponId)`取那把**由Player常驻持有**的`Weapon`(含它的脚本；`Weapon`不随装备增删)，找不到id/未在`config.json`的`weapon_mods`启用时返回false、静默保留当前武器不变。`ClearWeapon()`只把本组件的`currentWeapon`置空、关闭HUD、清`currentAmmo/sourceSlot`等状态，**不销毁**`Weapon`或任何脚本。`HasWeapon()`供`AForeverCharacter::StartAim()`判断能不能瞄准。肩膀槽位上的`Asset`本体由`AForeverCharacter`/`Player`管理，见`ForeverCharacter.md`。

### 后坐力
`WeaponMod`的`recoilPitchMin/Max`/`recoilYawMin/Max`(度)每次开火各自在自己区间内独立取随机值，`recoilPitchMin/Max`都是正数保证垂直方向只往上踢。`ApplyRecoil()`直接改`Controller->GetControlRotation()`的Pitch/Yaw再`SetControlRotation`回去，不用`AddControllerPitchInput/AddControllerYawInput`(会被输入缩放)。故意不做自动回正/衰减——连发时准心会持续走偏，直到玩家自己拉回。单发/连发走同一个`Fire()`，每次命中后坐力只踢一次(下一发的朝向)。Basic 里手枪的后坐力比步枪大，具体数值由各`WeaponMod`决定。

### 与投掷物互斥
同一时刻手上要么是肩上的武器、要么是投掷物(见`ForeverThrowableComponent.md`)：激活投掷物会`ClearWeapon()`，按1/2切回武器会让投掷物退出激活。投掷物激活期间`StartFireWeapon`不会走本组件的`StartFire`。

### 死亡处理
`Citizen`/`Player`(Core)有`health`/`maxHealth`+`TakeDamage`/`Heal`/`IsDead()`；`IsDead()`由独立字段`isDead`决定，`npc_revive`可以复活。武器命中后的伤害结算在脚本的`single_damage`/`area_damage`里，走`FForeverDamage::DamageCitizen`：非致死广播`citizen_injured`，致死后结算、广播`citizen_decease`，再由`UForeverDeathFrameworkComponent::HandlePlayerDeath`(玩家操控的市民)/`UForeverPopulaceFrameworkComponent::HandleCitizenKilled`(其他市民尸体)处理，见`ForeverDamage.md`与`Framework/ForeverPopulaceFrameworkComponent.md`"尸体"。自然死亡/离城等走`HandleCitizenDeath`销毁Actor。`Player::TakeDamage`目前没有调用方，为将来NPC向玩家开火预留。

### 瞄准
实现在`AForeverCharacter`，不在本组件里。不新建相机，直接在`cameraBoom`(`USpringArmComponent`)上插值`SocketOffset`/`TargetArmLength`，并插值瞄准FOV(`WeaponMod::aimFov`，狙击枪20度)；`Fire()`读`character->IsFirstPerson() ? GetFirstPersonCamera() : GetFollowCamera()`的实时位置做开火起点，动的是父级`cameraBoom`，`GetComponentLocation()`自动取到瞄准后的新位置。准心、弹药和换弹进度在各武器的HUD界面蓝图(`WeaponMod::hudWidgetPath`，见`UI/WeaponHudWidget.md`)，不在`AForeverHUD`里。完整设计见`ForeverCharacter.md`"瞄准"一节。

## HUD

- `EquipWeapon`先`CloseHud()`关掉上一把的HUD，再按`Weapon::GetHudWidgetPath()`(`WeaponMod::hudWidgetPath`)用`UModWidgetLibrary::LoadWidgetClass`加载类，存在`hudClass`；不是`UWeaponHudWidget`子类会打警告但仍显示。`ClearWeapon`/`EndPlay`关掉并清空。
- 显示/关闭集中在`UpdateHud()`：有武器、有HUD类、拥有者正被玩家操控(`IsPlayerControlled`)就经拥有者的`AForeverPlayerController::ShowModWidget(拥有者Pawn, hudClass, /*bModal=*/false, 武器脚本的稳定键)`显示(HUD里的`$$self`=武器脚本)，否则`CloseHud()`(用界面自己的`GetOwningPlayer`找控制器、`CloseModWidget`)。`TickComponent`每帧调它，所以上车、换人(不再被操控)、下车回来都不用另外挂钩子。界面只记弱引用`hudWidget`，归控制器管。
- `Fire()`通过公共闸门、扣完弹药后，分派到射线/截屏之前，调一次HUD的开火回调`UWeaponHudWidget::OnFire()`(基类空实现，蓝图重写；相机用它在这一帧隐藏手上的模型、快门闪白)。
- 给HUD读的数：`GetCurrentAmmo`、`GetMagazineCapacity`、`GetReserveAmmo`(`Player::CountByType(ammoType)`，不用弹药的为0)、`IsReloading`、`GetReloadProgress`(按`reloadEndTime`和换弹时长算0~1)。蓝图侧接口见`UI/WeaponHudWidget.md`。

## 开火方式分派(`FireMode`)与不用弹药的武器
`Fire()`只做公共闸门(有武器/没在换弹/正在瞄准/冷却)，之后若`Weapon::UsesAmmo()`才检查并扣`currentAmmo`，然后按`Weapon::GetFireMode()`分派：`Hitscan`和`Launch`都走`FireHitscan()`(见上"开火路径")；`Custom`走`FireCustom()`。相机发`"screen capture"`请求，用`FScreenshotRequest`存到截屏文件夹(每次拍照现读玩家设置`UForeverGameUserSettings::GetScreenshotFolder()`，没设置是`UForeverGameUserSettings::GetDefaultScreenshotFolder()`默认`<项目Saved>/Photos/`)。截屏卡顿优化：引擎默认在游戏线程同步压PNG，所以`FireCustom`订阅一次性的`UGameViewportClient::OnScreenshotCaptured`接管——引擎只做GPU回读，拿到像素后PNG压缩+写盘丢到线程池；装备`Custom`武器时(`EquipWeapon`)用1x1图预热ImageWrapper；第一次GPU回读的初始化由`WarmUpScreenshot`趁加载界面预热掉(`AForeverFrameworkActor`的"预热截屏"阶段)。截图读的是视口渲染结果，UMG(Slate，包括武器HUD/相机取景框)本来就不在里面，不用另外隐藏界面。

## 已知坑(避免重踩)
- 碰撞检测必须用`ECC_Pawn`，不能用`ECC_Visibility`，见上"命中判定"一节及`CONVENTIONS.md`第11节。
- 任何"有mesh用mesh位置，没mesh退化成角色位置"的分支，要确认两条分支应用了同一套偏移/变换。
- 若武器/瞄准等功能挂在默认关闭Tick的`AForeverCharacter`子类(如`ACitizenElement`)上失效，优先检查该子类自己的`Tick()`覆写是否在条件满足时又把Tick关掉了，而不是只看`PossessedBy`有没有打开Tick——见`CONVENTIONS.md`第11节。

## 资产状态
`weapon_*`(`Source/Basic/player/weapon_*.h/.cpp`)的`assetPath`指向自制的静态网格`/Game/Asset/Weapon/Mesh/SM_Weapon_Pistol`/`Rifle`/`Shotgun`/`Sniper`/`Camera`(真实尺寸，`modelScale=1`)，由`UForeverWeaponVisualComponent`加载显示。

## 依赖关系
- 依赖：`Source/Core/player/weapon.h`(`Weapon`，封装`Source/Dependence/player/weapon_mod.h`/`weapon_factory.h`的`WeaponMod`/`WeaponFactory`，见`weapon.md`)、`Source/Core/common/registry.h`(`Registry::Get().GetWeaponFactory()`)、`Source/Core/populace/citizen.h`(`TakeDamage`/`IsDead`)、`Source/Core/player/player.h`(`FindWeapon`/`ConsumeByType`/`CountByType`)、`Source/Forever/Player/ForeverCharacter.h`(相机/`IsFirstPerson()`/`IsAiming()`)、`Source/Forever/Element/CitizenElement.h`(`GetCitizen()`反查命中目标)、`Source/Forever/Player/ForeverDamage.h`(`ClassifyPart`)、`Source/Forever/Player/ForeverWeaponVisualComponent.h`(枪口/模型位置)、`Source/Forever/Framework/ForeverStoryFrameworkComponent.h`(`NotifyWeaponFire`)、`Source/Forever/Framework/ForeverWindowFrameworkComponent.h`/`ForeverSplashFrameworkComponent.h`(Hitscan的窗/水面规则)、`Source/Forever/Player/ForeverPlayerController.h`(`ShowModWidget`)、`Source/Forever/UI/WeaponHudWidget.h`。
- 被谁依赖：`AForeverCharacter`(`CreateDefaultSubobject`+`StartFireWeapon`/`StopFireWeapon`/`ReloadWeapon`/`ActivateShoulderWeapon`转发)。
