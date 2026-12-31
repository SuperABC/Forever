# asset_mod.h / asset_mod.cpp

## 职责

`AssetMod`：物品/资产的类型定义，目录性质，比照`ProductMod`/`WeaponMod`。

## 关键设计

- **分类是同一个`AssetMobility`枚举字段，不是子类**：`Estate`(不动产)/`Vehicle`(载具)/`Object`(独立物体)/`Containee`(容器内容物)/`Fixture`(可摆放的固定物品)。"是否为容器"用`volume > 0`表达，和`mobility`正交，见`Core/player/asset.md`。
- **`SetProperty()`两段式**：具体子类在这里赋值公开字段，不在构造函数里赋值。
- **字段**：`weight`/`size`/`volume`；`productType`(对应的Industry `Product`类型，商店据此查零售价，空=不能在商店买；与Asset自己的id没有代码关联)；`backpack`(能否放进"后背"槽)；`weapon`+`weaponType`(能否放进左肩/右肩，以及在肩膀上激活时装备的`WeaponMod` id)；`usable`(int，每件资产能被"使用"的次数：0=不能使用，N=用N次后这一件用完(`count`-1，到0销毁，汉堡=1)，-1=无限次永不消耗；效果由资产自己的脚本响应`use_asset`事件，如`satisfy_service`)；`throwable`(投掷物，按3键激活、瞄准后扔出，和`weapon`正交)；`stackable`(默认true；false=不可堆叠，永远count=1、不参与合并/拆分，带弹匣等单件状态的武器必须设false)；`twoHanded`(默认false；true=拿在手上时占两只手，两手都空才能拿)；`hangable`(默认false；只对Fixture有意义，true=可悬挂墙面，摆放命中墙面时直接以墙面交点贴墙，不向下找地面)；`assetPath`+`animPath`+`meshScale`(世界里掉落物/投掷/固定预览的模型：静态网格、骨骼网格或Actor蓝图，见`common/mod.md`"资产路径规则"；空=Forever层默认Cube占位。骨骼网格和Actor的物理用一个和包围盒一样大的方块)。
- **脚本**：`scriptModName`+`milestoneNames`，和Vehicle/Job同一套机制；两者都空(默认)=这件资产没有脚本、也不挂弹选项的触发盒。`$$self.name`=资产实例名，`$$self.type`=mod id。
- **显示名**：每个物品AssetMod都要重写`GetDisplay()`给玩家看的中文名(如“汉堡”“手枪”“单人床”)；不要再退回`GetName()`技术id。背包/投掷列表统一经`Asset::GetDisplayName()`取它。
- 带存档钩子，默认不存任何东西，见`common/mod.md`。
- `AssetMobility::Fixture`给固定物品用：能进背包/拿在手上，但只能通过摆放模式放到场景，放下后不模拟物理、不移动，仍可拿回。旧的无mod `Fixed` 形式已经删除。新的枚举值只能加在末尾(外部mod按数值编译)。

## 依赖关系

- 依赖：`common/mod.h`。
- 被谁依赖：`asset_factory.h`创建它；`Core/player/asset.h`/`player.h`消费它；具体实现在`Source/Basic/player/asset_*.h/.cpp`。
