# Source/Test

自动化测试管线。Mod 自测(`Mod/`，`ModTest.exe`：给 mod 作者用，只依赖 Dependence，见 `Mod/ModTest.md`)、Core 无画面管线(`Core/`)和 UE 管线(`UE/`，模块 `ForeverTest`，有 boot/components/streaming/detour/saveload(无渲染)、perform/commute/junction/ride 四个带画面的性能场景、changes，另有手动跑的 skip 和打包管线里的 traffic)。

## 用法
```
Source\Test\run_tests.bat [quick|full] [core|ue|package|all]
```
**测试用自己的 config**(2026-11-30)：`Source/Test/config.json`(Test mod + `test.script` 主线，内容取自教学 mod 接入之前测试全过的那份 config；`dll_paths` 里有 Tutorial 的 dll，因为 `roadnet_small`/`terrain_small` 在它里面，但没启用教学的剧情和其它 mod)。ModTest、CoreTest 和 UE 管线都用它，不读游戏的 `Resource/Config/config.json`(菜单"开始游戏"/"读取配置"会改写那份，比如换成新手教学，开局对话要按空格才能继续，会让 saveload 等套件失败)。UE 管线不再直接打开 `/Game/Levels/World`，而是只带这份 config 的路径一个参数(不带地图)从菜单地图启动：菜单不显示，直接用这份配置开局(和点"开始游戏"同一条路径，含挂载 mod 内容)，不写回文件，见 `Forever/Mod/ForeverModSubsystem.md`"命令行配置文件"。打包管线(2026-12-10 起)也一样：打包出来的 `Forever.exe` 只带这份 config 的路径启动。之前是直接打开 `/Game/Levels/World`、用打包目录里的 config，那样不经过开局流程，**mod 自己的 pak 不会被挂载**，mod 的资产(Mohar 的模型、Test 的载具蓝图)全部加载失败却不会让任何检查变红。这份 config 里是本机绝对路径(CoreTest 的 green/fault 等套件会把 config 派生到输出目录，相对路径会解析错)。
`core` 管线先对 config 里 `dll_paths` 下的全部 mod dll 跑 ModTest(报告在 `<out>/../mod`)，再跑 CoreTest。最后 `summarize.py` 把这次运行目录下所有报告(core、mod、ue*、package)汇总成 `summary.md`：失败项、notes 里的警告和"没覆盖到"、指标漂移(>25% 且超过按单位的绝对门槛；每份报告和比它早、同档位(运行目录里 `run_tests.bat` 写的 `mode.txt`：quick/full)、最近一次有同一份报告的运行比，不需要 baseline 目录)。
单独跑 ModTest：`x64\Release\ModTest.exe <mod.dll|目录>... [--with <dll|目录>] [--config config.json] [--seed N] [--out dir]`，全量(含 `Forever_Mod` 下所有 mod、查重名)用 `x64\Release\ModTest.exe x64\Release ..\Forever_Mod`。
单独跑 CoreTest：`x64\Release\CoreTest.exe Source\Test\config.json --suite random,mods,lint,world,econ,demography,save,perform,route,green,presets,plateau,polit,transit,terrain,unload,fault,dialog,scheduler|all [--seed S|--seeds N] [--size N] [--months N] [--quick|--full] [--out dir]`。
先编译：`MSBuild Source\Framework.sln /p:Configuration=Release /p:Platform=x64`(必须编整个 sln：只编 `Source/Test/Core/Test.vcxproj`(输出仍是 `CoreTest.exe`)不会重编 Core.lib，改了 Core 会测到旧代码)。改了 `Dependence` 要把 `common/mod.h` 的 `FOREVER_DEPENDENCE_VERSION` 加 1，并把 `Forever_Mod` 下 Empty/Test/Wxdj/Yuanshen/Tutorial 也各自重编(`build.bat` 会编)，lint 会检查每个 mod DLL 编进去的版本号和 Dependence 是否一致。UE 代码用 UBT 编 `ForeverEditor Win64 Development`。

