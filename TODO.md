# 待办

全项目还没做的事都记在这里，代码文档里不再写待办(见 `CONVENTIONS.md` 第 1 节)。2026-11-26 从各代码文档原来的"待办"小节、代码里的 TODO 注释和原 `REVIEW.md` 汇总整理；截至这一天做过的功能都已经验证过。

- 每条后面的括号是相关的代码文档，现状和设计去那里看。
- 做完一条就删一条；新的待办直接加在对应的节里。

---

## 功能

- [ ] **仓库要有收入**：仓储公司(`organization_storage`)现在只有工资和库房房租支出，没有收入；货物进出库时按批发价同价买卖，不赚钱，亏损只能靠增发股票补。要给仓库设计收入，比如按存放量/天向货主收仓储费，或进出库差价（`Basic/society/organization_storage.md`、`Basic/industry/storage_solid.md`、`Core/society/settlement.cpp`）。

- [ ] **日程(scheduler)支持固定数量分配**：现在 `Populace::AssignSchedulers` 只按各 scheduler mod 的 `GetPower` 权重(已限制在[0,1]，见 `Core/common/registry.md`"权重上限")对全体市民按 CDF 抽签。要支持"全城固定 N 个人分配这个 scheduler"(比如只有 1 个人)：先按数量分出这 N 个人，权重再置 0 表示之后不会再有人被分配成它(包括运行时出生/迁入的新市民)。接口形式(新的 static 函数还是数量字段)、挑哪 N 个人、存档里怎么记已分配的人数都还没定。
- [ ] **载具分配可定制化**：`AssignVehicles` 写死成年市民 20% 概率分一辆 `"car"`、组织随机 1-5 次分 `"truck"`（[traffic.cpp:567-568](Forever_UE/Source/Core/traffic/traffic.cpp:567)、587-588），这是 Core 里仅剩的两个载具种类名。应该由 mod 声明"谁拥有哪类车、概率多少"（比如 `OrganizationMod`/`SchedulerMod` 上的字段，或车辆 mod 注册时带"适用所有者"），Core 只负责找车位和建资产。顺带：这里的成年年龄用的是自己的 `kAdultAge = 18`（35 行），经济和选举用的是可调政策 `GovernmentPolicy::adultAge`，两处会不一致。
- [ ] **各状态值低的时候加惩罚**：现在只有清醒度掉到 0 会强制睡觉；服务状态(饱食度、短视频等，由 service mod 声明，见 `Forever_UE/Source/Core/society/service.md`)掉到 0% 没有任何后果。要给各状态值低的时候加上惩罚。
- [ ] **跳时间的时候清掉所有前景和背景对话**：现在跳时间(睡觉、jump_time、清醒度到 0 强制睡觉、死亡复活)不碰对话队列，黑屏期间前景对话还开着、背景对话的计时器照走，跳完以后旧对话还会接着播。跳时间开始时要清掉所有前景和背景对话。
- [ ] **市民房间内行为**：市民在房间里没有任何活动，没有工作或日程的市民就站在分配到的房间里不动；做的时候房间内寻路要感知家具(现在不感知，靠布局器保证房间中央和门前留空)，房间分区之间也没有隔墙（`citizen.md`、`populace.md`、`CitizenElement.md`、`room.md`）。
- [ ] **市民同行**：现在每个市民都单独寻路、单独走（`RequestWalk` 一人一条路线），没有几个人一起走的情况(一家人出门、同事结伴、跟着玩家走)。要支持多个市民同行：共用一条路线、按队形并排或前后跟随、互相等待(过横道、上下车)，以及对应的 change（`ForeverPopulaceFrameworkComponent.md`、`Controller/CitizenController.md`、`citizen.md`）。
- [ ] **被打死的人要进行结算**：现在武器致死（`FForeverDamage::DamageCitizen` → `Citizen::TakeDamage` → `Die()`）不结算遗产、不释放工作、不腾房，死者还在领利息/分红/房租；只有自然死亡走 `Demography::Kill`。具体后果(2026-12-12查)：死者的钱冻在账户里，子女拿不到；死者的岗位一直挂着死人，`Society::MatchUnemployed`只往没人占的岗位上分人，所以这个岗位永远补不上(工资倒是不发，`PayWages`查`IsActive`)。**一户的成年人全被打死时**：服务和住宅房租按兜底改由户里的未成年人自己付，未成年补助也直接发给孩子(约50元/天，付不起吃饭+房租)；开局起未成年人不分钱(2026-12-12)，所以孩子从0开始欠债；满18岁搬出时户里没有活着的成年人，安家钱是0(`GiveMoveOutFunds`)。孤儿的生活费怎么办要一起定(欠着等成年工作再还 / 政府加补助 / 别的)。要单独设计（要考虑 `npc_revive` 复活后怎么办），不能直接套自然死亡那套。另外要有死亡动画与尸体清理：现在市民一死 Actor 就被直接 Destroy（`UForeverPopulaceFrameworkComponent::HandleCitizenDeath`），没有倒地，也不留尸体(只有玩家自己死时 `AForeverCharacter` 有布娃娃)；要让死者倒地(死亡动画或布娃娃)、尸体留在原地一段时间，再按时间、离玩家的距离和数量上限清理，读档时尸体怎么处理也要定（`Core/populace/demography.md`、`ForeverDamage.md`、`ForeverPopulaceFrameworkComponent.md`）。
- [ ] **市民头像、身体随年龄更新**：新生儿和孩子还是成人的身体网格，头像落到最小那一档（3~5 岁）；Actor 存在期间年龄变了头像也不换（`Core/populace/demography.md`）。
- [ ] **市民动态上学**：新出生的孩子不会上学（入学只在开局 `GenerateEducations` 分配），长大成年后也不会有同学关系（`Core/populace/demography.md`）。
- [ ] **夫妻分居与团聚**：开局就分居的夫妻（约 10%）一直分居，不会自动团聚；运行时也没有离异、分居、婚外情（`Core/populace/demography.md`）。
- [ ] **武器状态与市民绑定**：现在身上的武器、弹匣余量、激活的是哪把都记在全局唯一的 `Player` 身上，不属于某个市民，切换操控别的市民后用的还是同一套。要改成每个市民各有一份，切换操控时跟着换（`ForeverWeaponComponent.md`、`ForeverCharacter.md`）。
- [ ] **在医院复活和在警局释放**：现在还没有医院，死亡后"继续游戏"跳 15 天，在随机一个路口（人行道转角，`Map::PickJunctionRespawn`）复活。有医院以后改成：城里没有医院就不能复活（结算界面只剩退出游戏），有医院就在医院门口复活。被捕以后同理在警局门口释放（通缉、警察还没做）（`ForeverDeathFrameworkComponent.md`）。
- [ ] **玩家受伤、康复、生病、痊愈**：要有对应的 event 和 change（2026-11-28 把从没实现过的 `player_injured`/`player_cured`/`player_ill`/`player_recover` 删了，做这个功能时重新设计）（`event.md`、`change.md`）。
- [ ] **房屋与车辆的交易**：买卖、过户名下的房产和车辆，以及对应的 event 和 change（原来没实现的 `give_estate`/`remove_estate`/`give_vehicle`/`remove_vehicle` 已删）（`Core/player/asset.md`、`change.md`）。
- [ ] **转账**：个人、组织、政府之间互相转账的 event 和 change（原来没实现的 `bank_transaction` change 和 `transaction_result` 事件已删）（`Core/society/ledger.md`、`event.md`、`change.md`）。
- [ ] **截屏路径和默认存档路径可配置**：相机拍照现在存在临时目录 `<项目>/Saved/Photos/`（UE 层 `UForeverWeaponComponent::FireCustom` 注入的截屏回调里写死，打包版在用户本地应用数据目录下，玩家不好找、清缓存可能被删）；存档只有保存/读取时弹的文件对话框，默认文件名 `save.fsav`，没有默认目录。要在 config.json 里能指定游戏截屏目录和默认存档目录（不配时给一个合理的默认，比如"我的文档"下的游戏目录），截屏回调和存档对话框都读它（`ForeverWeaponComponent.md`、`Mod/ForeverSaveSubsystem.md`、`Core/common/config.md`）。
- [ ] **mod 界面蓝图的后续**（入口 2026-12-10 已做：`UModWidget`、`ShowWidget`/`HideWidget`、`open_widget`/`close_widget`、载具 `hudWidgetClass`，见 `Forever/UI/ModWidget.md`）：界面读不到脚本变量、脚本也不能往已经打开的界面里送数据（原设想的 `widget_message` 事件没做）；界面不进存档；独占界面开着时再开关主程序的面板(手机等)，鼠标会被收走；独占界面不屏蔽游戏输入也不暂停。
- [ ] **门禁判定**：`Door::CanPass` 的玩家分支恒按 Open，没有真正的玩家门禁；市民寻路也不看门禁（`door.md`、`DoorComponent.md`）。
- [ ] **窗户 mesh**：窗户资产有问题已经去掉显示，现在门窗只是墙上的几何缺口（`building.md`、`ForeverBuildingFrameworkComponent.md`）。
- [ ] **园区内部道路**：园区里的道路没有模型（`ForeverZoneFrameworkComponent.md`）。
- [ ] **树和灯避开园区建筑行人出入口**：行道树、路灯摆放时不避开园区里建筑的行人出入口（`ForeverVegetationFrameworkComponent.md`、`lamp.md`）。
- [ ] **地形资产**：地形现在只显示纹理(`TerrainMod::SetMaterial`)，地形上没有任何摆放物。要让地形 mod 也能声明自己地形上的物件：森林地形带树、山体地形带石头等，按地形覆盖范围撒、避开路网和地块，远处走 HISM/LOD。现在只有建筑和绿化 mod 能摆树(`AddTreeLine`/`AddTreeArea` → Core Vegetation)，地形 mod 没有这类接口（`terrain_mod.md`、`Core/map/vegetation.md`、`ForeverTerrainFrameworkComponent.md`）。
- [ ] **原材料分配**：`StartProduce()` 的 `overallRatio` 按整个工坊统一限制，多条产线争同一种紧缺原料时怎么分要重新设计（`manufacture.md`）。
- [ ] **火车驾驶**：线路车(火车)不能由玩家驾驶，`VehicleMod::drivable` 是预留的（`TransitVehicleElement.md`）。
- [ ] **路边停车位**：现在车位只在建筑 layout 的停车位矩形里(`parkings`→`AssignParking`→`ParkingSlot`)，路边没有车位。要在道路边上划出停车位，市民/玩家的车能停进停出(从车道切到车位、倒车出位)，并接进车位预定和按所有权分配（`Core/traffic/traffic.md`、`Core/map/roadnet.md`、`Basic/map/room_parking.md`）。
- [ ] **线路载具倒车**：线路车(火车、公交)现在只会往前开，线路必须成环，到头靠几何掉头：火车在地图边界和掉头节点铺一段半圆轨道(`boundaryExtern`/`addUTurn`)，公交靠路口的 U 形连接回到对侧站。要让线路载具能倒着开，比如火车在尽头站停车后换向原路返回(不用铺半圆)，线路条目里要能表达"在这里换向"（`Dependence/traffic/route_mod.md`、`Basic/traffic/route_train.md`、`Core/traffic/route.md`、`Core/traffic/vehicle.md`、`TransitVehicleElement.md`）。
- [ ] **路网自定义是否放置红绿灯**：现在多于两条路的路口全放，要能由路网(地图编辑器)指定哪些路口放（`junction.md`、`ForeverTrafficLightFrameworkComponent.md`）。
- [ ] **载具细节**：①**损毁(通用)**：所有载具都能受伤害——子弹、爆炸(`single_damage`/`area_damage`)和碰撞都扣耐久，耐久见底就坏掉(开不动、冒烟/起火之类的表现)，不按载具种类写死，各车型在载具蓝图/mod 里只填参数；现在子弹、爆炸打不坏载具（`ForeverDamage.md`）。②**油量(通用)**：所有载具都有油量，开车消耗、耗尽开不动，加油的入口另定；不只是飞机。③飞机专有的：起落架收放、襟翼；轮子没刷权重时不随转动画（`PlaneElement.md`）。④HUD：载具自带 HUD 的入口已有（`VehicleElement.md` 的 `hudWidgetClass`），飞机/船/汽车自己的 HUD 还没做，耐久和油量做好后要显示在上面。
- [ ] **市民反击**：市民被攻击时只会逃跑，不会反击；`Player::TakeDamage` 现在没有调用方，有会反击的市民或敌人时再接上（`ForeverWeaponComponent.md`）。
- [ ] **准星自定义**：准星现在是 HUD 里画的固定图形，要能换成贴图、按武器自定义(比如按 `baseSpread` 张开)（`ForeverHUD.md`、`ForeverWeaponComponent.md`）。
- [ ] **游戏内改键**：游戏里改按键并持久化；Move/Look 的模拟量组合按键也要能配置（`ForeverKeyBindingSubsystem.md`）。
- [ ] **音频流式解码与音量控制**：文件音乐现在整首解码进内存（一首约 35MB，缓存上限 128MB），很长的音频要改成流式解码；没有全局/分轨音量设置（`Core/player/music.md`、`ForeverMusicFrameworkComponent.md`、`ForeverVoiceSubsystem.md`）。
- [ ] **播放视频**：弹出一个 UI 播放视频(播放/暂停/跳过、播完自动关)。脚本用 change(新 ChangeKind) 触发，mod 和脚本也能用 Post 请求(RequestHandle，类型两个词，进 `Core/common/implement.md` 总表)触发和查询状态，做法参照音乐的 `music` change 和 `music track` 请求；视频来源规则同音乐/对话语音(/开头是 UE 资产，否则从 resource_paths 读文件)，播完/被跳过要发事件给脚本（`Core/player/music.md`、`ForeverMusicFrameworkComponent.md`、`Dependence/story/change.md`）。
- [ ] **资源打包**：脚本、mod 图片、对话语音和音乐这些从 `resource_paths` 读的原始文件，现在靠 `pak.bat` 把 `Resource/` 做成 junction 指回开发目录才能读到，正式分发时要 stage 进包（`config.md`、`ForeverVoiceSubsystem.md`）。
- [ ] **夜晚天空**：没有月光和星空（`ForeverSkyFrameworkComponent.md`）。
- [ ] **夜间室内灯光**：建筑和房间里现在没有任何灯，天黑后室内全靠自动曝光拉亮；街上只有路灯(`ALampElement`)。要让夜里房间开灯：室内用灯光照明，从外面看窗户是亮的；开关按时间走，也可以按房间里有没有人。灯多了很费，实时光源只给玩家附近、已加载楼层的房间(跟楼层近 LOD 一起加载卸载)，远处的楼只用窗户自发光材质（`ForeverSkyFrameworkComponent.md` 的夜间曝光、`ForeverBuildingFrameworkComponent.md`、`Core/map/room.md`、`LampElement.md`）。
- [ ] **车灯**：载具现在没有灯。2026-12-12 讨论定的方案如下。
  - **灯罩自发光(所有车)**：前大灯、尾灯、刹车灯、转向灯都用自发光材质，由动态材质参数控制亮灭。尾灯、刹车灯、转向灯只用自发光。
  - **前大灯真实光源(所有行进中的车)**：行进中的车 Actor 有上限(`maxMovingVehicles` 默认 16)，最多约 32 盏聚光灯。做法照搬路灯：在载具蓝图的 Class Defaults 里填参数数组(参考 `FLampLightSettings`)，C++ 现场创建和销毁光源组件，不在蓝图里预放。只有玩家车投影，其他车不投影；衰减半径控制在 30~40m，配 IES 或 Light Function 做出车灯光型。
  - **先不按距离分档**：做完后在夜景里用 `stat gpu` 实测帧数，并看漏光(不投影的光会穿过隧道和地下车库的墙、楼板，也会穿过前车)。帧数不够或漏光明显时，再改成只给最近 N 辆挂光源，或在隧道和车库里关掉光源，远处可以用地面光斑 Decal 代替。
  - 开灯时机：跟着昼夜走，停在车位里的车不开灯。
  - 相关文档：`VehicleElement.md`、`LampElement.md`、`ForeverTrafficFrameworkComponent.md`。
