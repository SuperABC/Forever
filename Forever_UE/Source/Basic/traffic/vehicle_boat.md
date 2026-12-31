# vehicle_boat.h / vehicle_boat.cpp

## 职责

`BoatVehicle`(`vehicle_boat`)：vehicle域的默认实现之一，可驾驶的船(目前是一艘拖网渔船)。

## 关键设计

- **显示名**：`GetDisplay()`返回"船"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- 载具种类`boat`(`GetCategory()`)：港口的船位(`building_port`，`ParkingSlotSpec`里`categories={"boat"}`、`stocked=true`、`offRoad=true`)开局由`Traffic::InitStockedVehicles`各停一艘；普通车位不收`boat`。
- `blueprintPath`=`/Game/Asset/Basic/Vehicle/Actor/BP_Boat_Trawler.BP_Boat_Trawler_C`，蓝图继承`ABoatElement`(见`Forever/Element/BoatElement.md`)；模型是自己建的拖网渔船(`Tools/Internal/Props/fam_craft.py`，带驾驶室内饰和5个座位定位骨)，蓝图由`Tools/Internal/Props/make_vehicle_actors.py`生成；蓝图没做好时`SpawnCar`的`LoadClass`失败只打警告，船不生成。
- 没有`transitMeshPath`/航线：`boardable=false`、`capacity=0`，暂时没有公交船。
- 脚本：不指定`scriptModName`(脚本没有ScriptMod)，`milestoneNames={"vehicle_boat"}`(`Resource/Story/vehicle_boat.script`)，只有"驾驶"选项(进入`enter_vehicle`)。上船/下船走载具通用链路(`ApplyEnterVehicle`/`ExitVehicle`)，下船后船留在水上(`ParkPlayerVehicle`在不在房间里时是空操作)。
- `size`=(2224,654,1092)(高度含桅杆)、`exitOffset`=(0,-450,300)(左舷外、抬高)。另一款船是快艇，见`vehicle_speedboat.md`。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 模型资产

模型的材质合并(不透明部分一个槽 `VehiclePacked` + 车窗玻璃)和自动 LOD 见 `vehicle_common.md`。

## 依赖关系

- 依赖：`traffic/vehicle_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Forever`层`ABoatElement`读取字段。