## 套件
- random：同种子跨进程所有阶段严格一致、各阶段无未包作用域的随机(逐阶段)、源码里无绕过 GetRandom 的随机源、流状态快照恢复、`ModArgs`/`ExtractSeed` 解析。DLL 导出 BindModHost 由 ModTest 查。其它世界子进程只记一条"生成期间无未包作用域的随机"(它们的 config 可能换了夹具)。
- mods：只查 mod 接进 Core 之后的事——Core 的 `Registry` 认得每个 mod(mod id 全局唯一由 ModTest 查；concept 清单和 Dependence 符号表对不上时 `Registry` 构造就抛异常)、`ResetInstanceCounters` 复位命名计数器、`Config` 对 mod 参数的读写/暂存。**对 mod 本身的测试(UnitTest、漏包随机、名字唯一、字段合法性、依赖声明)在 ModTest 里**，见 `Mod/ModTest.md`。
- lint：`dll_paths` 下每个 mod DLL 的 Dependence 版本号和当前一致(`Config::GetIncompatibleMods()` 为空)，配置的 dll 都存在("至少有一个 dll"由 ModTest 查)。
- terrain：地形覆盖图烘焙(2026-11-24)。`Core/map/terrain`覆盖图的纯函数：覆盖度和=255、对称、直边单调、45°斜线边界模糊后沿对角线波纹≤8(不模糊>100)、mip链、降采样、非法输入、大图耗时。UE侧材质画面只能 PIE 目测。
- green：绿化区(2026-11-20)。纯函数(`polygon`)、直接构造`green_park`测凹多边形圆/连路圆校验丢弃，再用`Tools/MapEditor/samples/demo.roadnet`(一块连路、一块不连路的凹多边形绿化)+`demo.terrain`替换config里的路网/地形生成世界：圆在多边形内且互不重叠、装饰物在多边形内、`LocateGreen`地址往返、房间↔圆的行人路线、地图存档往返字节稳定、市民站在/走向绿化区的存档往返和Core行进到达。demo文件缺失=失败；`make_demo.js`改动后要重新生成。
- unload(2026-11-25)：一局结束后Core有没有泄漏、mod dll能不能卸干净。子进程里对已生成的世界连做3轮"销毁(和UE的`EndPlay`同一个顺序)→查泄漏→`Registry::UnloadMods`→重新加载→再生成"：销毁后没有活着的`Script`(`Script::ClearCache`返回true)、24个Factory里没有活着的mod实例、每个dll都卸载并且确实不在进程里(`GetModuleHandle`)、没有mod id还留着注册、卸载重载后同种子生成的世界指纹和第一次一致、相邻两轮销毁后的私有内存不持续上涨(涨幅小于一个世界的20%)。最后故意留一个取名mod的实例不销毁，查保护：只有它所在的dll被留下、别的照常卸载、实例还能用还能销毁、销毁后再卸一次全部走干净。fault 套件的收尾检查也会销毁世界。泄漏和卸载与种子、地图大小无关，只跑一个种子、256 的地图。
- scheduler(2026-12-16)：日程mod的两个接口，用测试自己注册的假scheduler。保底人数：权重0时恰好N个、都符合条件、以后新增的人和读档后都不变，权重>0时至少N个，要的人太多时全给，全部权重为0的兜底不碰保底的，同种子挑到同样的人；选档：`SelectService`收到的参数和世界一致、被操控的市民不问、全城都选最低/最高档时销量跟着变、越界返回值按Core选的。
- dialog(2026-12-13)：对话和对话历史，不需要世界和mod，在本进程里跑。解析：临时写一份脚本，查Dialog/台词/选项的`record`缺省true、写了false能读到，`Script::FindDialogMilestone`把两段顶层对话都对到它们的milestone、选项里嵌套的不算，台词不写`label`/`voice`时求值为空。搜索：随机建600组前景+2500条背景(小字母表：大小写、全角、中文、半角和全角空格，组可以在后面的组建好以后再补行、选选项)，随机查询、逐字输入的各个前缀(中间退格一次)、加了记录后再查，和暴力子串查找逐条比对(按时间升序、不跨字段)。存档：`Save->Load->Save`逐字节一致，读回来的搜索结果和选中的选项一致。耗时：5万条背景+1万组前景(full 10万+2万)，记建索引时间和1/2/3/5个字查询两栏合计的avg/p99。
- fault：故障注入，逐条验证异常体系的规则(`Dependence/common/error.md`)。父进程里(不需要mod)：三类异常的类别/消息/抛出位置、不是`ExceptionBase`的异常按"当时是不是在mod里"归类、`ErrorScope`的顺序和过期清理、`GuardData`只接数据错误、`MOD_CALL`、`TryParseInt`/`TryParseDouble`和`stoi`/`stod`逐个输入一致、坏config读完是空的不是半份；**异常穿过mod dll边界**(2026-12-14)：测试自带的`FaultMod.dll`(`Test/Core/FaultMod`，输出到所有dll_paths之外的`x64/FaultMod`)只有一个地形mod`terrain_fault`，`DistributeTerrain`就抛`DataException`，用只启用它的config建16×16地图调`InitTerrains`(地形是第一步，后面不跑)，查宿主`catch (const DataException&)`按类型接得住、统一接法归类为数据错误、指名`terrain_fault`、消息完整、抛出位置指向`fault_mod.cpp`、dll能卸掉、卸掉以后报告仍完整，最后还原config。子进程里(一个种子、256的小地图)：测试自带的假小游戏mod(登记在测试自己的工厂里，不经过dll)抛三种异常(标准库异常/`DataException`/`throw 42`)，都能接住、归类正确、指名到这个mod；坏的脚本/layout/表达式是数据错误且报告里带文件；出过这些错之后世界仍能销毁、没有泄漏、mod dll仍能全部卸掉。子进程的config从当前config派生：去掉`script_empty`、启用占位的app/route/station mod；当前主线本身就是`script_empty`时(比如菜单读取了新手教学的config)子进程不要主线，所以换哪个故事的config都能跑。验证不了的：UE层`CoreGuard`的回菜单流程；宿主和mod分配器不同的问题(CoreTest和mod用同一个堆，只有UE里才不同)。
- plateau：非0高度地块(2026-11-23)。`Tools/MapEditor/samples/plateau.roadnet/.terrain`(make_plateau.js生成：抹平出z=3的平台+平台上方框路(节点z=3)+一块居住地块+一条贴合路下山)，config仅换路网/地形mod，其余mod照常自动填充地块。对每个所属地块z≠0的建筑/园区检查：平台格`IsConstruction`但高度不为0、地块z=平台高度、`GetGroundZ()`=地块z、房间导航节点z=`GetFloorWorldZ`、建筑门不低于地坪、园区大门/内部路z=地坪、地块边界路水平且同高。夹具缺失=失败。
- presets：路网预设(2026-11-21)。`Tools/MapEditor/samples/presets.roadnet`(make_presets.js生成：方框路+一块地+4个预设，含子地块里的、一个id不存在的)，config里`zone_residence --skip`：zone只有3个预设的、矩形(Quad中心位置)和编辑器模拟器一致、`--skip`生效、无效id只告警不崩。
- transit：MapEditor"线路"工具手动设计的火车线路(2026-11-23)。`Tools/MapEditor/samples/transit.roadnet`(make_transit.js生成：方框路+一块地+2个火车站预设+n0->n1平地铁轨、n1->n2曲线桥+一个线路环[s0停,n0,n2,s1停])，config里`route_mods`换成只有`route_train --skip`：环规划成1条线2段(停靠站之间)、每段所有片段首尾相接(<1e-3)且接缝朝向突变<25°、n0处右手铁轨出发点偏中轴+0.25而左手铁轨到达点偏-0.25(两轨相距0.5)、桥面升到节点高度、铁轨高度按编辑器导出的`pieces`走(相邻段接缝坡度连续，爬升段中间接缝坡度不为0，2026-12-04)。套件开头还直接测`BuildHatch`：弯曲连接切成约1单位一段的洞、端墙只在首尾，直的(只有高度起伏)保持一个洞。fixture缺失=失败；`make_transit.js`改动后要重新生成并同步`suite_transit.cpp`里的坐标。另有两份(同一个站在环里出现两次，往返各停一次)：`transit_twice`(东西两侧各一条铁轨，铁轨原路掉头)、`transit_hub`(没有铁轨，两个孤立节点夹在站两侧，节点处掉头)：1条线2段、两段都从该站出发回到该站、两次停靠落在不同轨道。第四份 `transit_bus`(2026-11-23，MapEditor"路网路线"手动公交)：方框路上顺时针 4 个站成一个环，config 里 `route_mods` 是 `route_bus --skip`：4 个 `BusStop_L0_S*` 站(没有自动的棋盘格站)、都挂在路上、不压同侧车辆开口，1 条线 4 段、每段连两个不同的站。四份依次各跑一遍子进程。
- route：先检查行人图边全是双向、每个有导航节点的房间都接进了行人图(不在图里的房间作终点永远NO_PATH、作起点会退化成"取离原点最近的节点"凭空算出路线，正反向结果不一致；失败时`Note`列出前12个房间)；随机行人房间→房间、车辆车位→车位的寻路耗时分布(mean/p50/p90/p95/p99/max + 对数直方图)、平均路径点数、失败率(>5%判失败)，样本由世界种子派生可复现。行人路线缓存：同一批起终点冷缓存/同方向再跑/反方向跑三轮耗时，检查命中后结果与冷算逐点相同、反方向是正方向倒过来(端点互换、长度一致、edges首尾相接)且没有新条目和未命中，条目数/字节/每条字节，25游戏小时过期(24h还在、26h被清、刷新过的保留)；车辆寻路不碰行人缓存。
- 内存统计(所有Core套件)：`RecordMemory(label)`(`test_framework.h`)记"memory <label> private"(进程私有内存MB)和"delta"(比上一次记录的增量)。世界套件的子进程自动记每个生成阶段的内存(`stage.<阶段> memory`)、生成后/套件结束后的内存和峰值工作集；mods(单测前后)、world(连通校验后)、econ(每月末，单调增长=泄漏或无上限缓存)、save(一份存档/回环重建后)、perform(寻路/每日tick前后)、route(各缓存状态/车辆寻路前后)各自在关键点记。
- perform：每日 tick 耗时(`daily_tick` p50/p95/max、每千市民)；再按UE跳时间的步法跳15天(`skip15.*`：总耗时、步数、排空轮数、各域耗时，不含UE层)。只记指标。生成各阶段耗时看所有世界子进程都记的 `stage.*`，车位间车辆寻路耗时和失败率在 route 套件。2026-11-29 删掉了 `budgets.json`(阈值是实测的 20~60 倍，超了也只写 Note)和这里重复 route 的寻路抽样。
- world：多种子世界不变量(建筑/房间/车行与步行连通——飞机位不计/人口/账本/股份)；所有 stocked 车位(`ParkingSlotSpec::stocked`，机场飞机位、港口船位)开局都停了车。"有房间就有户"由 demography 查。
- demography：运行时人口推进(Core/populace/demography，2026-11-27)。先用`DemographyConfig`把某一项概率拉到1、其余置0逐个分支检查：自然死亡(变成不活跃、工作空出、遗产给在世配偶且账本仍为0、独居者的房子空出、被操控的市民不死)、怀孕(只有育龄已婚女性、预产期280天后)、出生(住父母共同的家/分居时住母亲家、父母和兄弟姐妹的亲属关系、钱包0、名字唯一)、配对(异性/成年/单身/非近亲/双向配偶/同住一间、旧房空出、被操控的不参与)、成年搬出(18岁生日搬到空房、家人留在原处、已独居的不搬)；生成后和各场景后住户与家互相一致。再用默认参数按WorldStep逐日跑400天：账本每天为0、出生/死亡/结婚都发生、住户一致、没有作用域外随机数；事件日志写到`<out>/demography_logs/demography_seed<S>_<tag>.log`，同种子两遍逐字节一致(第二遍只拿日志比较，不重复导入检查和指标)。econ套件的月报也多一行出生/自然死亡/结婚/搬家。
- polit：政治域(2026-11-21)，长期行为(选举、政策演化、党代会、权力)全靠它验证，PIE只看第一天的党内选举。纯函数/目录检查；带两党的世界推进>=13个月(步长<=1小时覆盖每月1号12:00~15:00的党代会窗口)，模拟党员按月轮换的出席(全到/部分/没人；没有会议室的党线上召开，全体党员都算到场、通知地址为空、照常选出党首)，逐步检查选举时点、政策单次变化幅度<=10%且在[min,max]内、执政期数、执政党不开会、start/end通知成对、党首只能是到场者、权力只属于执政党党员、账本总和恒0；跳时间补发、党员死亡被移出、会议室重叠兜底(最多4次；这个世界里没有任何党拿到会议室时这一项跳过并记一条note)；完整政治日志写到`<out>/polit_logs/polit_seed<S>_<tag>.log`并解析日志交叉验证；同种子两次日志逐字节一致(第二遍只拿日志比较)；没启用党派时政策值始终是默认值(一个种子、256 地图、3 个月)。纯函数检查只在第一遍跑。世界/econ/save/perf套件也带两党跑。
- econ：每月经济报表(`econ_report.*` 的 `Reporter`)写到 `<out>/econ_digests/econ_report_seed<S>.txt`；分红、倒闭重启场景作为检查项。`Tools/EconSim` 已移除。
  用 Core `WorldStep`(与 UE StepWorld 同一份)按日推进，逐日账本守恒，同种子逐日摘要必须一致(第二遍只拿摘要比较)。每天另查物流规则(2026-12-15)：工坊出口某种货时营业的独立仓库都放不下它了，独立仓库自己只在跨月那天出口、每种货不超过上限，有货进口时当天没有工坊把同种货存进独立仓库。
