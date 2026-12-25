# FurnitureCollision.h / .cpp

## 职责

家具阻挡碰撞在UE侧剩下的两件事：按网格资产是否带简单碰撞决定要不要开碰撞(`Apply`)，以及给碰撞体设统一的阻挡响应(`ApplyBlockingResponse`)。室内家具、露天家具、固定物品和窗的碰撞体都用这套响应。

## 关键设计

- **碰撞形状在网格资产里**：每个家具网格(`/Game/Asset/Room/Mesh/<名字>`)的简单碰撞由`Tools/Internal/Furniture/fam_*.py`和外形写在同一处、用同一批尺寸(`a.hit(...)`盒、`a.hit_capsule(...)`胶囊)；什么都不写时留一个包围盒，`a.no_hit()`把简单碰撞清掉。`import_furniture.py`把它写进资产的`BodySetup.AggGeom`，并把`CollisionTraceFlag`设成`CTF_USE_SIMPLE_AS_COMPLEX`(射线也打在这些简单碰撞上)。`FURNITURE_COLLISION_ONLY=1`可只改碰撞不重导网格。具体每件家具的形状和尺寸看脚本/数据，不在本文重复一份。
- **`Classify`和组合碰撞体**：室内家具和露天摆件/窗优先用`UCompoundCollisionComponent::BuildPacked`把资产自带的简单碰撞(盒/球/胶囊)按实例变换装进少量物理体(见`CompoundCollisionComponent.md`)。`Classify`把网格分成`Supported`(可装进组合体)、`Fallback`(含凸包/三角网或复杂碰撞当简单碰撞用)、`None`(没有碰撞)。`Supported`的网格由组合体负责碰撞，家具ISM自己设`NoCollision`；`Fallback`的网格保留ISM自己的碰撞，用`FurnitureCollision::Apply`。`None`不建碰撞体也不开ISM碰撞。
- **`Apply(UStaticMeshComponent*)`**：只给`Fallback`网格的ISM用。它看网格`BodySetup->AggGeom`元素数：有就`ApplyBlockingResponse`，没有就`SetCollisionEnabled(NoCollision)`。不是每个家具ISM都走这里；室内家具ISM在`ABuildingElement::BuildRoomFurniture`里只对`Fallback`调用它，外壳的Cube/Box fallback也由框架组件自行设`BlockAll`。调用方(`BuildRoomFurniture`/`BuildFurnitureCollision`)只在近处家具碰撞距离内为`Supported`网格建组合体，所以`Supported`的碰撞不随家具显示常驻。
- **`ApplyBlockingResponse(UPrimitiveComponent*)`**：开启`QueryAndPhysics`，对象类型`ECC_WorldStatic`，先对所有通道`Ignore`，再只`Block`：`ECC_Pawn`(玩家/市民)、`ECC_PhysicsBody`(投掷物/地上的物品)、`ECC_Visibility`和`ECC_Camera`。Visibility必须挡：Mannequin的脚部IK用Visibility球形射线找地面，否则站上家具盒顶时脚会塌进家具；Camera必须挡：弹簧臂探测默认走ECC_Camera，否则相机穿进家具。家具盒顶可以站，不能设成不可行走。
- **固定物品**和普通房间家具共用同一批收集、家具ISM和碰撞逻辑(`ABuildingElement::GatherFloorFurniture`/`BuildFurnitureCollision`)；它们没有`AssetMod`时由`Asset::IsFixture()`识别，显示/阻挡跟随所在房间的Near，不按距离流式。
- **代价/取舍**：组合体按每栋楼每层打包(`kFurnitureMaxExtent`限制水平跨度)，室内家具不长期带物理体；只有在家具碰撞距离内才建立。凸包/三角网网格退回ISM自带碰撞的旧形式，不能进组合体。具体打包规则和`Fallback`判定在`CompoundCollisionComponent.md`，不要在这里复制常量。

## 依赖关系

- 依赖：UE的`UPrimitiveComponent`/`UStaticMeshComponent`、网格资产的`UBodySetup`(`AggGeom`)；不依赖Core。
- 被谁依赖：`ABuildingElement`(房间家具、固定物品、露天家具的ISM和组合碰撞体)、`UForeverBuildingFrameworkComponent`(外壳的露天摆件/窗 fallback 和组合体)、`UCompoundCollisionComponent`的调用方。
