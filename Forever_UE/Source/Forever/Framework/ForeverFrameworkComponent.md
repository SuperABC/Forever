# ForeverFrameworkComponent

## 职责

`UForeverFrameworkComponent`是所有Framework域组件的抽象基类，继承`UActorComponent`，没有任何逻辑，只作为
类型标签用。`AForeverFrameworkActor`在构造函数里用`CreateDefaultSubobject`创建25个具体子类，每个子类把一个
Core域(或一类表现)翻译成UE里的网格/Actor/效果：

| 域组件 | 负责的内容 |
|---|---|
| `UForeverTerrainFrameworkComponent` | 地形网格(clipmap式LOD)、地形材质 |
| `UForeverWaterFrameworkComponent` | 水面、水下后处理 |
| `UForeverRoadnetFrameworkComponent` | 道路/路口网格、桥墩 |
| `UForeverZoneFrameworkComponent` | 园区围墙、园区触发盒 |
| `UForeverGreenFrameworkComponent` | 绿化区的装饰物 |
| `UForeverBuildingFrameworkComponent` | 建筑LOD调度与`ABuildingElement`的生成 |
| `UForeverRoomFrameworkComponent` | 目前是空实现(房间的表现都在`ABuildingElement`里)，原因见`ForeverRoomFrameworkComponent.md` |
| `UForeverDoorFrameworkComponent` | 全图门的流式生成/销毁 |
| `UForeverPropFrameworkComponent` | 自由摆放的骨骼网格和Actor按相机距离生成/销毁 |
| `UForeverRoomLightFrameworkComponent` | 房间灯光：把Core算出的房间亮度推给灯罩、窗户和真光源 |
| `UForeverWindowFrameworkComponent` | 打碎窗户 |
| `UForeverVegetationFrameworkComponent` | 全图植被实例与风 |
| `UForeverLampFrameworkComponent` | 路灯实例与昼夜开关 |
| `UForeverSkyFrameworkComponent` | 昼夜循环 |
| `UForeverWeatherFrameworkComponent` | 天气表现(云/雨雪粒子和水花/地面变湿、水坑、积雪/闪电和雷声/雨雪风的环境音) |
| `UForeverTrailFrameworkComponent` | 地面痕迹(把相机周围的脚印和车辙记进一张贴图，雪地贴花读) |
| `UForeverRippleFrameworkComponent` | 水面交互波纹(在跟着相机的贴图上解波动方程，波自己传开衰减；水面材质读进法线) |
| `UForeverSplashFrameworkComponent` | 谁碰了水(涉水和游泳的人、船、落水的车和物品、子弹、爆炸)：往波纹里加扰动、放水花粒子和水声(入水是一次性的一声；趟水、游泳、船行是跟着速度的循环声) |
| `UForeverMusicFrameworkComponent` | 音乐音轨：对照Core的`Player::GetMusic`播放并把进度/时长/状态回写Core |
| `UForeverDeathFrameworkComponent` | 玩家死亡流程：慢镜头+渐暗、结算界面、继续游戏跳时间后在复活点复活 |
| `UForeverPopulaceFrameworkComponent` | 市民Actor的流式生成、走路/通勤/任务的执行 |
| `UForeverTrafficFrameworkComponent` | 载具Actor、线路车辆、导航线、车位 |
| `UForeverTrafficLightFrameworkComponent` | 路口红绿灯的流式生成和信号激活 |
| `UForeverAssetFrameworkComponent` | 地上物品Actor、背包相关Change、伤害/特效/音效 |
| `UForeverStoryFrameworkComponent` | 事件广播、对话/小游戏/商店界面、计时器、操控权切换 |

每个子类各有同名的独立`.md`，这份文档只说明基类本身。

## 关键设计

- 基类是空`UCLASS(Abstract)`，没有构造函数、没有成员——每个域组件的接口形状由该域自己的需要决定，不在基类里预设。
- 用组件而不是把所有逻辑堆在`AForeverFrameworkActor`上：给某个域改逻辑时改动范围只在该组件自己的`.h/.cpp`里。
- "串起各个域"的全局逻辑(分阶段生成世界、全局时钟、`StepWorld`、`ApplyChange`分发、存读档编排)在
  `AForeverFrameworkActor`自己身上，没有对应的"Global"域组件，见`ForeverFrameworkActor.md`。
- 域组件和Core域对象是两回事：Core域(`Map`/`Populace`/`Traffic`…)由`AForeverFrameworkActor`创建并持有，域组件
  只拿裸指针读它们，世界销毁时(`EndPlay`)随Actor一起失效。

## 依赖关系

- 依赖：无(基类不依赖Dependence/Core)。
- 被谁依赖：`AForeverFrameworkActor`(创建并持有全部子类)。