- save：存档幂等、容器序列化/截断/损坏不崩、人口/社会段读回再存、随机流恢复(存档时已有的每条流都先往前抽再恢复；2026-11-29 以前只抽了一条存档后新建的流，恢复什么都不做也能通过)。

多种子/世界在子进程里运行(崩溃只算该种子失败，失败信息带 `--seed`)。green、presets、plateau、transit 的路网/地形来自固定夹具，种子只影响建筑填充，只跑一个种子；transit 四份夹具的检查名带夹具名。

## UE 管线
`UnrealEditor-Cmd Forever.uproject Source/Test/config.json -game -nullrhi -unattended -ForeverTest=boot,perform [-ForeverTestPerfSeconds=N] [-ForeverTestOut=dir]`。`UForeverTestSubsystem` 只在带 `-ForeverTest=` 时创建，等 `AForeverFrameworkActor::IsInitialGenerationDone()`，跑套件，写 `ue_<suite>.json`，以失败数为退出码。模块在 `Forever.uproject`(Developer 类型)和两个 Target(Shipping 不带)里注册。
- boot：Core 各域生成、建筑/市民/车辆计数、无漏包随机(含 UE 层)、各类 Actor 数、内存。账本为0和线路站间检查在 CoreTest world 套件。
- components：每栋建筑一个 BuildingElement、流式市民数有界、方向光为 Movable、UE NavigationSystem 关闭、玩家有 Pawn、各 FrameworkComponent 齐全。mod 界面读脚本变量(`UModWidget::EvaluateNumber/String/Bool`，2026-12-15)：三种变量归属、带运算、变量改了读到新值，不存在的变量/写错的表达式/除以零得默认值。
- streaming(流式收回和渐显渐隐，2026-12-15，无渲染)：飞机空中下人后继续滑翔，又高又在飞的再远也不收回，挪到远处低空才渐隐收回；停着的车刚生成从透明开始、淡完换回原材质，100 米不收回，170 米先渐隐，途中回到 100 米会淡回来，再走远淡完收回；走路的市民淡完交还 Core、目的地不丢；玩家操控的人和车始终完全显示。只查逻辑，画面要看截图。
- detour(市民绕开停着的车，2026-12-15，无渲染)：挑一条 45 米以上的直的地面车道(不是路口连线)，时钟几乎停住，玩家站到车道一头外面，市民从那头往另一头走，依次四种情形。head-on：车从对面沿同一条线开过来，两边都要在 50 秒内到头(不绕的话车一直停着让行、人一直顶着，谁也到不了)；walled：车停在中间、中间的路点正好在车底下，市民选定一侧后就在那侧立一堵墙，必须跳过路点、退回来从另一侧过去；covered：终点在车底下，市民要停在车身侧面等，15 秒后拿走车再走到终点；parking：同 covered 但目的房间有车位，车不拿走，离终点 4 米内就要算到达(2026-12-15)。车用任意一辆没有 Actor 的 "car" 类载具，必须 `Init` 绑上 Core 车，否则 `PushNearbyCharacters` 不生效、人会直接穿过车。
- saveload：SaveToFile → RequestLoad → 等新世界生成完，比对市民/建筑/车辆/组织数、账本为0、日期。
- commute(场景2：上班时间大量市民寻路)：`BeginTimeSkip` 跳到 08:59(岗位脚本的 `leave_home` 计时器在 08:00/09:00/10:00 整点触发，09:00 这一波人最多)，时间流速调到 1(现实 1 秒=游戏 1 分钟)，采样 max(PerfSeconds,20) 秒：09:00 一大批市民同时寻路出门。记帧时间分布、异步寻路队列峰值、同时在路上的人数峰值(`commute.peak_walking_citizens`)、排空耗时、账本为0；检查采样覆盖到 09:00、确实有人在走。2026-11-29 以前是 07:50 出发、流速 60(现实 1 秒=游戏 1 小时)跑到 09:00，实际只采到 1 秒多、而且在 09:00 那一波出门之前就结束了。必须带渲染运行：跳时间要等黑屏渐变 widget 的 Tick，`-nullrhi` 下渐变不会完成，跳时间会一直卡住(超时失败)。
- junction(场景3：室外路口市民过马路，2026-11-29)：接在 commute 后面(只选 junction 也会先跑 commute 的跳时间和出门潮)。市民走路按现实时间走，出门潮之后路上还有很多步行者：用每个在走的市民的剩余路线(`GetRoutePath`)，数沿路线 40m 以内就要过人行横道(`JunctionTraffic::FindCrosswalk`)的人，挑人数最多的路口，把玩家放到它人数最多那条横道的一端(人行道上)，等 5 秒让附近市民 Actor 生成，再采样 max(PerfSeconds,30) 秒。采样期间每 0.2 秒数持有这个路口横道的行人(`JunctionTraffic::GetCrosswalkHolders`)：`junction.crossing_pedestrians`(见过的不同行人)、`peak_on_crosswalks`、`signal_active`；检查真的有人过了马路、没有超过 1 秒的帧。
- skip：等建筑LOD收敛后`BeginTimeSkip`跳`-ForeverTestSkipDays=`天(默认15，同死亡复活)，指标`skip.total_seconds`加上`AForeverFrameworkActor::GetLastTimeSkipMetrics()`的全部分段耗时(见`ForeverFrameworkActor.md`"跳时间耗时统计")。带窗口跑：`UnrealEditor Forever.uproject Source/Test/config.json -game -windowed -ForeverTest=skip -ForeverTestOut=dir`。
- changes：对每种 Change 在主线程上同步 `ApplyChange` 并计时(每种 10 次，first=首次，avg/max=除首次外的平均/最大)，指标 `change.<type>.first_ms/max_ms/avg_ms/real_args`，检查"单个 Change 主线程不超过 100ms"。参数尽量用世界里取到的真实市民/房间/载具；`real_args=0` 的用占位值，走的是"找不到目标"的快速失败路径，耗时只代表入口开销；`real_args=1` 也不保证真正执行了业务(例如目标被拒绝时同样很快)。会改世界状态，建议单独跑(`-ForeverTest=changes`，需要完整世界，带窗口)。全部 54 种 Change 都覆盖(2026-11-29 补上 for_range、add_satiety、spawn_effect、sound_effect、spawn_actor、single_damage、area_damage、destroy_asset、jump_time)。位置类(特效/音效/放 Actor/范围伤害)用玩家旁边的点，spawn_actor 放的火箭弹朝正上方飞走；single_damage 挑一个已经有 Actor、不是玩家的市民；destroy_asset 用不存在的资产名，只测入口。jump_time 只执行一次(往后跳 1 小时)，计的是启动开销，之后等跳时间结束(`change.jump_time.skip_seconds`)再写报告。start_puzzle 用未启用的 id 只测"忽略并打日志"的路径。
- ride(场景4：搭乘火车/飞机)：把玩家放上飞机、火车(线路车的 `AVehicleElement`，搭乘模式，运动学状态)各 PerfSeconds 秒，记帧时间、检查一直在车上、能下车；坐车期间对藏起来的那个市民发走路和瞬移请求，检查他仍算玩家操控、没被挪走、下车后还是他；在最后一辆(火车)上用 change_control 换人，3 秒后检查原来的角色重新显示并且在回家(2026-12-15)；检查每帧(世界 Tick 和相机都更新完之后)载具都正好在 Core 这一帧的时刻表位置上(`ride.<类别>.stale_frames`，必须为 0，不为 0 说明运动学载具的刚体还在模拟(被重力/地面挤动)或比 Framework 先 Tick 读了上一帧的位置，镜头会抖)，另记相机世界速度相邻两帧相差超过 30% 的次数 `camera_jumps`(只记不判)；世界里没有可搭乘的该类载具判失败(2026-11-29 以前只记指标)。需要带渲染。
- lights(车灯，2026-12-12，2026-12-13 改成亮度接口，需要带渲染)：跳到 20:00，时间流速 1(现实 1 秒=游戏 1 分钟；别用 traffic 的 30，几十秒就天亮了)，玩家每 6 秒被放到一辆行驶中的车前方 15 米、面朝它；传送 2 秒后检查每辆 `AVehicleElement` 最近一次传给 `SetLightBrightness` 的亮度(`GetLightBrightness`) = 路灯组件那一刻的亮度 × 在用(`IsInUse`：玩家在开、有司机且没停在车位里、或者是线路车)(连续两帧都对不上才算错，状态刚变的那一帧可能还没跟上)；之后是展示环节：在路上(传送时记下的行驶中车辆位置，往前找 8 米内没有别的车的地方)把每种实现了 `SetLightBrightness` 的 `AVehicleElement` 蓝图各生成一辆，给它一个默认 AI 控制器(有控制器=在用)、空挡停着(不能踩刹车：低速踩刹车是倒挡)，检查亮度是 1，再用专用相机(`ACameraActor`，玩家相机有弹簧臂会被挡)拍 `<out>/lights_<类名>_front/rear.png`；最后对准一辆主程序拼出来的线路车(`IsMeshOnly`，只给网格，灯罩在网格里常亮)拍 `<out>/lights_meshonly_<载具名>.png`(找不到这种车就不拍，指标 `lights.mesh_only_found`=0)。跑 `-ForeverTestLightsSeconds=`(默认 90)秒后跳到次日 10:00，检查亮度都是 0。在 boot/components/changes 之后、其它带时间的套件之前跑，跑完接着跑选了的其它套件。只测通用规则，不认具体车型。
- perform(场景1：开局房间内静息)：开局(07:00)玩家被分到的市民站在自己的房间里，检查玩家确实在房间里；采样期间把时钟流速压到 0.001(10 秒现实=0.6 秒游戏，结束后恢复)，不会有计时器触发、没人出门，只剩渲染和每帧固定开销。等建筑 LOD 收敛后记站立帧时间 avg/p50/p95/p99/max、>33ms/>100ms 帧数、采样结束时在走的人数。2026-11-29 以前不停时钟：默认流速 10 秒就是游戏 100 分钟，会跑进 08:00 的出门潮。`run_tests.bat` 里带窗口跑(和 commute/junction/ride 同一个进程，按这个顺序)，帧时间包含渲染和 GPU；用 `-nullrhi` 单独跑时只剩游戏线程。
- 每份 `ue_<suite>.json` 只写上一份报告之后新增的检查和指标(2026-11-29 以前同一进程里后面的报告带着前面套件的全部结果)。

