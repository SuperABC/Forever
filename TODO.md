# 待办

全项目还没做的事都记在这里，代码文档里不再写待办(见 `CONVENTIONS.md` 第 1 节)。2026-11-26 从各代码文档原来的"待办"小节、代码里的 TODO 注释和原 `REVIEW.md` 汇总整理；截至这一天做过的功能都已经验证过。

- 每条后面的括号是相关的代码文档，现状和设计去那里看。
- 做完一条就删一条；新的待办直接加在对应的节里。

---

## 功能

- [ ] **市民需求可定制化**：每日需求的服务类型现在写死在 Core 里（`kMealServiceType="food"`、`kVideoServiceType="video"`，视频需求的财富阈值 `kVideoWealthLow/High` 是 2000 元/5000 元，位置 [economy.cpp:34-38](Forever_UE/Source/Core/society/economy.cpp:34)、284、311-313）。"市民需要什么服务、需要多少"应该由餐厅、视频公司这类 mod 声明，比如让 `SchedulerMod` 或一个新的需求声明接口返回"(服务类型, 份数, 预算规则)"列表，Core 只做撮合；现在换一套组织 mod 后仍然只会产生这两种需求。
- [ ] **载具分配可定制化**：`AssignVehicles` 写死成年市民 20% 概率分一辆 `"car"`、组织随机 1-5 次分 `"truck"`（[traffic.cpp:567-568](Forever_UE/Source/Core/traffic/traffic.cpp:567)、587-588），这是 Core 里仅剩的两个载具种类名。应该由 mod 声明"谁拥有哪类车、概率多少"（比如 `OrganizationMod`/`SchedulerMod` 上的字段，或车辆 mod 注册时带"适用所有者"），Core 只负责找车位和建资产。顺带：这里的成年年龄用的是自己的 `kAdultAge = 18`（35 行），经济和选举用的是可调政策 `GovernmentPolicy::adultAge`，两处会不一致。
- [ ] **动态属性应用到所有市民**（`Core/populace/citizen.md`）
  - 现在只有被玩家操控过的市民才有饱食度、瞌睡值；瞌睡值更窄，只有正在操控的那个才扣。别的市民不会饿、不会困。
  - 市民"吃饭"现在只是经济系统每天按户扣钱，和饱食度互不相关；"睡着"只是一个标记，没有动作，不影响日程和对话。
  - 要做的是：全体市民都有这两项，由他们自己的日程去吃饭、睡觉来恢复。届时要重新考虑每帧给几千人算一遍的开销（现在的做法就是为了躲开它），以及它们和经济需求、日程的关系。
  - 一并考虑：瞌睡值掉到 0 的强制睡觉触发跳时间时，不检查是否正在对话。
