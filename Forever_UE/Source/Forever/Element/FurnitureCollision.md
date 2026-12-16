# FurnitureCollision.h / FurnitureCollision.cpp

## 职责

家具的阻挡碰撞在UE这一侧的部分：只剩碰撞响应的设置。房间家具和固定物品(床之类)都在`ABuildingElement::BuildRoomFurniture`的ISM里，共用这一份。

## 关键设计

- **碰撞体存在网格资产里**(2026-12-07改，用户要求；之前是运行时`GetBoxes`按网格名把包围盒拆成几块、另建一个隐藏的立方体ISM当碰撞体)：
  每个家具网格(`/Game/Asset/Room/Mesh/<名字>`)的简单碰撞是1~7个盒子(可以带旋转)或胶囊，`BuildRoomFurniture`给每种网格的ISM开碰撞，每个实例各自带着资产的盒子。
  - 碰撞体在`Tools/Internal/Furniture/fam_*.py`里和外形**写在同一个函数里、用同一批数**(`a.hit(...)`/`a.hit_capsule(...)`)，外形改了碰撞跟着走；
    没写的=整个包围盒一个盒子；`a.no_hit()`和整件矮于8cm的(地毯)没有碰撞。结果进`furniture.json`的`collision`。
  - `import_furniture.py`把它写成资产的`BodySetup.AggGeom.BoxElems`(导入时顺手写；只改了碰撞可以设`FURNITURE_COLLISION_ONLY=1`只改碰撞不重导网格)，
    并把`CollisionTraceFlag`设成"复杂碰撞用简单碰撞代替"(射线也打在这几个盒子上，和以前用立方体时一样)。Interchange导入时自动生成的那个凸包被清掉。
  - 现在的分块(和改之前一样，2026-11-26用户逐类指定的)：

| 家具 | 盒子 |
|---|---|
| 床 | 床头板(到顶)；床身(到枕头顶0.60) |
| 沙发、扶手椅 | 靠背(厚0.20、到顶)；坐垫(两扶手之间、到0.50)；左右扶手(各宽0.15、到0.62) |
| 椅子、餐椅 | 靠背(到顶)；座面和椅腿(到0.47) |
| 电视柜 | 柜体(到0.45)；电视屏(柜顶中间的薄板，到顶) |
| 马桶 | 水箱(到顶)；座(到0.44) |
| 淋浴 | 只有背面中间的立管和花洒臂；底盘不挡，人能走进去 |
| 地毯 | 没有 |
| 其余 | 一个等于包围盒的盒子 |

  - 核对：`Tools/Internal/Furniture/inspect_furniture.py`会列出每个资产里存的盒子(日志搜`FURNITURE-INSPECT collision`)。
- **资产里没有简单碰撞的网格不挡人**：`BuildRoomFurniture`看`BodySetup.AggGeom`的元素数，0个就`NoCollision`。别的mod自带的家具/固定物品网格要挡人，资产里得有简单碰撞(以前是代码兜底给一个包围盒，现在不兜底了)。
- **`Apply(component)`**：看网格资产有没有简单碰撞，有就`ApplyBlockingResponse`，没有就`NoCollision`。室内家具ISM和露天房间的常驻ISM都走它。
- **`ApplyBlockingResponse(component)`**：`ECC_WorldStatic`，只Block `ECC_Pawn`、`ECC_PhysicsBody`、`ECC_Visibility`、`ECC_Camera`，其余忽略。
  Visibility是为了脚部IK，Camera是为了弹簧臂，原因见`BuildingElement.md`"房间家具"。
- **代价**：以前整栋楼的家具碰撞合在一个组件里，现在每种用到的家具网格各一个带碰撞的ISM组件(一栋楼最多五十来个)。帧率有没有受影响没测过。

## 依赖关系

- 依赖：引擎的`UPrimitiveComponent`。不依赖Core。
- 被谁依赖：`ABuildingElement`(房间家具和固定物品的ISM)。
