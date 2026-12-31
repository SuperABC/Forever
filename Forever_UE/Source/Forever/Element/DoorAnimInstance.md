# DoorAnimInstance.h

## 职责
`UDoorAnimInstance : UAnimInstance`：门动画实例的父类，只暴露两个只读变量，模型怎么动交给动画蓝图或它的子类：
- `OpenProgress`：开合度，0=全关，1=全开，按`DoorSpec::openSeconds`线性变化（缓动自己在动画蓝图里加）。
- `OpenSide`：+1/-1，这次往组件本地+Y（墙法线）一侧还是另一侧开，永远是远离触发者的一侧；平开门的动画可用它决定转向，推拉门忽略。

变量由`ADoorElement::ApplyOpenProgress`写入（推送，不是动画实例自己拉取），见`DoorElement.md`。没有`.cpp`——没有任何逻辑。

## 做一个新门（UE里）
1. 门是父类为`ADoorElement`的蓝图 Actor。mod 只在`DoorSpec::blueprintPath`里填这个门蓝图的路径（`Dependence/map/feature.h`），不直接指定网格、骨骼网格或动画类。
2. 门蓝图里所有要让主程序按门洞缩放的模型都挂在`DoorRoot`下；骨骼动画用自带的`DoorMesh`（骨骼网格组件），给它选骨骼网格和动画类。
3. 动画类可以是主程序的`DoorNativeAnimInstance`（按骨骼名驱动，不需要动画蓝图，见`DoorNativeAnimInstance.md`），也可以新建动画蓝图，父类选 **DoorAnimInstance**。在 AnimGraph 里对门扇骨用 Transform (Modify) Bone（旋转/平移量由`OpenProgress`驱动，需要的话乘`OpenSide`）→ Output Pose；也可以用 Sequence Evaluator 把`OpenProgress`映射到动画时间。
4. 不用骨骼动画时，重写`OnOpenProgressChanged(progress, side)`自己转动/移动网格。门蓝图的路径填进对应建筑/园区/房间 mod 的`doorSpecs[<门标签>]`（`Layout()`里），重新编译 mod。

## 注意
- `ADoorElement`按`DoorRoot`下全部网格在关门姿势的包围盒把模型对齐门洞：X、Z 分别缩放到门洞宽/高（`DoorSpec::widthScale`/`heightScale`非0时可直接给缩放倍数），厚度 Y 跟随宽度或高度缩放（`thicknessFollowsHeight`）。所以包围盒要包含整扇门（含门框）。
- 给`DoorMesh`的动画类不是`DoorAnimInstance`（或它的子类）时，门不会动，日志告警一次。
