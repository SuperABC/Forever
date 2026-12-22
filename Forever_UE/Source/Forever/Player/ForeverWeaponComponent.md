# ForeverWeaponComponent

## 职责
挂在`AForeverCharacter`上的武器组件,玩家角色与任何被`ChangeControlChange`切换过去操控的citizen共用同一基类,因此都天然带一份。负责开火判定/伤害/换弹/切枪/瞄准这条核心链路。

## 已实现范围
核心武器机制:`WeaponMod`/`WeaponFactory`+`Player`/`Citizen`的生命值字段+hitscan开火/伤害/击杀+换弹夹(扣减Player背包里的真实备弹)+数字键切枪+瞄准+后坐力,命中citizen致死会广播一次`CitizenDeceaseEvent`。

**未做**:通缉值(`ChangeWantedChange`)、警察`JobMod`、反抗小游戏——这些需要先有一个"把任意运行时Event广播给剧情脚本匹配"的通用机制(目前只有`BroadcastGameStart`这一个特化入口)和一个警察`JobMod`,工作量明显大于武器本身,留待后续单独实现。

## 关键设计

### 高频/低频两条路径
**开火路径**(2026-11-17改)：`Fire()`通过瞄准/冷却/弹药闸门后，`FireHitscan`对每颗弹丸打一条`LineTraceSingleByChannel`射线，把结果(`hit`/`normal`/`sufferer`/`part`/`distance`/`fire`/`asset`/`direction`)交给`UForeverStoryFrameworkComponent::NotifyWeaponFire`，变成`weapon_fire`事件发给`Weapon`自己的脚本；特效和伤害都由脚本里的`spawn_effect`/`single_damage`完成，UE层不再直接扣血、不再放特效。唯一的例外是窗(2026-12-22)：射线打中窗就把它打碎，是主程序的通用规则、不经脚本(`Framework/ForeverWindowFrameworkComponent.md`)，事件照发。事件只发给这把武器的脚本，不走全城广播，开火频率下开销可接受。
**低频/叙事阈值路径**(目前只有一个):命中导致Citizen死亡时广播一次`CitizenDeceaseEvent`——这是唯一"值得让剧情系统知道"的时刻。

### 为什么不做成通用的"广播任意Event"机制
`UForeverStoryFrameworkComponent::BroadcastCitizenDecease`是单独写的方法,没有抽象出一个"把任意`Event*`广播给任意`Script*`"的通用接口:
1. 目前只有三个"构造具体Event、广播给具体脚本"的调用点(`BroadcastGameStart`/`OptionDialog`/`BroadcastCitizenDecease`),三者结构相似但每次要广播的对象集合不完全一样,案例数不够之前抽象形状大概率猜不对。
2. 通缉值→警察JobMod这条真正需要通用广播机制的链路不在当前范围内,现有需求用已有写法就能满足。

### `WeaponMod`没有`Fire()`/`ApplyRecoil()`虚方法
`WeaponMod`只留纯数据字段(`maxRange`/`baseSpread`/`fireRate`/`magazineCapacity`/`reloadDuration`等，没有伤害)，真正的开火判定/相机取值/碰撞查询都放在这个UE侧组件里——避免发明一套"Dependence层声明、Forever层实现"的跨层虚方法签名。唯一例外是`OnFire(RequestHandle*)`：`Custom`开火方式的武器(相机)开火后回调，mod只能通过`RequestHandle`向Core发请求，不碰UE类型。

### 命中判定用`ECC_Pawn`,不是`ECC_Visibility`
这个项目的`Pawn`碰撞预设对`Visibility`通道是`Ignore`(见`CONVENTIONS.md`第11节),用`ECC_Visibility`做射线检测会打墙正常、打citizen直接穿过去。`Fire()`用`ECC_Pawn`通道,`BlockAll`/`BlockAllDynamic`对未覆盖通道默认Block(挡墙),`Pawn`预设对`Pawn`通道也是默认Block(挡citizen),两者都正常命中。
射线打到什么都发事件(墙/地面/市民/没打中，没打中`hit`取射程终点)。`sufferer`只填打中的**活着的**`ACitizenElement`的姓名，`part`按命中点相对高度粗分(`FForeverDamage::ClassifyPart`)。是否放特效、是否扣血由脚本的`condition`决定。

