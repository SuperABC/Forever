# component_church.h / component_church.cpp

## 职责

`ChurchComponent`(`component_church`)：教堂系列 mod 之一(2026-12-18)。一栋教堂(`building_church`)的两间房(礼拜堂 `room_church_hall`、办公室 `room_church_office`)挂在同一个组合下。

## 关键设计

- 只是个名字：没有额外字段，也没有组织来经营它(教堂现在只是能进去的建筑，没有礼拜、捐款之类的玩法)。
- `GetDisplay()`返回"教堂"。`GetName()`必须全局唯一：static计数器+id现拼，计数器存档见`Source/Dependence/common/mod.md`。

## 依赖关系

- 依赖：`map/component_mod.h`。
- 被谁依赖：`mod_sample.cpp`注册；`building_church`按 id 引用。
