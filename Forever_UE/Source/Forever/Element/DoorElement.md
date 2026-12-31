# DoorElement.h / .cpp

## 职责

`ADoorElement`：门的基类 Actor(2026-12-20，原来是框架 Actor 上的 `UForeverDoorComponent`)。一扇真正放了门扇的门在场景里的渲染和交互，绑定一个 Core 端 `Door*`，
由 `UForeverDoorFrameworkComponent` 按玩家距离流式生成/销毁(建筑门/房间门/园区门一视同仁，和建筑 LOD 无关)。父类是 `ASceneElement`(见 `SceneElement.md`)。负责：按门洞缩放模型、挡板、触发盒、开合度插值、身份判定和门禁、MeetOption 交互选项。

## 做一个门蓝图

父类选 `DoorElement`，模型都挂在 `DoorRoot` 下面(挂在别处不会按门洞缩放)。关门姿势，+X 沿墙，+Y 朝墙外，宽高随意，生成时按门洞缩放。两种做法可以混用：

- **骨骼动画**：给自带的 `DoorMesh` 选骨骼网格和动画类(父类 `DoorAnimInstance`)，主程序把 `OpenProgress`/`OpenSide` 写进动画实例。主程序的 8 种门都是这样(`/Game/Asset/Basic/Door/Actor/BP_Door_*`，`Tools/Internal/Props/make_door_actors.py` 生成)，动画类用 C++ 的 `DoorNativeAnimInstance`(按骨骼名算姿势，不用做动画蓝图)。
- **自己动**：重写事件 `OnOpenProgressChanged(progress, side)`，用它转动/移动自己加的网格(组件要设成 Movable)，也可以放声音、开灯。开关过程中每帧一次，刚生成时按 0 调一次。

触发盒、挡板、自动关门、门禁、选项都在基类里，蓝图不用管。**不要用 Event Tick**：门全关后 Actor 停止 Tick。灯别投影，门多的地方会很慢。
mod 里把蓝图路径填进 `DoorSpec::blueprintPath`；没继承 `DoorElement` 的报一次警告、门洞空着。

想让某种门比默认看得更远(比如很大的城门)，在门蓝图的类默认值里填 `loadDistance`/`unloadDistance`(来自父类 `ASceneElement`)：0=按默认(跟"移动中的市民"的流式距离)，正数=近到这个距离加载，负数=常驻。比默认小的值不生效，见 `Framework/ForeverDoorFrameworkComponent.md`。

## 关键设计

### 坐标约定

`MakeTransform(door)` 给出生成位置：门洞底边中点，`Door` 的几何本来就是 Core 算好的绝对地图坐标(乘 `DOOR_WORLD_SCALE`)。`Door::GetYaw()` 是墙体**外法线**方向，Actor 的 +X 要对齐"沿墙"，所以 Yaw 减 90 度。

### 开合度

基类只算 `openProgress`(0=全关，1=全开，按 `openSeconds` 线性插值)，`ApplyOpenProgress` 每帧写进动画实例，有变化时再通知蓝图。**模型怎么动完全由蓝图决定**，基类里没有任何平移/平开/铰链代码。动画类没继承 `UDoorAnimInstance` 时只告警一次、门不动。

### 按门洞缩放(`FitModel`)

`MeasureModel` 取 `DoorRoot` 下全部网格在关门姿势的包围盒(骨骼网格取资产自带的参考姿势包围盒)，算三个轴的缩放，作用在 `DoorRoot` 上：
- **宽度(X)**：`DoorSpec::widthScale` 非 0 直接用，否则 = 门洞宽/包围盒宽。
- **高度(Z)**：`heightScale` 非 0 直接用；为 0 时园区门(`DOOR_KIND_ZONE`，没有门洞高度)跟随宽度系数，建筑/房间门 = 门洞高/包围盒高。
- **厚度(Y)**：`thicknessFollowsHeight` 为 false 跟随宽度系数(平开/推拉门绕 Z 转动，XY 必须等比，否则门扇转开会变窄/变宽)，为 true 跟随高度系数(掀开的车库门)。

缩放后的实际宽高传给 `BuildBlocker`/`BuildTriggerBox`，挡板和触发盒按门实际大小摆，不一定等于门洞尺寸；包围盒中心落在本地 `(0,0,实际高/2)`，不管模型原点在哪。

### 挡板（blocker）

门关着挡人靠一个`UBoxComponent`挡板（宽×`DOOR_BLOCKER_THICKNESS`(10cm，和墙同厚)×高，`BlockAllDynamic`，隐藏）。`openProgress < 0.5`时开启，之后关闭，只在状态变化时切换`SetCollisionEnabled`。骨骼网格带物理资产的，门扇自己也挡人(只做查询，忽略镜头通道)。

### 门永远往远离触发者的一侧开（`OpenSide`）

本地+Y就是墙法线方向（local X=沿墙）。门**从全关状态**被一个`CanPass()`通过的Actor触发时（`!bWantsOpen && openProgress≈0`），`ChooseOpenSide`把它的位置变换到本地坐标：在+Y一侧`OpenSide=-1`，反之`+1`，写进动画实例的`OpenSide`、传给`OnOpenProgressChanged`。平开门可以用它决定转动方向（从房间外靠近就往房间里推开），推拉门忽略即可。门已经开着、或者正在关但还没关严时不改，避免门在半空中反向翻转。

### 身份判定：`ResolvePasserIdentity`

