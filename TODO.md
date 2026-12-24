# 待办

全项目还没做的事都记在这里，代码文档里不再写待办(见 `CONVENTIONS.md` 第 1 节)。2026-11-26 从各代码文档原来的"待办"小节、代码里的 TODO 注释和原 `REVIEW.md` 汇总整理；截至这一天做过的功能都已经验证过。2026-12-23 做了一次全项目 review(精读 Dependence/Core/Forever/Basic)，结果并进了下面各节：Bug、设计、感知特定 mod 的地方、内容搬到 mod 的阻碍、文档和代码不一致是这次新加的，原来的"功能"一节已经拆掉、条目按性质并进了其他各节，玩法一节末尾有一组"可以丰富的点"，mod 还缺的能力列在"内容搬到 mod 的阻碍"里；性能和内存方面的发现在 `OPTIMIZATION.md`。review 的结论都来自读代码，标"已核实"的是我又对照代码确认过的，标"存疑"的是有一步没确认。

- 每条后面的括号是相关的代码文档，现状和设计去那里看。
- 做完一条就删一条；新的待办直接加在对应的节里。

---

## 玩法

- [ ] **贪腐**：两个方向——
  - 玩家当官时，市民(或组织)前来贿赂：找上门、发短信或当面送钱送物，求玩家用手里的权力(调政策、批项目、放过违法等)办事；玩家可以收下办事、收下不办、拒绝或举报。
  - 玩家找到官员进行贿赂：用钱或物件换官员利用权力给玩家办事，官员可能接受、拒绝或反过来举报。
  两边都要有被发现的风险和后果(查处、撤职、坐牢、声望)，钱走账本。政治域的权力和政策、短信 app 是前置（`Core/polit/polit.md`、`Core/polit/power.md`、`Core/player/sms.md`）。
- [ ] **警察对抗**（类似 GTA 那种警察和玩家的对抗）：玩家犯罪(伤人、杀人、抢车等)会被记通缉等级，等级越高出动的警察越多、手段越强(步行警察 → 警车追捕 → 封路、开枪)；玩家脱离警察视野一段时间后通缉逐渐消退，被抓住则被捕(接"在警局释放"那一条)。要有警察组织/警局、警察市民和警车，通缉等级的 event 和 change，以及 HUD 上的通缉显示（`ForeverDamage.md`、`ForeverWeaponComponent.md`）。
- [ ] **五行斗诀PVE**（`battle.md`、`puzzle_wxdj.md`）
  - UE 的 PvE 入口没接：给玩家/敌人传特性列表、`SetCritBase`、敌人 `SetNoAccumulate(true)`；`ai.cpp` 按权重维数加载 PvE 权重并调用 PvE 特征。PvE 训练侧暂时移除了，要重做；接入需要另行批准。
  - 规则或系数改动后按"从零重训"流程重训 PvP 模型并重新导出；AI 目前看不到玩家的五行属性。
  - 强度评估：火之高兴、安如磐石、天动万象三个家族的第 20 式。
- [ ] **五行斗诀通用剧情**（`puzzle_wxdj.md`）
  - `Wxdj.script` 还没有按 `puzzle_result` 的胜负分支。
  - 玩家只有 `xiaohua.txt` 一套招式，不会随剧情成长或换招式表。
  - 战报面板不能滚轮回看。
- [ ] **操纵供应链与走私**：通过囤货或走私赚钱——
  - 囤货：玩家大量买进某种商品、占着仓库不卖，造成城里短缺、价格上涨后再高价卖出；要确认囤货造成的短缺真能推高价格：城内批发价现在一直是(进口价+出口价)/2，`Product::SetWholesalePrice` 除读档外没有任何调用方(批发价进了存档但从不变化)，零售价是 mod 定的固定值，两头都要先接上供需。
  - 走私：绕过进出口渠道把货运进运出城(避开关税或禁运)，赚差价；有被查获、没收和处罚的风险(接"警察对抗")。
  玩家要能拥有/租用仓库、自己运货，钱走账本（`Core/industry/industry.md`、`Core/industry/storage.md`、`Core/industry/product.md`、`Dependence/industry/product_mod.md`、`Core/polit/policy.md`）。
- [ ] **各状态值低的时候加惩罚**：现在只有清醒度掉到 0 会强制睡觉；服务状态(饱食度、短视频等，由 service mod 声明，见 `Forever_UE/Source/Core/society/service.md`)掉到 0% 没有任何后果。要给各状态值低的时候加上惩罚。
- [ ] **市民房间内行为**：市民在房间里没有任何活动，没有工作或日程的市民就站在分配到的房间里不动；做的时候房间内寻路要感知家具(现在不感知，靠布局器保证房间中央和门前留空)，房间分区之间也没有隔墙（`citizen.md`、`populace.md`、`CitizenElement.md`、`room.md`）。
- [ ] **市民跟随与同行**：现在每个市民都单独寻路、单独走（`RequestWalk` 一人一条路线），没有跟随玩家或者几个人一起走的情况。要支持市民跟随玩家，多个市民同行就做成市民跟随市民，以及对应的 change（`ForeverPopulaceFrameworkComponent.md`、`Controller/CitizenController.md`、`citizen.md`）。
- [ ] **人物外观与穿衣**：基础属性(性别、生日、成年身高体重)和 avatar 已经由日程 mod 声明、`spawn_npc` 可覆盖，avatar 可以是骨骼网格，身高按年龄和成年身高推算并缩放角色(2026-12-22，`Dependence/populace/scheduler_mod.md`"基础属性"、`Core/populace/citizen.md`"身高体重"、`Forever/Player/ForeverCharacter.md`"身体")。还没做的：孩子是等比缩小的成年人，头身比例没处理；网格里的变形目标 `Immature`/`ChildFace` 没有按年龄驱动；体重没有任何地方用，脚本读不到身高体重；走路速度不随身高变；Actor 存在期间长高不会更新；肤色、发色、瞳色按人变化；穿衣换衣(自制素体已按部位分好材质段，没有默认内衣，`Forever_UE/Tools/Internal/Human/README.md`)；打包版下 mod 自带骨架的人物没验证过。
- [ ] **市民动态上学**：新出生的孩子不会上学（入学只在开局 `GenerateEducations` 分配），长大成年后也不会有同学关系（`Core/populace/demography.md`）。
- [ ] **市民坐公共交通通勤**：现在市民通勤只有走路和开自己的车(`Traffic::BeginCommute`)，公交、火车、飞机只有玩家能坐。要做：①让市民会坐公共载具通勤：走到站、等车、上车、到站下车、再走到目的地(含换乘)。②人在公共载具上的时候也能开始导航：从所在载具接下来的停靠站起算，到合适的站下车，再继续走。③玩家在载具上切换操控别的市民(`change_control`)时，原来的角色留在车上继续导航回家；现在是先强制下车，再从下车的地方走回家(`UForeverPopulaceFrameworkComponent::WalkHomeFromHere`)（`Core/traffic/traffic.md`、`Core/traffic/route.md`、`ForeverPopulaceFrameworkComponent.md`"开车通勤"、`ForeverStoryFrameworkComponent.md`）。
- [ ] **夫妻分居与团聚**：开局就分居的夫妻（约 10%）一直分居，不会自动团聚；运行时也没有离异、分居、婚外情（`Core/populace/demography.md`）。
- [ ] **司机和乘客坐进车里**：现在上车后人物直接隐藏。自制的载具模型都带内饰和座位定位骨(`seat_driver`、`seat_passenger_N`，公交另有站位 `stand_N`，火车车厢是同名插槽)，还差逻辑：上车后把玩家和市民摆到座位上、播坐姿，开车通勤的市民和线路车的乘客也显示出来（`VehicleElement.md`、`vehicle_sedan.md`）。
- [ ] **市民反击**：市民被攻击时只会逃跑，不会反击。伤害已经统一走 `Citizen::TakeDamage`(玩家操控的市民也一样)，做反击时接这条路；`citizen_decease` 的 reason 现在写死 "player"，有市民互相伤害时要带上真正的凶手（`ForeverWeaponComponent.md`、`Forever/Player/ForeverDamage.cpp:101`）。
- [ ] **在医院复活和在警局释放**：现在还没有医院，死亡后"继续游戏"跳 15 天，在随机一个路口（人行道转角，`Map::PickJunctionRespawn`）复活。有医院以后改成：城里没有医院就不能复活（结算界面只剩退出游戏），有医院就在医院门口复活。被捕以后同理在警局门口释放（通缉、警察还没做）（`ForeverDeathFrameworkComponent.md`）。
- [ ] **玩家受伤、康复、生病、痊愈**：要有对应的 event 和 change（2026-11-28 把从没实现过的 `player_injured`/`player_cured`/`player_ill`/`player_recover` 删了，做这个功能时重新设计）（`event.md`、`change.md`）。
- [ ] **房屋与车辆的交易**：买卖、过户名下的房产和车辆，以及对应的 event 和 change（原来没实现的 `give_estate`/`remove_estate`/`give_vehicle`/`remove_vehicle` 已删）（`Core/player/asset.md`、`change.md`）。
- [ ] **银行 app**：做一个手机 app，让玩家手动存款取款、买国债、买卖股票，并看到自己的现金、存款、国债、股票。现在这些只在暂停界面的状态里显示，玩家操控的市民和别人一样由 `Investor` 自动理财，做的时候要定玩家要不要关掉自动理财（`Core/society/investor.md`、`treasury.md`、`market.md`、`Core/common/implement.md` 的 `account balance`）。
- [ ] **市民和组织修窗**：窗已经能被子弹、爆炸、扔出去的物品打碎(2026-12-22，`ForeverWindowFrameworkComponent.md`)，碎了以后一直是碎的。要做：市民组织(物业、店主等)主动把自己楼里碎掉的窗修好——Core 清掉 `Building` 的碎窗标记，UE 把窗模型、碰撞恢复，撤掉发光假窗和地上的碎玻璃。
- [ ] **飞机排队时走盘旋线路**：非路网线路车互相排队以后(火车驾驶一起做，见 `Forever_UE/Source/Core/traffic/rail.md`)，飞机也在占用表里：两架飞机航线重叠、都要降落时，后面那架会停在空中等。要改成排队时转去走一段盘旋线路，等前面的让开再进近（`Forever_UE/Source/Core/traffic/route.md`、`Forever_UE/Source/Basic/traffic/route_air.md`）。
- [ ] **路边停车位**：现在车位只在建筑 layout 的停车位矩形里(`parkings`→`AssignParking`→`ParkingSlot`)，路边没有车位。要在道路边上划出停车位，市民/玩家的车能停进停出(从车道切到车位、倒车出位)，并接进车位预定和按所有权分配。另外，玩家开车时切换操控别的市民(`change_control`)，原来的角色要继续开着这辆车导航回家，家所在的建筑里没有停车位就停在路边；现在是先强制下车，再从下车的地方走回家，车留在原地(`ForeverStoryFrameworkComponent.md`"开车/坐车中换人")（`Core/traffic/traffic.md`、`Core/map/roadnet.md`、`Basic/map/room_parking.md`）。
- [ ] **线路载具倒车**：线路车(火车、公交)现在只会往前开，线路必须成环，到头靠几何掉头：火车在地图边界和掉头节点铺一段半圆轨道(`boundaryExtern`/`addUTurn`)，公交靠路口的 U 形连接回到对侧站。要让线路载具能倒着开，比如火车在尽头站停车后换向原路返回(不用铺半圆)，线路条目里要能表达"在这里换向"（`Dependence/traffic/route_mod.md`、`Basic/traffic/route_train.md`、`Core/traffic/route.md`、`Core/traffic/vehicle.md`、`VehicleElement.md`"线路车跟时刻表"）。
- [ ] **路网站点名称显示与独立站点时刻表显示**：①路网站点(公交站)的站牌上显示站名和经过的线路名。给人看的名字已经有了(2026-12-21：地图编辑器里给线路、公交站、车站预设起名，游戏里是 `Station::GetDisplayName()` 和 `Route::RouteLine::display`，没起名的退回内部编号)，目前只有 M 地图上会显示起了名字的站名；站牌、车内报站、线路名还没有地方显示，没起名的站也还没有自动生成的给人看的名字。②独立站点(火车站、机场)的时刻屏显示真实的到发时刻，现在屏上是固定画面（`station_bus.md`、`route_bus.md`、`room_train_station.md`、`Core/traffic/route.md`"时刻表"、`Core/traffic/station.md`"显示名"、`MapWidget.md`"站名"）。
- [ ] **载具细节**：①**损毁(通用)**：所有载具都能受伤害——子弹、爆炸(`single_damage`/`area_damage`)和碰撞都扣耐久，耐久见底就坏掉(开不动、冒烟/起火之类的表现)，不按载具种类写死，各车型在载具蓝图/mod 里只填参数；现在子弹、爆炸打不坏载具（`ForeverDamage.md`）。②**油量(通用)**：所有载具都有油量，开车消耗、耗尽开不动，加油的入口另定；不只是飞机。③飞机专有的：起落架收放、襟翼；轮子没刷权重时不随转动画（`PlaneElement.md`）。④HUD：载具自带 HUD 的入口已有（`VehicleElement.md` 的 `hudWidgetClass`），飞机/船/汽车自己的 HUD 还没做，耐久和油量做好后要显示在上面。
- [ ] **实例化资产跟随工业**：房间里实例化出来的物品(比如商店仓库里的 10 个汉堡)和仓库库存数字无关，捡走不扣库存、不付钱；要跟着产业的库存和买卖走（`room_warehouse.md`、`Core/industry/industry.md`）。
- [ ] **从背包往场景里放置固定物品**：玩家能把背包里的物品摆到场景里，摆好以后是固定物品，比如把一台电脑放在桌子上。现在固定物品只能由房间 mod(`PlaceFixture`)和建筑 mod(`AssignFurniture`)在开局布局时摆，它没有 `AssetMod`，挪不走、也进不了背包(`Player::StoreAsset`、`Player::AddWorldAsset`、`Asset::AddContent` 都拒绝它)；背包里的物品都带 `AssetMod`，拖出来只能落在玩家脚下，带物理和重力，位置和朝向选不了（`Core/player/asset.md`"固定物品"、`Core/map/room.md`"房间mod放的物品"、`Forever/Element/AssetElement.md`、`ForeverAssetFrameworkComponent.md`、`Forever/UI/InventoryWidget.md`、`InventoryTransfer.md`）。

