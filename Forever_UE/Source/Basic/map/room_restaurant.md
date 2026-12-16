# room_restaurant.h / room_restaurant.cpp

## 职责

`RestaurantRoom`(`room_restaurant`)：餐厅room：ResidenceHighBuilding twin布局一楼的联排。

Room域的默认实现。`SetProperty()`里按类型声明房间的功能属性(`isResidence`/`isWorkspace`/`isStorage`/`isManufacture`及对应容量、房租、门规格)，没声明的属性保持`RoomMod`基类默认值。

## 关键设计

- **门**：登记`doorSpecs["home"]`(读卡器门，同`FlatRoom`)，因为twin一楼联排的门洞标签是`home`，没有对应标签的门洞不会生成门。
- `isStorage=true`+`storageType="storage_restaurant"`：每个餐厅房间有一点food库存，物流从汉堡厂补货；餐厅组织靠它卖饭。
- `isWorkspace=true`、`workspaceCapacity=2`(2026-12-07用户改，原来5)：餐厅组织开局按容量满编，每间2个服务员；之后每月跟着利润在容量的一半到2倍之间扩缩(1~4人，见`organization_restaurant.md`)。
- 三种工坊房间由`IndustryBuilding`等概率随机选一种；生产类型是`ManufactureMod`的id，Industry按它为房间生成`Manufacture`。

- **tag(2026-12-09)**：`GetTags()`声明tag `restaurant`(权重1，2026-12-09从food改名)，也是restaurant tag的退化房间，自带component `component_restaurant`(`GetComponent()`)，注册时交给RoomFactory；建筑可以用`AssignRoomTag`/`ArrangeRowTag`按tag抽到它。自带component写进了它的存在依赖(`basic.cpp`)。
- **内饰**(2026-12-16)：餐厅：里面一排后厨，吧台隔开，前厅桌椅和靠墙卡座。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。
- **墙地面材质**：墙用白砖`BrickWhite`，地面用米色地砖`FloorTileBeige`；天花板用楼的默认。`Layout()`里用`SetSurfaceMaterial`指定，盖过楼的室内默认，见`building_style.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
