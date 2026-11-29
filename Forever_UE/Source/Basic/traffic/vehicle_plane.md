# vehicle_plane.h / vehicle_plane.cpp

## 职责

`PlaneVehicle`(`vehicle_plane`)：vehicle域的默认实现之一。

## 关键设计

- **两类车型**：停车场里的可驾驶车(`blueprintPath`，继承`AVehicleElement`的蓝图，Chaos物理，骨骼网格/轮骨`Phys_Wheel_FL/FR/BL/BR`在蓝图里设，这里只存资源路径，见`Forever/Element/VehicleElement.md`)和线路车辆(`transitMeshPath`，`ATransitVehicleElement`运动学显示)。公交、飞机两种都有，同一个车型两种用法；火车只有线路版本。`sizeX/Y/Z`是模型包围盒(UE单位)。
- **脚本**：不指定`scriptModName`(脚本没有ScriptMod)，"靠近弹出上车/驾驶"完全靠`milestoneNames`触发：小汽车和货车用`vehicle_basic`，公交`vehicle_bus`、火车`vehicle_train`(照抄公交去掉"驾驶")、飞机`vehicle_plane`，均在`Resource/Story/`下。
- **载具种类**：每个类有`static GetCategory()`(`car`/`bus`/`truck`/`train`/`plane`)，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤(`room_*.cpp`的停车位种类含`car`/`bus`/`truck`)。
- **`exitOffset*`**是车身局部坐标(车头+X)的下车点，全部是估计值，进游戏看着不对再调。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

### PlaneVehicle

- 两种用法：线路上的飞机(`Route`生成，`ATransitVehicleElement`，用`transitMeshPath`=`/Game/3rdParty/Low-poly_Airplane/StaticMeshes/SKM_low_poly_airplane.SKM_low_poly_airplane`，就是可驾驶飞机蓝图用的那个骨骼网格，缩放/朝向已烘焙进网格，所以`meshTransform`保持默认(1倍、不修正yaw)，两种飞机大小和机头朝向天然一致；骨骼网格走`ATransitVehicleElement`的骨骼网格分支(子组件`skeletalBody`))和机场停机位里的飞机(`AirportRoom`车位，`APlaneElement`可驾驶，用`blueprintPath`=`/Game/3rdParty/Low-poly_Airplane/Actor/BP_PlaneElement.BP_PlaneElement_C`，见`Forever/Element/PlaneElement.md`)。`vehicle_plane.script`靠`$$self.on_route`区分：`on_route==0`的才提供"驾驶"选项；线路上的飞机`boardable=true`、`capacity=150`，停靠跑道中点(`enter_stop`)时提供"上车/下车"(逻辑同`vehicle_train.script`)。
- `size`=(3000,2500,800)，`drivable=true`。`exitOffset`=(-300,-200,200)：机身左后方，避开机翼；Z=200是因为飞机原点比地面低约9cm，Z=100时胶囊体底部陷进TerrainLod被挡(日志实测命中点Z=2)，抬高后人才能落地。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`BusRoute`/`TrainRoute`/`AirRoute`按`vehicleType`引用；`Forever`层`AVehicleElement`/`ATransitVehicleElement`/`APlaneElement`读取字段。
