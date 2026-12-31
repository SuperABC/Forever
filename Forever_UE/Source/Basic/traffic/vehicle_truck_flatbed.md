# vehicle_truck_flatbed.h / vehicle_truck_flatbed.cpp

## 职责

`TruckFlatbedVehicle`(`vehicle_truck_flatbed`)：卡车(种类`truck`)五款之一：绿色驾驶室、栏板平板，载着木箱和钢管。五款(`vehicle_truck_box`/`flatbed`/`dump`/`tanker`/`reefer`)共用同一个驾驶室和底盘，只有上装、颜色、显示名和车高不同。

## 关键设计

- **显示名**：`GetDisplay()`返回"平板货车"，给玩家看。
- **外观**：`blueprintPath`=`/Game/Asset/Basic/Vehicle/Actor/BP_Truck_Flatbed.BP_Truck_Flatbed_C`，继承`AVehicleElement`的蓝图(Chaos物理)。模型是自己建的(`Tools/Internal/Props/fam_truck.py`)：骨骼`root`+四根轮骨`Phys_Wheel_FL/FR/BL/BR`(后轴双胎绑同一根)，座位定位骨`seat_driver`、`seat_passenger_1`；驾驶室有内饰，车窗半透明；车灯是单独的灯罩网格。蓝图由`Tools/Internal/Props/make_vehicle_actors.py`生成，轮半径45，物理体是驾驶室和上装两个盒(`Tools/Internal/Props/rig_physics.py`)。
- **脚本**：`milestoneNames={"vehicle_basic"}`，和私家车一样靠近弹出"上车"。只有停车场版本，没有线路。
- **载具种类**：`static GetCategory()`返回`truck`；停车位和送货任务都按种类挑车，所以五款会混着出现。
- `size`=(715,240,272)，`exitOffset`=(230,-230,100)(左侧驾驶室车门)，`drivable=true`。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Forever`层`AVehicleElement`读取字段。
