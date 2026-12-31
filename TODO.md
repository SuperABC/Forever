# 待办

全项目还没做的事都记在这里，代码文档里不再写待办(见 `AGENTS.md` 第 1 节)。2026-11-26 从各代码文档原来的"待办"小节、代码里的 TODO 注释和原 `REVIEW.md` 汇总整理；截至这一天做过的功能都已经验证过。2026-12-23 做了一次全项目 review(精读 Dependence/Core/Forever/Basic)，结果并进了下面各节：Bug、设计、感知特定 mod 的地方、内容搬到 mod 的阻碍、文档和代码不一致是这次新加的，原来的"功能"一节已经拆掉、条目按性质并进了其他各节，玩法一节末尾有一组"可以丰富的点"，mod 还缺的能力列在"内容搬到 mod 的阻碍"里；性能和内存方面的发现在 `OPTIMIZATION.md`。review 的结论都来自读代码，标"已核实"的是我又对照代码确认过的，标"存疑"的是有一步没确认。

- 每条后面的括号是相关的代码文档，现状和设计去那里看。
- 做完一条就删一条；新的待办直接加在对应的节里。

---

## 玩法

- [ ] **贪腐**：两个方向——
  - 玩家当官时，市民(或组织)前来贿赂：找上门、发短信或当面送钱送物，求玩家用手里的权力(调政策、批项目、放过违法等)办事；玩家可以收下办事、收下不办、拒绝或举报。
  - 玩家找到官员进行贿赂：用钱或物件换官员利用权力给玩家办事，官员可能接受、拒绝或反过来举报。
  两边都要有被发现的风险和后果(查处、撤职、坐牢、声望)，钱走账本。政治域的权力和政策、短信 app 是前置（`Core/polit/polit.md`、`Core/polit/power.md`、`Core/player/sms.md`）。
  - 人类补充：
    - Core只需提供查询某个市民的官职，某些scheduler或者job脚本可以在适当的时候查询玩家是否当官，如果当官的话就去玩家工作地点或者家里等着并加入对话选项，也可以查询自己是否当官，如果自己是官员的话提供被贿赂的选项。
    - Core里需要提供一批针对经济的Change以供mod实现各自的贿赂与被贿赂的逻辑。
    - 要支持市民和市民之间的贿赂，在common里写上默认的逻辑，默认不向市民贿赂，默认被贿赂时根据随机生成的人格来决定是否接受贿赂。
- [ ] **警察对抗**（类似 GTA 那种警察和玩家的对抗）：玩家犯罪(伤人、杀人、抢车等)会被记通缉等级，等级越高出动的警察越多、手段越强(步行警察 → 警车追捕 → 封路、开枪)；玩家脱离警察视野一段时间后通缉逐渐消退，被抓住则被捕(接"在警局释放"那一条)。要有警察组织/警局、警察市民和警车，通缉等级的 event 和 change，以及 HUD 上的通缉显示（`ForeverDamage.md`、`ForeverWeaponComponent.md`）。
  - 人类补充：
    - 首先需要支持市民报警，可以只先只在common里实现市民目睹杀人现场的时候报警，如果没有任何人看到的话就顺理成章地没人报警，或者把整个房间里的人都杀了那么也无人报警。 
    - 市民经过尸体的时候也要报警，不过因为没有目睹杀人过程，所以警察来了只是收尸而不进行追捕。
    - 警察的逻辑也是由mod自己实现，Core不插手。接到报警后给在职警察发追捕change，如果警察都被玩家打死了那就没有警察了，但会开放招聘，第二天会有新警察。
    - 还要给警察开放呼叫国际维和部队的change，国际维和部队由Core实现，不过由mod自行决定是否要呼叫。
    - 允许城市里根本没有警察mod，这时报警是没人受理的，也不会有维和部队进场。
- [ ] **五行斗诀PVE与剧情**（`battle.md`、`puzzle_wxdj.md`）
  - UE 的 PvE 入口没接：给玩家/敌人传特性列表、`SetCritBase`、敌人 `SetNoAccumulate(true)`；`ai.cpp` 按权重维数加载 PvE 权重并调用 PvE 特征。PvE 训练侧暂时移除了，要重做；接入需要另行批准。
  - 规则或系数改动后按"从零重训"流程重训 PvP 模型并重新导出；AI 目前看不到玩家的五行属性。
  - 强度评估：火之高兴、安如磐石、天动万象三个家族的第 20 式。
  - `Wxdj.script` 还没有按 `puzzle_result` 的胜负分支。
  - 玩家只有 `xiaohua.txt` 一套招式，不会随剧情成长或换招式表。
  - 战报面板不能滚轮回看。
  - 人类补充：
    - 构造SchedulerMod或者继承SchedulerBasic，把五行斗诀的script附加进来，配合主线剧情给修炼者加上属性变量，这样非修炼者无法决斗，只能和修炼者决斗并且每次能读取对手的属性。
- [ ] **操纵供应链与走私**：通过囤货或走私赚钱——
  - 囤货：玩家大量买进某种商品、占着仓库不卖，造成城里短缺、价格上涨后再高价卖出；要确认囤货造成的短缺真能推高价格：城内批发价现在一直是(进口价+出口价)/2，`Product::SetWholesalePrice` 除读档外没有任何调用方(批发价进了存档但从不变化)，零售价是 mod 定的固定值，两头都要先接上供需。
  - 走私：绕过进出口渠道把货运进运出城(避开关税或禁运)，赚差价；有被查获、没收和处罚的风险(接"警察对抗")。
  玩家要能拥有/租用仓库、自己运货，钱走账本（`Core/industry/industry.md`、`Core/industry/storage.md`、`Core/industry/product.md`、`Dependence/industry/product_mod.md`、`Core/polit/policy.md`）。
  - 人类补充：
    - 需要先模拟零售价的波动，我的想法是进口价和出口价基本固定，允许脚本通过change来修改，但是Core不会自动改，而零售价只是开局为进口出口平均值，后面要按照供需关系波动。我希望可以通过通用的供需关系逻辑让零售价处于进口价和出口价之间，因为低于出口价的话工厂就会直接全部出口，而高于进口价的话商店工厂又会全部进口，二者都是负反馈调节。
    - 之后要实现囤货，那么需要给玩家操控工厂行为的change，怎么触发不需要Core来管，Core只提供change来对物流逻辑进行修改就足够了。
    - 现在的关税是城市外的供应商交，这是之前为了保证进口价固定而设计的，但现在物价波动也实现的话，就没必要固定进口价了，关税改成城市内的进口商来交。
    - 出口我想了一下感觉没啥好走私的，走私只有进口端做吧，可以免关税来赚钱。
    - 此外，还需要实现玩家与个人或者组织的货物交易，初步想法是和个人只能交易背包里的东西，和组织可以交易卡车里的东西，只要卡车停到车位里组织就可以通过Core找到车里的货物并将其自动转移到工厂里。
- [ ] **经营公司**：可以从头创办一家公司并经营。
  - 人类补充：
    - 玩家只允许创办已启用的organization的公司，一个organization可以通过把权重设成0来表示只能由玩家创办。
    - 玩家创办公司的时候要收集玩家操控市民名下的component，持有一个component里所有的房间才算持有component，只有市民名下的component满足organization要求才可以创办公司。
    - 由于现在的公司运行并不需要主动做任何决定，所以新办的公司就以创始人100%控股，然后再增加入股change来让玩家可以通过对话来劝说其他人入股。
    - 给组织增加一个董事长头衔，由持股最多的市民担任，这样玩家也可以通过购买股份来成为已经存在的公司的董事长，同事自己的公司也可能因为别人入股太多而丢失董事长头衔。

