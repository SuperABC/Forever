# vehicle_bus.h / vehicle_bus.cpp

## 职责

`BusVehicle`(`vehicle_bus`)：vehicle域的默认实现之一。

## 关键设计

- **显示名**：`GetDisplay()`返回"公交车"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- **两类车型**：停车场里的可驾驶车(`blueprintPath`，继承`AVehicleElement`的蓝图，Chaos物理，骨骼网格/轮骨`Phys_Wheel_FL/FR/BL/BR`在蓝图里设，这里只存资源路径，见`Forever/Element/VehicleElement.md`)和线路车辆(同一个载具蓝图，远处运动学；没有蓝图时主程序按`transitMeshPath`拼一个只显示网格的，见`Dependence/traffic/vehicle_mod.md`)。公交、飞机两种都有，同一个蓝图两种用法；火车只有线路版本(只给网格)。`sizeX/Y/Z`是模型包围盒(UE单位)。
- **脚本**：不指定`scriptModName`(脚本没有ScriptMod)，"靠近弹出上车/驾驶"完全靠`milestoneNames`触发：小汽车和货车用`vehicle_basic`，公交`vehicle_bus`、火车`vehicle_train`(照抄公交去掉"驾驶")、飞机`vehicle_plane`，均在`Resource/Story/`下。
- **载具种类**：每个类有`static GetCategory()`(`car`/`bus`/`truck`/`train`/`plane`)，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤(`room_*.cpp`的停车位种类含`car`/`bus`/`truck`)。
- **`exitOffset*`**是车身局部坐标(车头+X)的下车点，全部是估计值，进游戏看着不对再调。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

### BusVehicle

`sizeX/Y/Z`=1051/250/312(车身包围盒，不含后视镜)，`blueprintPath`=`/Game/Asset/Vehicle/Actor/BP_Bus_City.BP_Bus_City_C`；模型是自己建的城市公交(`Tools/Internal/Props/fam_truck.py`：低地板、右侧前门和中门、23个座位定位骨`seat_passenger_N`和6个站位`stand_N`，供以后把乘客放进车里)，蓝图由`Tools/Internal/Props/make_vehicle_actors.py`生成(停车场驾驶和线路公交共用：线路上远处运动学、近处物理段，不再给`transitMeshPath`；这个蓝图的`Line Controller Class`要选`BusController`，否则线路公交不切物理)，`milestoneNames={"vehicle_bus"}`，`exitOffset`=(250,250,100)(右侧前门)，`drivable`/`boardable`=true。`capacity=30`。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`BusRoute`/`TrainRoute`/`AirRoute`按`vehicleType`引用；`Forever`层`AVehicleElement`/`APlaneElement`读取字段。
