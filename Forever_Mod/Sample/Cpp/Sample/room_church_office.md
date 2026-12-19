# room_church_office.h / room_church_office.cpp

## 职责

`ChurchOfficeRoom`(`room_church_office`)：教堂系列 mod 之一(2026-12-18)，教堂的办公室(侧室)。

## 关键设计

- 不重写`Layout`：陈设(隔墙以东、钟楼下面的侧室：办公桌、椅子、书架)都做在建筑的成品模型`SM_Landmark_Hall`里，房间 mod 不再摆家具。房间只划分范围(触发盒)、当行人导航的终点。
- 不重写`SetProperty`：不是住宅、不是工作场所，没有房租；市民不会被分配到这里住或上班。
- `GetName()`必须全局唯一：static计数器+id现拼，计数器存档见`Source/Dependence/common/mod.md`。

## 依赖关系

- 依赖：`map/room_mod.h`。
- 被谁依赖：`mod_sample.cpp`注册；`building_church`按 id 引用。
