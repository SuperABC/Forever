# room_bookstore.h / room_bookstore.cpp

## 职责

`BookstoreRoom`(`room_bookstore`)：书店营业room(2026-12-11)。中/高密度商业按`shop` tag抽房间时抽到它，`organization_bookstore`认领它的组件、在这里配`job_bookseller`。

## 关键设计

- **tag**：`GetTags()`声明`shop`(权重0.1)，自带component `component_bookstore`(`GetComponent()`)，注册时交给RoomFactory；自带component写进了它的存在依赖(`basic.cpp`)。同tag的退化房间`room_shop`权重是0，只在没有候选时兜底。
- 属性：工位2、房租20元/天、`isStorage`+`storageType="storage_bookstore"`(书的库存，见`industry/storage_bookstore.md`)；门同`room_shop`(名字"书店大门"、挂`door_shop_entrance`脚本)。
- **内饰**(2026-12-16)：书店：四面高书架，中间书台和背靠背书架，窗边阅读椅。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。
- **墙地面材质**：墙用米白涂料`WallCream`，地面用胡桃木地板`FloorWalnut`；天花板用楼的默认。`Layout()`里用`SetSurfaceMaterial`指定，盖过楼的室内默认，见`building_style.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_commerce_high/middle`按`shop` tag抽到；`organization_bookstore`按`component_bookstore`配岗。