## 功能

- [ ] **手上拿着的东西实时显示**：角色手里当前拿着的物品要在场景里实时显示出来，并随拿取、换手、收纳、使用、放置、投掷和读档等状态变化同步。
  - 人类补充：
    - 目前需要显示的是单手持物和双手持物，背包由于会影响后背枪的位置所以先不管。
    - 单手持物把物体显示在手部骨骼，不用管物体多大也不管物体和人体怎么重叠，显然也不加碰撞。
    - 双手持物把物体显示在胸前，同样不用管物体多大也不管物体和人体怎么重叠，显然也不加碰撞。
- [ ] **动画自定义**：交互动画由独立 mod 提供任意实现，调用方只按语义标签请求（动作 id + 参与者角色），不写资产路径，也不直接调用提供者的代码。提供者注册演出定义和资产，宿主负责查找、校验、播放和冲突/缺失处理；一个 mod 可以调用其他 mod 注册的动作。Core 只增加与 UE 无关的表演动作接口，UE 负责统一演出：在同一时间基准驱动已有 Actor，包括玩家的通用动作/Montage 层、门的显式开合、站位对齐和可通行时机；手动门与门禁分开，动画只做表现，缺失或取消不能影响玩法。ScriptMod 用通用 Change 触发，placeholder 可替换，不把 Post 作为主通路。
  - 人类补充：
    - 需要在文档里写清楚，用了别的mod注册的动画需要声明依赖。
    - 首次尝试只需要实现玩家通过选项播放开门动画然后动画结束之后玩家在门外即可，注意门从内从外开的方向是反的，要做对称的动画。
    - 在一个建筑里注册这个开门动画，然后其他建筑直接用就行，正好跑通调用不同mod的动画这条路
    - 脚本change和post两种方式都跑通，placeholder没必要测了，只是换个方式change而已。
- [ ] **路网mod自定义**：roadnet_file 的车道资产写死在 /Game/Asset/Core/Roadnet/Unit/Mesh/，树和灯的 tag 对应表写在 C++ 里；.roadnet 不走 resource_paths；路口面沥青、隧道墙、红绿灯外观换不了；路口缩进等几何要自己抄；路面材质要在插件里另放一份 M_RoadUnit。
  - 人类补充：
    - 路网及其关联的的所有内容都要可自定义，包括路口、路灯、植被、红绿灯、桥墩、隧道口侧壁等。
    - roadnet_file要和地图编辑器联动，或者说它俩本来就是一起的，二者组合让地图作者可以自定义任意资产。
- [ ] **各状态值低的时候加惩罚**：现在只有清醒度掉到 0 会强制睡觉；服务状态(饱食度、短视频等，由 service mod 声明，见 `Forever_UE/Source/Core/society/service.md`)掉到 0% 没有任何后果。要给各状态值低的时候加上惩罚。
  - 人类补充：
    - 我设这个需求的目的是为了比如饿了走路速度变慢且不能跑步，困了直接挂个半透明UI屏幕整体变暗等等。具体这个惩罚是什么逻辑完全由mod决定。
    - 上面我举了两个例子，你看看其他服务需求状态低的时候做什么逻辑好，不用都做，可以有些状态比如理发就是没有惩罚。
    - 每种低状态惩罚最好能用现有的机制完成，现有机制完不成的话你要设计好新机制怎么实现。
- [ ] **市民房间内行为**：市民在房间里没有任何活动，没有工作或日程的市民就站在分配到的房间里不动；做的时候房间内寻路要感知家具(现在不感知，靠布局器保证房间中央和门前留空)，房间分区之间也没有隔墙（`citizen.md`、`populace.md`、`CitizenElement.md`、`room.md`）。
  - 人类补充：
    - 市民房间内行为我觉得该由房间指定，在市民走到房间中心导航行为结束之后，市民的动画就开始由房间接管了。市民在房间中时自身是没有动画的，所以二者不会冲突。
    - 这个阶段就只给房间一个接口，在接口里让房间指定一个行为list就行了，每个行为又是一个list，里面每一项是一个"走到xy"或者播放动画或者保持不动一段时间等行为。比如在家里的市民在白天会在书桌和沙发之间循环，晚上又会躺在床上睡觉。
    - 每当市民被实例化出来之后调用一次接口获取房间的行为list，每个房间内的市民指定一个行为。如果市民比房间提供的行为多，则多出来的人还是在房间中心站着不动。
- [ ] **市民跟随与同行**：现在每个市民都单独寻路、单独走（`RequestWalk` 一人一条路线），没有跟随玩家或者几个人一起走的情况。要支持市民跟随玩家，多个市民同行就做成市民跟随市民，以及对应的 change（`ForeverPopulaceFrameworkComponent.md`、`Controller/CitizenController.md`、`citizen.md`）。
  - 人类补充：
    - 做成一个change就行了，然后在Tutorial里加一段林夏跟随陈安的剧情作为测试。
    - 我的一个想法是，在跟随者与被跟随者距离不同的时候采用不同的寻路方式，距离近的时候直接直线走向被跟随者，远的时候则要进行寻路。注意水平距离和竖直距离阈值不同，不然楼梯这种地方跟随会乱。
    - 市民跟随市民一般都是直线靠近就行，而跟随玩家则变化就多了。我觉得寻路的刷新可以做的高频一点，只要跟随玩家的市民不多应该问题就不大。
    - 跟随玩家的市民是必须实例化的，即当前预算满了也生成，并且占市民实际化预算即满了也加一。跟随市民的市民是否实例化跟随被跟随的市民，被跟随的市民因为预算不够而没显示则跟随他的市民都不显示，否则都显示，都显示的时候超预算了则显示并且占实例化预算。
- [ ] **人物外观与穿衣**：基础属性(性别、生日、成年身高体重)和 avatar 已经由日程 mod 声明、`spawn_npc` 可覆盖，avatar 可以是骨骼网格，身高按年龄和成年身高推算并缩放角色(2026-12-22，`Dependence/populace/scheduler_mod.md`"基础属性"、`Core/populace/citizen.md`"身高体重"、`Forever/Player/ForeverCharacter.md`"身体")。还没做的：孩子是等比缩小的成年人，头身比例没处理；网格里的变形目标 `Immature`/`ChildFace` 没有按年龄驱动；体重没有任何地方用，脚本读不到身高体重；走路速度不随身高变；Actor 存在期间长高不会更新；肤色、发色、瞳色按人变化；穿衣换衣(自制素体已按部位分好材质段，没有默认内衣，`Forever_UE/Tools/Internal/Human/README.md`)；打包版下 mod 自带骨架的人物没验证过。
  - 人类补充：
    - 要注意游戏内一天是24分钟，Actor存在期间几乎不会存在刷新外观的情况，所以不用考虑存在中的市民更新。
    - 体重体现在市民水平xy方向上的缩放，你用和身高相同的方式来更新市民体重，然后按照其与当前年龄的标准体重的比例来作为市民的水平缩放。
    - scheduler脚本要能通过self读到身高体重这些信息。
    - 穿衣先不做，留在TODO里。
- [ ] **窗的样式只能由建筑 mod 给**：应该有建筑定默认，然后支持room自行指定是否换成别的窗。
  - 人类补充：
    - 门和窗都这么搞，建筑指定一波，然后房间可以选择不变或者自己单独指定。