- 玩家当前pawn(不管是初始角色还是`ChangeControlChange`换过去的citizen) → `isPlayer=true`
  （**判断顺序很重要**：先比较`actor==GetPlayerPawn()`，再才尝试`Cast<ACitizenElement>`——
  被玩家占有的citizen应该按`isPlayer`走，不是按普通citizen身份走）。
- `ACitizenElement`（非玩家占有）→ `GetCitizen()`。
- `AVehicleElement`：`IsPlayerControlled()`为true→`isPlayer=true`；否则读
  `GetPreviousPawn()`转`ACitizenElement`拿司机身份；空车(`GetPreviousPawn()`为空，
  从没被开过)→`(nullptr,false)`，只有`Open`的门会给它开。
- 其余(公交载具等) → `(nullptr,false)`。

### 开关状态：`passers`集合+延迟关门

进入触发盒且`Door::CanPass()`通过的Actor才加进`passers`；非空就开，清空后
门是流式生成的，生成时玩家/市民/载具可能已在盒内：生成后静默刷新重叠记录，只对盒内的Pawn手动补一次BeginOverlap（不能让静态物体也触发，否则门全开）。
`DOOR_CLOSE_DELAY_SECONDS`(1秒)再关，`Tick`只在动画进行中/有未完成的开关请求时
跑；全关且没有待处理请求时多Tick一帧让动画实例评估一次0，随后`bPauseAnims=true`并`SetActorTickEnabled(false)`省性能，下次`UpdateOpenState`唤醒。门禁拒绝通行的Actor
**不会**被加进`passers`(门不会为它开)，但如果这扇门有`Script`，MeetOption选项照常弹出
给靠近的玩家——拒绝通行和拒绝对话是两件独立的事。

- **只响应Pawn，EndOverlap要核对，门开着会定期自检(2026-11-19，修"门莫名一直开着")**：
  触发盒是`Trigger`预设，会和WorldStatic/WorldDynamic/PhysicsBody/Vehicle等一切重叠；`OnOverlapBegin/End`只处理`APawn`，建筑碰撞盒、电梯轿厢、扔出的物品等非Pawn一律忽略
  (否则`Open`门/公有门会把它们当通行者，它们不离开门就常开)。一个Pawn有多个碰撞部件各自Begin/End，`OnOverlapEnd`先用`trigger->IsOverlappingActor`确认这个Actor已经没有任何部件在盒里才算离开。
  EndOverlap漏掉(Pawn在盒内被按距离流式销毁等)时`passers`会残留：门开着时`Tick`每`DOOR_PASSER_CHECK_INTERVAL`(0.5秒)用触发盒的实际重叠记录核对一次，已失效/不在盒里的移出，门自己关上。

- **交互选项运行中变化**：`add_option`/`remove_option`执行后，`AForeverFrameworkActor::RefreshInteractOptions`按名字找到场景里的这个对象调`RefreshOptions()`：重新烘焙`cachedOptions`快照后统一走`SyncOptionsForPlayer()`——先`RemoveName`，再在玩家当前Pawn仍压着触发盒且门有脚本时整组弹出。玩家进盒时门还没有选项、后来才添上的情况也能直接出现(2026-11-30)，换Pawn后旧选项没收到OverlapEnd的问题也由它收掉(2026-12-27：`AForeverPlayerController::OnPossess`遍历所有门、物品调`SyncOptionsForPlayer`)。Overlap回调仍然只读快照、不解引用Core对象。

- **`FindForDoor`**：静态登记表`elementsByDoor`(Door* -> Actor)，`Init`时登记、`EndPlay`时移除；门按距离流式创建/销毁，没生成时查不到。

## 依赖关系

- 依赖：`Source/Forever/Element/SceneElement.h`(父类，显示距离)、
  `Source/Core/map/door.h`（`Door`几何/外观/门禁/交互）、
  `Source/Core/populace/citizen.h`（`Citizen`，身份判定用）、
  `Source/Forever/Element/CitizenElement.h`/`VehicleElement.h`（身份判定）、
  `Source/Forever/Element/DoorAnimInstance.h`（动画实例基类，见`DoorAnimInstance.md`）、
  `Source/Forever/UI/MeetOptionWidget.h`（交互选项UI）。
- 被谁依赖：`Source/Forever/Framework/ForeverDoorFrameworkComponent.h`/`.cpp`（全部门的流式生成/销毁）。

## 包围盒

门用`UDoorMeshComponent`(继承骨骼网格组件)，`CalcBounds`返回固定的局部盒：网格自带范围，Y方向加上`2*extent.X`(门扇绕铰链转开最远扫到的距离，两个方向)。
不能用默认的每帧按动画/Physics Asset重算：门扇转开后盒子跟不上姿势，门会被可见性/遮挡剔除成一帧有一帧无；也不能用`SetBoundsScale`等比放大(X也跟着放大几十倍，包围球过大，阴影/灯光开销让帧率腰斩)。

## 为什么是 Actor 不是组件

原来是框架 Actor 上的组件，`DestroyComponent()` 不会带走挂在下面的门网格/挡板/触发盒，它们残留在原位，反复流式之后同一门洞叠着好几扇关着的旧门("有的门打不开")，只能手动逐个销毁。Actor 销毁时组件一起没了。
性能(2026-12-20，同一扇门各生成 60 次取中位数)：每扇 0.63 毫秒，原来的组件 0.75 毫秒；平时两者一样，全关就停动画、停 Tick。
