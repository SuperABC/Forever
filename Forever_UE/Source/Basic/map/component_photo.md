# component_photo.h / component_photo.cpp

## 职责

`PhotoComponent`(`component_photo`)：照相馆的组件(2026-12-11)，无字段、无逻辑。每间`room_photo`按tag抽到时自带一个(`room_photo::GetComponent`)，`organization_photo`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_photo`自带；`organization_photo`认领。
