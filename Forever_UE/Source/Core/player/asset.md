# asset.h / asset.cpp

## 职责

`Asset`：物品/资产的实例，用"factory+mod+自己的可变状态"模式——`AssetMod`
(`asset_mod.h`)是类型定义，构造时把字段拷贝进自己的私有字段（不持有mod的可变状态），
`count`/`contents`这些"这一份具体是多少/装着什么"是`Asset`自己的可变状态。

`AssetMod`子类直接在构造函数里赋值公开字段（参考`asset_mod.h`里`WheatProduct`/
`PistolWeapon`的写法），不提供字段拼装的工具方法。

## 四分类：一个枚举字段，不是四个子类

`AssetMobility`(`Estate`/`Vehicle`/`Object`/`Containee`/`Fixture`，见下面"Fixture")是`mobility`一个字段，`Object`/`Containee`用
`Asset`本身（带`AssetMod`）。`Estate`/`Vehicle`是`Asset`的Core内置子类`EstateAsset`/`VehicleAsset`（没有`AssetMod`，
`Asset`的无mod保护构造+虚析构为此而加），只存在于`Citizen`/`Organization`/`Society`的资产列表里，不进玩家背包，
见`asset.md`。"是否为容器"是独立的正交属性：`volume > 0`即为容器，和`mobility`无关——
一个容器本身还能被装进另一个容器/背包，没有限制。

## 武器弹匣余量：`magazineAmmo`字段

`int magazineAmmo`(`GetMagazineAmmo/SetMagazineAmmo`)：-1=没用过(装备时给满弹匣)，>=0=这把枪放下时弹匣里的子弹数。由`UForeverWeaponComponent`开火/换弹/装备时读写，随资产存档(`WriteAsset`在`usesLeft`后写一个`I32`，旧存档格式不兼容、未升版本)。

## 堆叠：`count`字段

`Asset`带一个`int count`代表"这一份的数量"——120发子弹是1个`Asset`实例(`count=120`)，
不是120个实例。`Use()`按mod的`usable`(每件能用的次数)计：0=不能用；-1=无限次，永不消耗(返回`false`)；
N>0=这一件剩余次数-1，降到0才用完一件(`count--`，下一件剩余次数回满)，`count`降到0时返回`true`，调用方负责把这个
`Asset`从所在容器/槽位/房间移除并`delete`。剩余次数(`GetUsesLeft()`)只对多次使用有意义，随资产存档(`PlayerSaveCodec::WriteAsset`在`count`后写一个`I32`)；堆叠拆分/合并不处理剩余次数。现有只有汉堡(`usable=1`)，每次使用都是用完一件，不受影响。

**可堆叠资格(2026-12-27)**：`AssetMod::stackable`默认true，拷贝到`Asset::IsStackable()`；false的类型每件必须独立，`SetCount`把大于1收成1，`Player::StoreAsset`、`InventoryTransfer`的合并不收、`Player::SplitAsset`也拒绝拆分。武器资产(弹匣余量是单件状态)都设了false；内置资产(车/房/固定物品)默认不可堆叠。

## 容器：`contents`

只做一维体积预算：`GetSpace() = volume - Σ(content->size * content->count)`，
`AddContent()`空间不够直接拒绝，没有更复杂的三维摆放逻辑。`contents`按
`Asset::GetName()`索引，独占持有——析构时递归`delete`。

## 按类型递归汇总/扣减：`CountByType`/`ConsumeByType`

供子弹/备弹这类"数量分散在多个容器/子容器"的场景用，递归写法支持任意层级嵌套容器。
`ConsumeByType`两阶段实现：先用`CountByType`确认总量够不够，够了才调用私有的
`ConsumeUpTo()`真正扣减——避免"扣到一半发现不够"把状态改坏一半。`ConsumeUpTo`按
`contents`的遍历顺序(`unordered_map`，顺序不重要，只要同一次调用内确定即可)逐个扣，扣到
0的条目整条移除并`delete`，不够再递归进子容器。

## 武器/背包系统的桥接：`AssetMod::weaponType`字段

`WeaponMod`和`AssetMod`各自独立注册，id各带自己concept的前缀(资产`"asset_pistol"`、武器`"weapon_pistol"`)。
武器"激活"时是`ForeverWeaponComponent`的`WeaponMod*`实例，不激活时是槽位/容器里的一个
`Asset*`实例。武器资产在`SetProperty()`里填`weaponType`(要装备的WeaponMod id)，`Asset::GetWeaponType()`
读它；转换逻辑在`Source/Forever/Player/ForeverCharacter.cpp::ActivateShoulderWeapon()`里（UE层），
`Asset`/`Player`这两个Core类不持有`WeaponMod`/`ForeverWeaponComponent`的任何指针。
工业系统的`Product`(小麦/牛肉/汉堡)和对应的资产(`asset_wheat`/`asset_beef`/`asset_burger`)目前没有
代码上的关联，id也不同(`product_wheat`/`asset_wheat`)；以后要互相换算时同样加一个显式字段，不要靠id相等。