- [ ] **市民房间内行为**：市民在房间里没有任何活动，没有工作或日程的市民就站在分配到的房间里不动（`citizen.md`、`populace.md`、`CitizenElement.md`）。
- [ ] **被打死的人要进行结算**：现在武器致死（`FForeverDamage::DamageCitizen` → `Citizen::TakeDamage` → `Die()`）不结算遗产、不释放工作、不腾房，死者还在领利息/分红/房租；只有自然死亡走 `Demography::Kill`。要单独设计（要考虑 `npc_revive` 复活后怎么办），不能直接套自然死亡那套（`Core/populace/demography.md`、`ForeverDamage.md`）。
- [ ] **市民头像、身体随年龄更新**：新生儿和孩子还是成人的身体网格，头像落到最小那一档（3~5 岁）；Actor 存在期间年龄变了头像也不换（`Core/populace/demography.md`）。
- [ ] **市民动态上学**：新出生的孩子不会上学（入学只在开局 `GenerateEducations` 分配），长大成年后也不会有同学关系（`Core/populace/demography.md`）。
- [ ] **夫妻分居与团聚**：开局就分居的夫妻（约 10%）一直分居，不会自动团聚；运行时也没有离异、分居、婚外情（`Core/populace/demography.md`）。
- [ ] **武器状态与市民绑定**：现在身上的武器、弹匣余量、激活的是哪把都记在全局唯一的 `Player` 身上，不属于某个市民，切换操控别的市民后用的还是同一套。要改成每个市民各有一份，切换操控时跟着换（`ForeverWeaponComponent.md`、`ForeverCharacter.md`）。
- [ ] **在医院复活和在警局释放**：现在还没有医院，死亡后"继续游戏"跳 15 天，在随机一个路口（人行道转角，`Map::PickJunctionRespawn`）复活。有医院以后改成：城里没有医院就不能复活（结算界面只剩退出游戏），有医院就在医院门口复活。被捕以后同理在警局门口释放（通缉、警察还没做）（`ForeverDeathFrameworkComponent.md`）。
- [ ] **玩家受伤、康复、生病、痊愈**：要有对应的 event 和 change（2026-11-28 把从没实现过的 `player_injured`/`player_cured`/`player_ill`/`player_recover` 删了，做这个功能时重新设计）（`event.md`、`change.md`）。
- [ ] **房屋与车辆的交易**：买卖、过户名下的房产和车辆，以及对应的 event 和 change（原来没实现的 `give_estate`/`remove_estate`/`give_vehicle`/`remove_vehicle` 已删）（`Core/player/asset.md`、`change.md`）。
- [ ] **转账**：个人、组织、政府之间互相转账的 event 和 change（原来没实现的 `bank_transaction` change 和 `transaction_result` 事件已删）（`Core/society/ledger.md`、`event.md`、`change.md`）。
- [ ] **mod 在自己的 UE plugin 里提供 UI 蓝图**（2026-11-28 讨论）：mod plugin 已能挂载，WBP 作为普通资产也能放进去，但主程序没有入口显示它，蓝图也碰不到游戏数据——现在所有界面都是 `ForeverPlayerController` 上写死的 `TSubclassOf`，mod 做界面只能走小游戏/手机 app 的 Dependence `canvas` 自绘。要做的：
  - `open_widget`(path)/`close_widget` 两个 Change，UE 层按路径 `LoadClass<UUserWidget>`（同 `spawn_actor`/`spawn_effect` 的路径加载）显示到屏幕，统一切换输入模式/鼠标/焦点；打开它的脚本是这个 widget 的所有者。
  - 主程序里的 C++ 父类（如 `UModWidget`）暴露给蓝图：读写所有者脚本变量、给所有者脚本发事件（新增如 `widget_message` 事件带字段）、关闭自己。游戏逻辑仍全在脚本里，蓝图只管显示和收集输入，不直接改 Core 状态。
  - 迷你工程挂 Forever 模块才能建父类在主程序里的蓝图，步骤同载具蓝图（`Forever_Mod/README.md`）。打包版 pak 挂载这条路径还没实测过。

## 资产

## Bug

## 安全

- [ ] **原生 mod DLL 签名认证**（2026-11-28 讨论定的路线）：原生 DLL 一旦加载就有和游戏进程相同的权限（写满硬盘、读写任意文件、联网），在进程内做导入表扫描或 API hook 都能被绕过，所以靠"签名 + 审核 + 用户知情"兜底，不做沙盒。
  - 自建签名：Ed25519 之类的密钥对签 DLL 的 SHA-256（多个 DLL 和配套文件合成一份 manifest 整体签），公钥编进主程序；签名格式预留 key id，以后能换密钥。不用 Authenticode。先只由官方签（审过源码才签），以后需要再考虑给可信作者发子证书。签名工具放 `Tools/` 下。
  - 校验必须在 `LoadLibrary` 之前（加载时 `DllMain` 就执行了）：两处加载点 [config.cpp:363](Forever_UE/Source/Core/common/config.cpp:363)、[loader.cpp:22](Forever_UE/Source/Core/common/loader.cpp:22)；可以参考 `ProbeModDll` 只读文件不执行代码的做法（[mod.cpp:264](Forever_UE/Source/Dependence/common/mod.cpp:264)）。哈希和加载要针对同一份内容，避免校验完、加载前文件被换（拷到临时目录再加载，或加载期间独占打开）。
  - 未签名的不一律拒绝（mod 作者要开发调试）：首次加载弹窗直白提示"含未认证的原生代码，可访问你电脑上的任何文件"，用户确认后记住哈希，DLL 变了要重新确认；另加开发者模式开关。
  - 吊销：启动时联网拉黑名单（哈希/签名 id），离线用上次缓存；可以晚于签名本身做。
  - 分层原则：`.script`/layout/资产是数据，本身安全，不需要签名；能力尽量往 Change/Event 里补，减少必须写 DLL 的 mod。
