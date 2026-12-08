# component_storage.h / component_storage.cpp

## 职责

`StorageComponent`(`component_storage`)：仓储组件(2026-12-08)，固体仓库建筑整栋一个，仓储组织(`organization_storage`)按它挑楼成立。和其它component一样是无字段、无逻辑的占位(见`component_manufacture.md`)。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_storage_solid.cpp`、`organization_storage.cpp`用字符串引用。
