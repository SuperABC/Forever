# vehicle_hatchback.h / vehicle_hatchback.cpp

## 职责

`HatchbackVehicle`(`vehicle_hatchback`)：私家车(种类`car`)三款之一：两厢小车，红色。三款(`vehicle_sedan`/`vehicle_hatchback`/`vehicle_suv`)除了外观(蓝图)、显示名和`size*`完全一样。

## 关键设计

- **显示名**：`GetDisplay()`返回"两厢车"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- **外观**：`blueprintPath`=`/Game/Asset/Vehicle/Actor/BP_Car_Hatch.BP_Car_Hatch_C`，继承`AVehicleElement`的蓝图(Chaos物理)。模型是自己建的(`Tools/Internal/Props/fam_car.py`)：骨骼`root`+四根轮骨`Phys_Wheel_FL/FR/BL/BR`，另有座位定位骨`seat_driver`、`seat_passenger_1..4`(只是位置，供以后把司机和乘客放进车里)；带简易内饰，车窗半透明；车灯是单独的灯罩网格。蓝图由`Tools/Internal/Props/make_vehicle_actors.py`生成，质量/扭矩/相机三款相同，只有网格、轮半径、车灯位置不同。
- **脚本**：不指定`scriptModName`，"靠近弹出上车/驾驶"靠`milestoneNames={"vehicle_basic"}`触发(`Resource/Story/vehicle_basic.script`)。
- **载具种类**：`static GetCategory()`返回`car`，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤。
- `size`=(406,176,151)是车身包围盒(UE单位cm，不含后视镜)；`sizeX`=车长，Core据此算倒车出库距离。`drivable=true`，下车点用默认值。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Forever`层`AVehicleElement`读取字段。
