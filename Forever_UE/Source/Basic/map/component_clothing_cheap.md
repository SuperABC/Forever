# component_clothing_cheap.h / component_clothing_cheap.cpp

## 职责

`CheapClothingComponent`(`component_clothing_cheap`)：廉价服装店的组件(2026-12-11)，无字段、无逻辑。每间`room_clothing_cheap`按tag抽到时自带一个(`room_clothing_cheap::GetComponent`)，`organization_clothing_cheap`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_clothing_cheap`自带；`organization_clothing_cheap`认领。
