# CompoundCollisionComponent.h / .cpp

## 职责

`UCompoundCollisionComponent`：只碰不画的组合碰撞体。一个组件就是一个物理体，里面装很多个简单形状(盒子/球/胶囊)。
用来代替"每个实例一个物理体"的ISM碰撞：现在用在每栋楼的外壳上(`UForeverBuildingFrameworkComponent::BuildShellCollision`，见`Framework/ForeverBuildingFrameworkComponent.md`"外壳ISM只画不碰")。

## 用法

一般直接用`BuildPacked(owner, 挂到哪个组件, 实例列表, 设碰撞响应)`：按下面的打包规则建好一批组合体并注册，返回它们。现在用在每栋楼的外壳(`UForeverBuildingFrameworkComponent::BuildShellCollision`)和近处家具(`ABuildingElement`)。

单个用：`NewObject`、`AddMeshCollision(网格, 实例的世界变换, 组件注册后的世界变换)`把网格资产自带的简单碰撞按实例变换(可带非均匀缩放，用引擎的`GetFinalScaled`)摆好、换算到组件空间，然后设碰撞响应、`SetupAttachment`、`RegisterComponent`。`OnRegister`把形状拷进自己的`UBodySetup`(`CTF_UseSimpleAsComplex`，盒子/球/胶囊不需要烘焙)。注册后一般不再改形状；唯一的例外是按编号删(下面"编号")。

## 打包(2026-12-19，用户定)

家具、窗、摆件都是mod指定的，规则要对任何网格都成立：
- **按形状数**：每个组合体最多`kMaxShapes`(32)个形状；一件网格本身超过32个的单独一个。
- **按空间**：按层(`kLayerHeight`，4米)分开，层内按Z字形曲线(2米一格)排序。室内家具一包里实例中心的水平跨度超过`kFurnitureMaxExtent`(10米，用户定)就另起一包；外壳(墙、楼板、窗、露天摆件)不限跨度——墙和楼板是大块盒子，10米里只有几块，限了会切成6万个组合体(实测开局多7秒、UObject多10万)，所以只按形状数切。
- **放不进的退回原做法**：`Classify`把网格分成三种——只有盒子/球/胶囊的`Supported`进组合体；有凸包等其它形状、或者"复杂碰撞当简单碰撞用"的`Fallback`，调用方让这种网格的ISM照旧自己带碰撞(每个实例一个物理体，和改之前一样，第一次遇到打一条日志)；资产里没有碰撞的`None`不建碰撞(和`FurnitureCollision::Apply`一致)。

## 编号(2026-12-22)

`FCompoundCollisionItem::tag`(≥0才记)：调用方自己的编号，记在这件网格的每个形状上。`GetTags`列出一个组合体里有哪些编号；`RemoveTag(编号)`把带这个编号的形状删掉，已经注册的话把形状重新拷进`UBodySetup`并`RecreatePhysicsState`(只重建这一个物理体，最多32个形状)，删光了就关掉碰撞。
现在只有窗用：编号=这栋楼的第几扇窗，窗被打碎时删掉它的形状(`Framework/ForeverWindowFrameworkComponent.md`)。

## 关键设计

- 不可见、不投影、不产生重叠事件、不影响导航、`Static`：不进渲染场景，没有渲染代理。
- **一个物理体别装太多形状**：引擎的场景查询(射线、扫掠、重叠)对物理体的形状是逐个检查的(`SQVisitor.h`，每个形状先测一次包围盒)，几千个形状的物理体让附近的每次查询都慢几个数量级，所以有上面的打包规则。也别切太碎，每个组合体本身是一个组件加一个BodySetup。物理模拟那边Chaos会给多形状物理体建包围盒层次，不受影响。
- `CalcBounds`用形状的轴对齐包围盒。

## 依赖关系

- 依赖：引擎`UPrimitiveComponent`、`UBodySetup`/`FKAggregateGeom`。
- 被谁依赖：`UForeverBuildingFrameworkComponent`(每栋楼的外壳碰撞)、`ABuildingElement`(近处家具的碰撞)。
