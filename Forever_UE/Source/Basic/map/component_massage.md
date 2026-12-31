# component_massage.h / component_massage.cpp

## 职责

`MassageComponent`(`component_massage`)：按摩店的组件(2026-12-11)，无字段、无逻辑。每间`room_massage`按tag抽到时自带一个(`room_massage::GetComponent`)，`organization_massage`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_massage`自带；`organization_massage`认领。
