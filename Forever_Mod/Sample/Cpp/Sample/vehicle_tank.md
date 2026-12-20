# vehicle_tank.h / vehicle_tank.cpp

## 职责

`TankVehicle`(`vehicle_tank`)：一辆可驾驶的中型坦克(自己建模，原来是 T-34-85 的下载模型)，用来验证"一个复杂载具完全由外部 mod 提供"(2026-12-10)。主程序(Core 和 UE)里没有任何坦克专用的代码：模型、操控逻辑、炮弹、特效都在 Sample 里，主程序只提供通用能力(载具基类的统一操控事件和驱动接口、蓝图直接执行 Change、任意 Actor 的 `spawn_actor`/`spawn_effect`)。

## 放在哪

| 内容 | 位置 |
|---|---|
| mod 类(只填蓝图路径、尺寸、下车点、脚本名) | `Forever_Mod/Sample/Cpp/Sample/vehicle_tank.{h,cpp}`，编进 `Sample.dll`，`mod_sample.cpp` 里注册 |
| 开炮脚本 | `Forever_Mod/Sample/Resource/vehicle_tank.script` |
| 模型、材质、贴图 | Sample 迷你工程插件 `/Sample/Model/{Mesh,Material,Texture}`：坦克骨骼网格 `SKM_Tank_Medium`(168 根骨骼，另有 4 根座位定位骨 `seat_driver`、`seat_passenger_1..3`)、灯罩 `SM_Tank_Medium_Lamps`；主工程 `Tools/Internal/Props` 的 `fam_*.py` 建模、`import_props.py`/`import_rigs.py`(`PROPS_PROJECT=sample`)导入，流程见 `UE/Sample/Scripts/TANK.md` |
| 蓝图、特效、音效 | `/Sample/T-34-85/Actor/{BP_TankElement,BP_TankWheel,BP_TankShell}`、`/Sample/T-34-85/Effects/{NS_Exhaust,NS_ShellFlash,NS_ShellSmoke,BP_ShellExplosion}`、`/Sample/T-34-85/Sound/{tank_fire,tank_explosion}`，全部由 `UE/Sample/Scripts/make_tank_blueprints.py` 生成(在主工程的编辑器里跑，资产直接存进 Sample 的插件目录) |

## 关键设计

