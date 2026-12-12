# component_bookstore.h / component_bookstore.cpp

## 职责

`BookstoreComponent`(`component_bookstore`)：书店的组件(2026-12-11)，无字段、无逻辑。每间`room_bookstore`按tag抽到时自带一个(`room_bookstore::GetComponent`)，`organization_bookstore`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_bookstore`自带；`organization_bookstore`认领。
