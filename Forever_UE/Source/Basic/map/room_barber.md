# room_barber.h / room_barber.cpp

## 职责

`BarberRoom`(`room_barber`)：理发店营业room(2026-12-11)。中/高密度商业按`shop` tag抽房间时抽到它，`organization_barber`认领它的组件、在这里配`job_barber`。

## 关键设计

- **tag**：`GetTags()`声明`shop`(权重0.2)，自带component `component_barber`(`GetComponent()`)，注册时交给RoomFactory；自带component写进了它的存在依赖(`basic.cpp`)。同tag的退化房间`room_shop`权重是0，只在没有候选时兜底。
- 属性：工位2、房租20元/天；门同`room_shop`(名字"理发店大门"、挂`door_shop_entrance`脚本)。
- **内饰**(2026-12-16)：理发店：两侧镜台配理发椅，里面洗头床，门口等候区和收银。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。
- **墙地面材质**：墙用白墙砖`WallTileWhite`，地面用黑白格地砖`FloorChecker`；天花板用楼的默认。`Layout()`里用`SetSurfaceMaterial`指定，盖过楼的室内默认，见`building_style.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_commerce_high/middle`按`shop` tag抽到；`organization_barber`按`component_barber`配岗。
