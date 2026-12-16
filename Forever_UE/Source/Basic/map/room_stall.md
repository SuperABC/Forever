# room_stall.h / room_stall.cpp

## 职责

`StallRoom`(`room_stall`)：路边摊摊位room(2026-12-09)，低密度商业路边摊的每个摊位一间。

## 关键设计

- 属性：工位1(每个摊位一个摊主)、房租1500(每日15元，2026-12-11从20元改)、读卡器门，门名字"摊位"，挂`door_shop_entrance`脚本；`isStorage`、`storageType="storage_stall"`(一点汉堡库存)。
- **tag `stall`(权重1)，自带component `component_stall`**：路边摊楼用`AssignRoomTag(…, "stall", "room_stall")`按tag分配、不给component，每个摊位各一个`component_stall`。它也是`stall`的退化房间：以后加了别的摊位房间，想让它们取代这个通用摊位就把权重改成0。自带component写进了它的存在依赖(`basic.cpp`)。
- 经营：路边摊组织(`organization_stall`)认领`component_stall`，给摊位配一个摊主(`job_stall_keeper`，下午4点到晚上12点)，按零售价的1.2倍卖汉堡(服务质量=商品质量+0.1，见`society/organization_stall.md`)。
- **内饰**(2026-12-16)：摊位：三面敞开，摊台和煎炉车朝街，背墙货架冰柜，边上折叠桌凳。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
- 被谁依赖：`Source/Basic/basic.cpp`(注册)、`building_commerce_low.cpp`(路边摊)。
