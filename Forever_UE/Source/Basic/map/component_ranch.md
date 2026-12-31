# component_ranch.h / component_ranch.cpp

## 职责

`RanchComponent`(`component_ranch`)：牧场组件(2026-12-08，由原来农场/牧场/食品厂共用的`component_manufacture`拆出来)，牧场建筑整栋一个，`organization_ranch`按它挑楼成立。和其它component一样是无字段、无逻辑的占位。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_*.cpp`、`organization_ranch.cpp`用字符串引用。
