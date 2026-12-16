# room_clothing_luxury.h / room_clothing_luxury.cpp

## 职责

`LuxuryClothingRoom`(`room_clothing_luxury`)：高档服装店营业room(2026-12-12)。中/高密度商业按`shop` tag抽房间时抽到它，`organization_clothing_luxury`认领它的组件、在这里配`job_clothing_luxury_saler`。

## 关键设计

- **tag**：`GetTags()`声明`shop`(权重0.1)，自带component `component_clothing_luxury`(`GetComponent()`)，注册时交给RoomFactory；自带component写进了它的存在依赖(`basic.cpp`)。同tag的退化房间`room_shop`权重是0，只在没有候选时兜底。
- 属性：工位2、房租20元/天、`isStorage`+`storageType="storage_clothing_luxury"`(高档服装的库存，见`industry/storage_clothing_luxury.md`)；门同`room_shop`(名字"高档服装店大门"、挂`door_shop_entrance`脚本)。
- **内饰**(2026-12-16)：高档服装：墙面壁龛包架，大理石中岛，少量挂架和模特，中间沙发地毯。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。
- **墙地面材质**：墙用米色大理石`MarbleBeige`，地面用白大理石`MarbleWhite`，天花板用白平顶`CeilingWhite`。`Layout()`里用`SetSurfaceMaterial`指定，盖过楼的室内默认，见`building_style.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_commerce_high/middle`按`shop` tag抽到；`organization_clothing_luxury`按`component_clothing_luxury`配岗。