### 开火：每颗弹丸一条射线、一个事件
- `FireHitscan`：起点是摄像机位置(保证"看哪打哪")，`pelletCount`颗弹丸各在`baseSpread`圆锥内随机方向打一条射线，先把所有弹丸的结果都算好(只读场景)，再依次发事件(事件里的Change可能让市民死亡、换枪，每发之前核对武器还在)。
- `ApplyRecoil`一次开火只踢一次(下一发的朝向)。`fire`取`GetActiveMuzzleWorldLocation`(没有模型退回摄像机位置)，`asset`取`GetActiveWeaponWorldLocation`(武器模型位置，没有退回角色位置)。
- 没有飞行弹道/曳光线，枪口到命中点的光线以后由脚本放特效Change实现。

命中点特效不再由C++放：`Resource/Story/weapon_*.script`每次开火在`hit`处`spawn_effect`枪击特效蓝图(`/Game/Asset/Effects/Weapon/BP_BulletImpact`)，打墙/地面/市民都放。目前没有枪口火光的真实VFX资产。

### 武器模型和摆放：交给ForeverWeaponVisualComponent
这个组件不生成/挂载武器模型：模型的生成、背在背后、瞄准时举到枪口位置都在`UForeverWeaponVisualComponent`，见`ForeverWeaponVisualComponent.md`。`WeaponMod::attachOffsetX/Y/Z`的含义是"瞄准时枪口摆放的位置"(角色本地，X前/Y右/Z上，cm)。开火判定仍然只读摄像机，不受模型影响。

### 武器装备:肩膀Asset与"活的"WeaponMod副本分开维护
`EquipWeapon(weaponId)`按`WeaponFactory`注册的id构造一份`Weapon`(Core层wrapper,`Source/Core/player/weapon.h`),找不到该id或未在`config.json`的`weapon_mods`数组启用时静默保留当前武器不变。`ClearWeapon()`销毁mesh+`Weapon`实例但不装备新的,供`AForeverCharacter::ActivateShoulderWeapon()`在"切到的肩膀是空的"时调用。`HasWeapon()`供`AForeverCharacter::StartAim()`判断能不能瞄准。这一层只负责"手上激活的是哪把武器及其开火/弹药状态",肩膀槽位上的Asset本体由`AForeverCharacter`/`Player`管理,见`ForeverCharacter.md`。

### 死亡处理
`Citizen`/`Player`(Core)有`health`/`maxHealth`+`TakeDamage`/`Heal`/`IsDead()`;`IsDead()`由独立字段`isDead`决定,`npc_revive`可以复活,见`Core/populace/citizen.md`(测试:`Resource/Story/schedule_empty.script`里`self_decease`创建`mode:"real"`的4秒计时器,`self_revive`在`time_up`时复活并teleport回家)。目前没有玩家死亡后果系统(game over)。`UForeverPopulaceFrameworkComponent::HandleCitizenDeath(Citizen*)`负责`Destroy()`掉对应`ACitizenElement`(如果存在)并从`activeInstances`摘除;`TickComponent`的流式生成循环、`FindOrSpawnCitizenByName`都会跳过`IsDead()`的citizen。`Player::TakeDamage`目前没有任何调用方,为将来"citizen/警察向玩家开火"预留。

### 瞄准:复用现有cameraBoom/followCamera插值
实现在`AForeverCharacter`,不在本组件里。不新建第三个`UCameraComponent`,直接在`cameraBoom`(`USpringArmComponent`)上插值`SocketOffset`/`TargetArmLength`。子弹从瞄准相机位置发出不需要改本组件代码:`Fire()`本来就读`character->GetFollowCamera()`的实时位置做开火起点,`followCamera`本身没动,动的是父级`cameraBoom`,`GetComponentLocation()`自动取到瞄准后的新位置。完整设计见`ForeverCharacter.md`"瞄准"一节。准心单独放在`AForeverHUD`类(见`ForeverHUD.md`),瞄准中才画。

### 必须瞄准中才能开火
`Fire()`最前面(比`fireRate`冷却/弹药检查更早)判断`if (!character || !character->IsAiming()) return;`——不瞄准时按开火键完全是空操作,不消耗弹药、不触发冷却、不打印任何消息。这个检查必须放在最前面,否则"没瞄准时按开火键"仍会消耗弹药/占用冷却。全自动武器持续按住开火键但未瞄准时,`TickComponent()`每帧调`Fire()`都会在这里直接返回,一旦开始瞄准会立刻恢复开火,不需要重新按键。

