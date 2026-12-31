# VehicleWheelAnimInstance.h / VehicleWheelAnimInstance.cpp

## 职责

`UVehicleWheelAnimInstance`(+ `FVehicleWheelAnimInstanceProxy`)：**纯C++驱动车辆轮子骨骼的滚动/转向动画**，绕开Animation Blueprint节点图，不需要在编辑器里手工搭动画蓝图。也驱动飞机螺旋桨骨骼的旋转。

## 关键设计

- **重写`FAnimInstanceProxy::Evaluate()`**：`PreUpdate()`(游戏线程)从`UChaosWheeledVehicleMovementComponent`读每个轮子的滚动角/转向角写进`WheelPoses`，`Evaluate()`(可能在工作线程)读，两者之间不加锁，因为`FAnimInstanceProxy`本身保证`PreUpdate`和`Evaluate`不会同时跑。
- **在轮骨的局部坐标系上叠加旋转**：骨骼局部Y是车轴(滚动)、Z是转向轴，所以导入的骨骼必须是"identity旋转、Y朝车轴"的约定(glTF导入的骨骼满足)，见`Forever_UE/Tools/Internal/VehicleRig/README.md`。轮子骨骼名取自`WheelSetups[i].BoneName`。
- **视觉滚动转速限速**：`UChaosVehicleWheel::GetRotationAngle()`是物理里的真实滚动角，车速一高每帧变化量很大，视觉上像抽风。所以每帧只累加"物理真实变化量"和"允许最大变化量(`MaxWheelSpinDegreesPerSecond`，默认1080度/秒=3圈/秒)"里更小的那个，只影响视觉，**不影响驾驶手感**。该值是`UPROPERTY(EditDefaultsOnly)`，不同车型可按轮子大小各调。
- **一直转的骨骼(螺旋桨之类)**：owner是`AVehicleElement`时通过`SetSpinOwner`设置，`PreUpdate`每帧问它的虚函数`GetSpinningBone`(骨骼名/局部轴/累计角度，基类返回false)，有的话`Evaluate`叠加到那根骨骼上；名字是`<骨骼名>_xxx`的同族骨骼一起转(双发飞机的`Propeller_L`/`Propeller_R`)。本类只认识`AVehicleElement`，不认识任何具体的载具子类；飞机在`APlaneElement::GetSpinningBone`里把螺旋桨交出来。头文件里`AVehicleElement`只前向声明，`TWeakObjectPtr`赋值需要完整类型，所以实现在`.cpp`。
- **载具登记的任意骨骼变换**(2026-12-10)：`PreUpdate`每帧从`AVehicleElement::GetBoneTransforms()`拷一份(`ExtraBones`)，`Evaluate`在骨骼自己的参考姿势坐标系里叠加：平移(按骨骼参考旋转转过去再加)、旋转(后乘)、缩放(相乘)。数据来自`AVehicleElement::SetBoneTransform`，本类不关心是炮塔还是机械臂。轮骨不要用它(轮骨的旋转来自物理)。
- **骨骼链位移**(2026-12-10)：`AVehicleElement::SetBoneChainPhase(prefix, phase, stride)`登记。第一次`Evaluate`时按前缀在骨架里找出所有骨骼、按名字排序成一圈(骨骼名带固定位数的序号，字典序=顺序；这些骨骼必须同一个父骨骼)；之后每帧把第 i 根的姿势换成"第 i 根参考姿势"和"第 (i+stride) 根参考姿势"的插值(`FTransform::Blend`，比例=`phase`的小数部分)。`phase`每走过 1，每根骨骼正好到了第 stride 根的位置，画面和 `phase`=0 相同，所以可以一直累加。用途：履带板(每块板一根骨骼，stride=同型的板隔几块重复)、传送带、链条。要求同型的元件在各自骨骼局部坐标里形状相同，骨骼的参考旋转要跟着元件的朝向。当前 LOD 里链上有骨骼被裁掉时整条链保持参考姿势。先处理骨骼链(整根替换)，再处理叠加变换和轮子。
- 车身组件通过`SetAnimInstanceClass(UVehicleWheelAnimInstance::StaticClass())`在`AVehicleElement`构造函数里指定；`transient`类。

## 依赖关系

- 依赖：`UChaosWheeledVehicleMovementComponent`、`AVehicleElement`(`GetSpinningBone`)。
- 被谁依赖：`AVehicleElement`/`APlaneElement`的`CarMesh`。