- **显示名**：`GetDisplay()`返回"坦克"，给玩家看(对话历史里option_dialog分组的标题，经`Vehicle::GetDisplayName`)。
- **种类现在临时是 `truck`**(`GetCategory`)：2026-12-18 从 `truck` 改成 `tank`(没有任何车位收 `tank`，开局不刷出，等做出军事基地再放)；2026-12-20 用户要在停车场里开它试第一视角，临时改回 `truck`，试完会改回 `tank`。是 `truck` 时停车位和组织的送货任务都会抽到它。
- **第一视角**(2026-12-20)：蓝图默认值 `firstPersonSocket=seat_driver`、`firstPersonOffset=(5,0,100)`(驾驶员座位往上 1 米，车体没有内饰，眼睛在驾驶员舱盖位置探出头)，在 `make_tank_blueprints.py` 的 `FIRST_PERSON_OFFSET`。第一视角时右键瞄准只显示准星、镜头不动(瞄准镜头改的是弹簧臂，第一视角相机不在弹簧臂上)；炮塔和炮管仍然跟视线，准星在屏幕中心，相机在驾驶员位置而炮在炮塔上，近处会差一两米。
- **mod 类不含操控逻辑**：`SetProperty` 只写 `blueprintPath`、包围盒尺寸、下车点(车体左侧)、`milestoneNames = { "vehicle_basic", "vehicle_tank" }`(前者是主程序自带的"上车"等选项，后者是本 mod 的开炮脚本)。怎么开是蓝图决定的。
- **坦克蓝图 `BP_TankElement`**(父类主程序的 `AVehicleElement`，事件图 240 个节点，全部由脚本生成)：
  - **轮子**：每侧 5 个负重轮参与物理(`BP_TankWheel`：不跟转向输入摆、不用 Chaos 引擎、侧向抓地力调低)，诱导轮和主动轮悬空不进物理。`WheelSetups` 的前 4 个是最前、最后两对(主程序的 AI 用它们算轴距)。
  - **差速转向**：指令只有两个数，`ForwardCommand`(前进速度)和 `TurnCommand`(转向量)，想要的是左侧履带速度 = 前进 + 转向、右侧 = 前进 − 转向：静止时打方向就是原地转，行进中就是走曲线。转向量随车速线性收敛到 `HighSpeedTurnScale`(全速时还按原地转的力度拧会甩尾打转)。
  - **扭矩分配**(2026-12-10)：每帧(`Tick`)把每侧的扭矩拆成"共同部分"(管加速，按前进指令和当前平均速度的差算)和"差动部分"(管转向，按转向量和当前两侧速度差算)，各自限幅后左侧 = 共同 + 差动、右侧 = 共同 − 差动，再换算成目标速度交给主程序的 `DriveWheelsAtSpeed`。差动部分先拿扭矩(上限是每轮扭矩上限 × 转向份额，原地转时份额是 1，前进指令越大越小，全速指令时是 `TurnTorqueShare`)，剩下的给共同部分。
    - 为什么不能直接把"前进 ± 转向"当两侧的目标速度：起步加速或刹车时两侧离目标都很远，两条履带都顶在扭矩上限上，力矩一样大，转向要的"一快一慢"被抹平——车在加速到接近目标速度之前完全不转。第一版就是这样，用户反映"速度低的时候拐弯不起作用"；实测静止起步同时打方向，头 0.5 秒车速到 490 厘米/秒、转角 0。改后头 0.5 秒转 4.9°(车速 248)，4 秒总转角从约 60° 到 77°，原地转和直线加速不变。
  - **加减速**(2026-12-10，用户反映加速减速都太快)：共同部分的扭矩另有两个更小的上限，`AccelTorque`(加速，2100)和 `BrakeTorque`(减速，4600；共同部分和当前行驶方向相反时用它)，转向仍然能用满 `MaxTorque`(14000)，所以原地转不受影响。平地上加速度约 2 米/秒²、减速度约 4.5 米/秒²。
    - **上坡补偿**(`SlopeTorque`)：往坡上使劲时(车头朝上要往前的力，或车头朝下要往后的力)，两个上限各加 `SlopeTorque × sin(坡角)`。顶住重力每个轮子要 `10000 × sin(坡角)`，只补其中 5800：坡越陡剩给加速的越少，10° 坡上加速度约平地的 65%、20° 约 30%，最陡爬得上 30°(T-34 实车约 30~35°)。最初补满 10000 时多陡的坡都和平地一样快，用户反映不合理，2026-12-10 调小；不补的话只爬得动 12°。
    - **怎么把扭矩交给主程序**：`DriveWheelsAtSpeed` 对一侧的每个轮子各按自己的轮速算"增益 × (目标速度 − 轮速)"再截到 `maxTorque`。现在 `maxTorque` 传这一侧想要的扭矩大小，目标速度取"参考轮速 + 4 倍的 扭矩/增益"，每个轮子都被截到正好想要的扭矩。之前目标速度不加倍、`maxTorque` 传总上限，上限降下来以后暴露出两个毛病：轮子之间转速稍有不同总扭矩就偏小(起步发软)；刹车时参考轮一打滑变慢，其余轮子的反向扭矩一路顶到总上限，变成先软后突然刹死(实测头 0.5 秒只减 100 厘米/秒，之后 1 秒内停住)。扭矩很小(车停着没指令)时不加倍，目标速度贴着轮速，主程序据此允许物理休眠。
  - **水上**(2026-12-10)：浮力用主程序的通用水体受力，只改参数：`waterBuoyancyRatio` 4(主程序默认 0.7 会沉底)，平衡时吃水约 0.75 米；水阻调小(0.4 / 0.0005)。炮管让包围盒往前多出一截，浮心在重心前面，浮着时车头翘约 4 度。浮在水上时履带够不着地，`Tick` 里入水程度(`GetWaterImmersion`)超过 `WaterDriveImmersion`(0.1)就直接给车体加力：前进按"目标速度(前进指令按比例缩到 `WaterSpeed` 300 厘米/秒) − 当前沿车头速度"乘增益、限幅后沿车头水平方向推；转向按"目标偏航角速度(满转向 `WaterTurnRate` 25 度/秒) − 当前"给角加速度。轮子照样按指令转，履带动画还在。浅水里履带着地时两种驱动叠加。
  - **玩家**：重写 `ControlMove`(WASD)直接写这两个指令，倒车时方向不反。**AI**：重写 `ControlDrive`，主程序的 AI 按汽车的习惯给(油门, 刹车, 转向)——低速踩刹车=倒车、倒车时方向反打——这里换算成履带指令。空格(和 AI 的手刹)：`ControlBrake` 把两个指令清零，等于刹住。
  - **炮塔跟镜头**：`Tick` 里读 `GetLookRotationLocal`(镜头相对车身的朝向，没人开或 AI 开时是 0)，炮塔以 `TurretSpeed` 度/秒追水平朝向，炮管追俯仰(加 `GunPitchOffset`、限幅)，用 `SetBoneTransform` 写到 `turret`/`gun` 骨骼上；物理资产里这两根骨骼上的碰撞盒跟着动。
  - **履带和悬空的轮子**：按每侧中间一个负重轮的轮速累计走过的距离，`SetBoneChainPhase("track_l_", 距离/(2×节距), 2)` 推进履带板；诱导轮、主动轮按同一段距离反算转角。
  - **开炮**：重写 `ControlPrimary`(鼠标左键)，冷却到了就 `SendVehicleAction("fire", "muzzle")`，给自己的脚本发 `actor_event`(带炮口骨骼的世界位置和朝向)。
  - **后坐力**(2026-12-10)：开炮同时在车体当前速度上叠加一个和炮口朝向相反的速度(`RecoilSpeed`，默认 380 厘米/秒，2026-12-10 用户要求从 140 调大，与质量无关)：向前开炮减速、向后开炮加速、停着开炮往后挫。两个细节：
    - 用 `SetPhysicsLinearVelocity`(叠加模式)，不用 `AddImpulse`：实测 `AddImpulse` 对停着休眠的 Chaos 载具不起作用，先 `WakeAllRigidBodies` 也不行。
    - 开炮后 `RecoilTime`(0.5 秒，原 0.3)内履带的扭矩上限乘 `RecoilTorqueScale`(0.08)：否则定速控制会立刻把后坐顶回去，车纹丝不动。之后恢复，车速被拉回指令值。横向的后坐基本被履带的侧向摩擦吃掉(朝侧面开炮只滑两三厘米)。
  - **右键瞄准**(2026-12-10)：重写 `ControlSecondary`，按住时 `bAiming` 为真。`Tick` 里 `AimAlpha` 在 0(平时)和 1(瞄准)之间平滑变化，相机臂长从 `CameraArm` 插值到 0、臂根位置从 `CameraPosition` 插值到 `AimPosition`(炮塔转轴正上方、炮塔顶上面一点)，车体不再挡住瞄准点。瞄准时炮管俯仰直接跟镜头(平时加的 `GunPitchOffset` 按 `1-AimAlpha` 淡掉)。相机臂长是弹簧臂组件的属性、没有设置函数，蓝图里用的是"设置属性"节点。没人开时 `bAiming` 自动复位。
  - **界面**(2026-12-10，三个界面蓝图都在 `/Sample/T-34-85/UI/`，父类是主程序的 `UModWidget`，见 `Forever_UE/Source/Forever/UI/ModWidget.md`)：
    - **HUD** `WBP_TankHud`：右上角一行车速(公里/小时)，界面自己每帧读所有者(这辆坦克)的速度。填在坦克蓝图类默认值的 `hudWidgetClass` 里，玩家上车时主程序自动显示、下车自动关，坦克蓝图里没有任何节点管它。
    - **准星** `WBP_TankCrosshair`：屏幕正中心四段短线加一个点，没有逻辑。`ControlSecondary` 里右键按下 `ShowWidget`、松开 `HideWidget`。
  - **C 键自由环视**(2026-12-10)：重写 `ControlFreeLook`，按住时 `bFreeLook` 为真，`Tick` 里炮塔和炮管追踪的目标换成它们的当前值，所以停在原处不跟镜头；松开后按原来的角速度转回镜头方向。(中间有一阵 C 键被用来弹一个测试面板，已删掉。)
  - **排气烟**：两个 Niagara 组件挂在 `exhaust_l`/`exhaust_r` 骨骼上，有行驶指令时发射(只在该不该发射变了的那一帧开关一次)。
