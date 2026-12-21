# vehicle_train.h / vehicle_train.cpp

## 职责

`TrainVehicle`(`vehicle_train`)：vehicle域的默认实现之一。

## 关键设计

- **显示名**：`GetDisplay()`返回"火车"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- **两类车型**：停车场里的可驾驶车(`blueprintPath`，继承`AVehicleElement`的蓝图，Chaos物理，骨骼网格/轮骨`Phys_Wheel_FL/FR/BL/BR`在蓝图里设，这里只存资源路径，见`Forever/Element/VehicleElement.md`)和线路车辆(同一个载具蓝图，远处运动学；没有蓝图时主程序按`transitMeshPath`拼一个只显示网格的，见`Dependence/traffic/vehicle_mod.md`)。公交、飞机两种都有，同一个蓝图两种用法；火车车头是载具蓝图`BP_Train_Coach`(2026-12-21，骨骼网格`SKM_Train_Coach`，只做运动学`bKinematicOnly`、不走路网、第一视角在`seat_driver`，`Tools/Internal/Props/make_train_actor.py`生成)，后面三节车厢仍是主程序拼的只给网格的Actor；蓝图加载失败时车头退回`transitMeshPath`的静态网格。原来火车没有蓝图：线路车只给网格；火车站存车线上停的火车(2026-12-21)也是同一个车型，开局`stocked`车位放进去、Core吸附到存车线上，`vehicle_train`脚本给它"驾驶"(`on_route=0`)，沿轨道开，见`Core/traffic/rail.md`。`sizeX/Y/Z`是模型包围盒(UE单位)。
- **脚本**：不指定`scriptModName`(脚本没有ScriptMod)，"靠近弹出上车/驾驶"完全靠`milestoneNames`触发：小汽车和货车用`vehicle_basic`，公交`vehicle_bus`、火车`vehicle_train`(照抄公交去掉"驾驶")、飞机`vehicle_plane`，均在`Resource/Story/`下。
- **载具种类**：每个类有`static GetCategory()`(`car`/`bus`/`truck`/`train`/`plane`)，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤(`room_*.cpp`的停车位种类含`car`/`bus`/`truck`)。
- **`exitOffset*`**是车身局部坐标(车头+X)的下车点，全部是估计值，进游戏看着不对再调。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

### TrainVehicle

`transitMeshPath`=`/Game/Asset/Vehicle/Mesh/SM_Train_Coach.SM_Train_Coach`(自己建的一节带司机室的客车车厢，`Tools/Internal/Props/fam_craft.py`；静态网格，长边沿X、车头+X，包围盒约2099x332x430，原点在轨道基准面即线路曲线的高度，车轮落在高57的轨顶上，和`fam_infra.py`的铁轨配套；头灯尾灯并在网格里常亮；座位做成同名插槽`seat_*`)，四节编组(2026-12-18)：车头 + 两节中间车厢`SM_Train_Coach_Middle` + 尾车(车头网格掉头，`VehicleMod::transitCars`，相邻两节原点相距`transitCarSpacing`=2.098即20.98米，见`Dependence/traffic/vehicle_mod.md`"多节车厢"；每节都能上车，触发盒每端缩进1米`transitBoxMarginX`=-100，两节之间隔2米)，`capacity`=300；`milestoneNames={"vehicle_train"}`，`exitOffset`=(0,290,100)(右侧车身中段)，`boardable=true`，`capacity=80`，`drivable=false`。模型车头朝向和下车点都是估计值，不对再调`meshTransform.yawOffsetDegrees`/`exitOffset`。没有蓝图，主程序按这个网格拼线路车(`AVehicleElement::SetupMeshOnly`)；车灯是并进`SciFiTram`网格里的常亮灯罩(`Tools/Internal/VehicleRig/set_vehicle_lights.py`)。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`BusRoute`/`TrainRoute`/`AirRoute`按`vehicleType`引用；`Forever`层`AVehicleElement`/`APlaneElement`读取字段。