### 可以丰富的点(2026-12-23 review 记下的，按领域合并，每条都是顺着现有设计能长出来的)

- [ ] **天气**：天气拆成独立的量(云量、降水量、雨/雪、雾、雷暴)而不是三选一的枚举，随机规律交给全局设置或气候 mod；闪电进 Core 并有脚本事件("打雷时停电")；天气影响模拟(车速、出行、产量)；晴天晨雾；浪幅随风力；水下听到的雨声风声和岸上不同；脚印车辙扩到沙滩泥地；天气预报（`Core/player/weather.md`、`ForeverWeatherFrameworkComponent.md`）。
- [ ] **政治**：玩家不能投票、入党、参选；党员只减不增(死亡/离城就移出)，几年后各党不足 2 人就再也选不出党首，需要入党机制；政策和权力由 mod 登记(id、单位、上下限)（`Core/polit/polit.md`）。
- [ ] **手机**：桌面没有翻页(约 15 个图标后画到导航栏底下且点不到)、图标是纯色方块(`AppMod` 没有图标和角标接口)；短信不能主动发、不能删会话；导航 app 的类型下拉显示的是 mod id，收藏只有家和公司；音乐 app 只扫文件夹(mod 不能提供歌单或 UE 声音资产)；小游戏里不能播放声音(接口没有)；画布收不到文字输入(大写、标点、中文)（`Core/player/phone.md`、`Dependence/player/canvas.md`）。
- [ ] **人口和经济**：运行时不维护工作经历和同事关系(再就业/裁员/倒闭/`hire_npc` 都不写 `JobExperience`)；一个组织只有一个工资数(不能按岗位定)；运行时配对没有年龄差条件(18 岁可以配 80 岁)；遗产只认配偶和子女(没有继承人的车留在原地永久占车位)；迁入只有单身成年人；存款和国债按结息那一刻余额计整月利息；倒闭重启时旧股份直接作废没有清算；被打死的剧情角色仍占着岗位；书和衣服全靠进口(可加印刷厂、服装厂把配方系统用起来)（`Core/populace/demography.md`、`Core/society/economy.md`）。
- [ ] **岗位和店铺内容**：13 个小游戏只有汉堡店接进了工作脚本，其余 12 个没有启动入口(文档里已写好对应职业)；餐厅/理发/美容/按摩/照相/手机店的员工没有给玩家的选项，玩家买不到这些服务；商场兜底的 `room_shop` 没有仓库，开出来永远没货；Basic 的 mod 都没重写 `GetDisplay()`，界面上是 `BarberOrganization12` 这类内部名（`Basic/player/puzzle_games.md`、`Basic/society/`）。
- [ ] **建筑和房间**：行人导航接电梯(现在楼层间只有楼梯，高层楼的市民只能爬楼，电梯只有玩家用)；电梯到站/开关门事件、呼梯排队、各层门口各自的选项、井道口的层门或挡板(轿厢不在这一层时开口是空的)、`ElevatorSpec` 给速度和初始楼层；园区只有一种(接口已支持车行出入口/内部车道/多栋楼，道闸模型 `SM_Zone_Barrier` 已做没用上)，园区里的楼写死 `building_residence_middle`；建筑 mod 都没有可调参数；别墅除客厅外全是 `room_empty`；机场港口没有室外布置；放不下时整块空着(可退化成绿地或停车场)；`RoomLayoutInfo` 不带楼层/外墙/标签(做不出"顶层""临街")；可交互固定物只有床；窗只有静态网格、走廊楼梯间的窗夜里不亮；数据驱动的建筑(一份 JSON 描述"模板名 + 每层槽位的房间 + 层数范围 + 配色"，不写 C++ 就能加楼)（`Core/map/building.md`、`Core/map/cabin.md`、`Basic/map/`）。
- [ ] **路网和地形**：程序化路网过河过海自动换桥(`_b` 桥面和 `AddPier` 已有，只有 `roadnet_file` 在用)、产出绿化区/停车道/单行道；路口的转向车道限制、左转专用相位、信号时长由路网 mod 配；路灯只有路网一个宿主(园区、建筑地块、绿化区摆不了路灯)；`terrain_beach` 只登记不生成(可自动铺海岸沙滩)；河汇流后下游不变宽、没有湖；`.terrain` 不带细高度；没连路的绿化区没有导航；拆楼后的空地不回填（`Core/map/roadnet.md`、`Basic/map/terrain_*.md`）。
- [ ] **交通**：线路运行时增减车辆、首末班和夜间停运；每段限速、每站停站时间由线路 mod 给；手动公交线共站(现在两条线经过同一位置会建两个站两块站牌)；晚点(`GetDelaySeconds`)显示在站台；玩家开的有轨载具进站没有 `enter_stop/leave_stop`；`VehicleMod::capacity` 接上满员；载具向 AI 声明驾驶参数(现在卡车、跑车、坦克同速同转弯)；船和飞机的 AI 驾驶；AI 倒车不看身后、不会绕过停在路中的车；车厢支持蓝图(灯光、车门)；刹车灯/转向灯、引擎声；存档不记载具速度(空中的飞机读档后直掉)（`Core/traffic/route.md`、`VehicleCommandController.md`）。
- [ ] **角色和武器**：换弹只能整弹匣(备弹 29、容量 30 时永远换不了)；没有持枪动画和手部 IK(枪悬在手前，所有枪瞄准姿势一样)；第三人称开火的射线从相机出发(相机和角色之间的东西先被打中，应从枪口打第二条线)；伤害部位按胶囊高度分；投掷物和生命值没有正式界面(现在是调试文字)；`citizen_flee` 不能指定速度；市民不会游泳；识别标签不显示年龄职业、自己头上也有；`Custom` 开火方式只能用截屏这一种 UE 能力（`ForeverWeaponComponent.md`、`ForeverCharacter.md`）。
- [ ] **界面**：地图缺图例、按类别筛选、搜索、悬停显示建筑名、自己打标记；背包不显示重量(`Asset::GetWeight` 没用)、没有物品说明和图标、不能丢弃或拆分指定数量、拖拽目标不高亮；商店只能买不能卖、购买失败没有反馈；设置缺分辨率/窗口模式/垂直同步/帧率上限/视野角/第二键位；没有手柄支持；界面文字全部写死中文、没有本地化途径；存档只有"弹对话框手动存"，没有自动存档和快速存档；跳时间不能中止；对话历史不能重播语音（`Forever/UI/`）。

## 资产

- [ ] **机场跑道**：没有专用的起飞/降落跑道，互联线路现在只用前两条跑道（`route_air.md`）。
- [ ] **绿化区资产**：①`green_park` 的长椅、路灯等装饰还没放。②地形上的物件也由绿化区来摆，不给地形 mod 加接口：森林地形上的树、山体地形上的石头等，在绿化区范围内撒、避开路网和地块，远处按现在植被的做法(分格子的 ISM + Nanite，矮的按距离剔除)。现在地形只显示纹理(`TerrainMod::SetMaterial`)，上面没有任何摆放物；绿化 mod 已经能摆树(`AddTreeSingle`/`AddTreeLine`/`AddTreeArea` → Core Vegetation)和自定义模型(`AddDecoration`)（`green_park.md`、`Core/map/vegetation.md`、`ForeverTerrainFrameworkComponent.md`）。

## Bug

- [ ] **玩家开走通勤中的私家车**：组织任务的车被玩家开走有 `OnTaskVehicleTaken` 处理，市民开车通勤没有对应处理，`ApplyEnterVehicle` 只清了车的导航指令（`ForeverTrafficFrameworkComponent.cpp` 的 `ApplyEnterVehicle`、`ForeverPopulaceFrameworkComponent.md`"开车通勤"）。要改成：①主人已在车里(`CommutePhase::Driving`)：现在通勤行程不结束、也没有导航完成回调，主人永久卡在"在途无位置"、从地图消失。改成在载具的下车点(`VehicleMod` 的 `exitOffset`)把他放下来、结束行程，再给 scheduler 发一个"被抢车" event，由 scheduler 脚本决定他步行去公司、抢车还是别的行为。②主人还在走向车(`CommutePhase::WalkToCar`)：现在行程不取消，玩家下车把车丢在别处后，主人到原停车房"上车"，车会从玩家丢下的位置自己开去目的地(相当于瞬移进远处的车)。改成取消这次开车、直接改成走路去目的地，再给 scheduler 发一个"丢车" event。
- [ ] **尸体清理**：被武器打死的市民现在会结算、倒地并留下尸体(2026-12-23，`Core/populace/demography.md`"被打死和复活"、`ForeverPopulaceFrameworkComponent.md`"尸体")，但尸体一直留着，只有这个人复活才消失；自然死亡的人在玩家眼前仍然直接消失。要做：尸体按时间、离玩家的距离和数量上限清理(清理时调 `Citizen::ClearCorpse`)，自然死亡要不要倒地留尸体一起定。

下面是 2026-12-23 review 找到的。路径都相对 `Forever_UE/Source/`；(已核实)=我对照代码确认过，没标的是阅读结论、触发场景按代码推出来的，(存疑)=有一步没确认。

### 会卡死、崩溃、写坏配置或存档、让模拟出错的

- [ ] **退出、回菜单、读档时有市民正在逃跑，读写已释放的 Citizen**(已核实)：市民 Actor 的 EndPlay 清指令时调 `NotifyFleeEnded`，它先碰 `citizen` 再判断关卡是否在卸载，而框架 Actor 已先释放了人口（`Forever/Controller/CitizenController.cpp:243`、`Forever/Framework/ForeverPopulaceFrameworkComponent.cpp:226`）。
- [ ] **广播给全部脚本时直接遍历 Core 的容器**(已核实)：`ForEachScript` 对组织、岗位、市民、载具直接 range-for(只有资产先拷了快照)，广播期间(game_start、global_message、天气变化、台词播完、玩家睡觉死亡复活)脚本执行 `spawn_npc` 或 `grant_vehicle` 会让迭代器失效。每类先拷成指针快照再发（`Forever/Framework/ForeverStoryFrameworkComponent.cpp:332-359`）。
- [ ] **菜单 Mod 面板刷新时，任一剧情脚本写错就把异常抛进引擎**：刷新会把 `story_scripts` 里每份脚本完整解析一遍，语法错、未知 change、缺字段都抛异常，这条调用链上没有任何保护；编辑器里是整个编辑器崩（`Forever/Mod/ForeverConfigBridgeSubsystem.cpp:28-63`、`Forever/UI/ModPanelWidget.cpp:60`）。
- [ ] **路径编码不一致，装在带中文的目录下发现不了任何 mod**(没实际跑过)：UE 传给 Core 的是 UTF-8，Core 按系统代码页用(`ifstream(string)`、`filesystem::path(string)`、`LoadLibraryA`)；资源目录里有代码页表示不了的文件名时 `path::string()` 抛异常，整份配置被清空。小游戏读文本资源(`LoadModTextFile`)是同一个问题。Core 里路径统一走 `Utf8ToPath`/`PathToUtf8`、`LoadLibraryW`（`Core/common/config.cpp:187、:368`、`Core/common/loader.cpp:22`、`Dependence/common/mod.cpp:288`、`Basic/player/puzzle_common.h`）。
- [ ] **JSON 解析失败后取错误信息读已释放内存**(已核实)：`Parse(const string& document…)` 里参数名遮住了成员，`begin` 取的是参数的指针；`Parse(istream&)` 把文件读进局部变量再转调。配置、楼层模板、脚本有语法错误时报出的行列号不可信，极端情况崩（`Dependence/common/json.cpp:87-98`）。
- [ ] **对已在列表里的 mod 目录再添加一次，清掉该目录下所有 mod 的启用状态和参数**(已核实)：`AddDllPath` 先 `RemoveDllPath`，重新扫描只恢复"已发现"。重编 mod 后在配置界面对同一目录再点添加就中招（`Core/common/config.cpp:346、:447-456`）。
- [ ] **游戏内读档在旧世界还在跑时就清空随机流、换掉启用表，异常路径不恢复配置**：校验失败游戏继续时所有随机流已被重建；之后任何一步抛异常时配置留在存档的 mod 集合上，之后开新局会把它写进 config.json（`Core/common/save.cpp:528-560`、`Core/common/registry.cpp:137`）。
- [ ] **运行时出生的孩子自成一户**(已核实)：入住(按亲属关系归户)在登记亲属关系之前。未成年补助发给婴儿自己、房租婴儿户付一半、服务按 0 财富选最低档、父母离城时把孩子单独留下、成年搬出拿不到安家钱。两步调换顺序即可（`Core/populace/demography.cpp:257` 早于 `:268`）。
- [ ] **工坊原料按没取整的比例预扣，批数却向下取整，原料凭空消失**(已核实)：每天 1 批、到岗率 0.8 时算出 0.9 批，产 0 批却扣 0.9 批原料，企业付过钱等于持续亏损（`Core/industry/manufacture.cpp:224-234`）。
- [ ] **小游戏结束后画布还留着它的尺寸回调和输入状态**：画布跨局复用，`Canvas::Init` 不清回调和输入队列，俄罗斯方块和五行斗诀注册了回调不注销；之后玩别的小游戏时改窗口大小会调已释放的对象(堆损坏)，上一局没消费完的按键和鼠标按下状态也会带进下一局。ModHost 换小游戏时清了，UE 侧漏了（`Forever/UI/PuzzleWidget.cpp:95-139`、`Dependence/player/canvas.cpp:237`、`Basic/player/puzzle_tetris.cpp:45`）。
- [ ] **建筑或园区落地途中抛异常，整栋楼和 mod 实例泄漏，mod dll 卸不掉**：`new Building` 后直接布局，没有保护；模板名不存在、组合没启用、tag 没候选且 fallback 没启用都是设计内的异常。用户在配置里关掉某个被当 fallback 的房间 mod 就会走到（`Core/map/map.cpp:660-678、:757、:796、:585`、`Core/map/building.cpp:968、:1399-1422`）。
- [ ] **已经在载具里时脚本再发 enter_vehicle/board_vehicle，玩家可能永远下不了车**：当前载具被当成"上车前的身体"隐藏，原来的人留在第一辆车里；第一辆车被流式销毁后，在第二辆车下车时找不到原来的身体（`Forever/Framework/ForeverTrafficFrameworkComponent.cpp:749-788、:856-876、:957`）。
- [ ] **开着车被打死，那辆车的输入被永久关掉，也没走下车流程**：死亡时 `DisableInput`，全工程没有 `EnableInput`；复活时没发下车事件、没处理车位。现在触发机会少，做了市民反击和载具伤害后会常见（`Forever/Framework/ForeverDeathFrameworkComponent.cpp:61、:140`）。
- [ ] **背包和对话队列持有裸指针，物品或脚本被销毁后继续用**：背包"使用"时脚本里 `deduct_asset` 扣同类会立即销毁物品，返回后继续解引用；背包开着时世界不暂停，计时器脚本销毁物品后行里的指针悬空。对话队列的分支项存着裸 `Script*`，物品脚本里同时有 `destroy_asset` 和带选项的对话时，玩家再点选项访问已释放对象。现有脚本没这么写，是 mod 作者一写就崩的坑（`Forever/UI/InventoryWidget.cpp:419-434`、`InventoryTransfer.cpp:255-299`、`Forever/Framework/ForeverStoryFrameworkComponent.cpp:1547-1565、:2317`）。
- [ ] **存档中途抛异常时不还原临时写进 Core 的行走状态**：mod 的存档函数抛异常时提示"存档失败"但游戏继续，在途市民在 Core 里多了一段和 Actor 并行的行走（`Forever/Mod/ForeverSaveSubsystem.cpp:145-208`）。