- **两条"蓝图→脚本"的路都用上了**：
  - 坦克蓝图只报告"开炮了"，放什么由 `vehicle_tank.script` 决定：`actor_event`(name="fire") → `sound_effect` + `spawn_actor` 放出 `BP_TankShell`(初速度 8000、10 秒自毁)。
  - 炮弹蓝图 `BP_TankShell`(父类就是 `Actor`，根组件是碰撞球 + 引擎的弹射物移动组件)自己处理命中：`BeginPlay` 里忽略发射者；`Hit` 事件里 `SetLocalVector` 登记命中点和法线，`ApplyChange` 直接执行 `spawn_effect`(Sample 自己的 `BP_ShellExplosion`)+ `sound_effect` + `area_damage`，然后销毁自己。不经过任何脚本。
- **特效**：`NS_Exhaust`、`NS_ShellFlash`、`NS_ShellSmoke` 是引擎模板 `FountainLightweight` 各复制一份，再用 `unreal.ForeverAssetTools.set_subobject_property` 改发射器参数。排气烟是持续发射；爆炸的火光和烟是**第 0 秒爆发一次、不循环**(`SpawnInfos` 的 `Burst` + `EmitterState` 的 `LoopBehavior=Once`)，之后靠模板自带的"透明度随寿命降到 0"慢慢消散，烟另外开了"大小随寿命变大"。`BP_ShellExplosion` 是带这两个 Niagara 组件、4.5 秒后自毁的 Actor。
- **音效**：`tank_fire`(开炮)、`tank_explosion`(炮弹爆炸)是 Sample 自己合成的(`UE/Sample/Scripts/make_tank_sounds.py`，numpy)，在 `vehicle_tank.script` 和炮弹蓝图的 `ApplyChange` 里用 `sound_effect` 播。一开始借用的是主程序的 `rocket_launch`/`rocket_explosion`，用户反映听不到：引擎确实播了，但 `rocket_explosion` 约 97% 的能量在 120Hz 以下，小音箱放不出来，`rocket_launch` 是一段气流声。新的两个把能量放在 150Hz~3kHz。
  - **爆炸声是 3D 的，开炮声是 2D 的**：脚本的 `sound_effect` 只是"在某个位置播放"，音效资产带了衰减设置(`USoundAttenuation`)引擎才按听者(相机)到声源的距离衰减并做左右声道定位，不带就是 2D、多远都一样响(主程序现有的枪声、手雷声都没带，所以都是 2D)。`tank_explosion` 配了 `/Sample/T-34-85/Sound/SA_TankExplosion`：离爆心 20 米内原音量，之后按"自然声音"模型衰减到 400 米处 -50 分贝；实跑时引擎算出的音量倍率是 50 米 0.65、100 米 0.32、200 米 0.07、400 米 0.004。数值在 `make_tank_blueprints.py` 的 `EXPLOSION_ATTENUATION`。要让别的音效变 3D，同样给那个资产配衰减设置即可，不用改脚本和主程序。借用的主程序/引擎内容只剩引擎的默认粒子材质和基本球体。