## 投掷物与世界网格：`throwable`/`assetPath`/`meshScale`

`AssetMod`上三个字段原样拷贝到`Asset`：`throwable`(`IsThrowable()`)标记投掷物(手雷/烟雾弹)，和`weapon`正交——
投掷物mobility为Object，能拿在手上、放进容器，不能挂肩膀；`assetPath`是资产在世界里(掉落物/投掷预览)显示的UE
静态网格软路径，空=沿用Forever层默认的Cube占位；`meshScale`是整体缩放(100cm直径的球体当手雷要缩到0.1)。这些
字段由`SetProperty()`填，不存档(读档时从mod重新派生)。**改`AssetMod`基类字段必须重编`Forever_Mod`下的外部Mod DLL。**

## 各物品mod的网格：`CollectRegisteredMeshes`(2026-11-27)

UE加载界面预热物品网格要知道每种已启用物品mod的`assetPath`/`meshScale`，但这两个字段只有建了mod实例、调过`SetProperty`才有，所以每个id临时建一个实例，读完就销毁。mod的命名计数器因此跳过一个号，**不恢复**：计数器只用来保证名字唯一，跳号不影响唯一(用户确认，2026-11-27)。CoreTest world套件检查每个启用的物品mod都列出来、汉堡带网格。

## 依赖关系

- 依赖：`Dependence/player/asset_mod.h`/`asset_factory.h`（`AssetMod`/`AssetFactory`）。
- 被谁依赖：`Player`（`leftHand`/`rightHand`/`backPack`/`leftShoulder`/`rightShoulder`
  五个槽位，均持有所有权）、`Room`（`assets`表，持有所有权）、
  `Source/Forever/Framework/ForeverAssetFrameworkComponent`（世界掉落物`AAssetElement`
  持有非owning指针，真正所有权仍在`Room`/容器里）。

## 脚本与选项
`AssetMod::scriptModName/milestoneNames`(默认都空)→`Asset`构造时`MakeScript`创建Script(都空则为空)，`$$self.name`=资产实例名、`$$self.type`=mod id。`Asset`有自己的`options`(`AddOption/RemoveOption/GetOptions`)和`scriptStarted`(是否已收过game_start；新建资产在第一次变成场景物体或`grant_asset`后由`StartAssetScript`补发)。`FindDescendant(name)`递归按名字找容器内容。存档：`options`和`scriptStarted`追加在mod状态之后；脚本状态由`script`的`asset:<名字>`键保存。

## productType
`GetProductType()`(对应Industry里的产品，购买定价用)，由AssetMod的同名字段拷贝。使用资产的效果不在Asset里：背包使用时发`use_asset`事件给资产自己的脚本，见`Forever/UI/InventoryWidget.md`。

## Fixture(2026-12-29 统一)

原来的无 `AssetMod` / `AssetFixtureDesc` / `AssetMobility::Fixed` Fixture 已经全部删除。现在只有一种固定物品：
`AssetMobility::Fixture`，由普通 `AssetMod` 声明，和其它物品走同一份构造、工厂、`Asset` 状态和存档格式。
房间的床也迁成了真正的床 fixture AssetMod(`asset_bed_*`)，不再在布局里临时拼网格规格。

- `Fixture` 可以进背包/容器、拿在手上，也可以有脚本和选项；`Asset::AddContent` 不再拒绝它。
- 它不能直接从背包拖到 `Room`/`Nearby`；只能通过摆放模式从手上放到场景，或按住 E 从场景拿回手上。
- 放下后不模拟物理、不会被推动，但保留阻挡碰撞；显示、碰撞和触发盒统一由 `AAssetElement` 管理。
- `AssetMod::twoHanded` 拷贝到 `Asset::IsTwoHanded()`。双手物品拿在手里时 `leftHand`/`rightHand` 指向同一个 `Asset`，
  两个手槽都算占用；从任一手槽移除会同时清空两槽。存档用右手槽的别名标记只写一份资产。