- [ ] **建筑侧门和后门**：现在建筑的行人 `outside` 和车辆 `entrance`/`exit` 只能接朝向方向的边界路。允许给行人或车辆出入口指定连接方向（侧门、后门等）；Core 按指定方向找路，该方向有路就接入导航图，没路就忽略该连接（`Core/map/building.md`、`Core/map/map.md`）。
  - 人类补充：
    - 不改建筑mod，直接在layout文件里就能闭环，在指定出入口的地方增加一个连接方向字段，编辑器里用下拉列表就行。
- [ ] **mod自定义设置**：对于所有mod而言都要允许其在设置界面增加属于自己的标签页。
  - 人类补充：
    - 你就仿照deepseekharness的效果就行，看看是让mod提供一个蓝图还是提供一段json还是什么其他方式描述自己的设置页。
    - 每个mod都是可以获取自己的设置和全局设置的值的，也可以看其他mod的设置，但这需要知道其他mod的id所以需要声明依赖。
- [ ] **mod 自定义红绿灯**：红绿灯的模型和灯色现在写死在主程序里(`ATrafficLightElement` 构造函数直接加载 `Asset/Roadnet/Traffic` 下的灯架和红黄绿三片灯罩，一个路口一个)，路网 mod 只能决定路口有没有信号灯，换不了外观，是场景里少数 mod 完全改不了样子的东西。要做成和路灯、门一样：路网 mod 给一个蓝图路径，蓝图必须继承 `ATrafficLightElement`(显示距离已经在父类 `ASceneElement` 上，2026-12-22)，灯色怎么亮由蓝图响应主程序推过来的信号状态；路径留空用现在的默认灯（`Forever/Element/TrafficLightElement.md`、`Forever/Framework/ForeverTrafficLightFrameworkComponent.md`、`Dependence/map/roadnet_mod.md`）。
- [ ] **script concept 支持每帧 tick**：让 mod 能做出实时效果。现在 `ScriptMod` 只有 `WrapScript` 一个钩子——脚本匹配到事件、取出一批动作之后才调到 mod，mod 只能改写这批动作；脚本本身完全是事件驱动的，最细的时间粒度是计时器，mod 的 C++ 没有任何"每帧被调一次"的入口，做不了随时间连续变化的东西(跟随、渐变、按帧推进的状态机)。要做：给 `ScriptMod` 加一个每帧调用的虚函数(带帧时间和请求对象)，mod 在里面产出 Change，由主程序照常执行。做的时候要定：①只对声明了要 tick 的脚本调用(全城约 2 万个脚本实例不能每帧都问一遍)；②每帧的耗时预算；③tick 里发的 Change 和帧率有关，不属于同种子保证范围，可以改模拟状态；④暂停和跳时间期间调不调、帧时间怎么给；⑤这是给基类加新虚函数，要改 Dependence 并升版本号（`Dependence/story/script_mod.md`、`Core/story/script.md`、`ForeverStoryFrameworkComponent.md`）。
- [ ] **脚本语言**：表达式加函数调用(`min/max/floor/round/abs`、`len`、补零格式化、`random(a,b)`、字符串包含，现在岗位脚本靠 `/ 60 + ":" + % 60` 拼时刻)；可重复的计时器(`repeat`/`interval`，现在每个岗位脚本都要在 `time_up` 里重建同名计时器)；条件分支(`if/else` 块或一组 Change 共用一个 condition)；`create_timer` 的归属类别补上组织/岗位/资产，`add_option` 支持建筑/房间/园区；`record_object` 加筛选(楼层、空房、没有剧情角色)；`spawn_actor` 返回句柄并配 `destroy_actor`；市民 Actor 调 `ApplyChange` 带 `$$self`；蓝图函数库暴露"读脚本变量"(`EvaluateAs` 已实现只给 `UModWidget` 用)；`open_widget` 传参数和"打开时暂停世界"；ModTest 加一个只载入并校验 `.script` 的模式；任务日志(里程碑的 `visible/goal/description` 现在只在暂停面板列出来)（`Dependence/story/expression.md`、`change.md`、`Core/story/story.md`）。
  - 人类补充：
    - 除了if else要做，还要看看有没有其他流程范式可以有效提升可读性以及减少脚本行数的。
    - 直接把脚本内表达式中的函数调用给实现了，然后允许所有mod注册自己的脚本表达式函数。为了保证唯一性，实际调用的时候函数名为mod_id.xxx()，只有系统函数是没有前缀的。
- [ ] **界面优化**：地图缺图例、按类别筛选、搜索、悬停显示建筑名、自己打标记；背包不显示重量(`Asset::GetWeight` 没用)、没有物品说明和图标、不能丢弃或拆分指定数量、拖拽目标不高亮；商店只能买不能卖、购买失败没有反馈；设置缺分辨率/窗口模式/垂直同步/帧率上限/视野角/第二键位；存档只有"弹对话框手动存"，没有自动存档和快速存档；对话历史不能重播语音（`Forever/UI/`）。
  - 人类补充：
    - 商店就是只能买不能卖，现在有mod自己开蓝图界面以后甚至整个商店页面都可以全部由mod实现了，到时候mod想怎么支持买和卖都行了。系统商店只起一个兜底作用。
    - 手动存档改成保存和另存为，在Player类记录当前路径，如果是新局则为空，保存的时候也弹路径框，如果是读档局则当前路径为存档路径，保存的时候直接覆盖。
    - 自动存档需要一个路径，这个路径和拍照保存路径这类设置放一起，然后每次睡觉跳时间完成的时候自动保存一下，避免运行时保存出现卡顿。实现方法我推荐给跳时间加个是否自动保存的参数，只有睡觉的时候才自动保存。
- [ ] **本地化**：界面文字全部写死中文、没有本地化途径；
  - 人类补充：
    - 作为测试就增加一个英文就行了，其他语言我也看不懂。
    - 你看看是不是只有界面需要本地化，有没有能帮助mod一起本地化的机制。
- [ ] **播放视频**：弹出一个 UI 播放视频(播放/暂停/跳过、播完自动关)。脚本用 change(新 ChangeKind) 触发，mod 和脚本也能用 Post 请求(RequestHandle，类型两个词，进 `Core/common/implement.md` 总表)触发和查询状态，做法参照音乐的 `music` change 和 `music track` 请求；视频来源规则同音乐/对话语音(/开头是 UE 资产，否则从 resource_paths 读文件)，播完/被跳过要发事件给脚本（`Core/player/music.md`、`ForeverMusicFrameworkComponent.md`、`Dependence/story/change.md`）。
- [ ] **武器交互**：换弹只能整弹匣(备弹 29、容量 30 时永远换不了)；没有持枪动画和手部 IK(枪悬在手前，所有枪瞄准姿势一样)；伤害没有按部位区分；投掷物和生命值没有正式界面(现在是调试文字)；市民不会游泳；
  - 人类补充：
    - 子弹不再用子弹数量表示，改成用弹夹数量表示，子弹资产也改成弹夹资产，这样换弹只是扣一个弹夹然后在武器上补满弹夹即可。
    - 枪在光线追踪的时候要用精细碰撞，毕竟开火不可能每帧调用，开火的那一帧耗时长一点能接受，这样就可以精确获取命中部位了，然后实现不同部位不同的伤害系数。
    - 生命值直接写到暂定面板的状态里去，投掷物可以切出来自己看所以不用额外显示。
    - 市民游泳也要一起做了，就是市民ai控制器控制其走到水里之后和玩家入水一样自动开始游泳。
- [ ] **工资与动态工作经历**：运行时不维护工作经历和同事关系(再就业/裁员/倒闭/`hire_npc` 都不写 `JobExperience`)；一个组织只有一个工资数(不能按岗位定)；
  - 人类补充：
    - 运行时同事关系必定新增在同一个房间里的人，在同一个组织但是不在同一个房间里的由组织mod提供一个概率，默认10%。
    - 现在架构上应该已经可以支持不同的岗位不同的工资了吧，只是没实际填数而已。