### 详细性能(各单元耗时)
perform、commute、junction、ride、traffic 采样期间另外按 `stat unit` 的口径逐帧记录(`Test/UE/ForeverPerfRecorder`，挂成引擎的 `IPerformanceDataConsumer`，引擎每帧在 `UEngine::TickPerformanceMonitoring` 里交来 `FFrameData`)。指标前缀分别是 `perf.idle`、`commute`、`junction`、`ride.<plane|train>`、`traffic`：
- `<前缀>.<game|render|rhi|gpu>.avg/p50/p95/p99/max`：游戏线程、渲染线程、RHI 线程、GPU 各自的忙碌时间(ms)。四段可以重叠，不能相加；帧时间约等于其中最大的一段。
- `<前缀>.bound.<单元>`：这个单元是四段里最大的一段(瓶颈)的帧占比(%)；`slow.frames` 是低于 30fps(>33.3ms)的帧数，`slow.bound.<单元>` 是慢帧里各单元当瓶颈的帧数；`hitches` 是引擎判定的卡顿帧数。
- `<前缀>.worst.*`：最慢那一帧的帧时间和各单元耗时、draw call、同步刷异步加载耗时，看最卡的那一下卡在哪。
- `<前缀>.draw_calls.avg/max`、`primitives.avg/max`：RHI 统计的 draw call 和图元数。
- `<前缀>.loading.flush_total/flush_max/sync_loads/async_packages_peak`：采样期间游戏线程同步等异步加载的耗时、同步加载次数、异步加载队列峰值(流式生成 Actor 时首次加载资源会出现在这里)。
- `<前缀>.scene.actors/citizen_actors/vehicle_actors`、`memory.used_physical/peak_used_physical`：采样结束时的场景规模和内存，和耗时对照看。
- `<前缀>.gpu.available`：GPU 时间有没有测到(`-nullrhi` 下渲染相关的值全是 0)。检查项只有"收到了引擎的逐帧数据"，各单元耗时只记指标不判失败。UE 的报告和 core 一起由 `summarize.py` 汇总、和上一次跑过同一份报告的运行比漂移。

