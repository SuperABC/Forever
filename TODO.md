# 待办

全项目还没做的事都记在这里，代码文档里不再写待办(见 `CONVENTIONS.md` 第 1 节)。2026-11-26 从各代码文档原来的"待办"小节、代码里的 TODO 注释和原 `REVIEW.md` 汇总整理；截至这一天做过的功能都已经验证过。

- 每条后面的括号是相关的代码文档，现状和设计去那里看。
- 做完一条就删一条；新的待办直接加在对应的节里。

---

## 功能

- [ ] **各状态值低的时候加惩罚**：现在只有清醒度掉到 0 会强制睡觉；服务状态(饱食度、短视频等，由 service mod 声明，见 `Forever_UE/Source/Core/society/service.md`)掉到 0% 没有任何后果。要给各状态值低的时候加上惩罚。
- [ ] **市民房间内行为**：市民在房间里没有任何活动，没有工作或日程的市民就站在分配到的房间里不动；做的时候房间内寻路要感知家具(现在不感知，靠布局器保证房间中央和门前留空)，房间分区之间也没有隔墙（`citizen.md`、`populace.md`、`CitizenElement.md`、`room.md`）。
- [ ] **市民同行**：现在每个市民都单独寻路、单独走（`RequestWalk` 一人一条路线），没有几个人一起走的情况(一家人出门、同事结伴、跟着玩家走)。要支持多个市民同行：共用一条路线、按队形并排或前后跟随、互相等待(过横道、上下车)，以及对应的 change（`ForeverPopulaceFrameworkComponent.md`、`Controller/CitizenController.md`、`citizen.md`）。
- [ ] **市民头像、身体随年龄更新**：新生儿和孩子还是成人的身体网格，头像落到最小那一档（3~5 岁）；Actor 存在期间年龄变了头像也不换（`Core/populace/demography.md`）。
- [ ] **市民动态上学**：新出生的孩子不会上学（入学只在开局 `GenerateEducations` 分配），长大成年后也不会有同学关系（`Core/populace/demography.md`）。
- [ ] **夫妻分居与团聚**：开局就分居的夫妻（约 10%）一直分居，不会自动团聚；运行时也没有离异、分居、婚外情（`Core/populace/demography.md`）。
- [ ] **武器状态与市民绑定**：现在身上的武器、弹匣余量、激活的是哪把都记在全局唯一的 `Player` 身上，不属于某个市民，切换操控别的市民后用的还是同一套。要改成每个市民各有一份，切换操控时跟着换（`ForeverWeaponComponent.md`、`ForeverCharacter.md`）。
- [ ] **在医院复活和在警局释放**：现在还没有医院，死亡后"继续游戏"跳 15 天，在随机一个路口（人行道转角，`Map::PickJunctionRespawn`）复活。有医院以后改成：城里没有医院就不能复活（结算界面只剩退出游戏），有医院就在医院门口复活。被捕以后同理在警局门口释放（通缉、警察还没做）（`ForeverDeathFrameworkComponent.md`）。
- [ ] **玩家受伤、康复、生病、痊愈**：要有对应的 event 和 change（2026-11-28 把从没实现过的 `player_injured`/`player_cured`/`player_ill`/`player_recover` 删了，做这个功能时重新设计）（`event.md`、`change.md`）。
- [ ] **房屋与车辆的交易**：买卖、过户名下的房产和车辆，以及对应的 event 和 change（原来没实现的 `give_estate`/`remove_estate`/`give_vehicle`/`remove_vehicle` 已删）（`Core/player/asset.md`、`change.md`）。
- [ ] **转账**：个人、组织、政府之间互相转账的 event 和 change（原来没实现的 `bank_transaction` change 和 `transaction_result` 事件已删）（`Core/society/ledger.md`、`event.md`、`change.md`）。
- [ ] **市民坐公共交通通勤**：现在市民通勤只有走路和开自己的车(`Traffic::BeginCommute`)，公交、火车、飞机只有玩家能坐。要做：①让市民会坐公共载具通勤：走到站、等车、上车、到站下车、再走到目的地(含换乘)。②人在公共载具上的时候也能开始导航：从所在载具接下来的停靠站起算，到合适的站下车，再继续走。③玩家在载具上切换操控别的市民(`change_control`)时，原来的角色留在车上继续导航回家；现在是先强制下车，再从下车的地方走回家(`UForeverPopulaceFrameworkComponent::WalkHomeFromHere`)（`Core/traffic/traffic.md`、`Core/traffic/route.md`、`ForeverPopulaceFrameworkComponent.md`"开车通勤"、`ForeverStoryFrameworkComponent.md`）。
- [ ] **门禁判定**：`Door::CanPass` 的玩家分支恒按 Open，没有真正的玩家门禁；市民寻路也不看门禁（`door.md`、`DoorComponent.md`）。
- [ ] **窗户可破坏和修复**：窗已经有模型和碰撞(`window_style.md`)，人和子弹都挡，但打不破。要做：武器(子弹、爆炸)能打破窗户，破了以后人和子弹能过；市民组织(物业、店主等)会主动把自己楼里破掉的窗修好（`building.md`、`ForeverDamage.md`）。
- [ ] **原材料分配**：`StartProduce()` 的 `overallRatio` 按整个工坊统一限制，多条产线争同一种紧缺原料时怎么分要重新设计（`manufacture.md`）。
- [ ] **火车驾驶**：线路车(火车)不能由玩家驾驶，`VehicleMod::drivable` 是预留的（`VehicleElement.md`"只给网格的线路车"）。
- [ ] **路边停车位**：现在车位只在建筑 layout 的停车位矩形里(`parkings`→`AssignParking`→`ParkingSlot`)，路边没有车位。要在道路边上划出停车位，市民/玩家的车能停进停出(从车道切到车位、倒车出位)，并接进车位预定和按所有权分配。另外，玩家开车时切换操控别的市民(`change_control`)，原来的角色要继续开着这辆车导航回家，家所在的建筑里没有停车位就停在路边；现在是先强制下车，再从下车的地方走回家，车留在原地(`ForeverStoryFrameworkComponent.md`"开车/坐车中换人")（`Core/traffic/traffic.md`、`Core/map/roadnet.md`、`Basic/map/room_parking.md`）。
- [ ] **线路载具倒车**：线路车(火车、公交)现在只会往前开，线路必须成环，到头靠几何掉头：火车在地图边界和掉头节点铺一段半圆轨道(`boundaryExtern`/`addUTurn`)，公交靠路口的 U 形连接回到对侧站。要让线路载具能倒着开，比如火车在尽头站停车后换向原路返回(不用铺半圆)，线路条目里要能表达"在这里换向"（`Dependence/traffic/route_mod.md`、`Basic/traffic/route_train.md`、`Core/traffic/route.md`、`Core/traffic/vehicle.md`、`VehicleElement.md`"线路车跟时刻表"）。
- [ ] **路网自定义是否放置红绿灯**：现在多于两条路的路口全放，要能由路网(地图编辑器)指定哪些路口放（`junction.md`、`ForeverTrafficLightFrameworkComponent.md`）。
- [ ] **载具细节**：①**损毁(通用)**：所有载具都能受伤害——子弹、爆炸(`single_damage`/`area_damage`)和碰撞都扣耐久，耐久见底就坏掉(开不动、冒烟/起火之类的表现)，不按载具种类写死，各车型在载具蓝图/mod 里只填参数；现在子弹、爆炸打不坏载具（`ForeverDamage.md`）。②**油量(通用)**：所有载具都有油量，开车消耗、耗尽开不动，加油的入口另定；不只是飞机。③飞机专有的：起落架收放、襟翼；轮子没刷权重时不随转动画（`PlaneElement.md`）。④HUD：载具自带 HUD 的入口已有（`VehicleElement.md` 的 `hudWidgetClass`），飞机/船/汽车自己的 HUD 还没做，耐久和油量做好后要显示在上面。
- [ ] **司机和乘客坐进车里**：现在上车后人物直接隐藏。自制的载具模型都带内饰和座位定位骨(`seat_driver`、`seat_passenger_N`，公交另有站位 `stand_N`，火车车厢是同名插槽)，还差逻辑：上车后把玩家和市民摆到座位上、播坐姿，开车通勤的市民和线路车的乘客也显示出来（`VehicleElement.md`、`vehicle_sedan.md`）。
- [ ] **火车后面的车厢也能上车**：现在上下车只认车头(触发盒只挂在车头上)，后面拖着的车厢(`VehicleMod::transitCars`)没有触发盒。要让每节车厢都能上车，上车后弹簧臂中心放在玩家上的那节车厢上，跟着那节车厢走（`VehicleElement.md`"多节车厢"、`route.md`）。
- [ ] **市民反击**：市民被攻击时只会逃跑，不会反击；`Player::TakeDamage` 现在没有调用方，有会反击的市民或敌人时再接上（`ForeverWeaponComponent.md`）。
- [ ] **播放视频**：弹出一个 UI 播放视频(播放/暂停/跳过、播完自动关)。脚本用 change(新 ChangeKind) 触发，mod 和脚本也能用 Post 请求(RequestHandle，类型两个词，进 `Core/common/implement.md` 总表)触发和查询状态，做法参照音乐的 `music` change 和 `music track` 请求；视频来源规则同音乐/对话语音(/开头是 UE 资产，否则从 resource_paths 读文件)，播完/被跳过要发事件给脚本（`Core/player/music.md`、`ForeverMusicFrameworkComponent.md`、`Dependence/story/change.md`）。
- [ ] **资源打包**：脚本、mod 图片、对话语音和音乐这些从 `resource_paths` 读的原始文件，现在靠 `pak.bat` 把 `Resource/` 做成 junction 指回开发目录才能读到，正式分发时要 stage 进包（`config.md`、`ForeverVoiceSubsystem.md`）。
- [ ] **夜间室内灯光**：建筑和房间里现在没有任何灯，天黑后室内全靠自动曝光拉亮；街上只有路灯(`ALampElement`)。要让夜里房间开灯：室内用灯光照明，从外面看窗户是亮的；开关按时间走，也可以按房间里有没有人。灯多了很费，实时光源只给玩家附近、已加载楼层的房间(跟楼层近 LOD 一起加载卸载)，远处的楼只用窗户自发光材质（`ForeverSkyFrameworkComponent.md` 的夜间曝光、`ForeverBuildingFrameworkComponent.md`、`Core/map/room.md`、`LampElement.md`）。
- [ ] **天气音效**：雨雪音效、雷声没做，闪电也没有（`ForeverWeatherFrameworkComponent.md`）。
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

