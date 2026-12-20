# room_villa.h / room_villa.cpp

## 职责

`VillaRoom`(`room_villa`)：别墅的住宅房间。低密度住宅`ResidenceLowBuilding`(八套别墅)每栋挑一个房间(客厅)用它，其余房间还是`room_empty`；有了它别墅才有人住。

## 关键设计

- `SetProperty()`：`isResidence=true`、`residenceCapacity=6`(用户定的，一栋别墅住6个人，整栋楼的名额都记在这一个房间上)；`rent=10000`(每日100元，2026-12-11用户定)。
- **不摆家具**：没有重写`Layout()`。别墅户型固定，整栋楼(包括这个房间)的家具由别墅建筑用`BuildingMod::AssignFurniture`摆，见`building_residence_low.md`"家具"。
- **灯**：重写`GetLightBrightness`，午夜到早上6点关灯(玩家在屋里就留着)，其余时间按默认。灯由别墅建筑和家具一起摆。别墅里住的人都记在客厅，所以只有客厅会因为有人亮灯，别的房间玩家进去才亮。
- 没有配门(`doorSpecs`空)、没有挂脚本：别墅模板里的门洞标签(`entrance`/`garage`/`terrace`/`room`)现在都只是洞。
- 没有Component/Organization逻辑，和别墅的其它房间一起挂在`component_residence`下。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`。被`building_residence_low.cpp`使用(`basic.cpp`的依赖表里是`building_residence_low`的存在依赖)。
