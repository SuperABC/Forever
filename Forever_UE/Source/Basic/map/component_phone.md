# component_phone.h / component_phone.cpp

## 职责

`PhoneComponent`(`component_phone`)：手机店的组件(2026-12-11)，无字段、无逻辑。每间`room_phone`按tag抽到时自带一个(`room_phone::GetComponent`)，`organization_phone`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_phone`自带；`organization_phone`认领。
