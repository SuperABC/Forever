# room_farm.h / room_farm.cpp

## 职责

`FarmRoom`(`room_farm`)：农场小屋的工坊房间，`building_farm`的小屋用它。`SetProperty()`设`isManufacture`、`manufactureTypes={"manufacture_farm"}`、`isWorkspace`、`workspaceCapacity=10`、`rent=1000`。

## 关键设计

- **内饰**：农场小屋(用户要求从简)：桌椅、垃圾桶、空调，墙边一排农具。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