- [ ] **天气音效**：雨雪音效、雷声没做，闪电也没有（`ForeverWeatherFrameworkComponent.md`）。
- [ ] **对话历史记录**：说过的对话没有地方回看（`SectionSpeakingWidget.md`）。
- [ ] **实例化资产跟随工业**：房间里实例化出来的物品(比如商店仓库里的 10 个汉堡)和仓库库存数字无关，捡走不扣库存、不付钱；要跟着产业的库存和买卖走（`room_warehouse.md`、`Core/industry/industry.md`）。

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
  - 囤货：玩家大量买进某种商品、占着仓库不卖，造成城里短缺、价格上涨后再高价卖出；要确认囤货造成的短缺真能推高价格：城内批发价已经由市场调控(`Product::SetWholesalePrice`)，零售价现在是 mod 定的固定值。
  - 走私：绕过进出口渠道把货运进运出城(避开关税或禁运)，赚差价；有被查获、没收和处罚的风险(接"警察对抗")。
  玩家要能拥有/租用仓库、自己运货，钱走账本（`Core/industry/industry.md`、`Core/industry/storage.md`、`Core/industry/product.md`、`Dependence/industry/product_mod.md`、`Core/polit/policy.md`）。

## 资产

- [ ] **烟雾弹效果**：烟雾弹落地后没有烟雾效果（`asset_smoke_grenade.md`、`ForeverThrowableComponent.md`）。
- [ ] **投掷物mesh**：除手雷、烟雾弹、汉堡外，其余物品掉在地上仍是 Cube 占位，美术资产到了在各自的 `AssetMod` 里填 `meshPath`（`ForeverAssetFrameworkComponent.md`）。
- [ ] **火车隧道资产**：隧道内没有专用的轨道资产（`route_train.md`、`ForeverTrafficFrameworkComponent.md`）。
- [ ] **默认道路桥梁**：公路桥(`kind=bridge`)现在用的是平地的路面断面资产(`/Game/Asset/Roadnet/Default/Mesh/default_<lanes>`)，桥墩是默认圆柱(`/Game/Asset/Common/Mesh/Cylinder`)，没有桥梁专用的资产。要给 `default` 车道资产配一套桥梁版：带桥面厚度/梁底的断面、两侧护栏，以及配套的桥墩 mesh(含墩帽)，像隧道那样按 kind 换后缀（`Basic/map/roadnet_file.md`、`ForeverRoadnetFrameworkComponent.md`、`Core/map/pier.md`）。
- [ ] **机场跑道**：没有专用的起飞/降落跑道，互联线路现在只用前两条跑道（`route_air.md`）。
- [ ] **绿化区资产**：`green_park` 的长椅、路灯等装饰还没放（`green_park.md`）。