## 打包测试
`run_tests.bat <档> package`(`full all` 会自动带上)：跑 `pak.bat`(BuildCookRun：编译+烘焙+暂存+pak，日志 `<run>\package\pak.log`)，检查 `Saved\Archive\Windows\Forever.exe` 和 `Forever-Windows.pak` 存在，再用打包出来的 `Forever.exe <测试config路径> -nullrhi -ForeverTest=boot,components` 无渲染跑一遍(走正常开局流程，会挂载 mod 的 pak；mod 的 pak 由各 mod 自己的 `pak.bat` 打，这个脚本不管，mod 内容改过要先自己重打)，最后带窗口跑 `traffic` 180 秒，退出码 = 失败数。很慢(烘焙)，所以 quick 档 `all` 不跑。注意：打包目标是非编辑器的 Game，编辑器专用头文件/API(如 `StaticMeshCompiler.h`)必须包在 `#if WITH_EDITOR` 里，否则只有打包才会暴露编译错误。

## traffic 套件(UE，带窗口)
`-ForeverTest=traffic [-ForeverTestTrafficSeconds=N]`(采样段在 trace 里标成区域 "ForeverTest traffic"：加 `-trace=cpu,frame,region -statnamedevents -tracefile=<文件>` 跑，再用 `UnrealInsights.exe -OpenTraceFile=<文件> -NoUI -AutoQuit -ExecOnAnalysisCompleteCmd="TimingInsights.ExportTimerStatistics <csv> -threads=GameThread -region=*traffic*"` 导出这段的各计时器耗时)：跳到早高峰后时间 30 倍速，玩家(步行)每 6 秒被传到一辆行驶中的车旁边，反复触发载具 Actor 的流式生成/销毁和 Chaos 物理，记帧时间、传送次数、场上载具 Actor 峰值。进程崩了由外层按退出码判失败。它复现并帮助修掉了两个问题：打包版 Chaos 悬挂崩溃(交通组件改到 `TG_PostPhysics` tick)、掉头(180°折返)让 `BuildPath` 圆角算出几百亿 uu 的点而卡死(`d` 夹紧)。world 套件另有 `CheckVehicleEdgeGeometry` / `CheckRouteLegGeometry` 检查车行边和线路站间规划点有限且连续(UE boot 原来有一份逐行相同的线路检查，2026-11-29 删了)。