### 交通、载具、路网

- [ ] **线路车排队只在"一步不超过 30 游戏秒"时生效**(已核实)：默认流速下一帧超过 50 毫秒就整帧不排队，被挡住的火车照时刻表往前走、能穿进挡路的车；流速×帧时间一直超过 30 时排队永久失效。长步要切成若干子步，"这是跳时间"由调用方明说（`Core/traffic/route.cpp:30、:785-793`）。
- [ ] **读档后和开局第一帧，区间里的火车、飞机原地刹停再重新加速**(已核实)：`lineSpeed` 不存档、初值 0；火车约 800 游戏秒才恢复，飞机在巡航高度上停住再加速（`Core/traffic/route.cpp:886、:963-983`）。
- [ ] **公交相邻两站在路网上不通时线路不丢弃，车在两站之间瞬移**(已核实)：寻路返回空时不区分"同一节点"和"不可达"，"不可达整条线路丢弃"的警告永远不出现（`Core/traffic/route.cpp:517-521`、`Core/map/map.cpp:3912`）。
- [ ] **公交的框架级脱困永远走不到**(已核实)：传送到下一站的唯一调用点在私家车登记表的循环里，线路车不在那张表里；物理段的公交翻车或被挡住时只能等玩家走出 160 米（`Forever/Framework/ForeverTrafficFrameworkComponent.cpp:650-673、:2169`）。
- [ ] **AI 开到车位后司机不回收，车在 160 米内不会换回停车替身**(已核实)：到达后司机控制器一直占着车，换替身的条件不满足；通勤高峰玩家附近到达的车全部保持真车加一个每帧 Tick 的控制器（`Forever/Framework/ForeverTrafficFrameworkComponent.cpp:638、:1869、:2897-2938`）。
- [ ] **跳时间期间没人开的火车挡线不计时**：玩家把火车丢在正线上去睡觉，这几小时不算进"挡线两小时送回车位"，期间线路车直接穿过它（`Core/traffic/route.cpp:792、:834、:1048`）。
- [ ] **园区内部道路的导航锚点高度写死 0**(已核实)：非 0 高度地块上带内部路的园区，节点在平台下面，路线会接到楼里的边上(穿墙)（`Core/map/map.cpp:2910`）。同类：**园区铺地没加地块高度**，平台地块上铺地被埋住（`Forever/Framework/ForeverZoneFrameworkComponent.cpp:174、:182`）。
- [ ] **程序化路网过山的几处错**：棋盘格出城路穿过贴着地图边的山时末端从山高直落到 0(已核实，城外点高度写死 0，`Basic/map/roadnet_checkboard.cpp:961`)；路穿过山里的河段时那几格路面掉到 0、埋在水下(路网只认地形名 `terrain_mountain`，`roadnet_checkboard.cpp:298`、`roadnet_jing.cpp:397`)；隧道地面端正好落在路口时生成零长度道路，路口方向和车道锚点算错(`roadnet_checkboard.cpp:313`、`roadnet_jing.cpp:412`)；井字路网两臂格点错位时抛异常、整局开不起来(概率很低，`roadnet_jing.cpp:455、:594`)；山能盖到地图中心而井字路网中间四条路不检查地形(`terrain_mountain.cpp:114`)。
- [ ] **`roadnet_file` 跳过坏路后，后面所有道路下标整体错位**(已核实)：地块有换算表、道路没有，地块边界路、绿化连接、公交站都会指错；只有手改或损坏的文件触发（`Basic/map/roadnet_file.cpp:222`）。手动线路数据的下标也不校验（`Basic/traffic/route_common.cpp:145、:292`）。
- [ ] **长方形地图上粗级地形画到地图外**(没运行验证)：宽高不等(如 512x128)时覆盖范围超出短边，地图外画出一片沿边拉伸、没有碰撞的地形（`Forever/Framework/ForeverTerrainFrameworkComponent.cpp:112、:232`）。
- [ ] **园区围墙的短段直接跳过**：大门和墙角之间不足 0.75 个单位的一小段没有墙，人能钻进去（`Forever/Framework/ForeverZoneFrameworkComponent.cpp:338`，代码里留着一句 TODO）。

### 人口、经济、政治

- [ ] **离城和被移除的人不清建筑、园区的房主，也不处理名下资产**：只清了房间的房主；整栋楼的房主离城后楼仍归他，他的车一直占着车位（`Core/society/emigration.cpp:38`，对照 `Core/populace/demography.cpp:140-167`）。
- [ ] **需求上限不足 1 份的服务永远买不到**：每天 `需求=min(旧+增量, 上限)` 再取整，上限(`EMPTY_DAYS×每天需求`)小于 1 时永远到不了 1 份。按现在的数值，财富低于约 3900 元的人永远不买书，低于约 7070 不做美容，低于约 9350 不按摩，低于约 3750 不看视频，0~2 岁孩子不吃饭。每天需求大于 0 时上限至少取 1 份（`Basic/society/service_*.cpp` 的宏、`Core/society/economy.cpp:352`）。
- [ ] **上下班计时器当天会重复触发**：到点后马上重抽窗口内的随机时刻、用 `mode:"next"` 重建，而 next 的规则是"钟点晚于现在就算当天"，平均每天触发约 1.7 次；在路上的人重新寻路，被别的事叫走的人被拉回去（`Forever_UE/Resource/Story/job_*.script` 全部 16 份）。
- [ ] **两党的福利目标值没跟着调高的默认值改，共和党变成削减福利**：默认养老金/失业/未成年补助现在是 10000/8000/5000，共和党目标 8000/8000/3000；穷人和富人的效用都偏向民主党，和文档写的相反。目标值改成"默认值的倍数"（`Basic/polit/party_republican.cpp:16`、`party_democratic.cpp:16`、`Core/polit/policy.h:11`）。
- [ ] **同种子的结果依赖对象地址和哈希表顺序的几处**：同一时刻到期的计时器按对象地址排序执行，整点几千条到期时先后顺序每次运行不同(`Core/populace/populace.h:135`、`Core/society/society.h:189`)；选空房按 `buildings` 的遍历顺序建候选，读档前后选到的房间不同(已核实，`Core/map/map.cpp:1873-1904`，迁入同理)；每日服务购买的顺序、站点编号、stocked 车辆编号、房间创建顺序和门牌号、同一事件命中多个里程碑的先后都跟着哈希表遍历顺序走(`Core/common/step.cpp:127`、`Core/traffic/traffic.cpp:384、:480、:531`、`Core/map/building.cpp:997-1022`、`Core/story/script.cpp:358-388`)；建筑 mod 挑朝向 13 处里 9 处没排序；dll 目录是无序表，注册顺序取决于安装路径的哈希(`Core/common/config.cpp:25`)。换编译器或标准库(比如 ModWeb 的 wasm)同种子会得到不同的城市。统一做法：进算法前按名字或下标排序。
- [ ] **地址按空格切词，路名带空格时整条路上的地址都解析不了**：地图编辑器里给路起 "Main Street" 这样的名字后，`npc_teleport`、`record_object`、手机导航、`spawn_npc` 的住处对这条路上的建筑全部失效且不报错。读入时替换空白或报数据错误（`Core/map/map.cpp:2151-2253`、`Basic/map/roadnet_file.cpp:230`）。
- [ ] **步行时被换走的市民，Core 里的当前房间还是玩家接手前的**：玩家操控甲走到街上再换到乙，甲下一次调度要么站在街上不动，要么从旧房间算路、Actor 从街上直线走过去撞墙，60 秒后被脱困回收（`Forever/Framework/ForeverStoryFrameworkComponent.cpp:1145-1165`）。
- [ ] **行走实例化概率只减不增**：按历史峰值算，玩家在高峰路口站过一次后全局概率永久降低，之后到人少的地方街上也长期没人；这个值不存档，读档前后街上人数不一样（`Forever/Framework/ForeverPopulaceFrameworkComponent.cpp:1700`）。
- [ ] **小的**：开局年表里女性可能嫁给男性数组的哨兵(每局约一例，孩子的姓取自空名字，`Core/populace/populace.cpp:658`)；脱困回收的标记在别的销毁路径上不清，残留后新 Actor 走路期间不按距离销毁(`ForeverPopulaceFrameworkComponent.cpp:397、:813、:1194`)；`player_sleep` 先让市民入睡再开跳时间、不看跳时间是否真的开始(`ForeverFrameworkActor.cpp:803`)；岗位 mod 产出的最后一批 Change 不释放(`Dependence/society/job_mod.h`)。

### 玩家、物品、界面

