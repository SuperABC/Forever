# PlaneElement.h / PlaneElement.cpp / PlaneWheel.h / PlaneWheel.cpp

## 职责

可驾驶飞机：停在机场停机位里、玩家走近选"驾驶"就能开的那架。线路上的飞机也是这个蓝图生成的，蓝图没有线路控制器，所以一直是运动学的、按 Core 时刻表走(见`VehicleElement.md`"线路车跟时刻表")；`Tick`在不模拟物理时不加飞行力，运动学时也不报"没有在模拟物理"的警告(玩家可能正搭乘)。两者共用`PlaneVehicle`这个车型，靠`vehicle_plane.script`的`on_route`区分谁提供"驾驶"选项。

## 关键设计

- **继承`AVehicleElement`**：白拿Chaos轮子(转向/滚动/手刹)、骨骼网格+物理、`Init`、近身"驾驶"选项、`ExitVehicle`、`Tick`写回位置、`LoadClass<AVehicleElement>(blueprintPath)`那条生成/按距离流式链路，`ForeverTrafficFrameworkComponent`一行没改。构造函数里把轮子改成3个：`[0]鼻轮(UPlaneWheelNose，转向)`、`[1][2]主轮(UPlaneWheelMain，手刹/刹车)`——蓝图`WheelSetups`的`BoneName`按这个顺序填。轮子都不带动力(`bAffectedByEngine=false`)，Chaos油门恒为0；关掉了Chaos自带的`DragCoefficient/DownforceCoefficient`，免得和手写阻力叠加。
- **输入**(2026-12-10 改)：按键由基类 `AVehicleElement` 统一注册，本类只重写用到的操控事件(`XXX_Implementation`，见 `VehicleElement.md`"统一操控")，不再有自己的 `SetupPlayerInputComponent`。`ControlMove`(WASD)：W=机头向下，S=机头抬升(`pitchCmd=-Y`)，D/A=向右/向左滚转(`rollCmd=X`)，**A/D同时**也给`SetSteeringInput`：地面轮子着地转向有效、滚转被忽略；空中轮子悬空转向无效、滚转有效，互不影响(`IsAirborne()`=没有任何轮子着地，轮子没配好时当作在空中)；松开时基类补发 (0,0) 归零。`ControlLook`=环视(镜头跟机身，不用控制器旋转)。`ControlWheel`(滚轮，每个有滚动的帧一次)=动力±`powerStep`(5)。`ControlBrake`(空格)=手刹，按下时还把动力`power`归零，防落地刹车后忘关动力溜车。`ControlFreeLook`(C)=自由环视。Q 下机(短按、被挡时长按强制)由基类处理。
- **螺旋桨动画**：飞机骨骼网格有螺旋桨骨骼`Propeller`，或者`Propeller_L`/`Propeller_R`这样带后缀的几根(自制的双发飞机)，桨叶和桨帽只绑在它上面。`Tick`里转速`propellerSpeed`以`propellerAccel`(1200度/秒²)向`|power|%*propellerMaxSpeed`(2400度/秒)靠拢，`propellerAngle`(度，BlueprintReadOnly)累加取模360；放在物理判断前，刚体没模拟时也转。**不需要动画蓝图**：和车轮同一个纯C++动画实例`UVehicleWheelAnimInstance`(见`VehicleWheelAnimInstance.md`)，它每帧在`PreUpdate`里问载具基类的虚函数`GetSpinningBone`(本类覆盖它，交出`propellerBoneName/propellerAxis/propellerAngle`；动画实例不认识本类)，`Evaluate`把骨骼局部旋转后乘一个绕`propellerAxis`(骨骼局部轴，默认(1,0,0)，转歪了在蓝图里改(0,1,0)/(0,0,1))转`propellerAngle`度的四元数。
- **线路上的表现**(2026-12-21，`IsFollowingRoute()`为真，即位置由Core决定，有人搭乘也算)：`Tick`在`Super::Tick`(按Core摆好、滚转0)之后调`UpdateRouteMotion`。
  - 速度、转弯角速度按相邻两次真正挪动之间的位置/朝向差和真实时间算(远处线路车隔几帧才摆一次也不会算错)。画面速度是真实秒的，时间压缩下线路飞机看起来约 750 km/h，所以弯道基本都会倾到上限。
  - 螺旋桨目标转速 = `propellerMaxSpeed × min(画面速度/topSpeed, 1)`，停站时按`propellerAccel`慢慢停。自己开时照旧按动力。
  - 倾斜：协调转弯 `atan(速度×转弯角速度/重力)`，限 `routeMaxBank`(30°)，离地低于 `routeBankGroundHeight`(2000cm，向下射线)按高度比例减小(跑道上滑行转弯不歪)，`routeBankInterpSpeed`(1.5)平滑；看不见又没人搭乘时不算倾斜(省射线)。参数都在蓝图 Class Defaults 的 Plane|Route 下。
  - 搭乘时追尾镜头跟着机身一起歪。
  - mod 想自己做：Post Tick 在这之后执行，可以直接覆盖滚转；`routeMaxBank=0`关掉倾斜，`propellerBoneName`清空关掉主程序转桨(自己用`SetBoneTransform`转)。