- **可调参数**都在 `make_tank_blueprints.py` 顶部，生成成蓝图变量的默认值：质量、最高/倒车速度、转向量、驱动增益和扭矩上限、炮塔/炮管角速度和俯仰范围、开炮间隔、后坐力大小和持续时间、平时和瞄准时的相机位置等。在编辑器里直接改蓝图变量也行，但重新跑脚本会改回脚本里的值。
- **车灯**(2026-12-13)：坦克蓝图里有灯罩组件 `Lamps`(前装甲两个大灯玻璃，`/Sample/Model/Mesh/SM_Tank_Medium_Lamps`，是单独建的网格，不再由 `set_vehicle_lights.py` 从模型里拆)和两盏 SpotLight `HeadLightL/R`(默认隐藏、不投影)；`SetLightBrightness` 事件里写灯罩亮度、亮着且不是运动学时开 SpotLight，同主工程其它载具(`VehicleElement.md`"车灯")。位置和光强在 `make_tank_blueprints.py` 顶部。

## 验证(2026-12-10)

开发时用一套临时的驾驶测试(上车、按固定序列给输入、记位移/转角/速度并截图)在编辑器和打包版里都跑过：前进、刹停、原地转、边走边转、倒车、开炮和爆炸、瞄准视角、后坐力、音效、HUD 和准星、加减速、浮在水上开，都正常。这套测试已经删掉(用户：Sample 只是个 mod，不需要放进主程序的自动化测试)，之后改了只能进游戏看。