- [ ] **不可信代码 mod 走 WASM 沙盒**（远期，签名之后再议）：进程内嵌 WASM 运行时，只导出宿主给的接口，同时能用 fuel/epoch 中断死循环、限制线性内存。需要宿主侧代理类把 `XxxMod` 虚调用转到 wasm 导出并序列化参数，热路径（Scheduler、交通）有开销，所以先从接口窄、调用少的 concept（puzzle、app）开始，已有 `Tools/ModWeb` 的 Emscripten 编译可以借鉴。

---

以下是整理前的原分节，正在逐条归进上面三类。每条前面的 `#编号`（#1～#92，按原顺序连续编）只是整理期间称呼用的，挪走的条目编号不复用。

## 一、架构

### 剧情脚本

- [ ] #17 **嵌套 Option 里的 Change 本体没有回收机制**（`change.md`、`dialog.md`）。
- [ ] #18 **分支选项的嵌套内容不能引用 `local.` 变量**；暂无脚本用到（`ForeverStoryFrameworkComponent.md`）。
- [ ] #19 多剧情共享同一份里程碑缓存时的命名冲突机制，真需要时再加（`script.md`）。
- [ ] #20 表达式语法等剧情作者反馈缺什么再扩展（`expression.md`）。
- [ ] #21 `implement` 的请求/响应 JSON 字段命名没有统一约定；`society`/`story`/`traffic` 三个域指针只存不用（`Core/common/implement.md`）。

---

## 二、功能缺口

### 地图与建筑

- [ ] #22 **电梯**：开关门动画、载客的市民调度没做（`Core/map/building.md`）。
- [ ] #23 **门**：没有真正的玩家门禁判定（`CanPass` 的玩家分支恒按 Open）；市民寻路不按门禁、不按门的开合绕路（`door.md`、`DoorComponent.md`）。门的骨骼网格大多数建筑共用同一对测试资产，之后按尺寸和用途分（`DoorComponent.md`）。
- [ ] #24 **窗户 mesh**：窗户资产有问题已删掉显示，现在门窗只是几何缺口（`building.md`、`ForeverBuildingFrameworkComponent.md`）。
- [ ] #25 **外墙/内墙材质区分**：现在统一一份 `wallMaterial`（同上两处）。
- [ ] #26 **园区**：内部剩余空间不会自动再分配建筑（现在是 mod 显式指定的固定列表）；建筑自己的出入口逻辑（`ConnectZoneAccessPoint` 只服务园区）（`zone.md`、`zone_mod.md`）。
- [ ] #27 **园区围墙**：长度铺不满一节时的退化兜底渲染（`zone_mod.md`、`ForeverZoneFrameworkComponent.md`、[ForeverZoneFrameworkComponent.cpp:332](Forever_UE/Source/Forever/Framework/ForeverZoneFrameworkComponent.cpp:332)）；园区内部道路没有模型（`ForeverZoneFrameworkComponent.md`）。
- [ ] #28 **路灯**：园区/建筑宿主的 `LayoutLamps`；灯多时按距离流式生成、回收 Actor，遍历改空间网格；昼夜亮度渐变、天气联动；近处真实光源数量上限（`lamp.md`、`ForeverLampFrameworkComponent.md`、`LampElement.md`）。
- [ ] #29 **绿化**：地面不单独铺材质、没有地形压平（`green.md`）；`green_park` 的长椅、路灯等装饰还没放（`green_park.md`）。
- [ ] #30 **桥墩**：先建的线路/路网不为后建的让位；桥下不判建筑，桥墩可能落在地块上（`pier.md`）。
- [ ] #31 **路网**：`roadnet_checkboard` 和 `roadnet_jing` 重复的建路/行道树逻辑没抽成共享代码（`roadnet_checkboard.md`）；`jing` 若要全程跟随真实地形，放射臂非山体采样点的 Z 要换成真实高度（`roadnet_jing.md`）。
- [ ] #32 **行道树**：没有避开建筑出入口；运行时增删只有组件接口，没有接到脚本指令（`ForeverVegetationFrameworkComponent.md`）。
- [ ] #33 **地形**：`clipGridCell` 只支持矩形 hatch；没做抗平铺（`ForeverTerrainFrameworkComponent.md`）。
- [ ] #34 **元神 mod 的楼内模板**没有行人/车行导航块，居民走不进楼（`Forever_Mod/Yuanshen/.../building_yuanshen.md`）。
- [ ] #35 **建筑 LOD 按 mod 配置**：切换距离和每帧队列上限现在是组件级固定值，不能按 mod 配置；距离只看水平距离（`ForeverBuildingFrameworkComponent.md`）。
- [ ] #36 **工坊产量分摊**：`StartProduce()` 的 `overallRatio` 按整个工坊统一限制，多个产线争同一种紧缺原料时需要重新设计（`manufacture.md`）。

