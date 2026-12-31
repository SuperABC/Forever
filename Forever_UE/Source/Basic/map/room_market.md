# room_market.h / room_market.cpp

## 职责

`MarketRoom`(`room_market`)：超市营业room(2026-12-09)，低密度商业超市一楼的整个大厅。

## 关键设计

- 属性照`room_shop`(工位2、房租2000、读卡器门)，门名字"超市大门"，同样挂`door_shop_entrance`脚本。
- **不带tag、不自带component**：超市楼(`building_commerce_low`)按id分配它，和仓库、地下停车场一起整栋一个`component_market`(2026-12-11从`component_shop`独立出来)。
- 超市组织(`organization_market`)按房间类型认它，给它配收银员(`job_market_saler`)。
- **内饰**(2026-12-16)：超市大厅：门口收银通道和购物车，南北向成列货架，两侧立式冷柜，里面生鲜和冰柜岛。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
- 被谁依赖：`Source/Basic/basic.cpp`(注册)、`building_commerce_low.cpp`(超市)、`organization_market.cpp`(排岗)。
