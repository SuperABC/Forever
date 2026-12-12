# component_clothing_luxury.h / component_clothing_luxury.cpp

## 职责

`LuxuryClothingComponent`(`component_clothing_luxury`)：高档服装店的组件(2026-12-12)，无字段、无逻辑。每间`room_clothing_luxury`按tag抽到时自带一个(`room_clothing_luxury::GetComponent`)，`organization_clothing_luxury`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_clothing_luxury`自带；`organization_clothing_luxury`认领。
