# front.h / front.cpp

## 职责

`ElevatorFront`：一台电梯的门口，即电梯开口外一块贯穿这台电梯所有可达楼层的区域。和轿厢（`ElevatorCabin`，见 `cabin.md`）是对称的两个实体，各挂一份 Script、各管一张选项表。

门口自己没有行程状态，只持有：
- 自己的 Script；
- 交互选项。

门口要做什么完全由它的脚本决定。比如默认脚本加一个"来到本层"，脚本也可以不加选项（电梯坏了），或者加多个。Core 不内置任何选项。

## 关键设计

- **交互名**：
  - 格式是 `"<building名> 电梯<n>门口"`，n 和同一台电梯的轿厢相同。
  - `Map::FindElevatorFrontByName` 按交互名查门口，和轿厢的索引分开。
  - `add_option`、`remove_option`、`option_dialog` 按交互名找到门口。
  - `launch_elevator` 填门口名也认，按它找到关联的轿厢。
- **和轿厢互相关联**：`Building::BuildElevators` 和读档时成对创建，`SetCabin` 把轿厢的交互名写进门口脚本的 `self.cabin`。
- **Script**：spec 里 `frontMilestoneNames` 非空时才创建，没有 Script 就不会弹选项。创建时写入这些脚本变量：
  - `self.name`：交互名；
  - `self.building`：建筑名；
  - `self.min`/`self.max`：层号范围，和轿厢相同；
  - `self.cabin`：轿厢的交互名（关联时写）；
  - `self.floor`：玩家所在的层号。初值是 1 楼（夹到范围内），玩家每次进入门口区域时更新。
- **玩家在几楼**：
  - UE 层在门口触发盒的开始重叠事件里，先按玩家脚底高度调 `Building::GetLevelAtZ` 算出楼层，再调 `SetPlayerFloor` 写进 `self.floor`（夹到 `[min,max]`），然后才弹选项。
  - 站在轿厢门槛上随电梯移动时，玩家和这个贯穿各层的触发盒一直重叠、不会补发 Overlap；UE 层的 `ABuildingElement::Tick` 每帧对正在显示选项的门口重算 `self.floor`，所以点击时读到的是当前脚底所在的层。
  - `Building::GetLevelAtZ` 是 `GetFloorWorldZ` 的反查：世界高度落在哪一层的"层底到下一层层底"之间就是哪层，低于最底层算最底层、高于顶层算顶层。
- **持有关系**：归 `Building::elevatorFronts`，和 `elevatorCabins` 下标一一对应。`Map::elevatorFrontsByName` 只是索引。

## 交互

- **默认脚本**：`Resource/Story/elevator_front_basic.script`。game_start 时加"来到本层"，点了执行 `launch_elevator`，`elevator` 填 `$$self.name`，`floor` 填 `$$self.floor`。
- **触发盒**：UE 层（`ABuildingElement`）只在近处 LOD 放一个：
  - 用最低层那口井定位，放在开口（`Elevator::GetDirection()` 那一侧）外；
  - 宽为开口宽×0.8（`kElevatorMarkerScale`，居中），深 2 米（`kElevatorFrontDepth`），贴着开口平面；
  - 高从最低层层底一直到最高层层顶，各层门口共用这一个盒子，所以各层门口的选项相同。
  - 只认玩家本人，进入时弹出门口的选项、离开时收起。
- **选项运行中变化**：`AForeverFrameworkActor::RefreshInteractOptions` 找到所在楼的 `ABuildingElement`，调用 `RefreshElevatorFrontOptions` 重新烘焙；玩家正压着触发盒时整组换掉。

## 存档

- 门口的交互名和选项跟在同一台电梯轿厢的记录后面写，见 `cabin.md`"存档"。
- 门口 Script 的状态由 `story/script` 存，键是 `elevator_front:<交互名>`（`self.floor` 也在里面）。

## 依赖关系

- 依赖：`story/script`（Script）、`common/config`（`GetScriptPath`）、`map/cabin`（互指）。
- 被谁依赖：
  - `map/building`（持有）、`map/map`（创建/索引/ApplyChange、存档）；
  - `story/script`；
  - `Forever/Element/BuildingElement`（触发盒、写 `self.floor`）；
  - `Forever/Framework/ForeverFrameworkActor`（`RefreshInteractOptions`）；
  - `Forever/Framework/ForeverStoryFrameworkComponent`（广播和选项点击）。