- [ ] **往"附近"放物品会并进全城任意一处的同类物品**(已核实)：找合并目标时遍历的是全世界的地面物品，没有距离限制，东西凭空消失到远处那一堆（`Forever/UI/InventoryTransfer.cpp:89`）。
- [ ] **合并和拆分堆叠丢失单件状态，可以刷满弹匣**：武器也参与合并，被并入那件的弹匣余量、剩余次数、脚本变量随实例销毁，拆出来的是满状态；两把空枪合成 x2 再拆出一把就是满弹匣；一堆 count=2 的枪还能当一把挂上肩。能不能堆叠应由物品 mod 声明，带实例状态的不合并（`Forever/UI/InventoryTransfer.cpp:77-93、:290`、`Core/player/player.cpp:125、:232-241、:439`）。
- [ ] **换 Pawn 时旧身体的冲刺、瞄准、开火状态不复位**(没实机验证)：按着 Shift 上车，下车后不按 Shift 也是冲刺速度；按着 Shift 被换走的市民之后被 AI 带着以冲刺速度走；按着左键被换走时全自动武器每帧开火直到打空（`Forever/Player/ForeverCharacter.cpp:235-260`）。
- [ ] **换人或上下车后，门和物品的交互选项不重新判定**：选项只在重叠事件里弹和收，换人时只给电梯补判了一次；站在带脚本的门或物品旁换人或上车，选项一直挂着，新身体本来就在触发盒里的不弹（`Forever/Element/DoorElement.cpp:278-314`、`AssetElement.cpp:200-215`）。
- [ ] **使用物品或回短信触发了小游戏、商店时，关背包或手机会把输入抢走**：小游戏铺满屏、世界停住但收不到键鼠（`Forever/UI/InventoryWidget.cpp:419-438`、`Forever/Player/ForeverPlayerController.cpp:294`）。
- [ ] **各界面的开关键不一致**：背包按 B 和 Esc 都关不掉(只能点按钮)；手机再按 P 关不掉；地图的开关键写死 M(已核实，改键后新键能开不能关，`MapWidget.cpp:328`)；"投掷物"改绑到鼠标键后长按弹出的列表关不掉，列表为空时没有任何出口(`ThrowListWidget.cpp:113-136`)。
- [ ] **商店数量到 1000 变成 1**(已核实)：回写用了带千位分隔符的格式 "1,000"，再解析得 1（`Forever/UI/ShopRowWidget.cpp:26-55`）。
- [ ] **小游戏启动失败时，进行中那局的结果发错脚本**；被顶替的旧局也不给原脚本发任何结果（`Forever/Framework/ForeverStoryFrameworkComponent.cpp:1203`、`Forever/UI/PuzzleWidget.cpp:81`）。
- [ ] **拖拽时丢失鼠标捕获**：背包拖到一半切窗口或被别的界面抢捕获后拖拽框残留；玩家死亡时拖拽框盖住死亡界面；地图拖出窗口松手后回来不按键也在平移（`Forever/UI/InventoryWidget.cpp:489-564`、`MapWidget.cpp:734`）。
- [ ] **小孩头上的名字位置太低，和头重叠**(已核实原因)：识别名牌挂在人物的根组件上，相对高度用的是"已经乘过身高缩放的胶囊半高"减去固定的 15 厘米再加 5 厘米，而根组件本身带着身高缩放，这个相对高度又被乘了一遍。成年人(缩放 1)正好在头顶上方 5 厘米；缩放 0.5 的孩子名牌只在身体中心上方约 17 厘米，头顶在约 36 厘米处，名牌压在脸上。名牌的字也跟着缩放变小。改成用没缩放的胶囊半高算相对高度(头顶留的 5 厘米和名牌自己的大小要除掉缩放，保持和成年人一样)（`Forever/Player/ForeverIdentifyComponent.cpp:73-76`、`ForeverCharacter.cpp:326-334` 的 `ApplyHeight`）。
- [ ] **门禁判定**：没有真正的玩家门禁——`Door::CanPass` 里常锁对玩家同样生效，但 Owner 模式对玩家一律放行，按名字登记的例外(`Door::Register`)对玩家操控的市民也不生效(UE 传的是 `(nullptr, true)`)；门禁只在进触发盒那一刻判一次，人在盒里时脚本解锁不会开门；房间门的 Owner 判定按整栋楼的房主算而不是房间的房主；市民寻路也不看门禁（`door.md`、`DoorElement.md`、`Core/map/door.cpp:78-86`、`Forever/Element/DoorElement.cpp:228-274`）。
- [ ] **小的**：短信 app 的"今天"只在有新短信时刷新(`Core/player/sms.cpp:308`)；第一人称下换人或上车后旧身体的动画一直全量更新(`ForeverCharacter.cpp:237、:257`)；全城短信共用 2000 条上限，NPC 群发会把玩家没回复的带选项短信挤掉(`Core/player/sms.h:38`)。

### 环境

- [ ] **下雪前踩的脚印车辙出现在新雪上，跳时间后也还在**(已核实)：痕迹图从晴天起一直在记，没有"雪从这一刻开始积"的概念（`Forever/Framework/ForeverTrailFrameworkComponent.cpp:74`、`ForeverWeatherFrameworkComponent.cpp:549`）。
- [ ] **打开暂停面板、地图时持续水声不停，波纹继续走**(已核实)：暂停是时间缩放 0，水花组件在帧时间极小时直接返回、不更新循环声；波纹组件把帧时间下限夹到 1 毫秒（`ForeverSplashFrameworkComponent.cpp:114`、`ForeverRippleFrameworkComponent.cpp:107`）。
- [ ] **很短的跳时间也会把地面的雪和水瞬间清掉或积满**(已核实)："直接到位"只看隔了几帧没更新，不看跳了多久；地面状态也不进存档（`ForeverWeatherFrameworkComponent.cpp:497、:549`）。
- [ ] **纬度相关**：南半球和赤道的季节不对(已核实，冬季写死 12~2 月，`Core/player/weather.cpp:26`)；高纬度进出极昼极夜的那一刻环境光、曝光、雾、星星跳变(`ForeverSkyFrameworkComponent.cpp:207`，白天系数改按太阳高度角算即可)。只在改了纬度设置后出现。

### 小游戏(这批只在 ModHost 的 480×640 竖屏里验证过)

- [ ] **打字追逐在 UE 里打不出标点，必输**：按键翻译表没有逗号句号，默认文章第 22 个字符就是逗号（`Forever/UI/CanvasInputTranslation.cpp`、`Basic/player/puzzle_chase.cpp:102`）。
- [ ] **横屏下布局错**：德州扑克的玩家手牌盖住公共牌和按钮(`puzzle_poker.cpp:388-399`)；黄金矿工的物体重叠、左右上角的东西永远钩不到，平衡楼房的对准窗口缩到不足一半(`puzzle_miner.cpp:36-163`、`puzzle_tower.cpp:61`)。
- [ ] **节奏大师按住键不放会自动命中**：宿主不过滤按键自动重复；平衡楼房、黄金矿工按住任意键同理自动连放（`puzzle_rhythm.cpp:204`、`Forever/UI/PuzzleWidget.cpp`）。
- [ ] **小的**：零花钱大作战手里硬币超过列高后永远放不下(`puzzle_coins.cpp:69-103`)；德州扑克在有人输光的摊牌画面按 Esc 返回"未完成"(`puzzle_poker.cpp:408`)；多色试管 12 色×10 层×1 空管时生成开局可能卡很久(`puzzle_tubes.cpp:61-138`)。

### 脚本语言和 JSON(现有脚本都没写到触发它的形式)

- [ ] **表达式**：字符串拼接里的小数带六位小数，`5.0 == "5"` 为假(`Dependence/story/expression.cpp:363-400`)；超出 int 的整数字面量、带前导 0 的号码被悄悄改值，整数运算没有溢出保护(`:869-891、:408-433`)；数组字面量里不能有负数和运算，`$$x in [-1, 0]` 报错(`:676-755`)；`$$(表达式)` 打头的整段动态变量名永远是 0(`:578、:849`)；条件必须严格是布尔值，`"condition": "$$self.user.flag"` 直接报错(`:488`)。
- [ ] **写变量的 Change 不展开变量名里的 `$$(…)`**：脚本没法按下标或动态键写变量，也不报错（`Core/story/script.cpp:168-182`）。
- [ ] **可重复触发的里程碑带 subsequences 时，后续里程碑被重复激活**：后续触发一次、动作执行两遍(对话重复、钱扣两次)，重复项进存档；现有带后续的里程碑全是 `drop: true`（`Core/story/script.cpp:439-466`）。
- [ ] **JSON 的 `/* */` 注释被当成 `//`**：注释和收尾括号同一行时整个文件解析失败，文档写明支持块注释（`Dependence/common/json.cpp:284-333`）。

### Basic 的生成内容

- [ ] **"保证至少一个超市"占的地和文档说的不一样，还可能失效**：代码以为拿到的是整块空地，实际是最小尺寸居中，超市落在街边正中、只有最小尺寸；占到的尺寸正好压在判断阈值上，浮点差一点这栋就变成路边摊，后面没有别的低密度商业地块时全城没有超市且不报错（`Basic/map/building_commerce_low.cpp:86-100、:149-168`）。
- [ ] **小的**：农场、牧场小屋靠东角时小屋周围的树种到地块西边(`building_yard.cpp:74、:182`)；快递柜、垃圾站、自行车架、立牌没摆下也被记成已摆过(`building_yard.cpp:217-254`)；小绿地的树比设定密(9 种树各至少一棵，`green_park.cpp:37`)。

### 存疑(有一步没确认，修之前先验证)

- [ ] **跨 DLL 分配**：mod 对 Core 持有的 `Road` 调非虚的 `GetPoint`/`CalcDistance`，首次调用会在 mod 的堆上建弧长缓存，由 Core 释放；现在大概率被 Core 提前算过所以没触发。把路交给 mod 之前统一把缓存算好就稳了（`Basic/traffic/station_bus.cpp:50-143`、`Basic/map/roadnet_file.cpp:580`、`Dependence/map/geometry.cpp:179-196`）。
- [ ] **`Node` 的全局 id 被寻路大量消耗**：每次取点都构造一个带 id 的临时节点，粗估每游戏日百万到千万级，计数随存档累加，长存档会逼近 int 上限；回绕后新旧节点可能撞 id。和 `OPTIMIZATION.md` 的 X2 是同一个计数器（`Dependence/map/geometry.cpp:13-18、:231-282`）。
- [ ] **地图**：小路接入顺序依赖对象的堆地址，存档字节可能每次运行不同(`Core/map/map.cpp:1729-1786`)；可建设标记只在地形阶段算一次，路和铁轨贴合改了地形后不重算(`map.cpp:169-187`)；多车道路旁有建筑接入时内侧车道的边可能从车行图消失(`map.cpp:2412`)；拆楼时每栋泄漏一条反向车行边(`map.cpp:3579`)；既转弯又有坡的路上单侧开口那一节可能有小高差(`ForeverRoadnetFrameworkComponent.cpp:611`)。
- [ ] **大楼边缘没有碰撞和房间检测**：近处细节和家具碰撞按"到楼中心的距离"判，边长约 120 米以上的楼站在角落时家具没有碰撞，更大的楼里可能没有房间检测盒。没确认现有地图里最大的楼体有多大（`Forever/Element/BuildingElement.cpp:1362-1370`）。
- [ ] **跳时间**：跳时间进行中可以打开暂停界面并存档，读回来在途的人和车可能丢(`ForeverSaveSubsystem.cpp:115`)；跳时间收尾回调里再开一次跳时间会被后面的收尾冲掉(`ForeverFrameworkActor.cpp:1789-1803`)；跳时间期间兜底瞬移的车不清跳时间腿(`ForeverTrafficFrameworkComponent.cpp:2512-2559`)。
- [ ] **载具**：玩家开过线路车后放手，线路控制器沿过期路径继续开(`VehicleCommandController.cpp:877、:1095`)；导航交接的失败路径不回滚，车位已放掉但车没动(`ForeverTrafficFrameworkComponent.cpp:2843-2864`)。
- [ ] **其它**：手机里打开过的 mod app 可能没在卸载 mod dll 之前销毁(两份报告对控件销毁先后的判断相反，`ForeverFrameworkActor.cpp:164-197`、`PhoneWidget.cpp:31`)；扔过一次的物品此后轻碰也会打碎窗(`AssetElement.cpp:232-247`)；站在轿厢门槛上乘电梯，门口脚本的楼层不更新(`BuildingElement.cpp:1034-1081`)；`room_flat` 的家具布局不看障碍区(`Basic/map/room_flat.cpp:92`)；高密度办公塔楼在窄长地块上核心筒和车道会重叠(`Basic/map/building_office_high.cpp:146`)；设置界面改键后 Esc 可能失灵(`SettingsWidget.cpp:157-258`)；脚本在 `citizen_decease` 里把玩家同步复活了仍进入死亡流程(`ForeverDeathFrameworkComponent.cpp:39`)；头像加载失败的记录跨局保留(`ForeverAvatarSubsystem.cpp:51-133`)。

## 设计

2026-12-23 review 认为不合理、值得改的设计。路径相对 `Forever_UE/Source/`。前面带 ★ 的是我认为收益最大的。

### 跨层