### 按住左键连续开火+弹药显示
`PistolWeapon`/`RifleWeapon`均为`fullAuto = true`,连发逻辑(`StartFire()`/`TickComponent()`/`fireRate`冷却)对两者通用。弹药数、准星、换弹进度由武器HUD显示(见下面"HUD")，原来左上角的`"弹药: X/Y"`调试输出2026-12-11删了。空弹匣扣扳机时什么都不打印。

### 换弹:按`ammoType`从Player背包扣减整个弹匣容量的备弹
`Reload()`检查未在换弹中且弹匣未满后启动计时(`reloadDuration`),真正的备弹检查/扣减放在计时结束时(`TickComponent`),不在按下R的瞬间就扣。无论弹匣里剩多少发,一次换弹都按`WeaponMod::GetAmmoType()`扣除整个弹匣容量的备弹(`Player::ConsumeByType`),不是"补齐差额";备弹不够就不扣减、不填满,`currentAmmo`保持原值(没有做"部分填充"这个edge case)。
- 弹匣余量跟着肩膀上的`Asset`走(2026-11-18)：`Asset::magazineAmmo`(-1=没用过，装备给满)；`ActivateShoulderWeapon`装备后`SetSourceSlot(slot)`并按Asset记着的余量`SetCurrentAmmo`；开火扣弹、换弹完成、`SetCurrentAmmo`都调`SyncAmmoToAsset()`把`currentAmmo`写回槽位上的Asset(只存槽位、写回时现取Asset，不缓存指针)。所以切肩膀/拖走再装上不会重新满弹匣；`EquipWeapon`返回bool表示是否装备成功。

### 后坐力:仿PUBG手感,无自动回正
`WeaponMod`的`recoilPitchMin/Max`/`recoilYawMin/Max`(度)每次开火各自在自己的区间内独立取随机值(不是固定角度),`recoilPitchMin/Max`都是正数保证垂直方向只会往上踢。`Fire()`开火后直接改`Controller->GetControlRotation()`的Pitch/Yaw再`SetControlRotation`回去,不用`AddControllerPitchInput`/`AddControllerYawInput`(会被`InputPitchScale`/`InputYawScale`缩放,符号不直观)。故意不做自动回正/衰减——连发时准心会持续走偏,直到玩家自己拉回,这是预期行为。单发/连发走同一个`Fire()`,后坐力逻辑无需区分。`PistolWeapon`后坐力比`RifleWeapon`轻,具体数值为目测值。

### 与投掷物互斥
同一时刻手上要么是肩上的武器、要么是投掷物(见`ForeverThrowableComponent.md`)：激活投掷物会`ClearWeapon()`，按1/2切回武器会让投掷物退出激活。投掷物激活期间`StartFireWeapon`不会走本组件的`StartFire`。

## HUD(2026-12-11)

- `EquipWeapon`先关掉上一把的HUD，再按`Weapon::GetHudWidgetPath()`(`WeaponMod::hudWidgetPath`)用`UModWidgetLibrary::LoadWidgetClass`加载类，存在`hudClass`；`ClearWeapon`/`EndPlay`关掉并清空。
- 显示/关闭集中在`UpdateHud()`：有武器、有HUD类、拥有者正被玩家操控(`IsPlayerControlled`)就经拥有者的`AForeverPlayerController::ShowModWidget(角色, 类, 非独占, 武器脚本的键)`显示(HUD里的`$$self`=武器脚本)，否则`CloseHud()`(用界面自己的`GetOwningPlayer`找控制器、`CloseModWidget`)。`TickComponent`每帧调它，所以上车、换人(不再被操控)、下车回来都不用另外挂钩子。界面只记弱引用`hudWidget`，归控制器管。
- `Fire()`通过公共闸门、扣完弹药后，分派到射线/截屏之前，调一次HUD的开火回调`UWeaponHudWidget::OnFire()`(基类空实现，蓝图重写；相机用它在这一帧隐藏手上的模型、快门闪白)。
- 给HUD读的数：`GetCurrentAmmo`、`GetMagazineCapacity`、`GetReserveAmmo`(`Player::CountByType(ammoType)`，不用弹药的为0)、`IsReloading`、`GetReloadProgress`(按`reloadEndTime`和换弹时长算0~1)。蓝图侧接口见`UI/WeaponHudWidget.md`。