- [ ] **机场跑道**：没有专用的起飞/降落跑道，互联线路现在只用前两条跑道（`route_air.md`）。
- [ ] **绿化区资产**：①`green_park` 的长椅、路灯等装饰还没放。②地形上的物件也由绿化区来摆，不给地形 mod 加接口：森林地形上的树、山体地形上的石头等，在绿化区范围内撒、避开路网和地块，远处走 HISM/LOD。现在地形只显示纹理(`TerrainMod::SetMaterial`)，上面没有任何摆放物；绿化 mod 已经能摆树(`AddTreeSingle`/`AddTreeLine`/`AddTreeArea` → Core Vegetation)和自定义模型(`AddDecoration`)（`green_park.md`、`Core/map/vegetation.md`、`ForeverTerrainFrameworkComponent.md`）。
- [ ] **重做水面和水下后处理**：现在效果太差，要整体重做。现状：水面是一整张平的网格配插件材质，波浪恒为0；水下是自写的后处理材质，雾亮度靠固定放大600倍再按昼夜系数压暗来凑，从水下往上看水面靠屏幕空间扰动，水面以上的物体被扭成锯齿状的深色碎块（`Forever/Framework/ForeverWaterFrameworkComponent.md`、`Tools/Internal/WaterMaterial/README.md`、`Forever/Water/WaterWave.md`）。
- [ ] **重做所有树和随风摆动**：行道树、观赏树、作物和草的模型整体重做，风摆效果也重做。现状：模型在 `Tools/Internal/Props`(bpy 建模)，风摆是 `M_Foliage` 材质里按离根高度平方整体摆、每棵树一个相位(`Tools/Internal/Props/import_props.py` 的 `build_foliage_master`，风参数在 MPC：`WindPhase`/`WindStrength`/`WindDirection`)（`ForeverVegetationFrameworkComponent.md`）。
- [ ] **公交车牌**：公交车上没有显示线路的车牌（`Core/traffic/route.md`、`VehicleElement.md`）。