## Bug

- [ ] **游戏内地图绘制效果有问题**：M 键打开的地图(`UMapWidget`，用软件光栅 `Canvas` 把地形、大路、园区、建筑、火车线路一次画进一张贴图)现在的绘制效果不对，具体表现待补充（`Forever/UI/MapWidget.md`）。
- [ ] **斜坡上的桥墩穿模**：公路桥和火车桥的桥墩放在斜坡上时会穿模。现在墩底只在墩中心取一次 `Map::SampleHeight`、墩顶是链上该点的 `topZ`，圆柱整体是竖直的平头平底，所以地形倾斜时上坡一侧会插进地形、下坡一侧会悬空，桥面有坡度时墩顶也会和桥面互相穿插。可以考虑墩底取墩半径范围内的最低地形高度并往下埋一段、墩顶往桥面下方收一点（`Forever/Framework/ForeverRoadnetFrameworkComponent.md`、`ForeverTrafficFrameworkComponent.md` 的 `BuildPiers`，`Core/map/pier.md`）。

## 安全

- [ ] **原生 mod DLL 签名认证**（2026-11-28 讨论定的路线）：原生 DLL 一旦加载就有和游戏进程相同的权限（写满硬盘、读写任意文件、联网），在进程内做导入表扫描或 API hook 都能被绕过，所以靠"签名 + 审核 + 用户知情"兜底，不做沙盒。
  - 自建签名：Ed25519 之类的密钥对签 DLL 的 SHA-256（多个 DLL 和配套文件合成一份 manifest 整体签），公钥编进主程序；签名格式预留 key id，以后能换密钥。不用 Authenticode。先只由官方签（审过源码才签），以后需要再考虑给可信作者发子证书。签名工具放 `Tools/` 下。
  - 校验必须在 `LoadLibrary` 之前（加载时 `DllMain` 就执行了）：两处加载点 [config.cpp:363](Forever_UE/Source/Core/common/config.cpp:363)、[loader.cpp:22](Forever_UE/Source/Core/common/loader.cpp:22)；可以参考 `ProbeModDll` 只读文件不执行代码的做法（[mod.cpp:264](Forever_UE/Source/Dependence/common/mod.cpp:264)）。哈希和加载要针对同一份内容，避免校验完、加载前文件被换（拷到临时目录再加载，或加载期间独占打开）。
  - 未签名的不一律拒绝（mod 作者要开发调试）：首次加载弹窗直白提示"含未认证的原生代码，可访问你电脑上的任何文件"，用户确认后记住哈希，DLL 变了要重新确认；另加开发者模式开关。
  - 吊销：启动时联网拉黑名单（哈希/签名 id），离线用上次缓存；可以晚于签名本身做。
  - 分层原则：`.script`/layout/资产是数据，本身安全，不需要签名；能力尽量往 Change/Event 里补，减少必须写 DLL 的 mod。
