# vehicle_sedan_cicada.h / vehicle_sedan_cicada.cpp

## 职责

`SedanCicadaVehicle`(`vehicle_sedan_cicada`)：私家车(种类`car`)三款之一，除了外观(蓝图)和`size*`，和`SedanArcadeVehicle`完全一样，见`vehicle_sedan_arcade.md`。

## 关键设计

- **显示名**：`GetDisplay()`返回"轿车"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- **两类车型**：停车场里的可驾驶车(`blueprintPath`，继承`AVehicleElement`的蓝图，Chaos物理，骨骼网格/轮骨`Phys_Wheel_FL/FR/BL/BR`在蓝图里设，这里只存资源路径，见`Forever/Element/VehicleElement.md`)和线路车辆(同一个载具蓝图，远处运动学；没有蓝图时主程序按`transitMeshPath`拼一个只显示网格的，见`Dependence/traffic/vehicle_mod.md`)。公交、飞机两种都有，同一个蓝图两种用法；火车只有线路版本(只给网格)。`sizeX/Y/Z`是模型包围盒(UE单位)。
- **脚本**：不指定`scriptModName`(脚本没有ScriptMod)，"靠近弹出上车/驾驶"完全靠`milestoneNames`触发：小汽车和货车用`vehicle_basic`，公交`vehicle_bus`、火车`vehicle_train`(照抄公交去掉"驾驶")、飞机`vehicle_plane`，均在`Resource/Story/`下。
- **载具种类**：每个类有`static GetCategory()`(`car`/`bus`/`truck`/`train`/`plane`)，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤(`room_*.cpp`的停车位种类含`car`/`bus`/`truck`)。
- **`exitOffset*`**是车身局部坐标(车头+X)的下车点，全部是估计值，进游戏看着不对再调。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

### SedanCicadaVehicle

Cicada复古卡通车(Fab: Cicada - Retro Cartoon Car)。原模型是Sketchfab骨骼网格(带开门动画)，骨架和载具约定不兼容，2026-12-12按蒙皮骨骼认轮子重做成root+4轮骨(`make_vehicle_glb.py --wheel-bones`)，原骨骼网格/动画/地面阴影片已删。`blueprintPath`=`/Game/3rdParty/Cicada_-_Retro_Cartoon_Car/Actor/BP_CicadaElement.BP_CicadaElement_C`，`milestoneNames={"vehicle_basic"}`，`size`=(374,194,205)(骨骼网格体包围盒)，`drivable=true`，下车点用默认值。蓝图是复制`BP_VehicleElement`(轿车)后换了骨骼网格体和`wheelRadius`，质量/扭矩/相机等都和`SedanArcadeVehicle`一样；车身高(205)、轴距短(212)容易翻，`centerOfMassOffset`从轿车的(0,0,-20)改成(0,0,-60)(2026-12-12)，制作命令见`Tools/Internal/VehicleRig/README.md`。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`BusRoute`/`TrainRoute`/`AirRoute`按`vehicleType`引用；`Forever`层`AVehicleElement`/`APlaneElement`读取字段。