- [ ] **路口车道连线限制**：路口的转向目前是全连通，要按车道数合理连接，比如不能在左车道上右转；路灯只有路网一个宿主(园区、建筑地块、绿化区摆不了路灯)；
  - 人类补充：
    - 目前一个方向只有0 1 2 3条车道这几种情况。一条车道那么这条车道可以左右拐和直行，两条车道那么左侧可以左拐直行。右侧可以右拐直行，三条车道那么左侧可以左拐直行。中间只能直行，右侧可以右拐直行。目前这个规则直接写到Core里就行，暂时不用管自定义的事。
- [ ] **各天气效果独立**：天气拆成独立的量(云量、降水量、雨/雪、雾、雷暴)而不是三选一的枚举，随机规律交给全局设置或气候 mod；晴天晨雾；浪幅随风力；水下听到的雨声风声和岸上不同；脚印车辙扩到沙滩泥地；天气预报（`Core/player/weather.md`、`ForeverWeatherFrameworkComponent.md`）。
  - 人类补充：
    - 地形mod现在只指定纹理，需要调研一下是否能做脚印和车辙效果。
    - 把走路声音完整做完。首先是走在不同地形上的声音，主程序提供默认声音，地形mod可以指定新声音。然后是走在道路园区建筑的声音，我建议在mod根据layout标签指定材质的时候允许其直接指定声音资产。然后是下雨下雪以后走路的声音，这个是不可以自定义的，并且只有被雨雪覆盖的地面用这个声音，室内及被遮挡的室外走路声音和晴天一致。
- [ ] **市民动态上学**：新出生的孩子不会上学（入学只在开局 `GenerateEducations` 分配），长大成年后也不会有同学关系（`Core/populace/demography.md`）。
  - 人类补充：
    - 由于生成市民和教育是在生成地图之后，所以已经能知道地图里所有的学校情况了，要把现在的无限学校生成教育经历改成按照实际学校信息生成教育经历。
    - 开局按照实际学校信息一次性生成之后，后面游戏进行时也要实时推进教育信息更新，理论上开局和后面实时用同一套接口推进就行。
    - 学校通过组织实现，学生和老师都算作员工，只是学生的工资是负数，用来表示学费。现在未成年没有存款，需要打通统一的未成年人花钱一概通过监护人的流程。
    - 给职位增加一个category字段，用来表示职业类型，现阶段就只做student和employee两种就行。
    - 把experience移到Dependence，然后教育经历和工作经历都改成组织mod来写。组织基类要有默认实现，在每个人入职的时候记录一下然后在离职的时候给市民增加经历，对应的接口需要你补充好。
- [ ] **市民坐公共交通通勤**：现在市民通勤只有走路和开自己的车(`Traffic::BeginCommute`)，公交、火车、飞机只有玩家能坐。要做：①让市民会坐公共载具通勤：走到站、等车、上车、到站下车、再走到目的地(含换乘)。②人在公共载具上的时候也能开始导航：从所在载具接下来的停靠站起算，到合适的站下车，再继续走。③玩家在载具上切换操控别的市民(`change_control`)时，原来的角色留在车上继续导航回家；现在是先强制下车，再从下车的地方走回家(`UForeverPopulaceFrameworkComponent::WalkHomeFromHere`)（`Core/traffic/traffic.md`、`Core/traffic/route.md`、`ForeverPopulaceFrameworkComponent.md`"开车通勤"、`ForeverStoryFrameworkComponent.md`）。
  - 人类补充：
    - 由route给每个站点指定一个候车室和到达室，在候车室里的市民可以直接上车，下车后出现在到达室。需要你先评估一下，导航图该怎么改才能实现市民的真实上下公共交通。
    - route指定候车室的时候应该需要额外的数据，用来知道每个方向的线路连哪边的房间。火车站的候车室和到达室都是三楼和线路同侧的房间，机场的两个候机室分别对应两个方向的航线，到达室固定用一楼行李转盘那个房间。
    - 这次就要启用公共交通的容量字段了，一辆公共交通满了之后就不再上人了。
    - 现在先不做市民长时间等车之后的行为，如果车一直不来市民就死等，然后待办里加一条，市民长时间等车后要有自定义行为。
- [ ] **夫妻分居与团聚**：开局就分居的夫妻（约 10%）一直分居，不会自动团聚；运行时也没有离异、分居、婚外情（`Core/populace/demography.md`）。
  - 人类补充：
    - 现在有单向通知global_message，尝试用它构造双向通信。在DailyPlan里先看一个人有没有配偶并同居，再按小概率判定让发起方给配偶发消息是否分居。配偶收到消息之后按一定概率决定是否同意，同意就返回一个global_message，发起方收到同意消息之后再执行新建的分居change，团聚同理只不过因为分居的人少所以团聚的概率要比分居高不然分居的人会越来越多。
- [ ] **市民上下车**：现在市民上下车都是直接在房间中心完成的，看起来像瞬移并且无法在室外上下车。
  - 人类补充：
    - 先做成从载具指定的下车点下车，然后按寻找最近的导航线的方式继续下车后的步行。上车同理，直接导航到载具指定的上车点。现在上车点下车点应该是在一起的，以后会分开。
- [ ] **尸体清理**：被武器打死的市民现在会结算、倒地并留下尸体(2026-12-23，`Core/populace/demography.md`"被打死和复活"、`ForeverPopulaceFrameworkComponent.md`"尸体")，但尸体一直留着，只有这个人复活才消失；自然死亡的人在玩家眼前仍然直接消失。要做：尸体由mod指定如何清理(清理时调 `Citizen::ClearCorpse`)
  - 人类补充：
    - 需要新增get用来查询世界中所有的尸体。
    - 需要新增清理尸体change，按名字清理就行。
    - 需要新增一个殡仪馆建筑然后派灵车出来收尸，你按照你对殡仪馆的理解设计其布局即可，放到低密度商业区里，同时补齐组合房间组织职业这些配套设施。
    - 对殡仪馆，需要新字段允许其作为公共服务组织，即殡仪馆的开销都由政府账户买单，盈利也都记入政府账户，只不过这次的殡仪馆没有盈利方式。
    - 灵车在殡仪馆的车位里通过stock标记直接生成，然后由殡仪馆组织派员工导航到尸体位置去收尸。这里的逻辑可以先写成每天某个时间查询一次，有几个尸体就派几个员工去收尸，如果尸体数比员工数多，则只给每个人安排一个尸体，多出来的放着第二天再收。
    - 这里需要统一改导航逻辑以支持任意位置导航到任意位置。如果目的地在房间里，则直接导航到房间，否则目的地就和从任意位置开始导航的逻辑一样，找到离目的地最近的导航线，然后以最短的方式连接目的地和导航线作为本次导航的最后一段。
    - 和现有的组织派任务的方式一致，让员工到目的地，如果目的地支持停车则开灵车去，否则走过去。
- [ ] **假窗亮度自定义**：目前只按"是不是住宅"决定窗户拉不拉窗帘来调整假窗亮度，需要交给mod自定义。
  - 人类补充：
    - 算了不用自定义了吧，感觉没多大必要，直接主程序按一定范围随机就行了。