- [ ] **mod 作者的 SDK 包**：给仓库外的 mod 作者编译和自测用的包还没有打包脚本。现在所有 mod 都在仓库里，`.vcxproj` 用相对路径直接引用 `Forever_UE/Source/Dependence` 和 `Forever_UE/x64/<Config>`。要做的是一个脚本(如 `sdk.bat`)收集 Dependence 头文件、`Dependence.lib`、`ModTest.exe`、`Basic.dll`/`Empty.dll`(给 `--with` 解析引用)，附一个从 Empty 改的模板 `.vcxproj`(路径相对 SDK 目录)和说明(RuntimeLibrary 必须 `/MD`、三个导出函数)。开放第三方 mod、和签名认证一起做（`ModTest.md`、`Forever_Mod/README.md`）。
- [ ] **异常穿过 mod dll 边界没有自动化覆盖**：CoreTest 的 fault 套件用的是登记在测试自己工厂里的假小游戏 mod，不经过 dll（原来专门出错的 `puzzle_fault` 2026-11-26 删了）。不专门为它写常驻 mod，以后有合适的测试用 dll 时顺手带上：在 dll 里按参数抛 `std::runtime_error`/`DataException`/`ModException`/`InternalException`/`throw 42`，检查宿主按类型接住、归类、指名 mod、位置指向 dll 源文件；接住后先 `Registry::UnloadMods` 卸掉 dll 再读 `ErrorReport` 仍完整。注意 `dll_paths` 递归扫 `x64/Release`，测试用 dll 必须输出到所有 dll_paths 之外；另编一份 `/MT`(独立堆)可以近似 UE 里宿主和 mod 分配器不同的情况（`CONVENTIONS.md` 第 14 节、`Test/README.md`）。