### 交通

- [ ] #37 **火车**：轨道与轨道、轨道与机场天空线的交叉不处理；隧道内没有专用轨道资产（`route_train.md`、`route_mod.md`、`ForeverTrafficFrameworkComponent.md`）。
- [ ] #38 **机场**：互联线路只用前两条跑道，没有专用起飞/降落跑道（`route_air.md`）。
- [ ] #39 **公交**：井字路网没有 4 车道大路，所以没有公交（`route_bus.md`）。
- [ ] #40 **线路**：寻路图没有动态加线路的入口，路网线路不支持路网动态变化（`route.md`）。
- [ ] #41 **站点挂载方式**只有"挂建筑"和"贴路"两种（`station_mod.md`）。
- [ ] #42 **线路车不能驾驶**（`VehicleMod::drivable` 预留）（`TransitVehicleElement.md`）。
- [ ] #43 **车辆控制器**：起步朝向和首段路径差很大时靠打满方向盘宽转弯，可能蹭墙；不处理倒车掉头；不做避障（`VehicleCommandController.md`）。
- [ ] #44 **红绿灯**：行人只在横穿的那条路红灯时过横道，但没有单独的行人灯模型；哪些路口放灯不能在地图编辑器里配置（现在多于两条路的路口全放）；灯位按行道树对齐，但比例 0.25 是从 Basic 路网 mod 的 `TREE_SIDEWALK_RATIO` 抄到 UE 里写死的（Core/UE 本不该知道 mod 的摆放规则，应改成路网 mod 提供灯位或比例），不能调；绿15秒/黄3秒写死在 `junction.h`（`junction.md`、`ForeverTrafficLightFrameworkComponent.md`）。
- [ ] #45 **园区车行门**按玩家距离加载，不按车辆的流式距离，车在范围外撞门时门可能还没生成（`ForeverDoorFrameworkComponent.md`）。
- [ ] #46 **飞机**：起落架收放、襟翼、油量、碰撞损毁没做；轮子没刷权重时不随转动画（`PlaneElement.md`）。

### 物品、武器、战斗

- [ ] #47 **烟雾弹落地效果**没做（`asset_smoke_grenade.md`、`ForeverThrowableComponent.md`）。
- [ ] #48 **房间物品的选项按归属房间算**：固定物品（床）的 `game_start` 推迟到玩家第一次进它所在的房间才发，房间物品的脚本不能指望开局就跑；可移动物品是按"出了房间触发盒"判断离开房间的，盒子四周比墙缩了10cm，贴墙不到10cm的物品也会被当成出了房间（`ForeverAssetFrameworkComponent.md`）。
- [ ] #49 **物品网格**：除手雷、烟雾弹、汉堡外，其余物品掉在地上仍是 Cube 占位，等美术资产到了在各自的 `AssetMod` 里填 `meshPath`（`ForeverAssetFrameworkComponent.md`）。
- [ ] #50 **伤害**：攻击者那边没有"造成伤害"事件；载具不受伤害；`area_damage` 只测中心到中心一条线的遮挡，没有部分遮挡比例，也没有 `ignore` 字段（手雷会炸到自己）；爆炸没有冲击力（`ForeverDamage.md`、`asset_grenade.md`、`ForeverRocketProjectile.md`）。
- [ ] #51 **火箭弹**弹道沿镜头方向、从枪口出发，没有向瞄准点修正（`ForeverRocketProjectile.md`、`weapon_rpg.md`）。
- [ ] #52 **通缉、警察、反抗小游戏**：需要先补"任意事件广播给剧情脚本"的通用机制（`ForeverWeaponComponent.md`）。
- [ ] #53 **`Player::TakeDamage` 没有调用方**，等有会反击的市民或敌人再接（`ForeverWeaponComponent.md`）。
- [ ] #54 **准心**：换成贴图资产，并按武器的 `baseSpread` 动态张开（`ForeverHUD.md`、`ForeverWeaponComponent.md`）。
- [ ] #55 **爆炸特效**：焦痕贴花、爆炸音效没做；火球加噪声湍流、烟加柔边贴图（`ForeverExplosionEffect.md`）。
- [ ] #56 **投掷列表**：只能鼠标点选，没有键盘/手柄选择；显示的是资产 id，没有中文名（`ForeverThrowableComponent.md`、`ThrowListWidget.md`）。