- [ ] ★ **脚本的执行器在 UE 层，Core 自己跑不了脚本**：条件判断、`for_range`、`global_message` 分发、计时器到时、按键找脚本、时间文本解析这些纯逻辑都写在 UE 模块里；CoreTest 只好另写一个只认少数 Change 的执行器，计时器和 `npc_navigate` 在测试里不跑；脚本稳定键的拼法在三处手工保持一致。把执行、广播、计时器、键解析搬进 Core，UE 只实现"只有 UE 能做的效果"；键由持有者在创建脚本时直接设(武器已经这样做)（`Forever/Framework/ForeverFrameworkActor.cpp:493-982`、`ForeverStoryFrameworkComponent.cpp:1715-2021`、`Test/Core/world_build.cpp:177`）。
- [ ] ★ **Change/Event 词汇表是封闭的手写样板**：`change.h/.cpp` 3836 行 60 个只有字段和 get/set 的类，`event.h/.cpp` 2646 行 39 个类；加一种 Change 要改五处、跨三层，外部 mod 完全加不了。改成表驱动：一张 schema 表声明每种 Change/Event 的字段(必填/可选、字面量/表达式)，解析、载入期校验、文档都从表生成，表留出给 mod 登记的入口。同时解决：同名字段有的是字面量有的是表达式(`category`、`destination`、`from/to`)；载入期只校验了一小部分(不认识的键一律忽略，`"conditon"` 这种拼写错误让 Change 变成无条件执行；里程碑文件名找不到脚本就成空壳)（`Dependence/story/change.h`、`event.h`、`Core/story/script.cpp:495-1269`）。
- [ ] ★ **没有 `main_story` 就没有系统变量池和全局变量池，而默认配置的主线 mod 来自 Sample**：主线为空或那个 ScriptMod 没启用时 `Story::Init` 整个跳过，`$$system.random` 恒为 0(全城岗位同一分钟出门)、`$$system.time.*` 读不到、写全局变量静默失败、`story_scripts` 也不读；默认 `config.json` 的主线是 `script_sample`，Basic 的 `script_basic` 没人用。两个变量池应无条件创建，主线允许没有 ScriptMod(开局把哪个市民交给玩家现在纯脚本已经能写)（`Core/story/story.cpp:32-49`、`Resource/Config/config.json:96`）。
- [ ] ★ **给玩家看的提示走 `AddOnScreenDebugMessage`，发行版里是空函数**：游戏时钟、收到短信、获得/失去物品、"现在还不困"、读档失败、当前投掷物、飞机/船/有轨载具的仪表、强制下车进度、"下车位置被挡住"、商店和背包的提示，全模块约 25 处；生命值是"测试用"的 AHUD 文字。做一个正式的提示条和 HUD(mod 脚本的提示也走它)（`ForeverFrameworkActor.cpp:606、:797、:1387`、`ForeverStoryFrameworkComponent.cpp:460、:1293`、`Player/ForeverThrowableComponent.cpp:170`、`Element/PlaneElement.cpp:267`）。
- [ ] ★ **没有统一的界面栈**：切输入模式、显示鼠标、设焦点在九个界面各抄一份，互斥只在两处判断，层级全按创建顺序叠；Bug 一节里界面相关的几条都由此而来。做一个面板基类(或控制器上的面板栈)管打开/关闭/焦点/暂停/关闭键/层级(时间缩放已经集中到 `UForeverTimeDilationSubsystem`，各界面只登记和撤销自己的暂停)（`Forever/UI/`、`Player/ForeverPlayerController.cpp:294-371`）。
- [ ] **读档某一段失败时只重建那一域，得到拼接出来的世界**：每个域各自"失败就打一条 Error 再新建一个"，地图成功人口失败时新人口对着旧地图入住、脚本按下标恢复到另一批市民身上。任一段失败应整份丢掉回菜单（`ForeverFrameworkActor.cpp:1854-2223`）。
- [ ] **CoreGuard 只有最外层接异常，嵌套时异常穿过中间的引擎栈帧**：Possess→PossessedBy、SpawnActor→蓝图 BeginPlay→`ApplyChange`、蓝图入口。被引擎回调进来的入口应自己接住；另外背包、搬运、商店、对话历史、地图、水花和天气组件的 Tick、园区重叠回调这些会调 Core 的入口都没包（`Framework/CoreGuard.h:46-96`、`ForeverStoryFrameworkComponent.cpp:1175、:1420`、`UI/InventoryWidget.cpp`、`ShopWidget.cpp:53`）。
- [ ] **Core 和 UE 各算一份的几何规则和常数**：路面/车道分节规则"每节 [0.75,1.5]×unit"抄了 5 份(Core 一份、UE 四份，不一致时车道节点和路面节对不上)；墙洞位置、墙体内缩、园区围墙分段、法线朝向表各两份；墙厚、板厚、地图比例 1000 散在多个宏里；C++ 和材质生成脚本之间靠注释同步的常数(天空拍摄方向、锚点周期、波纹注入上限)。几何规则放进 Dependence 或由 Core 导出结果，UE 只读（`Core/map/map.cpp:2454`、`Core/map/building.cpp:50-64、:1515`、`Core/map/zone.cpp:201-275`、`Forever/Framework/ForeverRoadnetFrameworkComponent.cpp:22、:455`、`Forever/Element/BuildingElement.cpp:44-68`）。
- [ ] **电梯状态在 Core、推进在 UE 的建筑 Actor 里**：没有 Actor 的楼、CoreTest、跳时间时电梯永远在运行中；速度是 UE 框架组件的默认值，建筑 mod 给不了；`fromZ/elapsed/Advance` 没有读者却进存档。积分挪进 Core（`Forever/Element/BuildingElement.cpp:1570`、`Core/map/cabin.h:42`）。
- [ ] **UE 侧按帧时机消费 Core 的确定性随机流**：`StartVehicleLineRun`、`PickRandomVehicleRoom` 用 `core.traffic`，调用时机取决于帧和玩家位置；请求分发统一套 `core.story` 域，mod 在自己的流里发请求时随机数实际取自 core.story（`ForeverTrafficFrameworkComponent.cpp:2219、:2591`、`Core/common/implement.cpp:81`）。
- [ ] **成年年龄 18 在七八处各写一份**，其中一处是可调政策，政策一调各处就对不上（`Core/polit/policy.h:25`、`populace/household.cpp:41`、`society/society.cpp:32`、`populace/demography.h:18`、`traffic/traffic.cpp:33`、`map/map.cpp:1964`、脚本）。
- [ ] **正式内容里挂着测试内容**：默认日程 `scheduler_basic` 给所有市民挂开发测试脚本(带"测试""显示路线"两个选项，死后 4 秒自动在家复活，默认玩法里市民杀不死，和死亡结算矛盾)；每间公寓挂一个只会打印调试信息的脚本；四把枪的物品脚本是 `asset_test`(走近地上的枪看到"测试获得/测试扣除")；仓库房间摆 10 个测试汉堡；T 键测试导航正式版也绑着；跳跃 ×10、冲刺 ×27.8；`zone_residence` 里两栋楼转 10 度(注释写"测试")。测试内容挪到 Sample（`Basic/populace/scheduler_basic.cpp`、`Basic/map/room_flat.cpp:32`、`Basic/player/asset_pistol.cpp:21`、`Input/ForeverKeyBindingSubsystem.cpp`、`Player/ForeverCharacter.cpp:69`、`Basic/map/zone_residence.cpp:207`）。

### Dependence

- [ ] ★ **24 个工厂在安全细节上不一致**：重复注册只有 ScriptFactory 拒绝并告警，其余 23 个静默覆盖(已存活实例会被后注册的 dll 的 deleter 释放)；static 转发有的没套随机流(`StationFactory::AssignRoads`、SchedulerFactory、OrganizationFactory)、有的不判空；"创建后初始化"有四种做法(多数由 Core 调 `SetProperty`，Party/Service 由工厂调且没包异常和随机流)。把 Script 那套抄进模板，转发统一包随机流、异常和判空。相关：Core 调 mod 回调套不套随机流也不一致(`Scheduler::DailyPlan/ExecNode/SelectService`、`Job::ExecNode`、月结和服务的几个回调、存档的 `SaveState/LoadState` 都没套，mod 在里面抽随机数会退回 `random_device`)（`Dependence/*/_factory.cpp`、`Core/populace/scheduler.cpp:58-83`、`Core/society/economy.cpp:85、:263、:488`、`Core/common/save.h:257`）。
- [ ] **跨 DLL 的坑还开着的口子**：工厂上按值返回容器的 virtual 方法(`GetRegisteredIds/GetCategory/GetTagCandidates` 等)mod 一调就是跨堆，文档没说不能调；`Lot` 交给 mod 的 `Assign` 时是可变指针，公开非虚的 `RequestPlacement/SplitWithPath/AddAddress` 等 mod 一调就用自己的堆去长 Core 的容器(文档记过两次真实事故)；`Canvas::Init/Resize` 公开非虚。给 mod 的应是只读或只含安全方法的窄接口（`Dependence/map/geometry.h:605-662`、各 `*_factory.h`、`Dependence/player/canvas.h:82`）。
- [ ] **JSON 库**：写出把 64 位整数截成 32 位、小数只留 6 位、NaN 写成非法 token(第一个用 `StateWriter` 存私有状态的 mod 就会丢数据)；键的比较不是严格弱序(纯数字键按数值比，`"1"` 和 `"01"` 是同一个键)；非 const 的 `operator[]` 用在类型不对的值上是空指针解引用(数据文件字段类型写错就崩，接不住)；递归没有深度上限；带 BOM 的文件直接报语法错（`Dependence/common/json.cpp:1736-1742、:1275-1333`、`json.h:41-54`）。
- [ ] **表达式"一切都是表达式"加裸词当字符串，文本字段很脆**：`"mode": "next"` 和 `"\"real\""` 两种写法并存；裸文本里一出现 `! - + * / % ( ) < > =`、空格、纯数字含义就变(`成功!` 求值成 false，`2024-05-01 08:00:00` 被当成减法，`100%` 报错)，紧跟变量的中文标点并进变量名。台词和选项应改成模板语义(只替换 `$$变量`)，或载入时对"裸词里夹了运算符"警告（`Dependence/story/expression.cpp:551-636、:861-903`）。
- [ ] **接口上没人读或不一致的东西**：`VehicleMod::drivable/capacity`、`ServiceMod::online`、`WeaponMod::gripSocketName`、`OpenShopChange::saler`、里程碑的 `visible`、`Section::ownerScript` 没有读者；同一个 mod 类里厘米、米、地图单位混用，园区原点在中心而建筑在西北角；`Lot::SetPosition` 三点版和四点版两套约定；`FillRemainder` 在 mod 给出非正面积时死循环；`Time::AddMonths` 不修正日(1 月 31 日加一个月是 2 月 31 日)（`Dependence/traffic/vehicle_mod.h:41`、`Dependence/map/geometry.cpp:765-918、:1439`、`Dependence/common/utility.cpp:342`）。
- [ ] **Basic 私有但外部 mod 也需要的库**：家具布局器 `furnish::Planner` 和尺寸表、路口缩进/过山铺路/沿路排点(三个路网 mod 各抄一份，Tutorial 的又一份)、建筑朝向兜底(13 处)、小游戏公共工具 `puzzle_common.h`、手机 app 的列表控件(三个 app 各写一份)、成套配色和门窗登记。挪进 Dependence 或做成随 SDK 提供的源码库；`Test/Mod/mod_checks.cpp:32` 现在直接 include Basic 的尺寸表（`Basic/map/room_furnish.*`、`roadnet_checkboard.cpp:60、:206、:1030`、`Basic/player/puzzle_common.h`、`Core/player/sms.cpp:604`）。

### Core

- [ ] **`map.cpp` 7098 行**：存档编解码约 2000 行(:4973-6982)、搜索图和路线规划(:3666-4544)、接路网(:1214-1354、:1593-1811、:2296-2957)、绿化区落地(:829-1212)、格子和地形贴合(:3039-3431)、拆除(:3433-3651)都能各拆一个文件；房产归属、住处分配、搬家(:1821-2119)是人口域的逻辑(整体私有概率 2%/5% 也写死在这里，而公有概率由 mod 声明)。
- [ ] **重名兜底只修了一条路径**：`CreateBuildingAt` 是先查名字再布局，园区、园区内部建筑、填充建筑三处是布局、建门、建电梯、登记导航之后才查，失败再删，门表、电梯表、导航表里留下悬空指针；外部 mod 的 `GetName()` 重复时触发（`Core/map/map.cpp:622、:769、:815`）。
- [ ] **失败和退化路径大多静默**：组合没启用整组房间跳过、房间 mod 没启用跳过、层高数组长度不对整体换默认值、朝向非法得到空楼层、园区出入口接不上、日程 mod id 写错(市民照常建出来但没有日程)、组织没有脚本就不卖东西、mod dll 加载失败(缺依赖 dll 时 mod 凭空消失)、地图文件读不到(照样进一张空地图)、楼层模板撞名。约定是该抛的抛、至少警告一次（`Core/map/building.cpp:918-1339`、`Core/map/map.cpp:2816-2844`、`Core/populace/scheduler.cpp:15`、`Core/common/config.cpp:368-411`、`Basic/map/roadnet_file.cpp:173`、`terrain_file.cpp:72`）。
- [ ] **行人出路线两套办法并存**：房间到房间只连节点(弯路切弦可偏出人行道两米上下、不进路线缓存、没有边序列)，在途和绿化区用沿曲线采样的那套。统一成后者（`Forever/Framework/ForeverPopulaceFrameworkComponent.cpp:555-584`）。
- [ ] **销毁车辆这条路在游戏里没有调用方**：`Traffic::DestroyVehicle` 只有测试调，车只增不减，主人死亡或离城后车一直占着车位（`Core/traffic/traffic.cpp:659-692`）。
- [ ] **路口两处会堵死**：有红绿灯时左转车在对向车流不断的情况下整个周期走不了(黄灯又不放新车)；因为出口满而等着的车仍按排队时间挡住冲突方，几个路口出口互相堵满时形成环形等待（`Core/traffic/junction.cpp:371-432`）。
- [ ] **经济里几处规则**：按库存卖货的店(超市、餐厅、书店、服装店)产能等于库存、和在岗人数无关，却按利润扩招，一个员工都没有也照样卖货；没有组织经营或开放岗位为 0 的工坊按满员生产；农场和牧场每天派卡车送货但没有车位和货车(永远失败)，仓储公司有货车却没有送货脚本；房主自住也按全额房租缴房租税；实际税率可以超过 100%；mod 给的数值(服务质量、单价、配方循环引用)没有校验（`Basic/society/organization_common.cpp`、`Core/society/economy.cpp:264、:923`、`Core/industry/industry.cpp:216`、`Core/polit/policy.cpp:44`）。
- [ ] **政策和权力目录写死在 Core，政治域对外完全不可见**：9 项政策各绑一个字段，投票权重和系数是宏，mod 加不了政策和权力；`PowersOf/HoldersOf/FindParty/GetLastElection` 没有任何调用方（`Core/polit/policy.cpp:51-82`、`power.cpp:25`、`polit.h:80`）。
- [ ] **`Player` 上的死代码**：生命值那一套(`TakeDamage/Heal/IsDead`)没有调用方却还在进存档；`Story::Tick` 空函数；`Product::SetWholesalePrice` 无人调用；`industry.cpp:670` 留着旧存档兼容分支（`Core/player/player.h:105-114`）。
- [ ] **配置和 mod 管理**：`WriteConfig` 整文件重写(手写注释第一次开始游戏后全丢；版本不符而没被发现的 dll 的 mod 连参数一起被删)；开局校验规则("路网/取名必须且只能一个"等)写在 UE 桥接层，直接进关卡和 CoreTest 用不上；直接 PIE 进 World 关卡不挂载 mod 的 UE 内容(`/Sample/...` 全部加载失败)；`ResetInstanceCounters` 每次开局把每个启用的 mod 临时构造一遍(读文件的 mod 多读一遍)（`Core/common/config.cpp:84-100、:910-968`、`Forever/Mod/ForeverConfigBridgeSubsystem.cpp:194-234`、`ForeverModSubsystem.cpp:114`、`Core/common/save.cpp:130`）。
- [ ] **存档读取对坏数据的防护不统一**：多处按读到的数直接分配，截断或损坏的存档可能先申请几个 G；UE 侧按文件头的未压缩长度直接分配(上限 2GB)。统一带上限检查（`Core/map/map.cpp:5763-6807`、`Forever/Mod/ForeverSaveSubsystem.cpp:240`）。
- [ ] **随身状态与市民绑定**：现在身上的武器、弹匣余量、激活的是哪把都记在全局唯一的 `Player` 身上，不属于某个市民，切换操控别的市民后用的还是同一套。同样挂在 `Player` 上的还有五个物品槽(背包和手里的东西)、导航目标、正在放的音轨、手机和已打开的 app，换人后都原样跟到新角色身上；NPC 因此不能持有任何物品。要改成每个市民各有一份，切换操控时跟着换，`Player` 只留"当前操控谁"（`Core/player/player.h:93-99、:259、:274-284`、`ForeverWeaponComponent.md`、`ForeverCharacter.md`）。
- [ ] **原材料分配**：`StartProduce()` 的 `overallRatio` 按整个工坊统一限制，多条产线争同一种紧缺原料时怎么分要重新设计（`manufacture.md`）。

