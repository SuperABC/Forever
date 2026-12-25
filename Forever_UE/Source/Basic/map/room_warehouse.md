# room_warehouse.h / room_warehouse.cpp

## 职责

`WarehouseRoom`(`room_warehouse`)：仓储room。超市(`building_commerce_low`)后排、火车站东翼超市的后仓、港口超市的后仓用它，和超市大厅同属`component_market`，`organization_market`给它配仓库管理员。`SetProperty()`：`isStorage=true`、`storageType="storage_shop"`、`isWorkspace=true`、`workspaceCapacity=1`、`rent=1000`。

## 关键设计


- **房间里摆10个汉堡**(测试内容)：`Layout`在房间中央按2排×5个、间距0.5米、贴地，`PlaceAsset`十次`asset_burger`(每个`count=1`，十个独立的物品)，位置夹在房间范围内。不用随机数。`asset_burger`没启用时Core跳过并打一条警告。这些汉堡和`storage_shop`的库存数字没有任何关系，捡走不扣库存、不付钱。
- **内饰**：后仓：靠墙重型货架和托盘，打包台、液压车、笼车。中间留给仓管员和原来的测试汉堡。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
