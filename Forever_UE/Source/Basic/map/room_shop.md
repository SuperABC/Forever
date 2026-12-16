# room_shop.h / room_shop.cpp

## 职责

`ShopRoom`(`room_shop`)：商店营业room。

Room域的默认实现。`SetProperty()`里按类型声明房间的功能属性(`isResidence`/`isWorkspace`/`isStorage`/`isManufacture`及对应容量、房租、门规格)，没声明的属性保持`RoomMod`基类默认值。

## 关键设计

- **`ShopRoom`的门有名字"商店大门"、挂`door_shop_entrance`脚本**(开局加"敲门"选项，靠近会弹交互选项)。挂在房间门而不是`CommerceBuilding::doorSpecs["entrance"]`上，是因为商店用的一楼模板(`preset_lobby_linear_fg+`/`preset_circle_double_fg+-`)里门标签全是`room`，没有`entrance`，`CommerceBuilding`的`entrance`规格对不上任何门。
- 带`isWorkspace`的房间(商店/仓库/工坊)，Organization按容纳量一半定员。
- 三种工坊房间由`IndustryBuilding`等概率随机选一种；生产类型是`ManufactureMod`的id，Industry按它为房间生成`Manufacture`。

- **tag(2026-12-09)**：`GetTags()`声明tag `shop`，是shop tag的退化房间。2026-12-11加了理发店/美容院/照相馆/手机店/按摩店/书店/服装店7种shop房间(2026-12-12服装店拆成廉价/高档两种)后**权重改成0**：不参与抽签，只在没有任何候选时兜底。自带component `component_shop`(`GetComponent()`)，注册时交给RoomFactory；建筑可以用`AssignRoomTag`/`ArrangeRowTag`按tag抽到它。自带component写进了它的存在依赖(`basic.cpp`)。
- **内饰**(2026-12-16)：通用店铺：收银台、靠墙货架、中岛货架。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModRooms`注册全部类型)；`building_*.cpp`里各`Layout()`按房间类型调`ArrangeRow`/`AssignRoom`；Society域`ShopSalerJob`依赖`ShopRoom`。
