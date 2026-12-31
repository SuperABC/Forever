# vehicle_plane.h / vehicle_plane.cpp

## 职责

`PlaneVehicle`(`vehicle_plane`)：飞机，vehicle域的默认实现之一。

## 关键设计

- **显示名**：`GetDisplay()`返回"飞机"(经`Vehicle::GetDisplayName`)。`GetName()`全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。
- **脚本**：不指定`scriptModName`，靠`milestoneNames={"vehicle_plane"}`触发，脚本`Resource/Story/vehicle_plane.script`；"驾驶"选项只在`$$self.on_route==0`(停机位上的飞机)时出现。
- **载具种类**：`static GetCategory()`返回`plane`，停车位按种类过滤。
- **`exitOffset*`**是机身局部坐标(机头+X、右侧+Y)的下车点，估计值，进游戏后调。

### PlaneVehicle

- 停机位上的飞机和线路上的飞机是同一个载具蓝图`blueprintPath`=`/Game/Asset/Basic/Vehicle/Actor/BP_Plane_Prop.BP_Plane_Prop_C`(自己建的双发螺旋桨支线客机，`Tools/Internal/Props/fam_craft.py`；骨骼`Phys_Wheel_Nose/L/R`、`Propeller_L/R`和50个座位定位骨)。蓝图继承`APlaneElement`(见`Forever/Element/PlaneElement.md`)，没有线路控制器，所以线路上的飞机一直是运动学的。线路飞机在跑道中点(`enter_stop`)提供"上车/下车"，由`vehicle_plane.script`按`$$self.on_route`区分。
- `size`=(1687,1826,523)；`exitOffset=(700,-300,200)`(机身左前方，避开机翼和螺旋桨)；`drivable`/`boardable`=true，`capacity=150`。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`route_air`/`station_air`按`vehicleType`/`stationType`引用；`Forever`层`APlaneElement`读取字段。