### UE

- [ ] **交通组件 2953 行、人口组件 1804 行、天气组件 1293 行、建筑 Actor 1600 行**：交通组件里玩家导航线、铺轨/桥墩/站牌可以独立；一辆车的状态散在六张以名字为键的表里，每条退出路径都要记得清哪几张(Bug 一节里交通的几条都是漏清)，应并进登记项；人口组件里通勤和任务衔接、跳时间步行腿可拆；天气组件里遮挡图和闪电雷声可拆；建筑 Actor 里电梯占约 350 行；剧情组件里"现场构造请求对象"的七行出现约 25 次。
- [ ] **"到站停靠 + 进出站事件"放在以 Bus 命名的子类里**：这几个钩子是纯 C++ 虚函数，只有 `ABusController` 实现，mod 的线路车蓝图只能选它才有站点事件；公交的速度参数也写在它的构造函数里。并进基类用字段开关，或做成蓝图事件（`Forever/Controller/BusController.*`）。
- [ ] **物品组件里装着和物品无关的 Change**(伤害、特效、音效、服务)；所有 `spawn_effect` 的入口是"爆炸特效"类的静态函数，外来的特效 Actor 自己不销毁就一直留着（`ForeverAssetFrameworkComponent.cpp:692-866`、`Player/ForeverExplosionEffect.cpp:70`）。
- [ ] **运行时增删树和路灯的接口没有调用方，也不回写 Core**(连带一整套映射，开局每棵树都登记一遍)；交通组件没有 EndPlay，Core 指针一局结束后悬垂（`ForeverVegetationFrameworkComponent.cpp:71-119`、`ForeverLampFrameworkComponent.cpp:56-83`）。
- [ ] **地形种类上限 8 种**：超出的按 id 排序后全部画成第 8 种，只打一条 Error；Basic 现有 5 种加内置 plain，再启用两三个外部地形 mod 就撞上限（`Forever/Framework/TerrainMaterialBuilder.cpp:342`）。
- [ ] **物品只按水平距离流式，和家具碰撞没有先后保证**：塔楼里上下所有楼层 40 米内的物品都生成物理实体；mod 把物品放在家具上时实体可能先于家具碰撞出现、掉到地板并把新位置写回 Core（`ForeverAssetFrameworkComponent.cpp:263-298`）。
- [ ] **键位表**：是写死的静态表(mod 不能登记自己的按键)；冲突提示不分场景；滚轮改掉后选不回来；手柄等于不支持但留着半套（`Input/ForeverKeyBindingSubsystem.cpp:22-77`）。
- [ ] **卡顿看门狗在所有配置下都开**，开局每个生成阶段都会触发抓栈（`Forever/Forever.cpp:38-86`）。
- [ ] **失效代码**：交通组件 include 的 `PlaneElement.h/BoatElement.h`、`VehicleCommandController.cpp:484` 的 `if (false)` 块、`BuildingElement.cpp:73-109` 两个程序网格函数、`kMoonOrbitTilt`、痕迹和波纹组件的几个没人调的函数、灯蓝图的 `SetBrightness` 事件(每次开关灯仍逐盏调)、12 个广播入口里的 `!GEngine` 判断。

### Basic

- [ ] ★ **楼层模板和 C++ 靠手工同步**：每层槽位数量写死在 cpp；`building_yard_paths.h`(1476 行)、`building_residence_low_rooms.h`(447 行)是从模板生成后编进 dll 的副本，改模板要记得重跑脚本重编，漏了不报错。让 `BuildingMod::Layout` 能只读查询模板(元素数量、矩形、洞口、露天通路)，两张表和手写计数都能去掉，外部 mod 也能用室外布置（`Basic/map/building_yard.cpp:366`、`Tools/Internal/Building/yard_paths.py`）。
- [ ] **大量整份复制**：15 款载具、16 个岗位(`JobMod::DailyPlan` 是纯虚，每个都要写空实现)、组织的三个模板(`ApplyServiceUsage` 逐字复制 7 份)、9 个服务、36 个房间、22 个组合(除名字外完全相同)、16 份岗位脚本(只差两个分钟数)。用基类加参数表、注册宏、公共脚本加 mod 参数来收；Stair/Elevator/Ramp 等 Core 里的元素类也是逐字相同的三份（`Basic/traffic/vehicle_*.cpp`、`Basic/society/`、`Basic/map/component_*`、`Core/map/building.h:23-249`）。
- [ ] **两套家具布局器**：别墅那套 754 行全在头文件里，和房间那套规则靠注释对齐（`Basic/map/building_residence_low_furnish.h`、`room_furnish.*`）。
- [ ] **路网 mod 按写死的地形 id 认山、河、海**：接口给了高度和水的查询没用；外部地形 mod 的山会被路从地下穿过。按高度和有没有水判断，需要类别就在地形 mod 上声明（`Basic/map/roadnet_checkboard.cpp:286-533`、`roadnet_jing.cpp:384-408`、`terrain_river.cpp:168-713`）。
- [ ] **地图里没有合适的低密度商业地块就整局开不了**：`building_commerce_low` 找不到能放超市的地块就抛异常，地图编辑器自带的六个样例都没有这个分区；"超市强制"还靠文件级全局变量在两个函数之间传话。改成警告，"必须有某类店"交给剧情或 Core 的通用检查（`Basic/map/building_commerce_low.cpp:37、:143-175`）。
- [ ] **默认配置的坑**：汉堡厂工人的"制作汉堡"会启动小游戏，但默认 `config.json` 没启用任何小游戏、也没加 `Resource/Mod/Basic` 资源目录；脚本里引用的 mod id 没有地方声明依赖(可以读脚本时扫一遍做校验)；Basic 自己不能独立运行(7 种楼用到 Empty 的 `component_empty`、5 种用到 `room_empty`)；18 个楼层模板没有代码引用（`Resource/Config/config.json:128`、`Basic/basic.cpp`、`Resource/Layouts/`）。

## 感知特定 mod 的地方

2026-12-23 清点的结果。先说结论：Dependence/Core/Forever 的代码里**已经没有**具体 mod 的 id、种类字符串(`"car"`/`"bus"`…)的分支，也没有 `Cast<APlaneElement>` 这类对具体子类的特判(全局搜索确认过)。剩下的"感知"是下面五类，用户要的是清单，改不改另定。

### 一、为某一类 mod 写的专用类和规则

| 位置 | 是什么 | 只对谁成立 |
|---|---|---|
| `Forever/Element/PlaneElement.*`、`PlaneWheel.*` | 飞机专用 C++ 类：飞行力学、3 轮、螺旋桨、航线倾斜、"动力/速度/高度"仪表 | 飞机。别处没有代码引用它，mod 的直升机只能蓝图继承 `AVehicleElement` 自己搭 |
| `Forever/Element/BoatElement.*` | 船专用 C++ 类：浮力/推进/转向，把基类的驾驶输入重写为空(所以 AI 和线路控制器开不了继承它的载具) | 船 |
| `Forever/Controller/BusController.*` | 以公交命名的线路控制器，站点事件只有它能发 | 走路网的线路车 |
| `Dependence/traffic/route_mod.h:81`、`Core/traffic/route.cpp:504-596、:1204-1287`、`station.cpp:125`、`Forever/Framework/ForeverTrafficFrameworkComponent.cpp:255、:2023` | 线路分"借路网"和"自带轨道图"两种；借路网的每站只有一个停靠位、由 Core 寻路拼路径、近处切物理再交还时刻表 | 公交这一类 |
| `Core/traffic/rail.*`、`route.cpp:790-984` | 所有非路网线路(含飞机)都进占用表排队，没有开关；车宽、制动、停站、挡线两小时送回等常量是按火车定的(`kRailConflictDistance=0.35` 注释"一节车厢宽约 3.3 米") | 火车(飞机被动带上，缆车也会被强制按火车排队) |
| `Core/traffic/route.cpp:986-1160`、`Forever/Element/VehicleElement.cpp:594-600、:891-954、:1272` | 有轨载具：车位压在轨道上就吸附，W/S 推进、A/D 选岔道，"道岔：靠左/靠右/前方占用"的文案 | 火车头 |
| `Forever/Framework/ForeverFrameworkActor.cpp:1517-1524` | 发件人"铁路调度"和整句短信正文 | 假定有轨载具就是铁路 |
| `Dependence/traffic/vehicle_mod.h:50-73`、`route_mod.h:47、:86-90`、`building_mod.h:66` | 通用字段但只有一个 mod 在用：多节车厢的 `transit*`(火车)、`withinStation`/`sameStationSpeed`/`tiltAlongPath`(飞机，注释直接写着)、`roadName`(棋盘格公交)、车位的 `stocked/offRoad` | — |
| `Dependence/story/change.h:761-851`、`event.h:583` | 脚本词汇：`vehicle_command` 的 run/stop、`board_vehicle`、`enter_stop/leave_stop`、`$$self.on_route`；`vehicle_navigate` 的 random 是"随机一个有车行节点的地下室房间(目前只有工厂)" | 线路类载具 |
| `Core/industry/storage.h:46`、`settlement.cpp:94`、`industry.cpp:292-541` | "可取可放的仓库=独立仓库"走单独的结算价和存储上限 | 按通用标志判断，但目前只有 `storage_solid` 走这条分支 |
| `Core/player/app.cpp:72-86`、`phone.cpp:365` | 内置 app `app_sms`、`app_navigation` 写死在 Core、排最前，mod 换不掉也去不掉；未读角标只认短信 app | 这两个 app |
| `Forever/Player/ForeverWeaponComponent.cpp:77-117、:257-297`、`Dependence/player/weapon_mod.h:12` | 开火方式 `Custom` 分支按相机写(预热截图编码、只注入截屏回调)，`Launch` 为火箭筒加 | 相机、火箭筒 |
| `Forever/Framework/ForeverRoomLightFrameworkComponent.cpp:126` | 按"是不是住宅"决定窗户拉不拉窗帘 | 住宅房间 |
| `Forever/Framework/ForeverTrafficLightFrameworkComponent.cpp:23` | 灯杆位置比例 0.25 照抄 Basic 三个路网 mod 的行道树比例 | Basic 的路网 |
| `Dependence/map/geometry.h:434` | 分区值 `AREA_TEST` 注释"井字路网中心 lot 专用" | `roadnet_jing` |
| `Core/map/map.cpp:4685-4698` | `launch_elevator` 从被点的选项文字里找数字当楼层(`B`+数字=地下) | `elevator_cabin_basic.script` 的文案格式 |

### 二、固定枚举和写死的目录(mod 只能"选"不能"加")

- 分区 `AREA_TYPE`：住宅/商业/工业/办公 × 高/中/低，mod 不能新增分区(农业、港口、机场只能借用)；Core 里对 `AREA_PLACEHOLDER` 有特判（`Dependence/map/geometry.h:420-437`、`Core/map/map.cpp:630、:745`）。
- 天气枚举 Cloudy/Rain/Snow 和随机规律（`Core/player/weather.h:11`、`weather.cpp:14-53`）。
- 9 项政策、9 项权力、三种福利受益人（`Dependence/polit/agenda.h:6`、`Core/polit/policy.cpp:51`、`power.cpp:25`、`polit.cpp:282`）。
- 物品：`AssetMobility` 五种，内置大类 `"estate"`、`"vehicle"`，身上固定五个槽、武器只上肩（`Dependence/player/asset_mod.h:11`、`Core/player/asset.cpp:240`、`player.cpp:160-245`）。
- 房间能力四个布尔(居住/工位/仓储/制造)；地形材质混合三种、全图最多 8 种地形每种 2 层（`Dependence/map/room_mod.h:68`、`terrain_mod.h:30`）。
- 脚本：能挂脚本的所有者九类、`add_option` 的类别五类、`global_message` 的接收类别十一类、`record_object` 只认园区/建筑/房间、`transfer_money` 四种账户、伤害部位 head/body/legs(假定人形)（`Core/story/script.h:22`、`script.cpp:720、:855`）。
- 线路形态只能在 `useRoadnet/instantiate/tiltAlongPath` 三个开关里组合；站点只有"挂建筑"和"贴路"两种入口；编辑器的线路数据形状跟着现有三种线路定（`Dependence/traffic/route_mod.h:81`、`station_mod.h:53`、`Dependence/map/transit.h:55`）。
- 单选 concept 名单 `"Roadnets"`、`"Names"` 写在 Core 和 UE 两处（`Core/common/config.cpp:49`、`Forever/Mod/ForeverConfigBridgeSubsystem.cpp:213`）。
- 界面：声音类别只有 world 和 phone；暂停界面的现金/存款/国债/股票/清醒度五行；对话历史的来源种类六种；地图上道路、铁轨的颜色，"要实例化的线路"一律画成黑色铁轨线。