## 已知坑(避免重踩)
- 碰撞检测必须用`ECC_Pawn`,不能用`ECC_Visibility`,见上"命中判定"一节及`CONVENTIONS.md`第11节。
- 任何"有mesh用mesh位置,没mesh退化成角色位置"的分支,要确认两条分支应用了同一套偏移/变换。
- 若武器/瞄准等功能挂在默认关闭Tick的`AForeverCharacter`子类(如`ACitizenElement`)上失效,优先检查该子类自己的`Tick()`覆写是否在条件满足时又把Tick关掉了,而不是只看`PossessedBy`有没有打开Tick——见`CONVENTIONS.md`第11节、memory"Citizen Tick disabled by default"。

## 资产状态
`weapon_*`(`Source/Basic/player/weapon_*.h/.cpp`)的`assetPath`指向自制的静态网格`/Game/Asset/Weapon/Mesh/SM_Weapon_Pistol`/`Rifle`/`Shotgun`/`Sniper`/`Camera`(真实尺寸，`modelScale=1`)，由`UForeverWeaponVisualComponent`加载显示。

## 依赖关系
- 依赖:`Source/Core/player/weapon.h`(`Weapon`,封装`Source/Dependence/player/weapon_mod.h`/`weapon_factory.h`的`WeaponMod`/`WeaponFactory`,见`weapon.md`)、`Source/Core/common/registry.h`(`Registry::Get().GetWeaponFactory()`)、`Source/Core/populace/citizen.h`(`TakeDamage`/`IsDead`)、`Source/Core/player/player.h`(`ConsumeByType`换弹扣备弹)、`Source/Forever/Player/ForeverCharacter.h`(摄像机取值/`IsFirstPerson()`/`IsAiming()`)、`Source/Forever/Element/CitizenElement.h`(`GetCitizen()`反查命中目标)、`Source/Forever/Framework/ForeverFrameworkActor.h`/`ForeverStoryFrameworkComponent.h`/`ForeverPopulaceFrameworkComponent.h`(死亡时广播Event+清理Actor)。
- 被谁依赖:`AForeverCharacter`(`CreateDefaultSubobject`+`StartFireWeapon`/`StopFireWeapon`/`ReloadWeapon`/`ActivateShoulderWeapon`转发)。

## 开火方式分派(`FireMode`)与不用弹药的武器
`Fire()`只做公共闸门(有武器/没在换弹/正在瞄准/冷却)，之后若`Weapon::UsesAmmo()`才检查并扣`currentAmmo`，然后按`Weapon::GetFireMode()`分派：`Hitscan`→`FireHitscan()`(原有的摄像机射线+伤害+爆炸特效+击杀事件+后坐力)，`Custom`→`FireCustom()`(现场构造`RequestImplement`并注入截屏handler，调`Weapon::FireCustom(&request)`→`WeaponMod::OnFire`，mod自己通过`request`向Core发请求；相机发`"screen capture"`，用`FScreenshotRequest`存到截屏文件夹(每次拍照现读玩家设置`UForeverGameUserSettings::GetScreenshotFolder()`，没设置是`<项目Saved>/Photos/`)；没配置是`<项目>/Saved/Photos/`，2026-12-17)；`OnFire`之后照样`NotifyWeaponFire`发一次`weapon_fire`，命中对象留空、`hit`取镜头正前方射程处，2026-11-29)。截屏卡顿优化：引擎默认在游戏线程同步压PNG(约250ms，第一次约800ms)，所以`FireCustom`订阅一次性的`UGameViewportClient::OnScreenshotCaptured`接管——引擎只做GPU回读，拿到像素后PNG压缩+写盘丢到线程池；装备相机时(`EquipWeapon`)用1x1图预热ImageWrapper；第一次GPU回读的初始化(约0.5s)由`WarmUpScreenshot`趁加载界面预热掉(`AForeverFrameworkActor`的"预热截屏"阶段)，拍照实测每张约50ms。截图读的是视口渲染结果，UMG(Slate，包括武器HUD/相机取景框)本来就不在里面，不用另外隐藏界面(2026-12-11删了截屏这一帧临时关`AHUD`的逻辑：准星改成武器HUD画以后AHUD只剩左上角测试用的生命值，拍进去不管)。火箭弹、颜料球等抛射物武器再加`FireMode`值和各自的`FireXxx()`，不复用射线。`!UsesAmmo()`的武器`Reload()`直接返回，HUD里`GetMagazineCapacity()==0`，蓝图据此不显示弹药。
