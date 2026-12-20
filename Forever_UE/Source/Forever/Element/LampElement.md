# LampElement.h / LampElement.cpp

## 职责

`ALampElement`：一盏灯的基类Actor(不只路灯)。Mesh、灯头动态材质、光斑Decal都在Blueprint子类里摆(父类选`LampElement`，路径见
`roadnet_jing.cpp`的`LAMP_BLUEPRINT_PATH`)。C++负责三个状态入口，以及近处真实光源的创建/销毁。由
`UForeverLampFrameworkComponent`生成并驱动。

## 关键设计

- **三个状态入口**：
  - `ApplyBrightness(float)`(C++调用)：昼夜亮度，目前只取0(关)/1(开)。记下亮度，触发蓝图事件`SetBrightness`，再`RefreshLampEffects()`。
  - `SetBrightness(float)`(`BlueprintImplementableEvent`)：**在蓝图里实现**，对灯头材质的动态实例设`EmissiveStrength`
    (资产`M_Street_Light_Emission`的参数)，倍率在蓝图里调。
  - `SwitchNear()`/`SwitchFar()`(`BlueprintNativeEvent`)：玩家走近/走远。C++默认实现=设置`bNear`后`RefreshLampEffects()`，蓝图重写时要调父类。
    `IsNear()`就是当前状态，框架组件直接用它判断要不要切换。
- **近处用真实光源，远处用Decal，二者只生效一个**(`RefreshLampEffects`统一对齐，三个入口都走它)：

  | | 远 | 近 |
  |---|---|---|
  | 亮度>0 | Decal显示、无真实光源 | 真实光源存在、Decal隐藏 |
  | 亮度=0 | 都没有 | 都没有 |

- **真实光源由C++现场创建/销毁**，不在蓝图里预放Light组件(几千盏灯每盏一个已注册的光源组件开销太大)。参数是蓝图Class Defaults里的
  `lights`数组(`FLampLightSettings`：点光/聚光、颜色、强度(cd)、衰减半径、聚光内外锥角、相对位置/旋转、是否投影，默认关投影)，
  一盏灯可以有多个。创建=`NewObject`+Movable+挂到根+`RegisterComponent`，销毁=`DestroyComponent`。`lights`为空=这种灯没有真实光源。
- **Decal是可选组件**：`ULampDecalComponent`(见`LampDecalComponent.md`)，蓝图里按需添加；`RefreshLampEffects`用`GetComponents`找到全部并调`SetLampActive`，
  蓝图里不用写Decal的节点。`BeginPlay`里刷新一次，让Decal初始隐藏。
- **灯杆ISM参数`meshSettings`**(`FLampMeshSettings`，蓝图Class Defaults里填，每种灯一份)：灯杆网格不由Actor渲染而是进全城共享ISM时，
  `UForeverLampFrameworkComponent`按这种灯的蓝图类读它来建ISM：`emissiveMaterialSlot`(灯头材质槽，<0=没有)、`emissiveParameterName`、
  `emissiveStrengthOn/Off`(亮/灭时的参数值，亮度线性插值)、`cullDistance`(逐实例剔除，非Nanite才生效，0=不剔除)、`castShadow`、`hasCollision`。
  新增一种路灯只需要新建`LampElement`的蓝图子类、摆网格/Decal、填这些参数，不用改C++。
- 根组件是空`SceneComponent`，Tick关闭(状态只在变化时由框架组件推送)。灯不持有任何Core对象，没有`Init`。

## 当房间灯用(2026-12-20)

房间mod把这种蓝图当家具摆进房间时，主程序只读它的静态网格和`lights`，不生成实例，事件图不会跑，见`ForeverRoomLightFrameworkComponent.md`。
要求：灯罩材质读逐实例数据0(现成的`M_RoomLamp`)；`lights`里`castShadows`要开，不然光会穿墙；光源放在灯的网格外面(略低于灯面)。
`CreateLight(owner, 参数)`按一条参数建光源，路灯和房间灯共用。

## 不参与间接光照(2026-12-19)

只说路灯；房间灯参与。


`CreateRealLights`建的真光源都设`IndirectLightingIntensity=0`，不进Lumen全局光照(同车灯，见`Element/VehicleElement.md`)。
半径、亮度等仍由路灯mod的`FLampLightSettings`决定。

## 依赖关系

- 依赖：`Element/LampDecalComponent`、UE `UPointLightComponent`/`USpotLightComponent`。
- 被谁依赖：`Framework/ForeverLampFrameworkComponent`。
