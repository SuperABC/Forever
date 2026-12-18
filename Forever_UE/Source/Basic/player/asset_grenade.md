# asset_grenade.h / asset_grenade.cpp

## 职责

`GrenadeAsset`(`asset_grenade`)：asset域的默认实现之一。

物品/背包系统的默认资产，共14个`AssetMod`：

## 关键设计

- 武器资产的`weaponType`指向`WeaponMod` id(`weapon_pistol`等，见`weapon_*.md`)：在肩膀上激活时装备对应武器(激活只走肩膀；`weapon=true`的资产左右手拒绝)，桥接机制见`Core/player/player.h`的`ActivateShoulderWeapon`。武器资产的`milestoneNames={"asset_test"}`，对应`Resource/Story/asset_test.script`的测试脚本(捡起/测试获得/测试扣除/测试丢弃/测试扣除过量选项，`get_asset`/`lose_asset`里程碑`debug_print`)。
- 备弹资产重量/体积很小(0.01~0.02)；武器资产重量3~4.5、体积8~10；`WeaponMod::ammoType`引用备弹资产id。
- 投掷物是`Object`机动性：能拿在手上、放进容器，不能挂肩膀。破片雷网格是自己建的`/Game/Asset/Weapon/Mesh/SM_Weapon_Grenade`，`meshScale=1`；烟雾弹用自己的`SM_Weapon_SmokeGrenade`，不共用。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。
- `GetDisplay()`返回"手雷"(投掷列表显示，2026-11-29)。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(依赖表里武器资产->武器->备弹资产)；`Core/player/asset.h`消费。

## 补充说明
- 手雷`milestoneNames={"asset_grenade"}`：`Resource/Story/asset_grenade.script`，`throw_asset`(记下`$$local.thrower`)→3现实秒引信(`create_timer` mode `real`)→`spawn_effect`(蓝图`/Game/Asset/Effects/Weapon/BP_GrenadeExplosion`，由`Tools/Internal/make_effect_blueprints.py`生成；没有就无特效并打Warning)+`area_damage`(半径500cm、中心伤害150、判断遮挡、线性衰减，凶手=投掷者)+`destroy_asset`。