### 三、写死在 Core 里的内容性规则和数值(mod 改不了)

- 红绿灯：绿 15 秒、黄 3 秒、多于两条路才有灯；路口车行车道全联通、每侧只认第一条人行道（`Core/traffic/junction.h:24`、`Core/map/roadnet.cpp:212`）。
- 人口：出生死亡配对的参数、恋爱概率表、学制和班级、成长曲线和标准身高、清醒度常数、血量 100、整体私有概率（`Core/populace/demography.h:10`、`kinship.cpp:26`、`populace.cpp:935`、`citizen.cpp:172`）。
- 经济：开局积蓄分布、理财策略(整个 `investor.cpp`)、股价涨跌规则、服务选档指数和出口公式、岗位人数上限=房间容量 2 倍（`Core/society/settlement.cpp:27`、`market.cpp:15`、`economy.cpp:45`）。
- 建筑：联排切分规则、门牌号格式、园区门高 2.5 米、电梯初始停在 1 楼、电梯交互名的中文后缀"电梯N轿厢/门口"、路边让位 5 米、默认层高（`Core/map/building.cpp:1315`、`room.cpp:310`、`zone.cpp:18`、`map.cpp:4590`）。
- 武器在角色身上的基础挂点(厘米，按默认人物骨架定，属于表现层的数)（`Core/player/weapon.cpp:15-20`）。
- Core 里拼的中文界面文字："目标：""详细内容："、账本里的"买饭(服务)"、班名前缀"第"（`Core/story/script.cpp:212`、`Core/society/ledger.cpp:76`）。
- UE 里：没生成 Actor 的市民走路 ×10、逃跑速度 ×4；AI 的车速、转弯、圆角半径只来自控制器类默认值(所有车同一套)；假定载具是四轮前转向(三轮、六轮、后轮转向的轴距算错)；树和灌木按网格高度 3 米/1 米分类；脚印车辙只认至少 4 个轮子的路面载具、一张鞋印一张胎印（`ForeverPopulaceFrameworkComponent.cpp:67、:156`、`VehicleCommandController.h:128`、`VehicleElement.cpp:75、:816`、`ForeverVegetationFrameworkComponent.cpp:191`、`ForeverTrailFrameworkComponent.cpp:209`）。

### 四、主程序 C++ 里写死的内容资产(`/Game/...`)

属于"内容"、mod 换不了或只能部分换的：

- 默认人物：`SKM_Manny_Simple`、`SKM_Quinn_Simple`、动画蓝图 `ABP_Unarmed`(所有人含 mod 的身体都用这一个)、默认头像、自动头像池 `Resource/Avatars`（`Forever/Player/ForeverCharacter.cpp:89-146`、`ForeverAvatarSubsystem.cpp:13-75`）。
- 红绿灯四个网格（`Forever/Element/TrafficLightElement.cpp:46`，见"内容搬到 mod 的阻碍"一节里的"mod 自定义红绿灯"）。
- 建筑默认件：住宅款楼梯、坡道、电梯轿厢(名字里带 Residence)、白墙；外壳只能由盒子拼（`ForeverBuildingFrameworkComponent.cpp:39-67、:183`）。
- 碎窗的发光片、碎玻璃、碎片和碎裂声（`ForeverWindowFrameworkComponent.cpp:25`）。
- 路面：路口面和各种补片的沥青 `MI_Road_Asphalt`、隧道口侧壁和端墙的颜色、默认桥墩圆柱（`ForeverRoadnetFrameworkComponent.cpp:103、:172`、`ForeverTerrainFrameworkComponent.cpp:38、:917`）。
- 默认地形 plain 的三张贴图和地图上的草绿色（`TerrainMaterialBuilder.cpp:33-47`、`Core/map/map.cpp:3657`、`UI/MapWidget.cpp:448`）。
- 水面材质和水下后处理（`ForeverWaterFrameworkComponent.cpp:25`，见"内容搬到 mod 的阻碍"一节里的"mod 声明水体"）；水花粒子和水声、入水出水声（`ForeverSplashFrameworkComponent.cpp:28-81`、`ForeverCharacter.cpp:148`）。
- 天气：雨雪粒子材质和贴图、环境音、雷声、闪电材质（`ForeverWeatherFrameworkComponent.cpp:50-65、:152`）；星空和月面（`ForeverSkyFrameworkComponent.cpp:31`）；鞋印胎印贴图（`ForeverTrailFrameworkComponent.cpp:24`）。
- 爆炸特效的两个材质（`Player/ForeverExplosionEffect.cpp:18`）。
- 渐显渐隐的专用模板只认主程序自己的人物身体和车灯材质，mod 的材质只能按参数名猜，认不出颜色时渐变期间是灰的（`Element/StreamFadeMaterials.cpp:18-22`）。
- `Forever_UE/Resource/Story/` 下 56 个脚本全是 Basic 各 mod 的内容，其中 `citizen_common.script` 写死载具种类 "car"，武器和手雷脚本引用 `/Game/Asset/Sound/*`、`/Game/Asset/Effects/Weapon/*`。

属于主程序通用资源、不用动的：关卡、输入资产、设置界面的蓝图、参数集(`MPC_Water/Wind/Weather`)、渐变模板目录、`PureColor`、`M_Terrain`、音乐的声音类。

### 五、骨架和资产约定(mod 的资产必须照着做)

- 人物骨骼名 `head/pelvis/spine_03/thigh_l/r/foot_l/r/hand_l/r`，mod 的身体骨骼必须和默认人物完全一致。
- 载具第一视角的插槽名 `seat_driver`；门的原生动画按骨骼名(`leaf` 开头或叫 `panel`)驱动；窗网格 -Y 朝室外(`Dependence/map/feature.h:134` 的注释写反了)。
- 逐实例数据位：外墙对齐贴图读 5 个数(`M_Building`)、窗玻璃读第 5、6 位(`M_WindowGlass`)、灯罩读第 0 位(`M_RoomLamp`)、路面读 6 个数(`M_RoadUnit`)、渐变占用自定义图元数据第 0、1 位；mod 的材质想要这些效果必须从主工程的母材质派生或照同样的数据位自己做，这些约定只写在主程序文档和工具 README 里，mod 文档里没有。
- 地面高度 20 厘米(假定人行道高 20 厘米)、地面材质参数名 `Frame`；风的参数集 `MPC_Wind` 要硬引用主工程资产。
- 手机画布字体写死 `Microsoft YaHei`。

## 内容搬到 mod 的阻碍

按"把 Basic 的某个 mod 连同资产、脚本整体搬到 `Forever_Mod/Sample`，游戏还能不能照常工作"评估的结果(2026-12-23)。

**总的结论**：24 个 concept 的 C++ 都只依赖 Dependence，Core 和 UE 不认任何具体 id，资产路径都是 mod 给的字符串(`/Sample/...` 和 `/Game/...` 走同一条加载路径)，楼层模板和脚本走所有 `resource_paths`，所以**代码层面都能搬**。阻碍集中在下面几类。Sample 目前只有 asset、building、component、room、scheduler、script、vehicle、weapon 八个 concept 的例子，地形、路网、园区、绿化、站点、线路、组织、岗位、服务、产品、仓库、工坊、取名、党派没有被外部 mod 实际验证过(Tutorial 有地形、路网、app，Wxdj 有小游戏)。

| concept | 结论 | 主要阻碍 |
|---|---|---|
| terrain | 能搬 | 全图最多 8 种；默认地形 plain 留在主程序；程序化路网和河只认 Basic 的地形 id；`.terrain` 文件只能用 `--path` 给绝对路径，不走 `resource_paths` |
| roadnet | 代码能搬，内容有阻碍 | `roadnet_file` 的车道资产写死在 `/Game/Asset/Roadnet/Unit/Mesh/`，树和灯的 tag 对应表写在 C++ 里；`.roadnet` 不走 `resource_paths`；路口面沥青、隧道墙、红绿灯外观换不了；路口缩进等几何要自己抄；路面材质要在插件里另放一份 `M_RoadUnit` |
| zone、green、component | 能搬 | 园区没有按权重生成和路灯入口；绿化多边形只能由路网 mod 给 |
| building | 功能上都能搬 | 共用库(配色、门窗登记、室外布置、家具布局器)在 Basic 内部；室外布置只认编进 dll 的模板表；材质的逐实例数据约定没写进 mod 文档；外壳只能是盒子；分区固定枚举 |
| room | 能搬 | 家具布局库和尺寸表是 Basic 私有，外部房间想摆家具要自己写坐标(Sample 的教堂房间没摆家具，这条路没被验证过)；窗的样式只能由建筑 mod 给 |
| vehicle | 轮式车能搬，飞机和船有阻碍 | 飞机、船的行为本体是主程序的专用类，新的运动方式只能纯蓝图实现；AI 驾驶参数不由载具声明；多节车厢的车厢不能用蓝图；公共脚本 `vehicle_basic.script` 在主程序 |
| station、route | 能搬，要成组搬 | 火车站和机场只能挂在建筑上，楼、站点、线路、载具互相按 id 引用；新的交通方式(缆车、地铁)卡在：线路只有两种且必须成环、非路网线路一律按火车排队、姿态只有偏航和俯仰、速度和停站时间全线一个值、车辆数只在开局定、站点必须在楼里或路边 |
| organization、job、service、product、storage、manufacture | 能搬 | 房间 tag 和仓库分类是裸字符串约定、没有集中清单；组织必须带一个脚本(哪怕是空的)才算卖家 |
| scheduler | 能搬，外观有阻碍 | 头像 PNG 只能从主程序 `Resource/Avatars` 选；身体骨架必须和默认人物一致，不能带自己的动画蓝图 |
| name、party | 能搬 | 党派只能对 9 项政策提主张 |
| asset | 能搬 | 实体类固定(触发盒、流式距离写死)，mod 给的 Actor 蓝图只当外观 |
| weapon | 能搬(Sample 火箭筒是先例) | 开火方式三选一；没有持枪动画接口；基础挂点在 Core |
| app、puzzle | 能搬 | 只能用 CPU 画布、收不到文字输入；app 状态不进存档(`AppMod::SaveState` 没有调用方)；没有图标和角标接口 |
| script | 能搬 | 脚本词汇表封闭(见设计一节)；脚本文件名和里程碑名全局平铺，两个 mod 重名会互相覆盖 |

**共同的阻碍**

- [ ] **脚本和资源的位置**：`Forever_UE/Resource/Story/` 混放了主程序公共脚本(`citizen_common`、`organization_trucks`、`vehicle_basic`、电梯的两个脚本)和 Basic 各 mod 的脚本，图片却在 `Resource/Mod/Basic/`。Basic 的脚本挪到 `Resource/Mod/Basic/` 之后，"搬走一个 mod 要带哪些文件"才一目了然；公共脚本要在文档里列明。
- [ ] **资产目录没分"主程序兜底用的"和"Basic 的内容"**：默认楼梯、坡道、轿厢和几个母材质既被主程序 C++ 引用、又和 Basic 的建筑/门/窗/家具放在同一批目录里，不能整个目录搬走。Sample 的教堂和摩天轮现在还直接引用 `/Game/Asset/Building/Material/Flagstone`。
- [ ] **制作工具只认主工程路径**：`Tools/Internal/Building` 的 `tag_layouts.py`、`yard_paths.py`、`import_building.py`，`Villa/make_villa_rooms.py`，`Furniture/import_furniture.py`，`Props/make_door_actors.py`，`make_effect_blueprints.py`，MapEmbed(以 Basic 源文件为模板)都写死了输入输出；`Props` 的 `import_props.py`/`import_rigs.py` 已支持 `PROPS_PROJECT=sample`，可以当样板。地图编辑器内置地形列表写死五种。
- [ ] **mod 的 UE 内容怎么被找到**：从 `resource_paths` 扫 `.uplugin`/`.pak`，不是 `dll_paths`，只把目录加进 dll 路径时模型蓝图全没有且没有提示；打包版蓝图接口版本不符时被拒绝只写日志，表现是"东西都在但看不见"；编辑器里直接 PIE 进关卡不挂载。
- [ ] **mod 文档缺的约定**：材质的逐实例数据位、渐变占用的数据位、骨骼和插槽命名、窗的朝向(见上一节第五类)要写进 `Forever_Mod/README.md` 和对应的 `*_mod.md`。

**mod 还缺的能力**

