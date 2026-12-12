# room_storage_solid.h / room_storage_solid.cpp

## 职责

`SolidStorageRoom`(`room_storage_solid`)：固体仓库的库房(2026-12-08)。`storageType="storage_solid"`，Industry开局按它生成一个固体仓库(名字=房间名)；是工作场所，容纳量1，房租1000(每日10元，2026-12-11从20元改)。

## 关键设计

- 只在`building_storage_solid`里由`ArrangeRow`切出来，整栋一个`component_storage`组件，由仓储组织(`organization_storage`)接手，每间1个仓管员(`job_warehouse_keeper`)。
- 没有`Layout`(不摆家具/物品)。

## 依赖关系

- 依赖：`map/room_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_storage_solid.cpp`用字符串引用。
