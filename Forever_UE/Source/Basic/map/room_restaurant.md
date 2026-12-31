# room_restaurant.h / room_restaurant.cpp

## 职责

`RestaurantRoom`(`room_restaurant`)：餐厅room。高密度住宅twin布局一楼的联排、商场的餐厅层和顶层餐厅等按`restaurant` tag抽到的都是它。

## 关键设计

- **门**：`SetProperty()`调`door_style::Register(doorSpecs)`登记通用门洞标签(含`home`，读卡器门，同`FlatRoom`)；没有对应标签的门洞不会生成门。
- `isStorage=true`+`storageType="storage_restaurant"`：每个餐厅房间有一点food库存，物流从汉堡厂补货；餐厅组织靠它卖饭。
- `isWorkspace=true`、`workspaceCapacity=2`：餐厅组织开局按容量满编，每间2个服务员；之后每月跟着利润在容量的一半到2倍之间扩缩(1~4人，见`organization_restaurant.md`)。

- **tag**：`GetTags()`声明tag `restaurant`(权重1)，也是restaurant tag的退化房间，自带component `component_restaurant`(`GetComponent()`)，注册时交给RoomFactory；建筑可以用`AssignRoomTag`/`ArrangeRowTag`按tag抽到它。自带component写进了它的存在依赖(`basic.cpp`)。
- **内饰**：餐厅：里面一排后厨，吧台隔开，前厅桌椅和靠墙卡座。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。
- **墙地面材质**：墙用白砖`BrickWhite`，地面用米色地砖`FloorTileBeige`；天花板用楼的默认。`Layout()`里用`SetSurfaceMaterial`指定，盖过楼的室内默认，见`building_style.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
