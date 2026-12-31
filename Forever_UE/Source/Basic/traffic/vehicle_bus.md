# vehicle_bus.h / vehicle_bus.cpp

## 职责

`BusVehicle`(`vehicle_bus`)：公交车，vehicle域的默认实现之一。

## 关键设计

- **显示名**：`GetDisplay()`返回"公交车"，给玩家看(对话历史来源名，经`Vehicle::GetDisplayName`)。`GetName()`全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。
- **脚本**：不指定`scriptModName`(脚本没有ScriptMod)，靠近弹出的上车/驾驶选项靠`milestoneNames={"vehicle_bus"}`触发，脚本在`Resource/Story/vehicle_bus.script`。
- **载具种类**：`static GetCategory()`返回`bus`，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤。
- **`exitOffset*`**是车身局部坐标(车头+X、右侧+Y)的下车点，估计值，进游戏后调。

### BusVehicle

- `sizeX/Y/Z`=1051/250/312(车身包围盒，不含后视镜)。
- `blueprintPath`=`/Game/Asset/Basic/Vehicle/Actor/BP_Bus_City.BP_Bus_City_C`。模型是自己建的城市公交(`Tools/Internal/Props/fam_truck.py`：低地板、右侧前门和中门、23个座位定位骨`seat_passenger_N`和6个站位`stand_N`)，蓝图由`Tools/Internal/Props/make_vehicle_actors.py`生成。停车场的可驾驶公交和线路公交共用这一个蓝图：线路上远处是运动学、近处切物理段，蓝图里把`Line Controller Class`选成`BusController`；没有再给`transitMeshPath`。
- `exitOffset=(440,230,100)`(右侧靠前的车门)；`drivable`/`boardable`=true，`capacity=30`。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`route_bus`按`vehicleType`引用；`Forever`层`AVehicleElement`读取字段。
