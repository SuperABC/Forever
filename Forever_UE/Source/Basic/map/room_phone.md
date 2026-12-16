# room_phone.h / room_phone.cpp

## 职责

`PhoneRoom`(`room_phone`)：手机店营业room(2026-12-11)。中/高密度商业按`shop` tag抽房间时抽到它，`organization_phone`认领它的组件、在这里配`job_phone_repairer`。

## 关键设计

- **tag**：`GetTags()`声明`shop`(权重0.2)，自带component `component_phone`(`GetComponent()`)，注册时交给RoomFactory；自带component写进了它的存在依赖(`basic.cpp`)。同tag的退化房间`room_shop`权重是0，只在没有候选时兜底。
- 属性：工位2、房租20元/天；门同`room_shop`(名字"手机店大门"、挂`door_shop_entrance`脚本)。
- **内饰**(2026-12-16)：手机店：中间展示桌，两侧玻璃柜和配件墙，里面维修台。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。
- **墙地面材质**：墙用白涂料`WallWhite`，地面用灰地砖`FloorTileGrey`，天花板用白平顶`CeilingWhite`。`Layout()`里用`SetSurfaceMaterial`指定，盖过楼的室内默认，见`building_style.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_commerce_high/middle`按`shop` tag抽到；`organization_phone`按`component_phone`配岗。