- [ ] **司机和乘客坐进车里**：现在上车后人物直接隐藏。自制的载具模型都带内饰和座位定位骨(`seat_driver`、`seat_passenger_N`，公交另有站位 `stand_N`，火车车厢是同名插槽)，还差逻辑：上车后把玩家和市民摆到座位上、播坐姿，开车通勤的市民和线路车的乘客也显示出来（`VehicleElement.md`、`vehicle_sedan.md`）。
  - 人类补充：
    - 首先是市民在车内的显示，需要载具把司机和乘客的位置和姿势都指定了，如果不指定的话就是保留现在的隐藏司机和乘客的表现。
    - 要允许载具mod自己指定一个列表，每个列表指定上车位置下车位置和上下车的动画。
    - 靠近载具之后点驾驶选项，脚本会发上车change，这个时候主程序检查载具有无上车动画，没有的话直接切换控制车辆并发上车event，有动画的话先播放动画，播放完了再发上车event。
    - 对于玩家在不同位置的时候点上车的区别，我初步想的是做成需要玩家主动到上车点附近，如果玩家在其他地方比如车头车尾这种无法上车的地方选开车选项则脚本直接拒绝发上车change。这样，上车动画就可以不管玩家在哪直接开始播放了。
- [ ] **路边停车位**：现在车位只在建筑 layout 的停车位矩形里(`parkings`→`AssignParking`→`ParkingSlot`)，路边没有车位。要在道路边上划出停车位，市民/玩家的车能停进停出(从车道切到车位、倒车出位)，并接进车位预定和按所有权分配。另外，玩家开车时切换操控别的市民(`change_control`)，原来的角色要继续开着这辆车导航回家，家所在的建筑里没有停车位就停在路边；现在是先强制下车，再从下车的地方走回家，车留在原地(`ForeverStoryFrameworkComponent.md`"开车/坐车中换人")（`Core/traffic/traffic.md`、`Core/map/roadnet.md`、`Basic/map/room_parking.md`）。
  - 人类补充：
    - 要允许不同的路段的单元长度是不同的，带路边停车位的道路单元改成8m的，然后每个道路单元的停车道做成一个停车位。
    - 主程序里给每个道路单元的停车道车位做成一个停车位放到路网里。
    - 做成8m停车位是为了避免侧方位停车，这种道路停车位的中心和前后两端单向连接，然后前后两端都直接和旁边的车道做垂线然后双向连接。
    - 需要你看下怎么区分一下现有的需要倒车出库的停车位与直接驶入驶出的路边停车位。
- [ ] **市民反击**：市民被攻击时只会逃跑，不会反击。伤害已经统一走 `Citizen::TakeDamage`(玩家操控的市民也一样)，做反击时接这条路；`citizen_decease` 的 reason 现在写死 "player"，有市民互相伤害时要带上真正的凶手（`ForeverWeaponComponent.md`、`Forever/Player/ForeverDamage.cpp:101`）。
- [ ] **在医院复活和在警局释放**：现在还没有医院，死亡后"继续游戏"跳 15 天，在随机一个路口（人行道转角，`Map::PickJunctionRespawn`）复活。有医院以后改成：城里没有医院就不能复活（结算界面只剩退出游戏），有医院就在医院门口复活。被捕以后同理在警局门口释放（通缉、警察还没做）（`ForeverDeathFrameworkComponent.md`）。
- [ ] **玩家受伤、康复、生病、痊愈**：要有对应的 event 和 change（2026-11-28 把从没实现过的 `player_injured`/`player_cured`/`player_ill`/`player_recover` 删了，做这个功能时重新设计）（`event.md`、`change.md`）。
- [ ] **房屋与车辆的交易**：买卖、过户名下的房产和车辆，以及对应的 event 和 change（原来没实现的 `give_estate`/`remove_estate`/`give_vehicle`/`remove_vehicle` 已删）（`Core/player/asset.md`、`change.md`）。
- [ ] **银行 app**：做一个手机 app，让玩家手动存款取款、买国债、买卖股票，并看到自己的现金、存款、国债、股票。现在这些只在暂停界面的状态里显示，玩家操控的市民和别人一样由 `Investor` 自动理财，做的时候要定玩家要不要关掉自动理财（`Core/society/investor.md`、`treasury.md`、`market.md`、`Core/common/implement.md` 的 `account balance`）。
- [ ] **市民和组织修窗**：窗已经能被子弹、爆炸、扔出去的物品打碎(2026-12-22，`ForeverWindowFrameworkComponent.md`)，碎了以后一直是碎的。要做：市民组织(物业、店主等)主动把自己楼里碎掉的窗修好——Core 清掉 `Building` 的碎窗标记，UE 把窗模型、碰撞恢复，撤掉发光假窗和地上的碎玻璃。
- [ ] **飞机排队时走盘旋线路**：非路网线路车互相排队以后(火车驾驶一起做，见 `Forever_UE/Source/Core/traffic/rail.md`)，飞机也在占用表里：两架飞机航线重叠、都要降落时，后面那架会停在空中等。要改成排队时转去走一段盘旋线路，等前面的让开再进近（`Forever_UE/Source/Core/traffic/route.md`、`Forever_UE/Source/Basic/traffic/route_air.md`）。
- [ ] **线路载具倒车**：线路车(火车、公交)现在只会往前开，线路必须成环，到头靠几何掉头：火车在地图边界和掉头节点铺一段半圆轨道(`boundaryExtern`/`addUTurn`)，公交靠路口的 U 形连接回到对侧站。要让线路载具能倒着开，比如火车在尽头站停车后换向原路返回(不用铺半圆)，线路条目里要能表达"在这里换向"（`Dependence/traffic/route_mod.md`、`Basic/traffic/route_train.md`、`Core/traffic/route.md`、`Core/traffic/vehicle.md`、`VehicleElement.md`"线路车跟时刻表"）。
- [ ] **路网站点名称显示与独立站点时刻表显示**：①路网站点(公交站)的站牌上显示站名和经过的线路名。给人看的名字已经有了(2026-12-21：地图编辑器里给线路、公交站、车站预设起名，游戏里是 `Station::GetDisplayName()` 和 `Route::RouteLine::display`，没起名的退回内部编号)，目前只有 M 地图上会显示起了名字的站名；站牌、车内报站、线路名还没有地方显示，没起名的站也还没有自动生成的给人看的名字。②独立站点(火车站、机场)的时刻屏显示真实的到发时刻，现在屏上是固定画面（`station_bus.md`、`route_bus.md`、`room_train_station.md`、`Core/traffic/route.md`"时刻表"、`Core/traffic/station.md`"显示名"、`MapWidget.md`"站名"）。
- [ ] **载具细节**：①**损毁(通用)**：所有载具都能受伤害——子弹、爆炸(`single_damage`/`area_damage`)和碰撞都扣耐久，耐久见底就坏掉(开不动、冒烟/起火之类的表现)，不按载具种类写死，各车型在载具蓝图/mod 里只填参数；现在子弹、爆炸打不坏载具（`ForeverDamage.md`）。②**油量(通用)**：所有载具都有油量，开车消耗、耗尽开不动，加油的入口另定；不只是飞机。③飞机专有的：起落架收放、襟翼；轮子没刷权重时不随转动画（`PlaneElement.md`）。④HUD：载具自带 HUD 的入口已有（`VehicleElement.md` 的 `hudWidgetClass`），飞机/船/汽车自己的 HUD 还没做，耐久和油量做好后要显示在上面。
- [ ] **实例化资产跟随工业**：房间里实例化出来的物品(比如商店仓库里的 10 个汉堡)和仓库库存数字无关，捡走不扣库存、不付钱；要跟着产业的库存和买卖走（`room_warehouse.md`、`Core/industry/industry.md`）。
- [ ] **玩家参与政治**：玩家不能投票、入党、参选；党员只减不增(死亡/离城就移出)，几年后各党不足 2 人就再也选不出党首，需要入党机制；政策和权力由 mod 登记(id、单位、上下限)（`Core/polit/polit.md`）。
- [ ] **手机与app优化**：桌面没有翻页(约 15 个图标后画到导航栏底下且点不到)、图标是纯色方块(`AppMod` 没有图标和角标接口)；短信不能删；导航 app 的类型下拉显示的是 mod id，收藏只有家和公司；音乐 app 只扫文件夹(mod 不能提供歌单或 UE 声音资产)；小游戏里不能播放声音(接口没有)；画布收不到文字输入(大写、标点、中文)（`Core/player/phone.md`、`Dependence/player/canvas.md`）。
- [ ] **人口细节**：运行时配对没有年龄差条件(18 岁可以配 80 岁)；遗产只认配偶和子女(没有继承人的车留在原地永久占车位)；迁入只有单身成年人，可以考虑迁入夫妻或者一家人；存款和国债按结息那一刻余额计整月利息；倒闭重启时旧股份直接作废没有清算；被打死的剧情角色仍占着岗位（`Core/populace/demography.md`、`Core/society/economy.md`）。
- [ ] **岗位和店铺内容**：13 个小游戏只有汉堡店接进了工作脚本，其余 12 个没有启动入口(文档里已写好对应职业)；餐厅/理发/美容/按摩/照相/手机店的员工没有给玩家的选项，玩家买不到这些服务；商场兜底的 `room_shop` 没有仓库，开出来永远没货；Basic 的 mod 都没重写 `GetDisplay()`，界面上是 `BarberOrganization12` 这类内部名（`Basic/player/puzzle_games.md`、`Basic/society/`）。
- [ ] **建筑与房间布局**：建筑放不下与拆楼之后地整块空着(可退化成绿地或停车场)；`RoomLayoutInfo` 不带楼层/外墙/标签(做不出"顶层""临街")（`Core/map/building.md`、`Core/map/cabin.md`、`Basic/map/`）。
- [ ] **交通动态变化**：线路运行时增减车辆、首末班和夜间停运；每段速度、每站停站时间由线路 mod 给；晚点(`GetDelaySeconds`)显示在站台；允许玩家开公共交通，并且正常发 `enter_stop/leave_stop`，在站点可以把载具还给线路；`VehicleMod::capacity` 接上满员；载具向 AI 声明驾驶参数(现在卡车、跑车、坦克同速同转弯)；船和飞机的 AI 驾驶；AI 倒车不看身后、不会绕过停在路中的车；车厢支持蓝图(灯光、车门)；刹车灯/转向灯、引擎声；存档不记载具速度(空中的飞机读档后直掉)（`Core/traffic/route.md`、`VehicleCommandController.md`）。
- [ ] **mod 声明水体**：现在 mod 只能继承水面材质(`MI_WaterSurface` 的子实例)做出看起来像水的网格，那里不能游泳、没有水下画面：游泳/浮力(`ForeverWater::QuerySurface`)和水下后处理只认地图地形格上的水。要给 mod 一个接口声明一块水体(位置、范围、水位、材质、光学参数)，并让查询和后处理按相机/角色所在的水体取参数；要改 Dependence（`Source/Forever/Water/WaterWave.md`、`ForeverWaterFrameworkComponent.md`"已知限制"、`Tools/Internal/WaterMaterial/README.md`"mod 用这套水"）。
- [ ] **mod 面板报错**：被拒绝挂载的 mod pak、版本不一致或加载失败的 dll 在面板上标出来并写原因(数据已有：`GetRejectedPaks`、`Config::GetIncompatibleMods`)；mod 声明参数表(名字、类型、默认值、范围、说明)，面板按表生成控件，写错参数名时警告；mod 列表显示给人看的名字和说明（`ModPanelWidget.md`、`Dependence/common/mod.md`）。
- [ ] **寻路考虑门禁**：现在市民和车辆寻路只看几何导航图，门禁只在到门前由 UE 按 `Door::CanPass` 判定，所以市民会绕路甚至走到进不去的门，玩家可视导航也可能这样导。寻路要按通行者身份套用同一套门禁规则，不能走无权通过的门；`set_door`、`register_door` 或换操控对象后，已有路线和可视导航也要按新的可通行性更新，无路可走就明确失败（`Core/map/door.md`、`Core/map/map.md`）。
- [ ] **运镜自定义**：电影视角、上下飞机等镜头变换由 mod 提供，独立于 Actor 动画。需要有可编排的相机轨道/镜头切换，以及 ViewTarget、镜头参数、输入和 UI 的进入与恢复，并明确被打断、暂停和读档时的处理。

