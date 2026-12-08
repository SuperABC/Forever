# component_farm.h / component_farm.cpp

## 职责

`FarmComponent`(`component_farm`)：农场组件(2026-12-08，由原来农场/牧场/食品厂共用的`component_manufacture`拆出来)，农场建筑整栋一个，`organization_farm`按它挑楼成立。和其它component一样是无字段、无逻辑的占位。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_*.cpp`、`organization_farm.cpp`用字符串引用。