- [ ] **播放视频**：弹出一个 UI 播放视频(播放/暂停/跳过、播完自动关)。脚本用 change(新 ChangeKind) 触发，mod 和脚本也能用 Post 请求(RequestHandle，类型两个词，进 `Core/common/implement.md` 总表)触发和查询状态，做法参照音乐的 `music` change 和 `music track` 请求；视频来源规则同音乐/对话语音(/开头是 UE 资产，否则从 resource_paths 读文件)，播完/被跳过要发事件给脚本（`Core/player/music.md`、`ForeverMusicFrameworkComponent.md`、`Dependence/story/change.md`）。
- [ ] **mod 声明水体(泳池等)**：现在 mod 只能继承水面材质(`MI_WaterSurface` 的子实例)做出看起来像水的网格，那里不能游泳、没有水下画面：游泳/浮力(`ForeverWater::QuerySurface`)和水下后处理只认地图地形格上的水。要给 mod 一个接口声明一块水体(位置、范围、水位、材质、光学参数)，并让查询和后处理按相机/角色所在的水体取参数；要改 Dependence（`Source/Forever/Water/WaterWave.md`、`ForeverWaterFrameworkComponent.md`"已知限制"、`Tools/Internal/WaterMaterial/README.md`"mod 用这套水"）。
- [ ] **mod 自定义红绿灯**：红绿灯的模型和灯色现在写死在主程序里(`ATrafficLightElement` 构造函数直接加载 `Asset/Roadnet/Traffic` 下的灯架和红黄绿三片灯罩，一个路口一个)，路网 mod 只能决定路口有没有信号灯，换不了外观，是场景里少数 mod 完全改不了样子的东西。要做成和路灯、门一样：路网 mod 给一个蓝图路径，蓝图必须继承 `ATrafficLightElement`(显示距离已经在父类 `ASceneElement` 上，2026-12-22)，灯色怎么亮由蓝图响应主程序推过来的信号状态；路径留空用现在的默认灯（`Forever/Element/TrafficLightElement.md`、`Forever/Framework/ForeverTrafficLightFrameworkComponent.md`、`Dependence/map/roadnet_mod.md`）。
- [ ] **script concept 支持每帧 tick**：让 mod 能做出实时效果。现在 `ScriptMod` 只有 `WrapScript` 一个钩子——脚本匹配到事件、取出一批动作之后才调到 mod，mod 只能改写这批动作；脚本本身完全是事件驱动的，最细的时间粒度是计时器，mod 的 C++ 没有任何"每帧被调一次"的入口，做不了随时间连续变化的东西(跟随、渐变、按帧推进的状态机)。要做：给 `ScriptMod` 加一个每帧调用的虚函数(带帧时间和请求对象)，mod 在里面产出 Change，由主程序照常执行。做的时候要定：①只对声明了要 tick 的脚本调用(全城约 2 万个脚本实例不能每帧都问一遍)；②每帧的耗时预算；③tick 里发的 Change 和帧率有关，改模拟状态的会破坏同种子可复现，要么只允许表现类的 Change，要么明确这部分不保证可复现；④暂停和跳时间期间调不调、帧时间怎么给；⑤这是给基类加新虚函数，要改 Dependence 并升版本号（`Dependence/story/script_mod.md`、`Core/story/script.md`、`ForeverStoryFrameworkComponent.md`）。
- [ ] **脚本语言**：表达式加函数调用(`min/max/floor/round/abs`、`len`、补零格式化、`random(a,b)`、字符串包含，现在岗位脚本靠 `/ 60 + ":" + % 60` 拼时刻)；可重复的计时器(`repeat`/`interval`，现在每个岗位脚本都要在 `time_up` 里重建同名计时器)；条件分支(`if/else` 块或一组 Change 共用一个 condition)；`create_timer` 的归属类别补上组织/岗位/资产，`add_option` 支持建筑/房间/园区；`record_object` 加筛选(楼层、空房、没有剧情角色)；`spawn_actor` 返回句柄并配 `destroy_actor`；市民 Actor 调 `ApplyChange` 带 `$$self`；蓝图函数库暴露"读脚本变量"(`EvaluateAs` 已实现只给 `UModWidget` 用)；`open_widget` 传参数和"打开时暂停世界"；ModTest 加一个只载入并校验 `.script` 的模式；任务日志(里程碑的 `visible/goal/description` 现在只在暂停面板列出来)（`Dependence/story/expression.md`、`change.md`、`Core/story/story.md`）。
- [ ] **请求(RequestHandle)**：没有政治域的请求(谁执政、政策值、党首、权力，脚本/app/界面都读不到)，没有查询当前天气和风的请求，`story`/`traffic` 两个域也还没有任何请求（`Core/common/implement.md`）。
- [ ] **mod 面板**：被拒绝挂载的 mod pak、版本不一致或加载失败的 dll 在面板上标出来并写原因(数据已有：`GetRejectedPaks`、`Config::GetIncompatibleMods`)；mod 声明参数表(名字、类型、默认值、范围、说明)，面板按表生成控件，写错参数名时警告；mod 列表显示给人看的名字和说明（`ModPanelWidget.md`、`Dependence/common/mod.md`）。

**主程序里其实属于"内容"、可以考虑挪进 mod 的**：默认人物和动画蓝图、默认头像和头像池、短信和导航两个内置 app、9 项政策和权力、天气种类和外观、红绿灯、默认地形 plain、路口沥青、隧道墙、碎窗资产、水的外观、"铁路调度"短信、电梯的两个脚本、rail 的车宽和手感常量、红绿灯时长。

## 文档和代码不一致

2026-12-23 review 顺带记下的，按目录合并。改的时候按 `CONVENTIONS.md`"文档只写现在是什么样"。

- [ ] **会误导 mod 作者的(优先)**：`Dependence/map/feature.h:134` 写窗网格"+Y 是室外"，实际 -Y；`roadnet_mod.h:85` 等三处写预设"id 以 zone_ 开头是园区"，实际问工厂(还违反"id 格式任意")；`feature.md`、`zone_mod.h:23`、`building_mod.md:18`、`door_style.md`、`DoorAnimInstance.md` 还把门写成网格或骨骼网格加动画类，现在只有蓝图路径；`feature.md:79` 说树只能是静态网格；约 18 个头文件里 `GetDisplay` 的注释"目前只有党派用到…见 TODO.md"(载具、物品、app 已在用)；`terrain_file` 的文档说其它地形只作用在没占用的格子上(实际海会覆盖)；`terrain_mod.md` 的优先级数字；`change.md:186` 的时刻例子照抄会被当成减法；`expression.md` 说数组里的负号可用、读写共用寻址；`weapon_mod.md` 的三处；`room_mod.h:98`"每隔几十帧问一次"。
- [ ] **Dependence/Core 公共层**：`save.md/.h`(id 可能重名、dll 常驻)、`config.h:34`/`config.md:128`(模板不去重)、`step.md:4`、`class.md:10`、`registry.md`("23 个 concept")、`mod.md:43、:57`(Test 已改名 Sample)、`json.md:13`、`Core/README.md`、`script.md`(按日期追加的流水、"20 个 Factory")、`story.md`、`script_mod.md:45`、`change.md:7`("57 种"现在 60 种)。
- [ ] **Core 地图和交通**：`map.md:7、:14、:58、:71`、`map.h:42、:636`、`room.md:15`(门牌格式)、`building.md:37、:140`、`zone.md:84`、`roadnet.md:8、:51-64`(保留了整段旧方案)、`cabin.md`、`green.h:75`、`vegetation.md:5`、`traffic.md:16、:95、:142、:151`、`route.md:36、:89`、`rail.md:36`、`vehicle.h:80`。
- [ ] **Core 人口、社会、玩家、政治**：`citizen.h:350`、`citizen.md:77`、`market.md:7`(价格系数的范围和回落，代码没有)、`economy.md:14`、`society.md:155`、`household.md`、`organization.md`、`populace.md:37`、`scheduler.md:252`、`product.md`、`player.md`(生命值一节等)、`weapon.md`、`sms.md`、`phone.md`、`polit.md`("月末选举"实际是月初)、`weather.h:51`、`wind.h:28`(间隔数字)、`weather.md`("现实 24 分钟一天"实际 144 秒)。
- [ ] **UE 框架和 mod 子系统**：`ForeverFrameworkActor.h:66、:184`/`.md`("7 个顶层域""13 个域组件""mod dll 常驻不卸载"、生成阶段数)、`ForeverFrameworkComponent.md`、`ForeverMemoryReport.md`(整节过时)、`ForeverStoryFrameworkComponent.md`"生命周期"、`ForeverChangeLibrary.md`、`ForeverSaveSubsystem.md`、`CoreGuard.md`。
- [ ] **UE 交通和市民**：`ForeverTrafficFrameworkComponent.md`("脱困补充"功能走不到、空的小节)、`.h:196、:394`、`VehicleCommandController.md`、`BoatElement.md`(推进参数默认值)、`PlaneWheel.md`、`VehicleWheelFront.md`、`ParkedVehicleProxy.md`("人走不进去"，实际替身不挡人)、`VehicleElement.md`、`ForeverPopulaceFrameworkComponent.md`"跳时间"、`ForeverCharacter.md`、`ForeverWeaponComponent.md`、`ForeverWeaponVisualComponent.md`、`ForeverHUD.md`、`ForeverExplosionEffect.md`、`ForeverDamage.md`、`CitizenElement.md`、`ForeverAvatarSubsystem.md`。
- [ ] **UE 地图和环境**：`ForeverTerrainFrameworkComponent.md:96、:135`、`TerrainMaterialBuilder.h:13`(且没有配对 `.md`)、`ForeverRoadnetFrameworkComponent.md:7、:83、:102、:130`、`ForeverZoneFrameworkComponent.h:40`/`.md:59`、`ForeverVegetationFrameworkComponent.md:52`、`ForeverLampFrameworkComponent.md:13`、`LampElement.md:14`、`ForeverMusicFrameworkComponent.md:14`、`ForeverBuildingFrameworkComponent.md`(多处旧做法)、`BuildingElement.md`、`FurnitureCollision.md`、`ForeverAssetFrameworkComponent.md`、`AssetElement.md:10`、`ForeverSkyFrameworkComponent.md:10、:91、:108`、`ForeverWaterFrameworkComponent.cpp:284`、`ForeverWeatherFrameworkComponent.h:417`。
- [ ] **UE 界面**：`InventoryWidget.h`("B 键可关")、`SettingsWidget.h`(脚本名)、`ForeverPlayerController.md`(已删的 `KeyBindings.ini`)、`.h:48`、`ThrowListButtonWidget.md`、`SectionSpeakingWidget.md`、`InventoryTransfer.md`、`PuzzleWidget.md`。
- [ ] **Basic**：建筑 md 的通用段落是整段复制的、多处过时("办公区保持空地""三个 zone""注册七个类型")；`building_ranch.md`、`building_farm.md`、`building_burger_factory.h:7`、`building_airport.md`、`building_port.md`、`building_commerce_low.md`、`green_park.md`、`component_*.md`、`basic.md:34`；10 个 `room_*.md` 带同一段无关样板，`room_furnish.md`、`room_flat.md`、`room_train_station.md`；`roadnet_checkboard.md`、`roadnet_jing.md`；`terrain_mountain.md`、`terrain_ocean.md` 各有约 40 行河流内容；`service_food.md`、`service_video.md`、`manufacture_farm.md`、`job_video_maker.md`、`job_stall_keeper.md`、`organization_common.md`、`organization_farm.md`("派员工开卡车"实际没车)；`vehicle_train.md:18`、`vehicle_plane.md`、`vehicle_bus.md`(下车点数值)、`station_bus.md`、`station_air.md`、`route_bus.cpp:47`(速度校准按"1 真实秒=120 游戏秒"，默认是 600)；`weapon_*.md`、`asset_*.md`("共 14 个"、Cube 占位)；两党的 `.h/.md` 立场描述。

## 安全

- [ ] **原生 mod DLL 签名认证**（2026-11-28 讨论定的路线）：原生 DLL 一旦加载就有和游戏进程相同的权限（写满硬盘、读写任意文件、联网），在进程内做导入表扫描或 API hook 都能被绕过，所以靠"签名 + 审核 + 用户知情"兜底，不做沙盒。
  - 自建签名：Ed25519 之类的密钥对签 DLL 的 SHA-256（多个 DLL 和配套文件合成一份 manifest 整体签），公钥编进主程序；签名格式预留 key id，以后能换密钥。不用 Authenticode。先只由官方签（审过源码才签），以后需要再考虑给可信作者发子证书。签名工具放 `Tools/` 下。
  - 校验必须在 `LoadLibrary` 之前（加载时 `DllMain` 就执行了）：两处加载点 [config.cpp:368](Forever_UE/Source/Core/common/config.cpp:368)、[loader.cpp:22](Forever_UE/Source/Core/common/loader.cpp:22)；可以参考 `ProbeModDll` 只读文件不执行代码的做法（[mod.cpp:374](Forever_UE/Source/Dependence/common/mod.cpp:374)）。哈希和加载要针对同一份内容，避免校验完、加载前文件被换（拷到临时目录再加载，或加载期间独占打开）。
  - 未签名的不一律拒绝（mod 作者要开发调试）：首次加载弹窗直白提示"含未认证的原生代码，可访问你电脑上的任何文件"，用户确认后记住哈希，DLL 变了要重新确认；另加开发者模式开关。
  - 吊销：启动时联网拉黑名单（哈希/签名 id），离线用上次缓存；可以晚于签名本身做。
  - 分层原则：`.script`/layout/资产是数据，本身安全，不需要签名；能力尽量往 Change/Event 里补，减少必须写 DLL 的 mod。
- [ ] **mod 作者的 SDK 包**：给仓库外的 mod 作者编译和自测用的包还没有打包脚本。现在所有 mod 都在仓库里，`.vcxproj` 用相对路径直接引用 `Forever_UE/Source/Dependence` 和 `Forever_UE/x64/<Config>`。要做的是一个脚本(如 `sdk.bat`)收集 Dependence 头文件、`Dependence.lib`、`ModTest.exe`、`Basic.dll`/`Empty.dll`(给 `--with` 解析引用)，附一个从 Empty 改的模板 `.vcxproj`(路径相对 SDK 目录)和说明(RuntimeLibrary 必须 `/MD`、三个导出函数)。开放第三方 mod、和签名认证一起做（`ModTest.md`、`Forever_Mod/README.md`）。
- [ ] **资源打包**：脚本、mod 图片、对话语音和音乐这些从 `resource_paths` 读的原始文件，现在靠 `pak.bat` 把 `Resource/` 做成 junction 指回开发目录才能读到，正式分发时要 stage 进包（`config.md`、`ForeverVoiceSubsystem.md`）。