## Bug

- [ ] **公交车实例化的位置有问题**：会看到好几辆公交车从天上掉下来，生成时的初始位置/高度疑似不对，尚未定位。
- [ ] **玩家开走通勤中的私家车**：组织任务的车被玩家开走有 `OnTaskVehicleTaken` 处理，市民开车通勤没有对应处理，`ApplyEnterVehicle` 只清了车的导航指令（`ForeverTrafficFrameworkComponent.cpp` 的 `ApplyEnterVehicle`、`ForeverPopulaceFrameworkComponent.md`"开车通勤"）。要改成：①主人已在车里(`CommutePhase::Driving`)：现在通勤行程不结束、也没有导航完成回调，主人永久卡在"在途无位置"、从地图消失。改成在载具的下车点(`VehicleMod` 的 `exitOffset`)把他放下来、结束行程，再给 scheduler 发一个"被抢车" event，由 scheduler 脚本决定他步行去公司、抢车还是别的行为。②主人还在走向车(`CommutePhase::WalkToCar`)：现在行程不取消，玩家下车把车丢在别处后，主人到原停车房"上车"，车会从玩家丢下的位置自己开去目的地(相当于瞬移进远处的车)。改成取消这次开车、直接改成走路去目的地，再给 scheduler 发一个"丢车" event。
- [ ] **开着车被打死，那辆车的输入被永久关掉，也没走下车流程**：死亡时 `DisableInput`，全工程没有 `EnableInput`；复活时没发下车事件、没处理车位。现在触发机会少，做了市民反击和载具伤害后会常见（`Forever/Framework/ForeverDeathFrameworkComponent.cpp:61、:140`）。
- [ ] **两党的福利目标值没跟着调高的默认值改，共和党变成削减福利**：默认养老金/失业/未成年补助现在是 10000/8000/5000，共和党目标 8000/8000/3000；穷人和富人的效用都偏向民主党，和文档写的相反。目标值改成"默认值的倍数"（`Basic/polit/party_republican.cpp:16`、`party_democratic.cpp:16`、`Core/polit/policy.h:11`）。
- [ ] **同种子的结果依赖对象地址和哈希表顺序的几处**：同一时刻到期的计时器按对象地址排序执行，整点几千条到期时先后顺序每次运行不同(`Core/populace/populace.h:135`、`Core/society/society.h:189`)；选空房按 `buildings` 的遍历顺序建候选，读档前后选到的房间不同(已核实，`Core/map/map.cpp:1873-1904`，迁入同理)；每日服务购买的顺序、站点编号、stocked 车辆编号、房间创建顺序和门牌号都跟着哈希表遍历顺序走(`Core/common/step.cpp:127`、`Core/traffic/traffic.cpp:384、:480、:531`、`Core/map/building.cpp:997-1022`)；建筑 mod 挑朝向 13 处里 9 处没排序；dll 目录是无序表，注册顺序取决于安装路径的哈希(`Core/common/config.cpp:25`)。换编译器或标准库(比如 ModWeb 的 wasm)同种子会得到不同的城市。统一做法：进算法前按名字或下标排序。
- [ ] **门禁判定**：没有真正的玩家门禁——`Door::CanPass` 里常锁对玩家同样生效，但 Owner 模式对玩家一律放行，按名字登记的例外(`Door::Register`)对玩家操控的市民也不生效(UE 传的是 `(nullptr, true)`)；门禁只在进触发盒那一刻判一次，人在盒里时脚本解锁不会开门；房间门的 Owner 判定按整栋楼的房主算而不是房间的房主；市民寻路也不看门禁（`door.md`、`DoorElement.md`、`Core/map/door.cpp:78-86`、`Forever/Element/DoorElement.cpp:228-274`）。
- [ ] **地图**：小路接入顺序依赖对象的堆地址，存档字节可能每次运行不同(`Core/map/map.cpp:1729-1786`)；可建设标记只在地形阶段算一次，路和铁轨贴合改了地形后不重算(`map.cpp:169-187`)；多车道路旁有建筑接入时内侧车道的边可能从车行图消失(`map.cpp:2412`)；拆楼时每栋泄漏一条反向车行边(`map.cpp:3579`)；既转弯又有坡的路上单侧开口那一节可能有小高差(`ForeverRoadnetFrameworkComponent.cpp:611`)。
- [ ] **载具**：玩家开过线路车后放手，线路控制器沿过期路径继续开(`VehicleCommandController.cpp:877、:1095`)；导航交接的失败路径不回滚，车位已放掉但车没动(`ForeverTrafficFrameworkComponent.cpp:2843-2864`)。
- [ ] **识别模式的市民姓名标签第一帧闪成默认材质**：按鼠标中键时，新建的世界空间 `UWidgetComponent` 姓名标签第一帧显示灰格默认材质，下一帧才变成正确姓名；在 `run.bat` 的 `UnrealEditor.exe -game`、正常曝光下已用逐帧截图复现。已确认 RenderTarget 里有文字像素、MaterialInstanceDynamic 有效且 SlateUI 指向 RenderTarget，IsComplete/IsCompiling/PSO/默认材质回退状态也都正常；开局姓名标签预热、隐藏帧绘制、等待着色器/PSO、同步重建渲染代理都已试过，均未消除第一帧。需要换实现或继续查引擎首次可见渲染为什么用默认材质，不要再靠继续调预热时机；相关代码已恢复原状(`Player/ForeverIdentifyComponent.cpp`、`UI/IdentifyTagWidget.*`)。