## 已知发现
- 已修：存档校验 `Config::FindMissingScripts` 原来只看 resource_paths，story_scripts 里的脚本(如 Test mod 的 test.script)不在其中时存档读不回("missing script: test")；现在 story_scripts 里存在的脚本也算。UE saveload 套件已全过(读档 19.6s，存档 42MB)。
- 已修：`CitizenElement::ComputeRoomLandingSpot` 的落脚点抖动用了没包作用域的 GetRandom，现在包进 `ue.citizen_landing` 域。
- 注意：Core 是静态库，ForeverTest 模块链接的是自己那份 Core 静态状态(Config/RandomRegistry 等)，读 Forever 模块里的状态必须走 Forever 导出的函数(如 `AForeverFrameworkActor::GetUnscopedRandomDraws`)。
- 已修(测试侧)：机场的飞机位(category=plane)不接车行路网，world 套件只统计接受 car 的车位；原先“第一个车位恰是机场位”还会让参照点本身孤立，造成 quick 档 seed 13 的大面积假失败。
- 已修：full 档 seed 14 的车库单向——挂车库入口的小路一端是死胡同(没接任何路)，`ResolvePathEndAnchors` 给该端留下两个互不相连的孤立锚点，到达侧车道无出边、离开侧车道无入边。`Map::ConnectPathRoad` 现在在死端把到达侧接到离开侧(掉头)。full 档 4 个 seed 停车位全部双向连通。
- 已修：UE 带渲染空闲卡顿(最长约 1.05s)是首次用到楼梯/墙网格时游戏线程同步加载+等静态网格编译；`UForeverBuildingFrameworkComponent::PrewarmMeshes` 在生成完成时一次性加载并 FinishCompilation，空闲最大帧降到约 46ms，0 帧超 100ms。
- 观察：commute 的跳时间(傍晚→次日 07:50)真实耗时 150~300+ 秒：时间步进每步 1 游戏小时、单步里要排空 leave_work 等计时器(单个动作 10~17ms)，不能再切片，所以单帧很长；测试超时放宽到 900s，并记 `commute.skip_seconds`。
- 已修：`Traffic::BeginCommute`/任务分配里的 `PickFreeSlot` 由 UE 层运行时直接调用，没有随机作用域(每次通勤会算一次漏包抽取)，现在在函数里自己包 `core.traffic`。
- 顶层 `seed` 只决定 Core 各域，mod 流需要 `--seed` 才固定；测试自动给每个 mod 条目注入派生种子。
- `Traffic::Init` 必须在 `Checkin` 之前(UE 同序)。
- 测试世界多一个 `game_start` 阶段(在 `story` 之后)：只给组织脚本和市民 Scheduler 脚本发 game_start，Change 求 condition、展开 for_range 后交给 Core 各域执行(UE 专属的跳过)，私家车/货车由这里的 `grant_vehicle` 分配。

