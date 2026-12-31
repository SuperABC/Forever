# vehicle_mod.h / vehicle_mod.cpp

## 职责

`VehicleMod`：一种具体车型的行为/外观定义(比如`SupercarVehicle`/`SedanVehicle`/`FastbackVehicle`/`OffroadVehicle`/`BugVehicle`五款私家车、`BusVehicle`公交、`TruckBoxVehicle`等五款货车)。

## 关键设计

- **`SetProperty()`两段式**：具体子类在这里填下面所有字段，不在构造函数里赋值；构造函数只负责id/count这类登记，Core创建完实例后立刻调一次，和`StorageMod::SetProperty()`同一套约定。
- **`blueprintPath`**：指向一个继承`AVehicleElement`的蓝图类的资源路径(`/Game/.../BP_XxxElement.BP_XxxElement_C`)。Dependence/Basic层是纯C++，不能持有`UClass`指针，只能存路径字符串。**用"蓝图类路径"而不是"骨骼网格路径"**，是因为Chaos载具组件要求骨骼网格在Actor构造函数阶段就绑好，而`SpawnActor`不能给构造函数传参，"这个Actor长什么样"必须靠"用哪个`UClass`去生成"在生成前定下来。`UForeverTrafficFrameworkComponent`用这个路径`LoadClass<AVehicleElement>()`再`SpawnActor`。新增车型的完整流程见`Forever_UE/Tools/Internal/VehicleRig/README.md`。
- **轮子半径和重心不在这里**：它们是`AVehicleElement`蓝图里的变量(`wheelRadius`/`centerOfMassOffset`)，按车型在蓝图里填。
- **Script配置**：`scriptModName`(成员默认空串=脚本没有ScriptMod，Basic的各车型都是这样)+`milestoneNames`，和`JobMod`同一模式；用来驱动"靠近车辆弹出'上车'选项"，车辆自己的milestone脚本在`game_start`时`add_option`，选中后`enter_vehicle`。
- **下车点**：`exitOffsetX/Y/Z`，车身局部坐标(UE单位，X前/Y右/Z上)，默认车身左侧。下车前用它算世界坐标并检测站不站得下人，站不下就拒绝下车。`exitOffsetZ`默认100而不是0：车身Actor原点在车轮接地点附近，碰撞检测胶囊体是以给定点为中心，若用贴地高度当中心，胶囊下半截会整个扎进地板，永远报"被挡住"。
- **车型分类不是实例字段**：每个具体子类提供`static const char* GetCategory()`，通过`VehicleFactory::RegisterVehicle`的`CategoryFunc`注册，Core用`VehicleFactory::GetCategory(id)`/`GetIdsByCategory(category)`查，不需要为读种类创建临时实例。多个车型可共用一个种类名，停车位(`ParkingSlot::categories`)按种类挑车型。
  **种类必须非空**：`GetCategory()`漏写或返回空串时，注册会打警告，这种车的种类是空串、不匹配任何车位(Core不会替它猜一个种类)；ModTest的字段检查会判失败。
- **操控/搭乘**：`boardable`决定线路车辆能否搭乘(UE层`board_vehicle`据此决定能不能上)；`drivable`/`capacity`目前Core和UE层都没有读取——能不能驾驶实际由车辆脚本给不给"驾驶"选项决定。线路车辆运动学地沿线路移动，不接受玩家直接操控。
- **立方体占位外观**：`sizeX/Y/Z`——线路车没有`blueprintPath`、`transitMeshPath`也为空时，主程序按这个缩放`/Engine/BasicShapes/Cube`。
- **线路车的外观**(2026-12-13)：有`blueprintPath`就用这个载具蓝图(和停车位里的这种车同一个蓝图，远处运动学、按时刻表走，蓝图指定了线路控制器的在玩家附近打开物理)；没有蓝图时才用**`transitMeshPath`+`meshTransform`**：主程序拼一个只显示这个网格(静态或骨骼网格)、一直运动学的载具，`meshTransform`修正这个网格的缩放和朝向(`yawOffsetDegrees`)，Actor朝向每帧仍由行驶方向决定。只给网格的车主程序不调车灯接口，要有灯就把常亮的灯罩做进网格里(火车就是这样，见`Forever_UE/Tools/Internal/VehicleRig/README.md`"车灯")。
- **多节车厢**(2026-12-18)：只给网格的线路车可以在`transitCars`里列车头后面拖着的车厢(从前往后，每节一个网格，`reversed`=掉头摆，尾车可直接用车头网格)，相邻两节原点沿轨道相距`transitCarSpacing`(地图单位)。Core在`Route::Update`里从车头在线路上的弧长往后量，每节一个位姿(`Vehicle::GetCarPoses`)；主程序每帧按它摆。火车(`vehicle_train`)是车头+两节中间车厢+尾车。
  每节都能上车(2026-12-20)，整列车仍然只有一份脚本：选项、`board_vehicle`、上下车事件都按这辆车的名字走，脚本分不出也不用管是哪一节，主程序让玩家上离他最近的那节。
  每节各有一个触发盒，宽高按模型外扩，**车长方向每端外扩`transitBoxMarginX`**(UE单位，默认150，负数=比模型短)。多节车厢要填负数让相邻两节的盒子隔开(火车-100，中间隔2米)；重叠的话各节各自弹选项，人站在连接处会看到两个"上车"。`exitOffset*`对每一节都一样用。
