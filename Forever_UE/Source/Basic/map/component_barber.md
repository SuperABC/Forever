# component_barber.h / component_barber.cpp

## 职责

`BarberComponent`(`component_barber`)：理发店的组件(2026-12-11)，无字段、无逻辑。每间`room_barber`按tag抽到时自带一个(`room_barber::GetComponent`)，`organization_barber`的`GetRequirements`要求1个。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_barber`自带；`organization_barber`认领。