### 五行斗诀（Wxdj）

- [ ] #57 **UE 的 PvE 入口没接**：给玩家/敌人传特性列表、`SetCritBase`、敌人 `SetNoAccumulate(true)`；`ai.cpp` 按权重维数加载 PvE 权重并调用 PvE 特征。PvE 训练侧暂时移除了，之后重做；接入需要另行批准（`battle.md`、`puzzle_wxdj.md`）。
- [ ] #58 **重训**：规则或系数改动后按"从零重训"流程重训 PvP 模型并重新导出；AI 目前看不到玩家的五行属性（`battle.md`）。
- [ ] #59 **强度评估**：火之高兴、安如磐石、天动万象三个家族的第 20 式（`battle.md`）。
- [ ] #60 **剧情按胜负分支**：`Wxdj.script` 还没有按 `puzzle_result` 的胜负分支（`puzzle_wxdj.md`）。
- [ ] #61 玩家只有 `xiaohua.txt` 一套招式，没有随剧情成长或换招式表；战报面板不能滚轮回看（`puzzle_wxdj.md`）。

### 界面与输入

- [ ] #62 **游戏内改键并持久化**；Move/Look 的模拟量组合按键配置化（`ForeverKeyBindingSubsystem.md`）。
- [ ] #63 **对话语音**：没有语音音量设置（声音分组是 `SOUNDGROUP_Voice`，但没有界面）；后台对话的语音一律 2D，不按说话人位置播 3D；文件语音只支持 16 位 PCM 的 WAV、单/双声道 OGG 和 MP3（`ForeverVoiceSubsystem.md`）。
- [ ] #64 **音乐**：没有全局/分轨音量设置；歌曲只读文件名，没有歌手/专辑信息和封面图；文件音乐整首解码进内存（一首约 35MB，缓存上限 128MB），很长的音频要改成流式解码（`Core/player/music.md`、`ForeverMusicFrameworkComponent.md`、`app_music.md`）。
- [ ] #65 **正式发行包里的原始文件**：脚本、mod 图片、对话语音和音乐（`.wav`/`.ogg`/`.mp3`）这些从 `resource_paths` 读的原始文件，现在靠 `pak.bat` 把 `Resource/` 做成 junction 指回开发目录才能读到，真正分发时要把它们 stage 进包（`config.md`、`ForeverVoiceSubsystem.md`）。
- [ ] #66 **识别模式**：更多信息行（年龄、职业等）；白天曝光材质（`ForeverIdentifyComponent.md`）。
- [ ] #67 **天空**：没有月光和星空（`ForeverSkyFrameworkComponent.md`）。
- [ ] #68 **天气**：雨雪音效、闪电、雷声没做（`ForeverWeatherFrameworkComponent.md`）。
- [ ] #69 对话框加防误触的最短展示时长；mod 参数对话框美化（`SectionSpeakingWidget.md`、`ModArgsDialogWidget.md`）。
- [ ] #70 `ForeverRoomFrameworkComponent` 现在没有逻辑，按需求落地时再收进来（`ForeverRoomFrameworkComponent.md`）。
- [ ] #71 **其余concept的`GetDisplay`还没用起来**（用户 2026-11-28 要求记下）：23个Mod基类都加了`virtual const char* GetDisplay()`(默认返回`GetName()`)，目前只有党派重写并被Core使用(短信/党首事件的`$$local.party_name`)。其余concept(建筑、房间、组织、岗位、资产、载具、App、小游戏等)的mod都还没重写，Core/UE里给玩家显示名字的地方也还在用`GetName()`或id，以后逐个改成`GetDisplay()`（`Dependence/README.md`）。

