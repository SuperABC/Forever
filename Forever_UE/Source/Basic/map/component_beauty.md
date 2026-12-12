# component_beauty.h / component_beauty.cpp

## 职责

`BeautyComponent`(`component_beauty`)：美容院的组件(2026-12-11)，无字段、无逻辑。每间`room_beauty`按tag抽到时自带一个(`room_beauty::GetComponent`)，`organization_beauty`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_beauty`自带；`organization_beauty`认领。
