# asset_burger.h / asset_burger.cpp

## 职责

`BurgerAsset`(`asset_burger`)：asset域的默认实现之一。

物品/背包系统的默认资产，共14个`AssetMod`：

## 关键设计

- 食物资产的id前缀虽然不同(`asset_`)，但`productType`指向`Industry`的`product_*`(见`industry/product_*.md`)：`Asset`只存这个type字符串，不持有`Product`实例，见`Core/player/asset.md`。只有`BurgerAsset`可使用(`usable=1`，一次性；使用时背包界面发`use_asset`事件给汉堡自己的脚本`Resource/Story/asset_burger.script`，脚本`satisfy_service`让使用者food大类的需求减1份(饱食度随之上升，到100%为止)；用一次`count`-1，到0销毁由UE层在事件处理完后做)，`productType="product_burger"`让商店按零售价卖。
- 武器资产的`weaponType`指向`WeaponMod` id(`weapon_pistol`等，见`weapon_*.md`)：在肩膀上激活时装备对应武器(激活只走肩膀；`weapon=true`的资产左右手拒绝)，桥接机制见`Core/player/player.h`的`ActivateShoulderWeapon`。武器资产的`milestoneNames={"asset_test"}`，对应`Resource/Story/asset_test.script`的测试脚本(捡起/测试获得/测试扣除/测试丢弃/测试扣除过量选项，`get_asset`/`lose_asset`里程碑`debug_print`)。
- 备弹资产重量/体积很小(0.01~0.02)；武器资产重量3~4.5、体积8~10；`WeaponMod::ammoType`引用备弹资产id。
- 网格是自己建的`/Game/Asset/Item/Mesh/SM_Item_Burger`，`meshScale=1.5`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

- **网格**(2026-11-26)：`assetPath = /Game/Asset/Item/Mesh/SM_Item_Burger`(自己建的汉堡)，`meshScale = 1.5`。之前没填，掉在地上是1米的占位方块。
- **"捡起"选项**(2026-11-26)：脚本加了`ready`(`game_start`时`add_option`"捡起")和`pick`(`pick_asset`)两个里程碑，汉堡在地上时(丢出去的、仓库里摆着的)玩家走近就能捡。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(依赖表里武器资产->武器->备弹资产)；`Core/player/asset.h`消费。
