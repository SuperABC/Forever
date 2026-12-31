# vehicle_train.h / vehicle_train.cpp

## 职责

`TrainVehicle`(`vehicle_train`)：火车，vehicle域的默认实现之一。

## 关键设计

- **显示名**：`GetDisplay()`返回"火车"，给玩家看(对话历史来源名，经`Vehicle::GetDisplayName`)。`GetName()`全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。
- **脚本**：不指定`scriptModName`(脚本没有ScriptMod)，停站时的上车/驾驶选项靠`milestoneNames={"vehicle_train"}`触发，脚本在`Resource/Story/vehicle_train.script`。
- **载具种类**：`static GetCategory()`返回`train`，`VehicleFactory::RegisterVehicle`注册。
- **`exitOffset*`**是车身局部坐标(车头+X、右侧+Y)的下车点，估计值，进游戏后调。

### TrainVehicle

- `sizeX/Y/Z`=2099/332/430(UE单位，车厢包围盒；原点在轨道基准面=线路曲线的高度，车轮落在高57的轨顶上)。
- `blueprintPath`=`/Game/Asset/Basic/Vehicle/Actor/BP_Train_Coach.BP_Train_Coach_C`：车头是载具蓝图(骨骼网格`SKM_Train_Coach`，只做运动学、不注册Chaos，第一视角在司机座位；`Tools/Internal/Props/make_train_actor.py`生成)。线路上的车和存车线上能开的车都用这个蓝图；后面三节车厢仍由主程序按`transitCars`拼成只显示网格的Actor。
- `transitMeshPath`=`/Game/Asset/Basic/Vehicle/Mesh/SM_Train_Coach.SM_Train_Coach`：蓝图加载失败时退回只显示网格的车头(静态网格，长边沿X)。`Tools/Internal/Props/fam_craft.py`建模。
- `transitCars`：四节编组(车头 + 两节中间车厢`SM_Train_Coach_Middle` + 尾车用同一车头网格`reversed=true`)，相邻两节原点相距`transitCarSpacing`=2.098(20.98米，见`Dependence/traffic/vehicle_mod.md`"多节车厢")，每节都能上车；触发盒每端缩进`transitBoxMarginX`=-100(1米)，两节之间隔2米。
- `exitOffset=(0,290,100)`(右侧车身中段)；`boardable=true`，`capacity=300`(四节，每节70多个座位)；`drivable`不设(默认false，能不能驾驶由车辆脚本给不给"驾驶"选项决定)。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`route_train`按`vehicleType`引用；`Forever`层`AVehicleElement`读取字段。