- 发现：搭乘飞机 15 秒内最长帧约 667ms、p99 约 280ms(火车最长 121ms)，疑似登机/远景流式加载卡顿，未查。

- 发现(changes)：首轮实测 enter_vehicle 102ms(生成并附身载具)、create_timer 约 50ms、remove_timer 约 49ms、global_message 约 42ms，是主线程耗时最长的几个，其余都在 10ms 以内。create_timer/remove_timer 单次 50ms 这么大值得查；`leave_work` 等计时器每次执行 10~17ms 与此一致。
- 已修：脚本 `start_puzzle` 指向未注册/未启用的 puzzle id 原来会因 `Puzzle::Puzzle` 抛未捕获的异常(现在归为 DataException)崩游戏；现在 `UPuzzleWidget::StartPuzzle` 先创建新的这局并捕获，失败就打 Warning 日志并忽略(正在进行的上一局保留)。changes 套件用未启用的 id 覆盖这条路径(首次约 30ms，是首个 C++ 异常的开销)。

## 字段检查(ModTest，`Mod/mod_checks.cpp`)
车辆(尺寸/载客量/蓝图)、武器(伤害/弹匣/射程，不开火的工具跳过)、产品(价格 retail>import>export>0、原料数量)、仓储(容量/能存能取/需求值)、制造(目标批数)、岗位(脚本 mod 已注册)、建筑(国有概率、脚本/车站 mod 已注册、电梯楼层范围)、站点(类型/端口，公交站贴路无端口)、房间(容量/租金/引用的 mod 已注册)、调度、资产(重量体积/武器类型/引用已注册)、地形(SetupTexture 后声明了材质或地图色)。占位模板按提供它的 dll(`Empty.dll`)识别，个别检查对它放宽。其余 concept 靠 UnitTest 与 world 套件覆盖。

## 引用和依赖(ModTest)
ModTest 把各 concept 字段里写到的别的 mod 的 id(脚本、房间/组件、站点、仓库/工坊、武器/产品/弹药、载具、岗位、内部建筑、配方)收集起来，核对每个都有 dll 提供；对每个 dll 的依赖声明查"被依赖的 id 存在"和"不成环"。不查依赖声明是否完整(引用方向不等于依赖方向，谁依赖谁按语义由作者写)。范围见 `Mod/ModTest.md`。