- `AssetMod::hangable` 拷贝到 `Asset::IsHangable()`；只有 `Fixture` 使用它。为 true 时摆放模式命中墙面会直接在墙面交点悬挂，不向下找地面；床等普通Fixture保持默认false。
- `Player::StoreAsset`/`AddByPath` 允许 `Object` 和 `Fixture` 入手；后背仍只收 `Object` 且 `GetBackpack()`。
- 原来的 Fixed 存档标记(1)读到时只消费字段、打 Warning 丢弃，不再重建旧固定物；新 Fixture 按普通 `AssetMod` 写。

## 地面摆位`AssetGround`(2026-11-26)

物品"放在地上"时的位置朝向记在物品自己身上(`GetGround()/SetGround()`)：`x/y/z`是**地图单位**(1=10米，和Core里别的位置一致，
UE侧乘除1000)，`pitch/yaw/roll`是度。房间里的(`Room::assets`)和室外的(`Player::worldAssets`)用同一套，随物品存档。
UE层在实体被流式销毁、以及存档之前把场景里的实际位置写回来，之后按它重新生成实体(速度不存，从静止开始模拟)。
`restOnBottom=true`表示`z`是"网格底面该落的高度"——房间mod布局时给的就是这个；UE层第一次生成实体时按网格包围盒把
原点抬到合适的位置并把实际位置写回，同时把它清成false。不在地上(在身上/容器里)时这个值没有意义。

## 不动产资产(EstateAsset)

`EstateAsset`：不动产资产（`AssetMobility::Estate`），`Asset`的Core内置子类，**没有`AssetMod`**——不动产没有
mod的概念，指向的是已经存在的`Zone`/`Building`/`Room`，本身不拥有它们。名字取被指对象的`GetAddress()`。

### 持有与挂接

- **`Map`持有**（`Map::estateAssets`，析构时delete，`Asset`有虚析构）。
- **`Map::BuildEstateAssets()`建立**：按`Map::Checkin`写下的归属（`owner`/`stated`）扫描，只记"最高层"——
  园区整体归属就只有园区一个资产，不再给下属建筑/房间各建一个；建筑整体归属同理；房间只有在和所在建筑归属不同
  （各自独立分配）时才建。私有归属挂进该`Citizen::GetAssets()`，公有(`stated`)的收进`Map::GetStatedEstateAssets()`，
  由框架交给`Society::SetGovernmentAssets`（政府资产列表）。
- **不存档**：完全由已存的`owner`/`stated`推导，读档在人口/社会恢复后同样调用`BuildEstateAssets`重建。
- 为什么是"事后一次扫描"而不是"指定owner时就建"：`Checkin`发生在`Society`创建之前（政府的列表在`Society`），
  且读档本来就要重建，一次扫描同时覆盖新游戏和读档。

### 注意

- 组织不能拥有不动产（房产`owner`只能是市民，`stated`=政府），所以组织的资产列表里没有`EstateAsset`。

## 载具资产(VehicleAsset)

`VehicleAsset`：载具资产（`AssetMobility::Vehicle`），`Asset`的Core内置子类，**没有`AssetMod`**——载具之间的差异
已经由`VehicleMod`承担，不需要每个载具mod再配一个资产mod。指向一辆`Vehicle`（不拥有它，`Vehicle`归`Traffic`），
名字取车名；记录所有者（`ownerCitizen`或`ownerOrganization`，都空=政府，目前没有）。

### 持有与挂接

- **`Traffic`持有**（`Traffic::vehicleAssets`，`DestroyVehicle`/`CreateVehicle`覆盖同名车时同步删除并从所有者列表摘除）。
- 分配：脚本发`grant_vehicle`(市民/组织脚本，种类任意)，现在市民开局各一辆`car`、汉堡厂和仓储公司各3~6辆`truck`，见`traffic.md`"载具分配"。机场的飞机不挂资产（没有机场组织，等有了再改）。
- 存档：随traffic段，见`traffic.md`。
- 车主离城或被移除时，`VehicleAsset`随车一起删除，不折价、不转给政府或继承人；由`Traffic::QueueVehicleRemovalForOwner`登记，UE拆完仍持有`Vehicle*`的场景对象后`FlushPendingVehicleRemovals`删除，见`traffic.md`。

## 显示名(`GetDisplayName`，2026-11-29)
给玩家看的名字取`AssetMod::GetDisplay()`(当场调用，不缓存)。mod没重写时`GetDisplay`默认返回mod自己现拼的实例名，这时退回`Asset::GetName()`：读档后Asset名是存档里的，mod实例名是新拼的，两者不一样。没有mod的Builtin Asset也返回`GetName()`。现在所有物品AssetMod都重写了`GetDisplay()`，投掷列表和背包界面(`InventoryWidget::DescribeAsset`、容器面包屑、拖拽框)统一用它。