- **飞行力学**(每帧`Tick`，对`carMesh`施加**加速度**：`AddForce/AddTorqueInRadians`的`bAccelChange=true`，忽略质量，系数和飞机质量无关，单位cm/s²与rad/s²)：
  - 推力：机头方向，大小`power/100*maxThrustAccel`；
  - 阻力：`-k|v|v`，`k=maxThrustAccel/topSpeed²`(满动力时推力=阻力，所以`topSpeed`就是满动力极速)；
  - 升力：沿机体"上"，`g*(vF/stallSpeed)²`，`vF`是机头方向速度分量，`stallSpeed`时刚好=重力，封顶`maxLiftAccel`；倒飞时朝下，要推杆才能保持高度；
  - 速度朝机头对齐(`alignRate`，空中，权限随空速增长)：让飞机"贴着机头飞"，抬头就爬升；
  - 风标(`weathervaneAccel`，空中)：机头朝速度方向转，倾斜转弯时机头跟着转向；
  - 舵面角加速度：俯仰`pitchAccel`(0.6；压杆低头额外乘`pitchDownScale`=0.5，比拉杆抬头弱)、滚转`rollAccel`，权限随空速线性增长到`controlSpeed`(低速几乎打不动舵)；
  - 角速度阻尼(机体局部三轴，`pitch/roll/yawDamping`)：松杆后旋转自己停下，稳定角速度≈角加速度/阻尼。
  力和力矩都按机体局部轴合成、不用欧拉角，所以任意姿态(360度筋斗、倒飞、滚转)都成立。方向约定由`ω×r`推出：绕`-右轴`=机头抬升，绕`-前轴`=右翼下沉；若试飞发现方向反了，改`Tick`里这两处符号。
- **视角**：追尾视角，弹簧臂`bUsePawnControlRotation=false`，跟着机身姿态一起转(翻滚/特技时画面跟着转)；鼠标环视只改弹簧臂相对旋转(`lookYaw/lookPitch`)，无操作`recenterDelay`(10)秒后才以`recenterSpeed`(0.3，较慢)回正；按住C(`FreeLook`)视为操作中，不回正。弹簧臂长/高度是组件默认值，蓝图里可改。第一视角(基类，见`VehicleElement.md`"第一视角")的视线也用这对`lookYaw/lookPitch`(重写`GetFirstPersonLook`)，一样会回正。
- **无人时**：`BeginPlay`拉手刹+刹车拉住(停机位里不会滚走)；`PossessedBy`松开并清零动力；`UnPossessed`清零动力/舵量(基类拉满刹车)；无人且速度几乎为0时`Tick`不施力，让刚体能睡眠。空中没人时飞行力学照算，所以会无动力滑翔下去。
- **流式销毁**(2026-12-15)：`ShouldStreamOut`在基类的距离条件之外，还要绝对高度(世界坐标Z，不是离地高度)低于`streamOutMaxHeight`(10米)，或速度低于`streamOutMaxSpeed`(1米/秒，比如停在楼顶)才收回，所以空中没人的飞机会一直滑翔到落地。存档不记速度，滑翔途中存档再读会直着往下掉。
- **HUD**：玩家控制时`Tick`用`AddOnScreenDebugMessage(210, 0.1s, ...)`在左上角显示`动力 xx%  速度 xxx km/h  高度 xxx m`(和游戏时钟同一做法；高度是向下射线(`ECC_WorldStatic`)到地面的距离，打不到地退回世界Z)。
- **重心**：`centerOfMassOffset`(基类`AVehicleElement`的蓝图变量，Details的`Mass`，机体局部cm，+X=机头)由基类`BeginPlay`通过`SetCenterOfMass`叠加到物理资产算出的重心上，飞机构造函数里把默认值设成往机头方向300cm——重心靠后会把鼻轮翘起来。也可以直接在物理资产编辑器里选Root body，改Physics下的`COM Nudge`，两处别重复设置。
- **`PlaneWheel`**：`UPlaneWheelNose`(半径25、转向40度)/`UPlaneWheelMain`(半径30、手刹/刹车)，半径是估值；改半径的办法是在编辑器里基于这两个类各建一个蓝图子类改`WheelRadius`，再填进飞机蓝图的`WheelSetups[i].WheelClass`。

