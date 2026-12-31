# vehicle_speedboat.h / vehicle_speedboat.cpp

## 职责

`SpeedboatVehicle`(`vehicle_speedboat`)：可驾驶的快艇(种类`boat`)，和渔船`BoatVehicle`(`vehicle_boat.md`)同一套逻辑，只有外观、尺寸和下船点不同。

## 关键设计

- **显示名**：`GetDisplay()`返回"快艇"。
- 载具种类`boat`：港口的船位按种类停船，所以渔船和快艇会混着出现。
- `blueprintPath`=`/Game/Asset/Basic/Vehicle/Actor/BP_Boat_Speed.BP_Boat_Speed_C`，蓝图继承`ABoatElement`，由`Tools/Internal/Props/make_vehicle_actors.py`从渔船蓝图复制后换网格生成。模型是自己建的(`Tools/Internal/Props/fam_craft.py`)：只有`root`和座位定位骨`seat_driver`、`seat_passenger_1..5`(驾驶位在右舷)，舷外机是固定的。
- 浮力、推力等手感参数和渔船蓝图相同，没有按快艇单独调过。
- 没有航线：`boardable=false`、`capacity=0`。脚本`milestoneNames={"vehicle_boat"}`，只有"驾驶"选项。
- `size`=(774,252,263)，`exitOffset`=(0,-220,150)(左舷外、抬高)。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

## 参数
- `--script a,b`：额外挂的剧情脚本，同`vehicle_boat.md`。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Forever`层`ABoatElement`读取字段。
