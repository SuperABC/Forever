# scheduler_mod.h / scheduler_mod.cpp

## 职责

`SchedulerMod`：每个市民挂一个的行为调度器定义，负责**下班之后**的行为。上班行为完全由`Citizen::GetJob()`负责(`Populace::Tick`驱动`Job::DailyPlan`/`ExecNode`)。

## 关键设计

- 结构和`JobMod`一致：`DailyPlan(currentTime, request)`生成今天的调度表，直接写进`this->plans`(节点名->今天触发的具体时间)；`ExecNode(node, request)`执行一个到期节点，直接`new Change*`写进`this->changes`(所有权留在这个mod实例身上，不转移给调用方)。这套调度机制和milestone/JSON完全独立，见`Core/society/job.md`"DailyPlan/ExecNode"一节。
- **`plans`/`changes`是mod实例自己的成员字段**：分配/写入/析构全程在同一侧，Core侧只读、不`delete`里面的`Change*`，和`BuildingMod::floors/singles/rows`同一个跨DLL安全模式。
- **`occupantName`**：当前绑定的市民姓名，由`Scheduler`在调用`DailyPlan`/`ExecNode`/`SelectService`前经`SetOccupantName`(同`JobMod`，见`common/mod.md`"跨DLL的内存")同步进来，mod只读，供构造需要知道"是谁"的`Change`使用，和`JobMod::occupantName`同一个用途。
- **`SelectService(category, options, wealth, assigned)`**(2026-12-16)：决定自己这个市民今天去哪一档买服务(吃饭：餐厅/路边摊/超市)。他今天在某个大类里真的要买东西时Core问一次，排在当天的`DailyPlan`之后，当天生效；每天重新问，不存档。
  - `options`：今天全城有供应的各个质量档(`ServiceOption`：这一档的最低单价、质量)，按质量从低到高；同一档有很多家时，具体去哪家仍由Core按各家份数分。`wealth`是他自己的资产(账户余额+存款+国债本金，分，可以为负)。`assigned`是Core已经按规则替他选好的下标(买得起的档里按质量加权随机，见`Core/society/economy.md`"选档")。
  - 返回要去的下标，默认原样返回`assigned`=不改；越界时Core打警告、按`assigned`。可以选买不起的档，钱照扣，账户会变负。选的档卖完了，Core先退到更低的档，再放宽到买得起的最高档(选的档更高就以它为准)。
  - 不会问：玩家正在操控的市民(他不自动买)、今天全城没有供应的大类、今天不用买。每天吃多少、预算怎么算归service mod，这里改不了。
  - 例：省钱的人总去最便宜的一档，`return 0;`；有钱(超过10万元)才去最好的，`return wealth > 10000000 ? (int)options.size() - 1 : assigned;`。
- **基础属性和外观**(2026-12-22)：日程mod就是这个市民的"人设"，除了行为还可以声明他的基础属性。全是mod实例自己的字段，Core只读；**空/0=不指定**，不指定的由主程序自己定。
  - `gender`(`"male"`/`"female"`，或`"男"`/`"女"`)、`birthday`(带日期的写法，如`"2000-08-31"`)：**只对`spawn_npc`创建的市民生效**。开局生成的市民、新生儿、迁入者的性别生日在分配日程之前就由人口系统定好了(牵涉配偶、亲子、取名)，不会被日程mod改。
  - `height`(成年身高，厘米)、`weight`(成年体重，公斤)：不指定时主程序按性别的标准值随机。15岁以前的身高体重由主程序按成长曲线从成年值推算(`Core/populace/citizen.md`"身高体重")，mod不用管年龄。
  - `avatar`：头像图片(`Resource/Avatars/`下不带扩展名的相对路径，或`/`开头的UE贴图)，或`/`开头的骨骼网格。是骨骼网格时主程序核对骨骼和它的人物骨架一致后直接当角色，不显示头像方块(`Forever/Player/ForeverCharacter.md`"身体")。骨架要**和内置人物骨架完全一致**：骨骼数量、名字、父子关系都相同(顺序、参考姿势可不同)，不通过就退回小白人并警告；主程序还会按名字找`head`(第一人称相机/头像)、`pelvis`(死亡镜头)、`foot_l`/`foot_r`/`hand_l`/`hand_r`(碰水时的手脚动画)，见`Forever_Mod/README.md`"骨骼和插槽名"。人物网格的材质还要避开流式渐变占用的图元自定义数据第1位(见同一节)。被打死倒地用的物理资产看这个网格资产自己挂没挂：挂了用它的，没挂借主程序默认身体的；UE导入时自动生成的那份很粗、倒地僵硬，不打算自己调就别带(同文档"布娃娃")；不指定时是小白人加头像方块、自动挑头像。
  - `SetCitizen(female, born)`：这个市民的性别、生日定下来以后调一次(只在新建市民时，读档不调)，随后Core读`height`/`weight`/`avatar`。要按性别或年龄决定的属性在这里填(例：`avatar = female ? "/Mod/Girl.Girl" : "/Mod/Boy.Boy";`)，这里可以用`GetRandom`(Core已经切到这个mod实例的随机流)。和性别无关的直接在`SetProperty`里填。
  - **优先级**：`spawn_npc`里写了的字段 > 日程mod声明的 > 主程序自己定。所以可以用`spawn_npc`造出和他的日程mod声明不一样的人。
  - 定下来的值存在Core的市民身上并随存档保存，mod自己不用存。
- **分给多少人**由注册时的几个static函数决定(权重`GetPower`、保底人数`GetCount`、保底条件`AcceptCitizen`)，见`scheduler_factory.md`。
- **`SetProperty()`两段式**：具体子类在这里填`scriptModName`/`milestoneNames`，不在构造函数里赋值。Script配置和`JobMod`/`OrganizationMod`同一套"mod自己声明意图，Core只读"的字段模式。
- `request`(`RequestHandle`)：向Core发起查询的句柄，同`JobMod::DailyPlan`，不需要这个能力可以忽略。

## 依赖关系

- 依赖：`common/mod.h`、`common/utility.h`(`Time`)、`common/handle.h`、`Change`(前向声明)。
- 被谁依赖：`scheduler_factory.h`创建它；`Core/populace/scheduler.h`消费它；具体实现在`Source/Basic/populace/scheduler_basic.*`。
