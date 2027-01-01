# cabin.h / cabin.cpp

## 职责

`ElevatorCabin`：一台电梯的轿厢。每条 `ElevatorSpec`（`BuildingMod::AssignElevator`）对应一台电梯，由一个轿厢和一个门口（`ElevatorFront`，见 `front.md`）组成。两者是对称的两个实体，各挂一份 Script、各管一张选项表。

轿厢持有：
- 自己的 Script；
- 交互选项；
- 当前所在楼层；
- 行程状态。

状态和行程积分全部在 Core，UE 层只按 `currentZ` 摆放轿厢；所以没有 Actor 的楼、CoreTest 和跳时间都能正常到站，LOD 重建、远景、存档也不会丢状态。

## 关键设计

- **楼层**：用人类直觉层号，0 是 1 楼，负数是地下。高度都是地图单位，不含 UE 的 `BUILDING_HEIGHT_EPSILON`。
- **初始楼层**：1 楼，夹到这台电梯的范围内。比如只负责 3~5 楼的电梯，初始停在 3 楼。
- **交互名**：
  - 格式是 `"<building名> 电梯<n>轿厢"`，n 按这栋楼已建的电梯数加 1，全局唯一。同一台电梯的门口用同一个 n：`"<building名> 电梯<n>门口"`。
  - `Map::FindElevatorCabinByName` 按交互名查轿厢。
  - `add_option`、`remove_option`、`option_dialog` 按交互名找到轿厢。
  - `launch_elevator` 填轿厢名或门口名都行，门口名会找到它关联的轿厢。
- **和门口互相关联**：
  - `Building::BuildElevators` 和读档时成对创建，`SetFront`/`SetCabin` 互指，不持有对方。
  - 关联时把门口的交互名写进轿厢脚本的 `self.front`。
- **Script**：spec 里 `cabinMilestoneNames` 非空时才创建，和 `DoorSpec` 同一个约定。创建时写入这些脚本变量：
  - `self.name`：交互名；
  - `self.building`：建筑名；
  - `self.min`/`self.max`：层号范围；
  - `self.front`：门口的交互名（关联时写）。
- **一口井多台电梯**：
  - 同一个 `shaftIndex` 可以声明多台电梯，各管一段楼层，比如 1~2 楼一台、3~5 楼一台。
  - 楼层范围和已建电梯重叠的，后一条在 `Building::BuildElevators` 里跳过并警告，门口也不建。
- **行程**：
  - `Launch(level)`：记下目标楼层。运行中再次 Launch 就是改目标，当前高度和速度（`velocity`，不存档）都保留：同向速度不变，反向先逐渐减速再反向加速；已经停在这一层时什么都不做。
  - `ElevatorCabin::Advance(deltaSeconds)` 在 Core 里按(高度,速度)状态积分（加速度=巡航速度/加速时间）算出当前高度和速度，到站时调 `Arrive`。短步按约1/60秒的子步积分：朝目标加速到不超过巡航速度，剩余距离不够刹车时提前减速；速度方向与目标相反时先减速过零再反向加速。运行中改目标时速度连续、位置不跳。跳时间可能一步传数小时，给保守的必已到站上界后直接落地，不逐子步空转。
  - 每步高度变化后实时更新 `currentLevel`：取 `Building::GetLevelAtZ(currentZ)`（楼面基准高度不高于当前高度的最高层）并夹到 `[minLevel,maxLevel]`。所以上升刚过第五层楼面时就是第五层，不再等 `Arrive` 才从出发层改成目标层；下降也随高度连续更新。
  - `WorldStep::Step` 开头调 `Map::AdvanceElevators(deltaSeconds)`，和任何 UE Actor/LOD 无关。UE 正常帧传 `DeltaTime`；跳时间传这一步的 `stepSeconds`，所以跳时间期间同样会到站；旧测试不传时默认0。`ABuildingElement::UpdateCabins` 只把权威 `currentZ` 同步到轿厢网格和触发盒。
  - 每台电梯自己的 `ElevatorSpec::cabinCruiseSpeed`（地图单位/秒，默认0.6=6m/s）和 `cabinEaseSeconds`（默认1.5秒）通过构造函数进入 Core；建筑 mod 在 `AssignElevator` 时可指定。`UForeverBuildingFrameworkComponent` 上的同名旧 `UPROPERTY` 仅为旧蓝图默认值保留序列化布局，Core和UE都不再读取。