---

## 三、占位内容

这些是先放进去跑通用的测试值，不是最终设计。

- [ ] #72 **产业数值**：三个工坊每天的目标批数远小于全城日需求，缺口靠进口补；三种产品的批大小/用量/价格、五个仓库的容量也都是占位值（`Basic/industry/*.md`、`Core/industry/industry.md`）。
- [ ] #73 **Mohar 建筑的二楼模板**：`fu2` 目前和一楼 `fg1` 内容一样，等二楼房间范围对上模型再改（`Basic/map/building_*.md`，共 15 个建筑）。
- [ ] #74 **商店仓库里的 10 个汉堡**是物品流式加载和捡起的测试内容，和仓库库存数字无关，捡走不扣库存、不付钱（`room_warehouse.md`）。

---

## 四、已知限制

不打算马上改，记在这里免得被当成遗漏。

- #75 读档失败时已经建出来的部分对象没有释放；读档失败本来就会退回重新生成世界（`map.md`）。
- #76 `Map::InitTerrains` 依赖 `Config::ReadConfig` 先跑过，这个顺序只是约定，代码里没有强制（`map.md`）。
- #77 跳时间"按小时步进 + 午夜对齐"的步进器在 UE 层，测试里有一份等价实现，两处要保持一致（`step.md`）。
- #78 同一个 Release 版 dll 在两个 `dll_paths` 目录里都有时，注册顺序决定用哪份；建议只保留一份构建产物（`config.md`）。
- #79 mod 的 UE 内容（pak、Content 目录）挂载后不卸载：去掉一个带内容的 mod，pak 仍被占用到退出程序（`ForeverModSubsystem.md`）。
- #80 `IsModLocked` 每次调用都重算整个依赖闭包，蓝图逐行调用、行数多时可以缓存（`ForeverConfigBridgeSubsystem.md`）。
- #81 市民寻路不感知家具，靠布局器保证房间中央和门前留空；房间分区之间没有隔墙（`room.md`）。
- #82 路口 mesh 没有圆角/斜切，开口挖掉整条路宽；小路是不跟随地形的直线（`ForeverRoadnetFrameworkComponent.md`）。
- #83 `ACitizenElement` 构造函数里的 `bRunPhysicsWithNoController=true` 可能是遗留，涉及行为风险没改（`CitizenElement.md`）。
- #84 `World.umap` 里一旦手动放了真实的 `AForeverFrameworkActor`，就要删掉 `ForeverPlayerGameMode` 里的动态兜底生成（`ForeverFrameworkActor.md`、`ForeverPlayerGameMode.md`）。
- #85 Factory 没有"探测阶段/正式生效阶段"两段式注册的隔离（`Dependence/README.md`）。
- #86 短信（2026-11-28）：玩家不能主动发短信，手机也没有文字输入，只能回复脚本给的选项；全城短信总数上限 2000 条，超出删最旧的，不区分有没有待回复；新短信只有左上角文字提示和桌面角标，没有提示音和弹窗（`Core/player/sms.md`、`sms.md`）。

---

## 五、测试与工具

- [ ] #87 **ModTest 的 SDK**：给 mod 作者的包（Dependence 头文件、`Dependence.lib`、`ModTest.exe`、`Basic.dll`/`Empty.dll`）还没有打包脚本（`ModTest.md`）。
- [ ] #88 **ModTest 查不到的**：写在 mod 代码判断条件里的 id（比如组织里的 `if (roomType == "room_shop")`）；依赖声明是否完整（`ModTest.md`）。
- [ ] #89 **逐 concept 的深度单元测试**，替换通用宏（`mod.md`）。
- [ ] #90 **无头测试**：车辆流式压测、带画面的 GPU 采样。
- [ ] #91 **字段检查**：组织、路线、路网、地块、脚本、名字、组件、应用、谜题没有可校验的静态字段，靠 UnitTest 和 world 套件覆盖（`Test/README.md`）。
- [ ] #92 **异常穿过 mod dll 边界**这一段没有自动化覆盖（`puzzle_fault` 已删）（`CONVENTIONS.md` 第 14 节、`Test/README.md`）。
