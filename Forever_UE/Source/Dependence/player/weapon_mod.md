# weapon_mod.h / weapon_mod.cpp

## 职责

`WeaponMod`：一把武器"打起来是什么样"的**纯数据描述**——伤害/射速/弹匣/挂载点/资产路径等字段直接是public成员(照抄`BuildingMod`的风格)。

## 关键设计

- **没有`Fire()`/`ApplyRecoil()`这类虚方法**：开火/命中判定整个放在Forever层的`UForeverWeaponComponent`里，直接读这些字段计算，不需要`WeaponMod`反过来调用UE接口。伤害不在`WeaponMod`里：开火后每颗弹丸向武器自己的脚本发`weapon_fire`事件，特效和伤害由脚本的`spawn_effect`/`single_damage`等Change完成。`scriptModName`/`milestoneNames`指定武器脚本(同`AssetMod`)，都空则没有脚本、开火事件不发。
- **`SetProperty()`两段式**：具体子类在这里填字段，不在构造函数里赋值；调用点在Core层`Weapon::Weapon()`构造函数里，创建完实例后立刻调一次。
- **武器和`Asset`背包系统靠"同一个id字符串"桥接**，不靠字段关联：`WeaponMod`自己不持有assetId，见`Core/player/player.h`的`ActivateShoulderWeapon()`/`Core/player/asset.md`。
- **资产引用**：`assetPath`(+`animPath`)是静态网格、骨骼网格或Actor蓝图(整件武器，见`common/mod.md`"资产路径规则")；留空=没有模型，开火/伤害/换弹逻辑不受影响。
- **挂载和锚点**(两个锚点都是枪托，模型原点在枪托/握把附近，+X朝前)：`attachOffset*`是瞄准时枪托相对基础位置(`Core/player/weapon.cpp`的`kAimBase*`)的偏移；`backOffset*`是背枪时相对基础位置(`kBackBase*`)的偏移，写的是右肩，左肩自动把Y取反；`modelScale`是模型缩放；`anchorOffset*`是"枪托"在模型自己坐标系里的位置(缩放后，默认0=模型原点)；`muzzleOffset*`是枪口在模型坐标系里的位置(缩放后)，开火事件`weapon_fire`的`fire`字段取它(没有武器模型时退回镜头位置)，Hitscan/Launch的`direction`按枪口→命中点算。`gripSocketName`目前没有读取方；武器网格的`sight`/`muzzle`/`grip`插槽主程序也不读，挂点、枪口都由这些偏移字段决定。
- **射击参数**：`fireRate`(最小开火间隔，秒)/`fullAuto`/`maxRange`/`baseSpread`(散射半角，度，圆锥内随机)。
- **弹药**：`magazineCapacity`/`reloadDuration`/`ammoType`(换弹时从Player背包按这个type扣备弹，`Player::ConsumeByType`)。
- **后坐力**：每次开火瞬间踢一下视角，不自动回正，靠玩家压枪抵消。`recoilPitchMin/Max`(都是正数，保证只往上踢)和`recoilYawMin/Max`在范围内随机取值，模拟每发不完全一致的手感，不是精确复刻某支枪的真实轨迹。单发/连发都走同一个`Fire()`调用，所以都会踢。
- **瞄准是腰射加 UI 准星**：不做瞄具相机，武器网格的`sight`插槽不读；镜头放大用`aimFov`(见下)。

- **HUD和瞄准视野**：`hudWidgetPath`=武器HUD界面蓝图的UE资产路径(父类`UWeaponHudWidget`，可以不带`_C`，空=没有HUD)，玩家操控的角色装备时显示，卸下/切换/上车/换人时关掉，准星、弹药、换弹进度都由它画(`Forever/UI/WeaponHudWidget.md`)；`aimFov`=瞄准时镜头视野(度，0=不变)，狙击枪20，转视角灵敏度同比变慢(`Forever/Player/ForeverCharacter.md`)。外部mod的例子是Sample的火箭筒(`/Sample/RPG7/UI/WBP_RpgHud`)。

## 依赖关系

- 依赖：`common/mod.h`。
- 被谁依赖：`weapon_factory.h`创建它；`Core/player/weapon.h`消费它；`Source/Forever/Player/ForeverWeaponComponent`、`ForeverWeaponVisualComponent`读它的字段；具体实现在`Source/Basic/player/weapon_*.*`。

## 开火方式 `FireMode`
`fireMode`(`Hitscan`默认 / `Custom` / `Launch`)只是数据标签，决定Forever层`UForeverWeaponComponent::Fire()`走哪条路径：
- `Hitscan`：摄像机射线瞬间判定。**每颗弹丸(`pelletCount`，各自在`baseSpread`圆锥内散射)各向武器脚本发一次`weapon_fire`事件**，特效和伤害由脚本完成。主程序另外按这些射线打碎窗、在水面生成水花(见`Forever/Framework/ForeverWindowFrameworkComponent.md`)。没有飞行弹道(没有初速/重力倍率/曳光线，狙击枪没有下坠和飞行时间)。
- `Launch`：发射弹体的武器(火箭筒`weapon_rpg`，见`Forever_Mod/Sample/Cpp/Sample/weapon_rpg.md`)。流程和`Hitscan`完全一样(射线、`weapon_fire`事件、后坐力)，但射线只用来算瞄准点，主程序不拿它打碎窗/算水花；伤害由脚本`spawn_actor`放出的弹射物Actor自己结算。
- `Custom`：开火后调`WeaponMod::OnFire(RequestHandle*)`，由mod自己通过`request`向Core发请求(相机发`"screen capture"`截屏，它的`magazineCapacity=0`所以不扣弹药)。仍然先过冷却/弹药闸门(有弹药就扣)，也照常向武器脚本发一次`weapon_fire`(没有射线，`hit`在镜头前方的`maxRange`处，`direction`是镜头朝向)，但主程序不判定射线命中、不造成伤害。`OnFire`默认空实现，`request`只在这次调用期间有效。

`magazineCapacity=0`表示不用弹药(不扣子弹、不换弹、不显示弹药数)。
