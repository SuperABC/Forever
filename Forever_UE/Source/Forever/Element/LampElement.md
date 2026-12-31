# LampElement.h / LampElement.cpp

## 职责

`ALampElement`是一盏灯的基类Actor(不只路灯)。蓝图子类摆静态网格、`ULampDecalComponent`光斑和真实光源参数；C++负责亮度状态、近/远状态、真实光源的现场创建/销毁，以及灯杆ISM设置和光源参数的结构体。由`UForeverLampFrameworkComponent`生成路灯并驱动；房间灯不生成实例，只临时生成蓝图来读静态网格和`lights`(见`ForeverRoomLightFrameworkComponent.md`)。

## 关键设计

- **状态入口**：
  - `ApplyBrightness(float)`：框架在全城亮度变化时调用，实际只传0/1。保存`brightness`，触发蓝图事件`SetBrightness(newBrightness)`，再`RefreshLampEffects()`。
  - `SetBrightness(float)`是`BlueprintImplementableEvent`，蓝图可重写做额外表现。C++不靠它保证路灯的发光：走共享ISM的灯头材质由框架组件按`meshSettings`的材质槽/参数/亮灭值统一写一个共享MID(`ForeverLampFrameworkComponent.md`)；只要灯杆被收进ISM，Actor自己的网格就被隐藏，蓝图对自身网格材质的修改不显示。
  - `SwitchNear()`/`SwitchFar()`是`BlueprintNativeEvent`，C++默认实现只设`bNear`再`RefreshLampEffects()`；蓝图重写额外表现时要调父类。`IsNear()`就是当前状态，框架组件据此决定切换。
- **真实光源和Decal互斥**(`RefreshLampEffects`)：亮=`brightness>0`。

  | | 远 | 近 |
  |---|---|---|
  | 亮=1 | Decal显示，无真实光源 | 真实光源存在，Decal隐藏 |
  | 亮=0 | 都没有 | 都没有 |

  `RefreshLampEffects`创建/销毁真实光源后，用`GetComponents`找到全部`ULampDecalComponent`并调`SetLampActive(!bNear && lit, brightness)`，蓝图里不用写Decal节点。`BeginPlay`里刷新一次，初始远且灭时Decal隐藏。
- **真实光源由C++创建/销毁**，不在蓝图里预放Light组件(几千盏灯每盏一个已注册光源开销太大)。参数是蓝图Class Defaults里的`lights`数组(`FLampLightSettings`：点光/聚光、颜色、强度(cd)、衰减半径、聚光内外锥角、相对位置/旋转、是否投影，默认关投影)，一盏灯可有多个；空数组=这种灯没有真实光源。`CreateRealLights`对每条参数调`CreateLight`，设`IndirectLightingIntensity=0`(不进Lumen全局光照，和车灯一致)，设置相对位置/旋转并注册；已创建过则直接返回。`DestroyRealLights`销毁并清空。路灯的真实光源因此不产生间接光；**房间灯**由房间灯光组件调同一个`CreateLight`、但走它自己的注册路径，仍参与间接光照。
- **`CreateLight(owner, settings)`**是路灯和房间灯共用的静态工厂：按类型`NewObject`点光/聚光，设坎德拉强度、衰减半径、颜色、强度、是否投影、`Movable`，挂到owner根组件上但**不注册**；调用方负责设置相对位置/旋转并注册(房间灯光组件也用)。
- **灯杆ISM参数`meshSettings`**(`FLampMeshSettings`，蓝图Class Defaults里每种灯一份)：`emissiveMaterialSlot`(灯头材质槽下标，<0=没有)、`emissiveParameterName`、`emissiveStrengthOn/Off`(亮/灭值，亮度线性插值)、`cullDistance`(逐实例剔除，只对非Nanite网格生效，0=不剔除)、`castShadow`、`hasCollision`。`UForeverLampFrameworkComponent`按灯蓝图类读它来建共享ISM并创建灯头的共享MID。新增一种路灯只需新建`LampElement`蓝图子类、摆网格/Decal、填这些参数，不用改C++。
- **给房间当灯用**：房间mod把继承`ALampElement`的蓝图当家具摆。主程序临时生成一个Actor、读静态网格和`lights`后销毁，不跑事件图；`CreateRealLights`/`SetBrightness`等Actor逻辑不用于房间灯。要求灯罩材质能接受逐实例数据(现成的`M_RoomLamp`)、`lights`里`castShadows`打开(否则光穿墙)、光源放在灯的网格外面略下方。见`ForeverRoomLightFrameworkComponent.md`。
- 根组件是空`SceneComponent`，Tick关闭(状态只在变化时由框架组件推送)。灯不持有任何Core对象，没有`Init`。

## 依赖关系

- 依赖：`Element/LampDecalComponent`、UE `UPointLightComponent`/`USpotLightComponent`/`USceneComponent`。
- 被谁依赖：`UForeverLampFrameworkComponent`(生成路灯、读`meshSettings`、调`ApplyBrightness`/`SwitchNear`/`SwitchFar`)、`UForeverRoomLightFrameworkComponent`(临时生成蓝图读`lights`、用`CreateLight`建房间光源)、载具车灯通过路灯组件的`GetBrightness()`跟随开灯(不直接依赖本类)。