- 带存档钩子(含命名计数器)，默认不存任何东西，见`common/mod.md`。

## 载具蓝图里的骨骼和插槽

- **轮子**：`CarMesh`的骨骼网格和`VehicleMovement.WheelSetups[i].BoneName`由蓝图子类 CDO 提供(Chaos 要求在构造函数阶段绑好，见`Forever/Element/VehicleElement.md`)。每个`BoneName`必须是骨架里真实存在的骨骼，至少4项：主程序按`[0]`/`[1]`的中点算前轴、`[2]`/`[3]`的中点算后轴(`ComputeWheelbase`/`GetFrontAxleLocation`)，`maxSteerAngle`覆盖只写到前两个；更多轮位只交给 Chaos，不参与这两项计算。轮子骨骼的局部Y是车轴(滚动)、局部Z是转向轴，`UVehicleWheelAnimInstance`按这个约定叠加旋转。内置模型的轮骨叫`Phys_Wheel_FL/FR/BL/BR`，但主程序只认`WheelSetups`里填的名字。
- **第一视角**：蓝图 Class Defaults 的`firstPersonSocket`是车身网格`CarMesh`上的插槽或骨骼名，留空=没有第一视角(见`Forever/Element/VehicleElement.md`"第一视角")。`firstPersonOffset`按车身局部坐标(+X前/+Y右/+Z上，UE单位cm)叠加，不随插槽朝向转。内置载具模型用`seat_driver`(坐垫上表面中心、人面朝+X)；只给网格的线路车(`SetupMeshOnly`)没有蓝图可填，主程序自动用网格上的`seat_driver`插槽，找不到就不提供第一视角。
- **飞机的螺旋桨**：`APlaneElement::propellerBoneName`默认`Propeller`，名字等于它的骨骼和所有以`<名字>_`开头的骨骼一起转，内置双发模型用`Propeller_L/R`；要换名字或转轴/转速，在飞机蓝图 Class Defaults 里改`propellerBoneName`/`propellerAxis`等属性。
- `seat_passenger_N`是内置载具模型和建模工具用的乘客位定位骨，主程序不读。`SendVehicleAction(action, socket)`的`socket`由蓝图自己选(内置坦克用`muzzle`)，网格上没有这个名字时退回车身组件的变换。

## 材质数据位

- **车灯亮度走图元自定义数据第0位**：内置载具灯罩材质`/Game/Asset/Basic/Vehicle/Material/MI_VehicleLamp_*`读`CustomPrimitiveData`第0位控制自发光；蓝图在`SetLightBrightness(brightness, bKinematic)`事件里去调灯罩组件的`SetCustomPrimitiveDataFloat(0, brightness)`(内置蓝图和 Sample 坦克都这样做，见`Tools/Internal/VehicleRig/README.md`"车灯")。自己给载具做的灯罩材质也按第0位读亮度。
- **流式渐变占用第1位**：`UStreamFadeComponent::kHiddenDataIndex=1`，载具(含停车替身)流式生成/销毁时，主程序把 Actor(含子 Actor)的骨骼/静态网格材质槽换成渐变模板，并往每个网格组件的图元自定义数据第1位写隐藏进度(0=完全显示，1=完全透明)，切回原材质前一直由它控制。所以载具的网格材质不要把第1位另作他用。这两套数据都只作用于普通网格组件的材质(ISM 的逐实例数据另见`map/building_mod.md`/`map/roadnet_mod.md`)。

## 依赖关系

- 依赖：`common/mod.h`。
- 被谁依赖：`vehicle_factory.h`创建它；`Core/traffic/vehicle.h`消费它；`Source/Forever/Element/VehicleElement`渲染它；具体实现在`Source/Basic/traffic/vehicle_*.h/.cpp`。
