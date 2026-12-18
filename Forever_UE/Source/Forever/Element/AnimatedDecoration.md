# AnimatedDecoration.h / AnimatedDecoration.cpp

## 职责

带动画的自定义模型(2026-12-08)：`DecorationInstance::animationPath`非空时，`meshPath`是骨骼网格，这里建一个`USkeletalMeshComponent`循环播放那段动画。建筑(`ABuildingElement::BuildDecorations`，跟近处LOD显隐)和园区(`UForeverZoneFrameworkComponent::BuildDecorations`，常驻)共用；绿化区全走ISM，不支持。字段约定见`Source/Dependence/map/feature.md`"带动画的模型"。

## 关键设计

- **组件而不是Actor**：不生成蓝图Actor，只建组件挂到宿主上，生命周期和静态装饰完全一样(调用方存起来、离开LOD时销毁)。资产自带的蓝图用不上，只取骨骼网格和动画(比如牛是`/Game/Asset/Animal/Cow/SKM_Cow`加`A_Cow_Graze`等动画)。
- **单段动画模式**：`SetAnimationMode(AnimationSingleNode)` + `PlayAnimation(anim, true)`循环；`SetPosition`到随机起始时间，几头同一段动画的牛不同步。随机用`FMath`(纯表现，不进Core随机流和存档)。动画要原地动画(没有根运动)，否则模型会走出原位。
- **碰撞用资产自带的**(2026-12-08)：和静态模型一样，碰撞预设BlockAll，形状来自骨骼网格的物理资产(不模拟，碰撞体跟着骨骼走)；物理资产里没形状就没碰撞。牛的`PHYS_Cow_01`改成了胯部骨骼上一个立方体，见`Source/Basic/map/building_ranch.md`。
- **省开销**：不影响导航；`VisibilityBasedAnimTickOption=OnlyTickPoseWhenRendered`(看不见不更新姿势)，开`bEnableUpdateRateOptimizations`(远了降频)。Mobility是Movable(骨骼动画)。
- **预加载**：`WarmUp`加载网格和动画，追加进调用方的UPROPERTY数组持有防GC(`UForeverBuildingFrameworkComponent::animatedDecorationAssets`，在`WarmUpDecorations`里)。
- 加载失败打Warning返回nullptr，调用方跳过。

## 依赖关系

- 依赖：`map/feature.h`(`DecorationInstance`)、引擎`USkeletalMeshComponent`/`USkeletalMesh`/`UAnimSequenceBase`。
- 被谁依赖：`ABuildingElement`、`UForeverBuildingFrameworkComponent`(预加载)、`UForeverZoneFrameworkComponent`。
