# VehicleWheelFront.h / VehicleWheelFront.cpp

## 职责

`UVehicleWheelFront`：**前轮配置**——参与转向(`MaxSteerAngle=40`)，不参与手刹。是`AVehicleElement`构造函数里`WheelSetups[0..1]`的默认`WheelClass`。

## 关键设计

- **`bAffectedByEngine=false`显式写出来**：它在`UChaosVehicleWheel`里默认就是false，但`AxleType`默认`Undefined`时`SetupVehicle()`直接用这个原值决定`EngineEnabled`，并不是由差速器决定是否驱动。驱动轮是`UVehicleWheelRear`(显式true)，配合`DifferentialSetup`默认的后轮驱动。
- `WheelRadius=35`是估值，**和模型实际轮子半径不一定对应**。按车型改半径不要建蓝图子类，直接在`AVehicleElement`蓝图里填`wheelRadius`，`BeginPlay`里会按轮位覆盖(`SetWheelRadius`)，因为Chaos建物理时读的是轮子类CDO、没法按实例改。转向角和抓地力也可在`AVehicleElement`蓝图的`maxSteerAngle`/`wheelFriction`里覆盖；悬挂行程(8/8)等仍读这里的类默认值，没法按车型改。
- `FrictionForceMultiplier=3`；刹车扭矩`MaxBrakeTorque=3000`、`MaxHandBrakeTorque=6000`(引擎默认值的两倍，见`.cpp`)。

## 依赖关系

- 依赖：`UChaosVehicleWheel`。
- 被谁依赖：`AVehicleElement`(`WheelSetups[0]`/`[1]`)。