## Bug

- [ ] **玩家开走通勤中的私家车**：组织任务的车被玩家开走有 `OnTaskVehicleTaken` 处理，市民开车通勤没有对应处理，`ApplyEnterVehicle` 只清了车的导航指令（`ForeverTrafficFrameworkComponent.cpp` 的 `ApplyEnterVehicle`、`ForeverPopulaceFrameworkComponent.md`"开车通勤"）。要改成：①主人已在车里(`CommutePhase::Driving`)：现在通勤行程不结束、也没有导航完成回调，主人永久卡在"在途无位置"、从地图消失。改成在载具的下车点(`VehicleMod` 的 `exitOffset`)把他放下来、结束行程，再给 scheduler 发一个"被抢车" event，由 scheduler 脚本决定他步行去公司、抢车还是别的行为。②主人还在走向车(`CommutePhase::WalkToCar`)：现在行程不取消，玩家下车把车丢在别处后，主人到原停车房"上车"，车会从玩家丢下的位置自己开去目的地(相当于瞬移进远处的车)。改成取消这次开车、直接改成走路去目的地，再给 scheduler 发一个"丢车" event。
- [ ] **被打死的人要进行结算**：现在武器致死（`FForeverDamage::DamageCitizen` → `Citizen::TakeDamage` → `Die()`）不结算遗产、不释放工作、不腾房，死者还在领利息/分红/房租；只有自然死亡走 `Demography::Kill`。具体后果(2026-12-12查)：死者的钱冻在账户里，子女拿不到；死者的岗位一直挂着死人，`Society::MatchUnemployed`只往没人占的岗位上分人，所以这个岗位永远补不上(工资倒是不发，`PayWages`查`IsActive`)。**一户的成年人全被打死时**：服务和住宅房租按兜底改由户里的未成年人自己付，未成年补助也直接发给孩子(约50元/天，付不起吃饭+房租)；开局起未成年人不分钱(2026-12-12)，所以孩子从0开始欠债；满18岁搬出时户里没有活着的成年人，安家钱是0(`GiveMoveOutFunds`)。孤儿的生活费怎么办要一起定(欠着等成年工作再还 / 政府加补助 / 别的)。要单独设计（要考虑 `npc_revive` 复活后怎么办），不能直接套自然死亡那套。另外要有死亡动画与尸体清理：现在市民一死 Actor 就被直接 Destroy（`UForeverPopulaceFrameworkComponent::HandleCitizenDeath`），没有倒地，也不留尸体(只有玩家自己死时 `AForeverCharacter` 有布娃娃)；要让死者倒地(死亡动画或布娃娃)、尸体留在原地一段时间，再按时间、离玩家的距离和数量上限清理，读档时尸体怎么处理也要定（`Core/populace/demography.md`、`ForeverDamage.md`、`ForeverPopulaceFrameworkComponent.md`）。
- [ ] **树和灯避开园区建筑行人出入口**：行道树、路灯摆放时不避开园区里建筑的行人出入口（`ForeverVegetationFrameworkComponent.md`、`lamp.md`）。
- [ ] **开车或搭乘时市民状态不显示也不更新**：开车或搭乘载具时，当前操控的市民的状态不显示，也不更新（`UI/PausePanelWidget.md` 的 `StatusText`、`ForeverFrameworkActor.md` 的 `GetControlledCitizen`、`ForeverTrafficFrameworkComponent.md`"上车到下车期间仍算玩家正在操控"）。

