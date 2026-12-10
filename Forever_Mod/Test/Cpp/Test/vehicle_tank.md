# vehicle_tank.h / vehicle_tank.cpp

## 职责

`TankVehicle`(`vehicle_tank`)：一辆可驾驶的 T-34-85 坦克，用来验证"一个复杂载具完全由外部 mod 提供"(2026-12-10)。主程序(Core 和 UE)里没有任何坦克专用的代码：模型、操控逻辑、炮弹、特效都在 Test 里，主程序只提供通用能力(载具基类的统一操控事件和驱动接口、蓝图直接执行 Change、任意 Actor 的 `spawn_actor`/`spawn_effect`)。

## 放在哪

| 内容 | 位置 |
|---|---|
| mod 类(只填蓝图路径、尺寸、下车点、脚本名) | `Forever_Mod/Test/Cpp/Test/vehicle_tank.{h,cpp}`，编进 `Test.dll`，`mod_test.cpp` 里注册 |
| 开炮脚本 | `Forever_Mod/Test/Resource/vehicle_tank.script` |
| 模型、材质、贴图、物理资产 | Test 迷你工程插件 `/Test/T-34-85/{Models,Materials,Textures}`，流程见 `UE/Test/Scripts/TANK.md` |
| 蓝图和特效 | `/Test/T-34-85/Actor/{BP_TankElement,BP_TankWheel,BP_TankShell}`、`/Test/T-34-85/Effects/{NS_Exhaust,NS_ShellBurst,BP_ShellExplosion}`，全部由 `UE/Test/Scripts/make_tank_blueprints.py` 生成(在主工程的编辑器里跑，资产直接存进 Test 的插件目录) |

## 关键设计

- **种类是 `truck`**(`GetCategory`)：出现在卡车车位里，组织的送货卡车也会随机抽到它，这时由主程序的 AI 驾驶。
- **mod 类不含操控逻辑**：`SetProperty` 只写 `blueprintPath`、包围盒尺寸、下车点(车体左侧)、`milestoneNames = { "vehicle_basic", "vehicle_tank" }`(前者是主程序自带的"上车"等选项，后者是本 mod 的开炮脚本)。怎么开是蓝图决定的。
- **坦克蓝图 `BP_TankElement`**(父类主程序的 `AVehicleElement`，事件图 138 个节点，全部由脚本生成)：
  - **轮子**：每侧 5 个负重轮参与物理(`BP_TankWheel`：不跟转向输入摆、不用 Chaos 引擎、侧向抓地力调低)，诱导轮和主动轮悬空不进物理。`WheelSetups` 的前 4 个是最前、最后两对(主程序的 AI 用它们算轴距)。
  - **差速转向**：指令只有两个数，`ForwardCommand`(前进速度)和 `TurnCommand`(转向量)。每帧(`Tick`)左侧 5 个轮子的目标速度 = 前进 + 转向，右侧 = 前进 − 转向，各调一次主程序的 `DriveWheelsAtSpeed`。静止时打方向就是原地转，行进中就是走曲线。转向量随车速线性收敛到 `HighSpeedTurnScale`(全速时还按原地转的力度拧会甩尾打转)。
  - **玩家**：重写 `ControlMove`(WASD)直接写这两个指令，倒车时方向不反。**AI**：重写 `ControlDrive`，主程序的 AI 按汽车的习惯给(油门, 刹车, 转向)——低速踩刹车=倒车、倒车时方向反打——这里换算成履带指令。空格(和 AI 的手刹)：`ControlBrake` 把两个指令清零，等于刹住。
  - **炮塔跟镜头**：`Tick` 里读 `GetLookRotationLocal`(镜头相对车身的朝向，没人开或 AI 开时是 0)，炮塔以 `TurretSpeed` 度/秒追水平朝向，炮管追俯仰(加 `GunPitchOffset`、限幅)，用 `SetBoneTransform` 写到 `turret`/`gun` 骨骼上；物理资产里这两根骨骼上的碰撞盒跟着动。
  - **履带和悬空的轮子**：按每侧中间一个负重轮的轮速累计走过的距离，`SetBoneChainPhase("track_l_", 距离/(2×节距), 2)` 推进履带板；诱导轮、主动轮按同一段距离反算转角。
  - **开炮**：重写 `ControlPrimary`(鼠标左键)，冷却到了就 `SendVehicleAction("fire", "muzzle")`，给自己的脚本发 `actor_event`(带炮口骨骼的世界位置和朝向)。
  - **排气烟**：两个 Niagara 组件挂在 `exhaust_l`/`exhaust_r` 骨骼上，有行驶指令时发射(只在该不该发射变了的那一帧开关一次)。
