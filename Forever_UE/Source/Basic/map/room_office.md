# room_office.h / room_office.cpp

## 职责

`OfficeRoom`(`room_office`)：办公室room，高/中/低密度办公楼都用它。

## 关键设计


- **tag**：`GetTags()`声明tag `office`(权重1)，**不自带component**：高/中密度办公楼按`office` tag逐间分配、每层给一个`component_office`；它也是office tag的退化房间(以后加了别的办公房间想取代它就把权重改成0)。低密度办公楼仍按id分配它。
- **内饰**：开放办公：成排工位，靠墙文件柜、复印机、饮水机，大间加会议桌和白板。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
