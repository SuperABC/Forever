# vehicle_plane.h / vehicle_plane.cpp

## 职责

`PlaneVehicle`(`vehicle_plane`)：vehicle域的默认实现之一。

## 关键设计

- **显示名**：`GetDisplay()`返回"飞机"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- **两类车型**：停车场里的可驾驶车(`blueprintPath`，继承`AVehicleElement`的蓝图，Chaos物理，骨骼网格/轮骨`Phys_Wheel_FL/FR/BL/BR`在蓝图里设，这里只存资源路径，见`Forever/Element/VehicleElement.md`)和线路车辆(同一个载具蓝图，远处运动学；没有蓝图时主程序按`transitMeshPath`拼一个只显示网格的，见`Dependence/traffic/vehicle_mod.md`)。公交、飞机两种都有，同一个蓝图两种用法；火车只有线路版本(只给网格)。`sizeX/Y/Z`是模型包围盒(UE单位)。
- **脚本**：不指定`scriptModName`(脚本没有ScriptMod)，"靠近弹出上车/驾驶"完全靠`milestoneNames`触发：小汽车和货车用`vehicle_basic`，公交`vehicle_bus`、火车`vehicle_train`(照抄公交去掉"驾驶")、飞机`vehicle_plane`，均在`Resource/Story/`下。
- **载具种类**：每个类有`static GetCategory()`(`car`/`bus`/`truck`/`train`/`plane`)，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤(`room_*.cpp`的停车位种类含`car`/`bus`/`truck`)。
- **`exitOffset*`**是车身局部坐标(车头+X)的下车点，全部是估计值，进游戏看着不对再调。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

### PlaneVehicle

- 两种用法，同一个蓝图`blueprintPath`=`/Game/Asset/Vehicle/Actor/BP_Plane_Prop.BP_Plane_Prop_C`(自己建的双发螺旋桨支线客机，`Tools/Internal/Props/fam_craft.py`；骨骼`Phys_Wheel_Nose/L/R`、`Propeller_L/R`和50个座位定位骨)(`APlaneElement`，见`Forever/Element/PlaneElement.md`)：线路上的飞机(`Route`生成，蓝图没有线路控制器，所以一直是运动学的、按时刻表走，不给`transitMeshPath`)和机场停机位里的飞机(`AirportRoom`车位，可驾驶)。`vehicle_plane.script`靠`$$self.on_route`区分：`on_route==0`的才提供"驾驶"选项；线路上的飞机`boardable=true`、`capacity=150`，停靠跑道中点(`enter_stop`)时提供"上车/下车"(逻辑同`vehicle_train.script`)。
- `size`=(1687,1826,523)(2026-12-18 模型整体缩到0.7倍：机库层高6米，原来的7.47米高放不下，靠近时物理和机库顶打架乱闪)，`drivable=true`。`exitOffset`=(-300,-200,200)：机身左后方，避开机翼；Z=200是因为飞机原点比地面低约9cm，Z=100时胶囊体底部陷进TerrainLod被挡(日志实测命中点Z=2)，抬高后人才能落地。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`BusRoute`/`TrainRoute`/`AirRoute`按`vehicleType`引用；`Forever`层`AVehicleElement`/`APlaneElement`读取字段。
