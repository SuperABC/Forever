# PlaneWheel.h / PlaneWheel.cpp

## 职责

飞机的两种轮子配置：`UPlaneWheelNose`(鼻轮)、`UPlaneWheelMain`(主轮，左右各一)。

## 关键设计

- **飞机的推力是直接作用在机身上的力**(见`PlaneElement.md`)，轮子不带动力(`bAffectedByEngine=false`)，只负责转向、滚动和刹车。
- **鼻轮**(`WheelSetups[0]`)：参与转向(`MaxSteerAngle=40`)，不参与刹车/手刹/驱动；半径21。**主轮**(`WheelSetups[1]`、`[2]`)：不转向，参与刹车和手刹(Space)，用来在地面刹停/停机位驻车；半径31.5。
- 两个类的摩擦系数都是3，悬挂行程8/8，`SuspensionDampingRatio=1.2`(过阻尼，落地不回弹)。
- **半径是估值**，按飞机模型的轮子大小调：飞机是基类`AVehicleElement`里的特例，轮子类不同(鼻轮和主轮半径也不同)，所以不用基类那个"四个轮子同一个半径"的`wheelRadius`覆盖，而是在这两个类里设默认半径；要按车型改就建蓝图子类改`WheelRadius`，再填进飞机蓝图的`WheelSetups[i].WheelClass`。

## 依赖关系

- 依赖：`UChaosVehicleWheel`。
- 被谁依赖：`APlaneElement`构造函数里把`WheelSetups`的三个轮子指派成这两个类。
