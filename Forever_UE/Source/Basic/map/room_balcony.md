# room_balcony.h / room_balcony.cpp

## 职责

`BalconyRoom`(`room_balcony`)：阳台。`ResidenceHighBuilding`的array布局里，1楼`preset_residence_array_fg+-`和2楼起`preset_residence_array_fu+-`的4~7号single(楼体一侧的四个小格子，各自和0~3号住宅single相连)用它。

## 关键设计

- 目前是空房间：`SetProperty()`什么都不设(不是住宅、没有容量/房租、不配门、不摆家具)，门用框架默认。
- 没有Component/Organization逻辑，挂在所在楼层住宅的`component_residence`下(和同层住宅共用一个组件)。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`。被`building_residence_high.cpp`(array布局)使用。
