# room_shop.h / room_shop.cpp

## 职责

`ShopRoom`(`room_shop`)：商店营业room。

## 关键设计

- **门**：`SetProperty()`调`door_style::Register(doorSpecs)`，并把`doorSpecs["room"]`命名为"商店大门"、挂`door_shop_entrance`脚本(开局加"敲门"选项，靠近会弹交互选项)。模板里一楼店铺的门洞标签是`room`，没有`entrance`，所以规格挂在`room`标签上。

- **tag**：`GetTags()`声明tag `shop`，是shop tag的退化房间。有了理发店/美容院/照相馆/手机店/按摩店/书店/廉价服装店/高档服装店这些shop房间后**权重是0**：不参与抽签，只在没有任何候选时兜底。自带component `component_shop`(`GetComponent()`)，注册时交给RoomFactory；建筑可以用`AssignRoomTag`/`ArrangeRowTag`按tag抽到它。自带component写进了它的存在依赖(`basic.cpp`)。
- **内饰**：通用店铺：收银台、靠墙货架、中岛货架。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModRooms`注册全部类型)；`building_*.cpp`里各`Layout()`按房间类型调`ArrangeRow`/`AssignRoom`；Society域`ShopSalerJob`依赖`ShopRoom`。
