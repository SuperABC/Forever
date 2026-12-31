# vehicle_offroad.h / vehicle_offroad.cpp

## 职责

`OffroadVehicle`(`vehicle_offroad`)：私家车(种类`car`)五款之一：方盒子越野车，军绿色，后门背备胎、车顶行李架。五款(`vehicle_supercar`/`vehicle_sedan`/`vehicle_fastback`/`vehicle_offroad`/`vehicle_bug`)在 mod 这一层只有外观(蓝图)、显示名和`size*`不同(2026-12-19 换成这五款，旧的两厢车`vehicle_hatchback`、城市SUV`vehicle_suv`已删)。

## 关键设计

- **显示名**：`GetDisplay()`返回"越野车"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- **外观**：`blueprintPath`=`/Game/Asset/Basic/Vehicle/Actor/BP_Car_Offroad.BP_Car_Offroad_C`，继承`AVehicleElement`的蓝图(Chaos物理)。模型是自己建的(`Tools/Internal/Props/fam_auto.py`，网格`SKM_Car_Offroad`)：骨骼`root`+四根轮骨`Phys_Wheel_FL/FR/BL/BR`，另有座位定位骨`seat_driver`、`seat_passenger_N`(只是位置，供以后把司机和乘客放进车里)；带简易内饰，车窗半透明；车灯是单独的灯罩网格。蓝图由`Tools/Internal/Props/make_vehicle_actors.py`生成，五款的网格、轮半径、车灯位置和手感参数(质量、引擎、变速箱、风阻、重心、转向角、抓地力、相机)各不相同，都写在那个脚本的表里(2026-12-19 按车型调过，见`Tools/Internal/Props/README.md`"私家车")；悬挂和驱动轮五款相同(后驱)。
- **脚本**：不指定`scriptModName`，"靠近弹出上车/驾驶"靠`milestoneNames={"vehicle_basic"}`触发(`Resource/Story/vehicle_basic.script`)。
- **载具种类**：`static GetCategory()`返回`car`，`basic.cpp`注册时传给`VehicleFactory::RegisterVehicle`，停车位按种类过滤。
- `size`=(499,206,190)是车身包围盒(UE单位cm，不含后视镜)；`sizeX`=车长，Core据此算倒车出库距离。`drivable=true`，下车点用默认值。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Forever`层`AVehicleElement`读取字段。