- **两条"蓝图→脚本"的路都用上了**：
  - 坦克蓝图只报告"开炮了"，放什么由 `vehicle_tank.script` 决定：`actor_event`(name="fire") → `sound_effect` + `spawn_actor` 放出 `BP_TankShell`(初速度 8000、10 秒自毁)。
  - 炮弹蓝图 `BP_TankShell`(父类就是 `Actor`，根组件是碰撞球 + 引擎的弹射物移动组件)自己处理命中：`BeginPlay` 里忽略发射者；`Hit` 事件里 `SetLocalVector` 登记命中点和法线，`ApplyChange` 直接执行 `spawn_effect`(Test 自己的 `BP_ShellExplosion`)+ `sound_effect` + `area_damage`，然后销毁自己。不经过任何脚本。
- **特效**：`NS_Exhaust`、`NS_ShellBurst` 是引擎模板 `FountainLightweight` 各复制一份，再用 `unreal.ForeverAssetTools.set_subobject_property` 改发射器参数；`BP_ShellExplosion` 是只有一个 Niagara 组件、1.2 秒后自毁的 Actor。借用的主程序内容只有两个音效(`/Game/Asset/Sound/rocket_launch`、`rocket_explosion`)和引擎的默认粒子材质、基本球体。
- **可调参数**都在 `make_tank_blueprints.py` 顶部，生成成蓝图变量的默认值：质量、最高/倒车速度、转向量、驱动增益和扭矩上限、炮塔/炮管角速度和俯仰范围、开炮间隔等。在编辑器里直接改蓝图变量也行，但重新跑脚本会改回脚本里的值。

## 验证(2026-12-10)

用主程序测试模块的通用驾驶套件(`-ForeverTest=drive -ForeverTestDriveVehicle=vehicle_tank`，配置用 `Resource/config_test.json`，见 `Forever_UE/Source/Test/README.md`)带画面跑：能上车；前进 5 秒走 36 米、稳定在最高速度；松开后刹停；原地右转 4 秒约 135°；前进+右转 4 秒约 57°(不甩尾)；倒车正常；镜头转到右侧后炮塔跟过去，开炮放出炮弹，落点有爆炸火球；行驶时两根排气管冒烟、停下后停；下车后 AI 用 `vehicle_navigate` 能把它开走。截图里模型、贴图、履带正常。

**打包版**也跑过同一套测试：主程序 `pak.bat` 打出来的 `Forever.exe` 带 `config_test.json` 启动，挂载 Test 的 `pak.bat` 打出来的 `Test.pak`，全部检查通过，数值和编辑器里一致(前进 5 秒 38 米、原地转 4 秒 136°、前进+右转 57°)，截图里爆炸火球正常显示。

## 已知限制

- **手感只是初值**：加速、原地转的快慢、过坎的表现没有人实际开过，要进游戏调。
- **AI 开得准不准没验**：AI 用的是汽车的沿线转向算法，经蓝图换算成差速；只验了"会动、不翻"，没验转弯会不会蹭路沿、能不能倒车入库。
- **炮弹只伤市民**(`area_damage` 的范围)，不伤载具和建筑；没有弹道以外的东西(穿甲、跳弹)。炮管俯仰只影响外观和出膛方向。
- **炮塔和炮管的碰撞是运动学的**：不会被墙挡住(炮管能穿进墙里)，也不计入整车质量。
- **炮塔角度等蓝图变量不进存档**：读档或车被流式卸载后重新生成会回到正前。
- **特效外观很简单**：排气是一团团白灰色的烟，爆炸是 1.2 秒的橙色火球喷射；排气只有开/关，不随油门渐变。特效用的引擎默认粒子材质不在 Test 的 pak 里，靠主程序的包里有(主程序的雨雪也用它)。
- **车体比卡车宽**(3.4 米对 2.3 米)：停在卡车车位里可能压到相邻车位的线。

## 依赖关系

- 依赖：`Dependence`(`VehicleMod`、`VehicleFactory`)。蓝图依赖主程序的 `AVehicleElement`(统一操控事件和 `Vehicle|Actuator` 接口)、`UForeverChangeLibrary`；脚本依赖 `actor_event`、`spawn_actor`、`sound_effect`。
- 被谁依赖：`mod_test.cpp`(注册)；游戏配置和 Test 的三份示例配置的 `vehicle_mods`。