## 蓝图制作(UE5.7)

现在的飞机蓝图不用手工做：`/Game/Asset/Basic/Vehicle/Actor/BP_Plane_Prop`(网格`SKM_Plane_Prop`，双发螺旋桨，骨骼`Phys_Wheel_Nose/L/R`、`Propeller_L/R`)是`Tools/Internal/Props/make_vehicle_actors.py`从同类蓝图复制后换网格生成的(网格是自己建的，`import_rigs.py`导入)。下面的步骤是原理说明，自己做新飞机时参照(不要用`/Sample/Airplane`，那是独立mod插件的内容)。
1. 静态网格确认Nanite关闭，机头原本朝+Y；Modeling Mode→Xform→Transform烘焙：Rotation Z=-90、Uniform Scale=0.15(和路线飞机一致)，Accept。
2. 右键静态网格→Convert to Skeletal Mesh(Skeleton选Create New，Root在包围盒中心)。
3. 骨骼网格里启用Editing Tools，选Root按Ctrl+N新建三根骨并F2改名：`Phys_Wheel_Nose`、`Phys_Wheel_L`、`Phys_Wheel_R`，用Gizmo移到轮心(不刷权重也行，只是轮子模型不会转)。
4. Create Physics Asset：基元类型盒体，**取消"默认禁用碰撞"**；只保留Root一个body，Physics Type=Simulated，质量约1500kg，阻尼0。
5. 蓝图：`/Game/Asset/Basic/Vehicle/Actor/BP_Plane_Prop`，父类`PlaneElement`；`CarMesh`的Skeletal Mesh设为上面的骨骼网格(Anim Class不要改)；`Vehicle Movement`的`Wheel Setups`三项的`Bone Name`依次填鼻轮、左主轮、右主轮骨名；Details的`Plane|Flight`/`Plane|Control`分类调手感。路径要和`PlaneVehicle::blueprintPath`(`/Game/Asset/Basic/Vehicle/Actor/BP_Plane_Prop.BP_Plane_Prop_C`)一致。
6. 蓝图没做好之前飞机不生成(`LoadClass`失败只打警告)，其余不受影响。

- **不弹跳**：`BeginPlay`给`carMesh`设恢复系数0、合并模式Min的运行时物理材质；轮子`SuspensionDampingRatio=1.2`(过阻尼)，高空坠落不会被弹起。
- **升力配平**：基础升力=`g*min((前向速度/stallSpeed)²,1)`，封顶在重力，速度再高松杆也平飞；多余升力只来自迎角(`aoaLiftGain`)，所以拉杆才爬升(基础升力不能随速度无限增长，否则高速时净向上+风标把机头带上去，正反馈越飞越抬头)。`stallSpeed`默认4500cm/s(约160km/h)，滑行初期升力很小。
- **负动力**：`minPower`(默认-50)~100，负值=沿机头反方向推力，用来减速和地面倒车；HUD直接显示负百分数。
- **推重比与失速**：`maxThrustAccel`默认800(约0.8g)，满动力也托不住垂直上爬；空中前向速度<`stallSpeed`时机头受`stallPitchAccel`×(1-速度/stallSpeed)的低头力矩(轴=机头x向下，垂直向上时补低头偏置)，垂直爬到速度耗尽会自己翻下来。
- **环视范围**：yaw不限制(规整到±180，可看正后方)，pitch ±80度。

## 依赖关系

- 依赖：`VehicleElement`(基类)、`PlaneWheel`、`VehicleWheelAnimInstance`(螺旋桨)、按键经基类的操控事件进来，本类不直接用`ForeverKeyBindingSubsystem`。
- 被谁依赖：`PlaneVehicle::blueprintPath`指向的蓝图以它为父类。
