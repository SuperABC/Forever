# ForeverRoomLightFrameworkComponent.h / .cpp

## 职责

房间灯光的画面。每个房间多亮由Core算(`Core/map/room_light.md`)，这里把亮度推给灯罩、窗户和真光源。

## 关键设计

- **灯是家具**：房间mod用`AddFurniture`(或建筑mod用`AssignFurniture`)摆，资产路径填继承`ALampElement`的蓝图。`ABuildingElement::GatherFloorFurniture`认出这种类，近处LOD建这一层家具时交给`AddLamps`，拆近处LOD时`RemoveLamps`。摆在露天房间的也一样。
- **不生成灯Actor**：全城几千个房间、上万盏灯，一盏一个Actor太贵。每种灯蓝图第一次见到时临时生成一个，读出静态网格组件和`lights`参数(`FLampTemplate`)就销毁；同一栋楼同一种网格合成一个ISM。所以灯蓝图里只放外形和光源参数，事件图不会跑。
- **灯罩亮度**：ISM的逐实例数据0=房间亮度。灯罩材质要读它：`/Game/Asset/Basic/Room/Material/M_RoomLamp`是现成的(参数`Color`、`EmissiveStrength`尼特)，mod做新灯时从它建材质实例。材质不读逐实例数据的灯罩会一直按材质自己的样子显示。
- **放大的灯照得更远**：摆放缩放s倍的灯，照射范围乘s，光强乘s²(发光面积)。大房间靠放大灯来照亮，不多放。
- **真光源**：每个房间只有一两盏灯，所以名额主要留给门窗外看得见的别的房间。同时最多`maxRealLights`盏灯，都带阴影、参与间接光照(和路灯车灯不同)。每`selectInterval`秒、玩家换房间或有房间亮度变了时重新挑：只考虑玩家同一层的灯，先玩家所在的房间，有剩再给`neighborDistance`(20米)内别的亮着灯的房间，都是近的先。玩家站在街上时，1楼亮着灯的店也会分到。`fadeSeconds`(0.3秒)淡入淡出，名额满时新灯等旧灯淡完。光源组件由`ALampElement::CreateLight`建，挂在框架Actor上。
- **窗户**：窗在常驻外壳ISM里，逐实例数据5=所属房间的亮度、6=房间的随机数(`WindowSeed`，住宅0~1、其它房间1~2)，建外壳时由`UForeverBuildingFrameworkComponent`登记给`AddWindow`。有真光源的房间窗户写0，直接看见屋里。材质`/Game/Asset/Core/Window/Material/M_WindowGlass`(`Tools/Internal/Props/import_props.py`的`build_window_master`)：上亮下暗，每个房间明暗色温略有不同，住宅有一部分拉着窗帘，离得近时变弱。亮到1时的发光是材质参数`LitNits`(4.2尼特，2026-12-20用户嫌太亮两次调低：25→12.5→4.2)，15米内只剩`NearShare`(0.4)倍，40米外是全亮。
- 窗被打碎后换上的发光假窗(`ForeverWindowFrameworkComponent.md`)也用`AddWindow`登记，带`bPushNow`：中途加进来的马上写上房间现在的亮度。原来那扇窗的登记留着(实例已经缩到看不见)。
- 亮度变化只调`SetCustomDataValue`，引擎只更新变了的实例，不重建组件。

## 性能(2026-12-20，史诗画质1080p，`perf_config.json`小地图，玩家在屋里)

每帧毫秒(两次平均)，0盏=只有灯罩发光：

| 房间 | 0盏 | 实际盏数 | 多花 |
|---|---|---|---|
| 公寓 | 18.1 | 2盏 19.7 | 1.6 |
| 办公室 | 19.2 | 2盏 20.9 | 1.7 |
| 服装店 | 19.5 | 1盏 20.7 | 1.2 |
| 超市 | 19.3 | 1盏 19.5 | 0.2 |
| 汉堡厂 | 21.3 | 2盏 22.4 | 1.1 |

几乎全是GPU时间：阴影投射计算、阴影贴图、直接光照。最早每4米挂一盏时，公寓10盏要多4毫秒以上，所以改成一间一两盏。光源不进体积雾(`SetVolumetricScatteringIntensity(0)`，室内看不出来)。
窗户、灯罩和Core的计算合起来0.1~0.7毫秒。试过把局部光的虚拟阴影降档(`r.Shadow.Virtual.SMRT.RayCountLocal=0`、`ResolutionLodBiasLocal=1`)，10盏时只省0.4~0.8毫秒，没采用。

## 依赖关系

- 依赖：`Core/map/room_light`、`Element/LampElement`(光源参数)。
- 被谁依赖：`AForeverFrameworkActor::Tick`(每帧推进)、`ABuildingElement`(登记灯)、`UForeverBuildingFrameworkComponent`(登记窗)。