- **持有关系**：轿厢归 `Building::elevatorCabins`，门口归 `Building::elevatorFronts`，两个列表下标一一对应，Building 析构时都释放。`Map::elevatorCabinsByName` 只是索引。
- **创建入口**：`Building::BuildElevators(Map&)` 逐条调用 `Map::CreateElevatorCabin` 和 `Map::CreateElevatorFront`。新开局时由 `Map::InitBuildings` 在 `BuildDoors` 之后调用；读档时由 `MapSaveCodec` 直接按存档重建。

## 交互

- **选项**：脚本在 game_start 里给自己加"前往x层"选项，见 `Resource/Story/elevator_cabin_basic.script`。地下用 B，地上从 1 楼起编。
- **点击选项**：触发 `option_dialog`，执行 `launch_elevator`，`command` 填 `$$local.option`，即被点的选项文字。
- **`launch_elevator` 的目标楼层**（`Map::ApplyChange`）：
  - 给了 `floor` 字段时直接按它的层号发车（门口"来到本层"就是这样，见 `front.md`）。
  - 没给 `floor` 时解析 `command`：`B`/`b` 后面跟数字 n 表示 −n（地下 n 层）；否则取第一个数字 n，表示 n−1（n 楼）。
  - 超出范围都夹到范围内。
- **触发盒**：UE 层（`ABuildingElement`）在轿厢内放一个触发盒，只在近处 LOD 存在：
  - 垂直于开口方向的宽取轿厢对应宽/深的 0.8、高取该楼最低层层高的 0.8（`kElevatorInnerScale`，底贴轿厢地板），沿开口方向深度取轿厢进深的 0.5（`kElevatorInnerDepthScale`）、贴着轿厢门平面，玩家走到轿厢最里面就不弹选项；跟着轿厢移动。
  - 只认玩家本人，进入时弹出轿厢的选项、离开时收起。
  - 门口有自己的触发盒，弹的是门口的选项（见 `front.md`）。两个盒子在开口处相邻，玩家站在门槛上时两组选项可能同时出现。
  - 选项运行中变化时，`AForeverFrameworkActor::RefreshInteractOptions` 按交互名找到轿厢所在楼的 `ABuildingElement`（`FindForBuilding`），调用 `RefreshElevatorCabinOptions` 重新烘焙；玩家正压着触发盒时整组换掉。

## 存档

- `world.map.structures` 里每栋楼的电梯都会写：轿厢的交互名、**实时所在层**和交互选项，后面跟同一台电梯门口的交互名和选项。`currentZ`、`moving`、`targetLevel`、`velocity` 都只是运行态，不存档；`fromZ`/`elapsed` 已删除。交互选项只在存档带脚本状态段时恢复，和门一样。
- 读档时按存档的 `currentLevel` 用 `Building::GetFloorWorldZ` 重建高度，并停在该层：`moving=false`、`targetLevel=currentLevel`、`velocity=0`。上升刚过第五层存档，读档后就是第五层静止；不恢复旧目标或速度。
- spec 里轿厢和门口两组脚本字段都存，读档时按 spec 重建两份 Script。
- 轿厢 Script 的状态由 `story/script` 存，键是 `elevator_cabin:<交互名>`。

## 依赖关系

- 依赖：`story/script`（Script）、`common/config`（`GetScriptPath`）、`map/front`（互指）。
- 被谁依赖：
  - `map/building`（持有）、`map/map`（创建/索引/ApplyChange、存档）；
  - `story/script`；
  - `Forever/Element/BuildingElement`（只读 `currentZ` 摆放、同步触发盒，不再推进行程）；
  - `Forever/Framework/ForeverFrameworkActor`（`RefreshInteractOptions`）；
  - `Forever/Framework/ForeverStoryFrameworkComponent`（广播和选项点击）。