## 安全

- [ ] **原生 mod DLL 签名认证**（2026-11-28 讨论定的路线）：原生 DLL 一旦加载就有和游戏进程相同的权限（写满硬盘、读写任意文件、联网），在进程内做导入表扫描或 API hook 都能被绕过，所以靠"签名 + 审核 + 用户知情"兜底，不做沙盒。
  - 自建签名：Ed25519 之类的密钥对签 DLL 的 SHA-256（多个 DLL 和配套文件合成一份 manifest 整体签），公钥编进主程序；签名格式预留 key id，以后能换密钥。不用 Authenticode。先只由官方签（审过源码才签），以后需要再考虑给可信作者发子证书。签名工具放 `Tools/` 下。
  - 校验必须在 `LoadLibrary` 之前（加载时 `DllMain` 就执行了）：两处加载点 [config.cpp:363](Forever_UE/Source/Core/common/config.cpp:363)、[loader.cpp:22](Forever_UE/Source/Core/common/loader.cpp:22)；可以参考 `ProbeModDll` 只读文件不执行代码的做法（[mod.cpp:264](Forever_UE/Source/Dependence/common/mod.cpp:264)）。哈希和加载要针对同一份内容，避免校验完、加载前文件被换（拷到临时目录再加载，或加载期间独占打开）。
  - 未签名的不一律拒绝（mod 作者要开发调试）：首次加载弹窗直白提示"含未认证的原生代码，可访问你电脑上的任何文件"，用户确认后记住哈希，DLL 变了要重新确认；另加开发者模式开关。
  - 吊销：启动时联网拉黑名单（哈希/签名 id），离线用上次缓存；可以晚于签名本身做。
  - 分层原则：`.script`/layout/资产是数据，本身安全，不需要签名；能力尽量往 Change/Event 里补，减少必须写 DLL 的 mod。
- [ ] **mod 作者的 SDK 包**：给仓库外的 mod 作者编译和自测用的包还没有打包脚本。现在所有 mod 都在仓库里，`.vcxproj` 用相对路径直接引用 `Forever_UE/Source/Dependence` 和 `Forever_UE/x64/<Config>`。要做的是一个脚本(如 `sdk.bat`)收集 Dependence 头文件、`Dependence.lib`、`ModTest.exe`、`Basic.dll`/`Empty.dll`(给 `--with` 解析引用)，附一个从 Empty 改的模板 `.vcxproj`(路径相对 SDK 目录)和说明(RuntimeLibrary 必须 `/MD`、三个导出函数)。开放第三方 mod、和签名认证一起做（`ModTest.md`、`Forever_Mod/README.md`）。