## 发布

- [ ] **原生 mod DLL 签名认证**（2026-11-28 讨论定的路线）：原生 DLL 一旦加载就有和游戏进程相同的权限（写满硬盘、读写任意文件、联网），在进程内做导入表扫描或 API hook 都能被绕过，所以靠"签名 + 审核 + 用户知情"兜底，不做沙盒。
  - 自建签名：Ed25519 之类的密钥对签 DLL 的 SHA-256（多个 DLL 和配套文件合成一份 manifest 整体签），公钥编进主程序；签名格式预留 key id，以后能换密钥。不用 Authenticode。先只由官方签（审过源码才签），以后需要再考虑给可信作者发子证书。签名工具放 `Tools/` 下。
  - 校验必须在 `LoadLibrary` 之前（加载时 `DllMain` 就执行了）：两处加载点 [config.cpp:368](Forever_UE/Source/Core/common/config.cpp:368)、[loader.cpp:22](Forever_UE/Source/Core/common/loader.cpp:22)；可以参考 `ProbeModDll` 只读文件不执行代码的做法（[mod.cpp:374](Forever_UE/Source/Dependence/common/mod.cpp:374)）。哈希和加载要针对同一份内容，避免校验完、加载前文件被换（拷到临时目录再加载，或加载期间独占打开）。
  - 未签名的不一律拒绝（mod 作者要开发调试）：首次加载弹窗直白提示"含未认证的原生代码，可访问你电脑上的任何文件"，用户确认后记住哈希，DLL 变了要重新确认；另加开发者模式开关。
  - 吊销：启动时联网拉黑名单（哈希/签名 id），离线用上次缓存；可以晚于签名本身做。
  - 分层原则：`.script`/layout/资产是数据，本身安全，不需要签名；能力尽量往 Change/Event 里补，减少必须写 DLL 的 mod。
- [ ] **mod 作者的 SDK 包**：给仓库外的 mod 作者编译和自测用的包还没有打包脚本。现在所有 mod 都在仓库里，`.vcxproj` 用相对路径直接引用 `Forever_UE/Source/Dependence` 和 `Forever_UE/x64/<Config>`。要做的是一个脚本(如 `sdk.bat`)收集 Dependence 头文件、`Dependence.lib`、`ModTest.exe`、`Basic.dll`/`Empty.dll`(给 `--with` 解析引用)，附一个从 Empty 改的模板 `.vcxproj`(路径相对 SDK 目录)和说明(RuntimeLibrary 必须 `/MD`、三个导出函数)。开放第三方 mod、和签名认证一起做（`ModTest.md`、`Forever_Mod/README.md`）。
- [ ] **`AddOnScreenDebugMessage`，发行版里是空函数**：游戏时钟、收到短信、获得/失去物品、"现在还不困"、读档失败、当前投掷物、飞机/船/有轨载具的仪表、强制下车进度、"下车位置被挡住"、商店和背包的提示，全模块约 25 处；生命值是"测试用"的 AHUD 文字。做一个正式的提示条和 HUD(mod 脚本的提示也走它)（`ForeverFrameworkActor.cpp:606、:797、:1387`、`ForeverStoryFrameworkComponent.cpp:460、:1293`、`Player/ForeverThrowableComponent.cpp:170`、`Element/PlaneElement.cpp:267`）。
- [ ] **正式内容里挂着测试内容**：默认日程 `scheduler_basic` 给所有市民挂开发测试脚本(带"测试""显示路线"两个选项，死后 4 秒自动在家复活，默认玩法里市民杀不死，和死亡结算矛盾)；每间公寓挂一个只会打印调试信息的脚本；四把枪的物品脚本是 `asset_test`(走近地上的枪看到"测试获得/测试扣除")；仓库房间摆 10 个测试汉堡；T 键测试导航正式版也绑着；跳跃 ×10、冲刺 ×27.8；`zone_residence` 里两栋楼转 10 度(注释写"测试")。测试内容挪到 Sample（`Basic/populace/scheduler_basic.cpp`、`Basic/map/room_flat.cpp:32`、`Basic/player/asset_pistol.cpp:21`、`Input/ForeverKeyBindingSubsystem.cpp`、`Player/ForeverCharacter.cpp:69`、`Basic/map/zone_residence.cpp:207`）。

## 设计

2026-12-23 review 认为不合理、值得改的设计。路径相对 `Forever_UE/Source/`。前面带 ★ 的是我认为收益最大的。

### 跨层