## 已知限制

- **从没被唤醒过的坦克起步会愣一下**(2026-12-10 发现，未解决)：刚生成、还悬在生成高度睡着的坦克，玩家上车后按 W，要过 0.7~1.8 秒才动(14 遍测试里出现 4 遍)；醒着的、或正常停稳休眠的坦克都是一两帧就响应。逐帧记录显示这段时间里引擎每 5 帧把车重新判睡一次，主程序的防休眠(`AVehicleElement::Tick` 里的偏航输入)没生效，原因没查清。以前扭矩大时同样的情况只愣 0.1~0.2 秒，看不出来。当时是用逐帧打印车速、轮速、驱动扭矩、刚体醒没醒查到的(那套测试已删)。
- **准星固定在屏幕中心**，表示镜头朝向：炮塔转得比镜头慢，镜头甩得快时要等炮塔转到位才打得到准星处；炮弹有下坠(重力系数 0.3)，远处落点比准星低。
- **界面是脚本生成的**，只有文字和默认样式的按钮；在编辑器里手工改过之后重跑生成脚本会被覆盖。

- **手感只是初值**：加速、原地转的快慢、过坎的表现没有人实际开过，要进游戏调。上坡补偿只算过数(最陡 30°、坡上加速变慢)，没找坡实测；长的缓坡上最后仍能到最高速度(没有按功率限速)。AI 按汽车的减速度提前刹车，坦克现在刹得慢了，可能在路口/车位冲过头，没验。
- **AI 开得准不准没验**：AI 用的是汽车的沿线转向算法，经蓝图换算成差速；只验了"会动、不翻"，没验转弯会不会蹭路沿、能不能倒车入库。
- **炮弹只伤市民**(`area_damage` 的范围)，不伤载具和建筑；没有弹道以外的东西(穿甲、跳弹)。炮管俯仰只影响外观和出膛方向。
- **炮塔和炮管的碰撞是运动学的**：不会被墙挡住(炮管能穿进墙里)，也不计入整车质量。
- **炮塔角度等蓝图变量不进存档**：读档或车被流式卸载后重新生成会回到正前。
- **特效外观很简单**：排气是一团团白灰色的烟，爆炸是一团橙色火光加一团淡烟；排气只有开/关，不随油门渐变。烟在画面里偏白(粒子材质是发亮的，做不出深色的烟)。
- **音效是合成的占位音**，没有人实际听过效果好不好。爆炸声的衰减距离是估的；开炮声没有衰减(别的坦克开炮和自己开炮一样响，目前只有玩家会开炮)。
- 特效用的引擎默认粒子材质不在 Sample 的 pak 里，靠主程序的包里有(主程序的雨雪也用它)。
- **车体比卡车宽**(3.2 米对 2.3 米，`vehicle_tank.cpp` 的 size 是 634x320x262)：停在卡车车位里可能压到相邻车位的线。

## 依赖关系

- 依赖：`Dependence`(`VehicleMod`、`VehicleFactory`)。蓝图依赖主程序的 `AVehicleElement`(统一操控事件和 `Vehicle|Actuator` 接口)、`UForeverChangeLibrary`；脚本依赖 `actor_event`、`spawn_actor`、`sound_effect`。
- 被谁依赖：`mod_sample.cpp`(注册)；游戏配置和 Sample 的三份示例配置的 `vehicle_mods`。