- [ ] ★ **没有 `main_story` 就没有系统变量池和全局变量池，而默认配置的主线 mod 来自 Sample**：主线为空或那个 ScriptMod 没启用时 `Story::Init` 整个跳过，`$$system.random` 恒为 0(全城岗位同一分钟出门)、`$$system.time.*` 读不到、写全局变量静默失败、`story_scripts` 也不读；默认 `config.json` 的主线是 `script_sample`，Basic 的 `script_basic` 没人用。两个变量池应无条件创建，主线允许没有 ScriptMod(开局把哪个市民交给玩家现在纯脚本已经能写)（`Core/story/story.cpp:32-49`、`Resource/Config/config.json:96`）。
- [ ] **读档某一段失败时只重建那一域，得到拼接出来的世界**：每个域各自"失败就打一条 Error 再新建一个"，地图成功人口失败时新人口对着旧地图入住、脚本按下标恢复到另一批市民身上。任一段失败应整份丢掉回菜单（`ForeverFrameworkActor.cpp:1854-2223`）。
- [ ] **CoreGuard 只有最外层接异常，嵌套时异常穿过中间的引擎栈帧**：Possess→PossessedBy、SpawnActor→蓝图 BeginPlay→`ApplyChange`、蓝图入口。被引擎回调进来的入口应自己接住；另外背包、搬运、商店、对话历史、地图、水花和天气组件的 Tick、园区重叠回调这些会调 Core 的入口都没包（`Framework/CoreGuard.h:46-96`、`ForeverStoryFrameworkComponent.cpp:1175、:1420`、`UI/InventoryWidget.cpp`、`ShopWidget.cpp:53`）。
- [ ] **Core 和 UE 各算一份的几何规则和常数**：路面/车道分节规则"每节 [0.75,1.5]×unit"抄了 5 份(Core 一份、UE 四份，不一致时车道节点和路面节对不上)；墙洞位置、墙体内缩、园区围墙分段、法线朝向表各两份；墙厚、板厚、地图比例 1000 散在多个宏里；C++ 和材质生成脚本之间靠注释同步的常数(天空拍摄方向、锚点周期、波纹注入上限)。几何规则放进 Dependence 或由 Core 导出结果，UE 只读（`Core/map/map.cpp:2454`、`Core/map/building.cpp:50-64、:1515`、`Core/map/zone.cpp:201-275`、`Forever/Framework/ForeverRoadnetFrameworkComponent.cpp:22、:455`、`Forever/Element/BuildingElement.cpp:44-68`）。
- [ ] **电梯状态在 Core、推进在 UE 的建筑 Actor 里**：没有 Actor 的楼、CoreTest、跳时间时电梯永远在运行中；速度是 UE 框架组件的默认值，建筑 mod 给不了；`fromZ/elapsed/Advance` 没有读者却进存档。积分挪进 Core（`Forever/Element/BuildingElement.cpp:1570`、`Core/map/cabin.h:42`）。
- [ ] **成年年龄 18 在七八处各写一份**，其中一处是可调政策，政策一调各处就对不上（`Core/polit/policy.h:25`、`populace/household.cpp:41`、`society/society.cpp:32`、`populace/demography.h:18`、`traffic/traffic.cpp:33`、`map/map.cpp:1964`、脚本）。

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
- [ ] **`Player` 上的死代码**：生命值那一套(`TakeDamage/Heal/IsDead`)没有调用方却还在进存档；`Story::Tick` 空函数；`Product::SetWholesalePrice` 无人调用；`industry.cpp:670` 留着旧存档兼容分支（`Core/player/player.h:105-114`）。
- [ ] **配置和 mod 管理**：`WriteConfig` 整文件重写(手写注释第一次开始游戏后全丢；版本不符而没被发现的 dll 的 mod 连参数一起被删)；开局校验规则("路网/取名必须且只能一个"等)写在 UE 桥接层，直接进关卡和 CoreTest 用不上；直接 PIE 进 World 关卡不挂载 mod 的 UE 内容(`/Sample/...` 全部加载失败)；`ResetInstanceCounters` 每次开局把每个启用的 mod 临时构造一遍(读文件的 mod 多读一遍)（`Core/common/config.cpp:84-100、:910-968`、`Forever/Mod/ForeverConfigBridgeSubsystem.cpp:194-234`、`ForeverModSubsystem.cpp:114`、`Core/common/save.cpp:130`）。
- [ ] **存档读取对坏数据的防护不统一**：多处按读到的数直接分配，截断或损坏的存档可能先申请几个 G；UE 侧按文件头的未压缩长度直接分配(上限 2GB)。统一带上限检查（`Core/map/map.cpp:5763-6807`、`Forever/Mod/ForeverSaveSubsystem.cpp:240`）。
- [ ] **随身状态与市民绑定**：现在身上的武器、弹匣余量、激活的是哪把都记在全局唯一的 `Player` 身上，不属于某个市民，切换操控别的市民后用的还是同一套。同样挂在 `Player` 上的还有五个物品槽(背包和手里的东西)、导航目标、正在放的音轨、手机和已打开的 app，换人后都原样跟到新角色身上；NPC 因此不能持有任何物品。要改成每个市民各有一份，切换操控时跟着换，`Player` 只留"当前操控谁"（`Core/player/player.h:93-99、:259、:274-284`、`ForeverWeaponComponent.md`、`ForeverCharacter.md`）。
- [ ] **原材料分配**：`StartProduce()` 的 `overallRatio` 按整个工坊统一限制，多条产线争同一种紧缺原料时怎么分要重新设计（`manufacture.md`）。
- [ ] **物流在跨天时瞬间结算，白天的卡车只是表现**：货在跨天那一步由 `Industry::Distribute()` 一次分完(工厂、独立仓库、进口 → 商店仓库和工坊原料仓)，然后把当天的送货目的地和件数写给组织脚本(`delivery[i].address/quantity`)，上午 10 点组织脚本再派员工开卡车把这些目的地跑一遍(delivery 任务，文档里自己写着"纯视觉")。卡车到没到和货无关：玩家把司机打死、把车开进海里，货早就在对方仓库里了，物流不受任何影响。方向是让货跟着车走：跨天只定"今天谁给谁送多少"，货装车时离开发货方、卡车到了才进收货方，车没到就没货(商店缺货、工坊缺料)；要一起定的：车没开到时怎么补(改天重送还是进口顶上)、损失算谁的、跳时间期间和玩家不在附近(车由 Core 推算)时怎么算、进口的货要不要也有车（`Core/industry/industry.md`"物流"、`Core/society/economy.md` 的 `RunServices`、`Resource/Story/organization_farm.script` 等三份送货脚本）。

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
- `Forever_UE/Resource/Story/` 下 56 个脚本全是 Basic 各 mod 的内容，其中 `citizen_common.script` 写死载具种类 "car"，武器和手雷脚本引用 `/Game/Asset/Core/Sound/*`、`/Game/Asset/Basic/Effects/Weapon/*`。

属于主程序通用资源、不用动的：关卡、输入资产、设置界面的蓝图、参数集(`MPC_Water/Wind/Weather`)、渐变模板目录、`PureColor`、`M_Terrain`、音乐的声音类。

### 五、骨架和资产约定(mod 的资产必须照着做)

- 人物骨骼名 `head/pelvis/spine_03/thigh_l/r/foot_l/r/hand_l/r`，mod 的身体骨骼必须和默认人物完全一致。
- 载具第一视角的插槽名 `seat_driver`；门的原生动画按骨骼名(`leaf` 开头或叫 `panel`)驱动；窗网格 -Y 朝室外(`Dependence/map/feature.h:134` 的注释写反了)。
- 逐实例数据位：外墙对齐贴图读 5 个数(`M_Building`)、窗玻璃读第 5、6 位(`M_WindowGlass`)、灯罩读第 0 位(`M_RoomLamp`)、路面读 6 个数(`M_RoadUnit`)、渐变占用自定义图元数据第 0、1 位；mod 的材质想要这些效果必须从主工程的母材质派生或照同样的数据位自己做，这些约定只写在主程序文档和工具 README 里，mod 文档里没有。
- 地面高度 20 厘米(假定人行道高 20 厘米)、地面材质参数名 `Frame`；风的参数集 `MPC_Wind` 要硬引用主工程资产。
- 手机画布字体写死 `Microsoft YaHei`。
