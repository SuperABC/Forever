# ForeverStoryFrameworkComponent

## 职责

Story域的UE层接线点。`Core/story`的`Script`/`Story`只做纯C++的匹配/求值，不感知UE；这个组件负责：

- 各类事件的广播入口（构造`Event`后调 Core `ScriptRuntime`；遍历/匹配/执行都在 Core，见`Core/story/runtime.md`）；
- `Dialog`的排队展示（`SectionSpeakingWidget`/`SectionOptionWidget`）与后台对话（Core 的`ScriptHost::ShowDialog`回调到这里）；
- Core层做不到（需要Actor/Controller/Widget）的Change效果（Core `ScriptHost::ApplyEffectChange`回调到`AForeverFrameworkActor::ApplyScriptEffectChange`）；
- Core `ScriptRuntime`的计时器接线（`ApplyCreateTimer`/`ApplyRemoveTimer`/`FireExpiredTimers`等只是委托）；
- 系统变量（时间、玩家所在位置）的写入。

`Init(Story*)`时创建`FForeverScriptHost`和`ScriptRuntime`（绑定当前`WorldDomains`）；`Init(nullptr)`（EndPlay）先释放它们，之后 story 为空时所有广播/查询都直接跳过。

## 生命周期

- 本组件是`AForeverFrameworkActor`的默认子对象，没有自己的`Tick`；由Actor在生成阶段/每帧调用。
- `Init(Story*)`只存指针（不持有所有权），由`AForeverFrameworkActor::EnsureStoryGenerated()`在`Story::Init()`之后调用：新游戏在"加载并执行主线剧情"这一格、读档在"恢复存档"阶段。
- `BroadcastGameStart()`由`AForeverFrameworkActor::StartOpeningStory()`在"加载并执行主线剧情"一格调用（只在`bGameStartPending`为真的新游戏调用），不在本组件`BeginPlay()`里：
  那里`story`还是空的，而且新游戏的`game_start`要等全城建筑外壳建完才广播。读档脚本状态恢复成功时不广播，恢复失败则整次读档失败、不回退到新游戏。
- `BeginPlay`注册`Script::SetDestroyedCallback`：某个`Script`析构时通知本组件（`HandleScriptDestroyed`）——把队列里属于它的条目移掉、置正在执行的选项为已取消，并按队头是否变化刷新前台/后台对话。
- `AForeverFrameworkActor::EndPlay`在删除Core各域**之前**调`Init(nullptr)`断开：之后的广播和系统变量写入因`story`为空直接跳过，不会碰到即将释放的Core对象。
- 组件自己的`EndPlay`（`CORE_GUARD_ALWAYS`）清掉`Script`的析构回调、`activeDialogExecutions`和`dialogSelectDepth`，删掉`actorChangeCache`里缓存的Change、清`expressionCache`/`actorStates`，
  清后台对话计时器和`backgroundQueue`，停掉前景/后台语音。之后`Super::EndPlay`。

## 事件广播入口

所有入口都复用`ProcessScriptActions`，并现场构造`RequestImplement`（供`WrapScript`反查Core状态，如"随机挑一个citizen"，生命周期只覆盖这次同步广播）。执行Change时不在屏幕上打任何调试消息，要看执行了什么在脚本里加`debug_print`。

- **`BroadcastGameStart()`**：开局调用一次。先`UpdateSystemTime()`（保证第一个事件就能读到时间），主线走`Story::BroadcastGameStart`，
  其余所有"独立持有Script"的对象走`BroadcastToAllScripts(includeMain=false)`，否则它们的`game_start`里程碑永远不会触发（市民"敲门"等选项全靠它）。
  主线广播结束、全员快照开始前就调`Script::SetStartQueueEnabled(true)`：主线阶段新建的脚本由全员广播覆盖；
  全员广播阶段新建的脚本（如市民`game_start`里`grant_vehicle`出的私家车）不在快照里，但会进补发队列，
  否则它们的`game_start`（包括`vehicle_basic`加的"上车"选项）永远不会触发。
- **`BroadcastToAllScripts(event, requestImplement, includeMain)`**：依次发给主线（可选）、每个`Organization`/`Job`、每个市民`Scheduler`、每辆车、有Script的门、电梯轿厢和门口（`ElevatorCabin`/`ElevatorFront`）、建筑/房间/园区实体脚本、
  以及资产脚本（玩家身上/estate/地上`worldAssets`/房间里的资产，含容器内容；`game_start`时对已`IsScriptStarted()`的跳过并置位，之后新建资产靠`StartAssetScript`补发）。
  `BroadcastGameStart`、`BroadcastGlobalMessage`、`BroadcastWeatherChange`、`BroadcastSpeakingFinish`共用。
  发给每个脚本之前先问`Script::ListensTo(事件类型)`，不监听的直接跳过(省掉建上下文和逐个里程碑求触发条件)：全城约两万个脚本，绝大多数没有某种事件的触发器。
  被跳过的脚本里别的事件类型的触发器，条件表达式这次不求值(条件里读`$$system.random`会影响随机序列)。
- **`BroadcastGlobalMessage(message, category)`**：`global_message` Change触发，发`GlobalMessageEvent`给全部Script（含主线）；category(逗号分隔的脚本类别，空=全部)限定只遍历那几类，`BroadcastToAllScripts`按位掩码跳过不需要的类别。嵌套深度`globalMessageDepth`超过`kMaxGlobalMessageDepth`(8)时丢弃并警告，防止里程碑互相触发无限递归。
- **`BroadcastWeatherChange(weather, intensity)`**：天气的类型或强度变了（自动随机换或`change_weather`）时由`AForeverFrameworkActor::Tick`调用，发`WeatherChangeEvent`(带变化后的类型和强度)给全部Script（含主线）；读档不广播。
- **`BroadcastSpeakingFinish(label)`**：一句带label的台词播完时由`AdvanceDialog`/`AdvanceBackground`调用，发`SpeakingFinishEvent`给全部Script（含主线）。
- **`OptionDialog(name, option)`**：玩家点击`MeetOption`选项时调用，构造`OptionDialogEvent`。匹配主线Script，再按`name`分别尝试：市民（其`Scheduler`脚本和`Job`脚本，工作中的市民在Job脚本里加选项）、
  车辆（`Traffic::FindVehicleByName`）、门（`Map::FindDoorByName`）、场景里的资产（`AssetFramework::FindElementByName`）、电梯轿厢（`Map::FindElevatorCabinByName`）、电梯门口（`Map::FindElevatorFrontByName`），命中哪个就额外匹配哪个的Script。
- **`BroadcastCitizenDecease`**（两个重载，字符串版转到事件版）：市民死亡时调用，匹配主线Script + 死者自己的`Scheduler`脚本（死亡只销毁UE侧Actor，Core里的`Citizen`和`Scheduler`还在）。
  不做通用的"任意Event广播给任意Script"机制，原因见`Player/ForeverWeaponComponent.md`。
- **`BroadcastMeeting(citizen, bStart, party, address)`**：党代会开始/结束(`meeting_start/end`)，由`ForeverFrameworkActor`的`onPoliticsTicked`对每个党员调用，只发给该市民自己的`Scheduler`脚本；`$$local.home`取自`citizen->GetRoom()->GetAddress()`，见`event.md`。
- **`BroadcastNpcArrive(citizen, room)`**：由`UForeverPopulaceFrameworkComponent::ReportArrival`调用，发`npc_arrive`给该市民自己的`Scheduler`脚本和`Job`脚本，嵌套深度`npcArriveDepth`超过`kMaxNpcArriveDepth`(8)丢弃并警告。
- **`BroadcastExecuteTask(citizen, task, destination)`**：员工接到组织任务，只发给该员工的Job脚本。
- **`BroadcastTaskComplete(org, task, destination, worker, origin)` / `BroadcastTaskFailed(..., reason)`**：单程任务到达/失败，只发给派任务的组织自己的脚本(`org->GetScript()`)。
- **`BroadcastToVehicle(event, vehicle)`**：只发给这辆载具自己的Script（`enter_stop`/`leave_stop`/`enter_vehicle`/`leave_vehicle`）。
- **`BroadcastPlayerLocation(event, kind, name, entering, target)`**：玩家进出园区/建筑/房间的Trigger盒回调里调用。先更新系统变量`system.player.zone/building/room`（进入写名字；离开时只有当前值还是这个名字才清空，
  避免"先进B后离开A"的回调顺序把刚写进去的B清掉），再把事件**只发给`target`**（被进出的那个实体自己的Script，为空=没挂脚本）。
- **`NotifyPuzzleFinished(event)`**：小游戏结束时由`UPuzzleWidget`调用，给`ApplyStartPuzzle`记下的启动脚本（`puzzleOwnerKey`）发`puzzle_result`，事件里是已展平的结果字段，脚本用`$$local.<展平名>`读。
- **运行时新建脚本补发game_start**(2026-12-13)：`BroadcastGameStart`在全员广播开始前调`Script::SetStartQueueEnabled(true)`；之后新建的市民/岗位/载具脚本登记进Core的队列（包括开局全员`game_start`里新建的），
  `StartPendingScripts()`(框架每帧和跳时间每一步在`StepWorld`之后调)逐个取出补发，物品和武器脚本跳过，见`Core/story/script.md`"运行时补发game_start"。
- **资产事件**：`StartAssetScript(asset)`给新资产（含容器内容）补发`game_start`；`NotifyAssetEvent(root, bGet, result, sender)`对root及递归容器内每件资产各发`get_asset`/`lose_asset`
  （先摊平成快照再发，事件处理里的Change可能改动容器；`sender`非空发给执行Change的脚本，为空发给资产自己的脚本；屏幕左上角显示"获取/失去 xxx"，嵌套深度`assetEventDepth`上限8）；
  `NotifyAssetResult`用于没有具体资产实例的失败（只按类型发给`sender`）。
- **`UpdateSystemTime()`**：把游戏时钟写进系统变量`system.time.year/month/day/hour/minute/second`；全局设置字典的变更计数变了时，把整份字典写进`system.setting.<键>`(见`Core/player/settings.md`)；`AForeverFrameworkActor::Tick`每帧在`Player::Tick`推进时钟后调用。

## UE相关的Change执行

Core层`Story::ApplyChange`不认识`AActor`/`APlayerController`/UMG Widget，下列Change不放进它的分派链，由`AForeverFrameworkActor::ApplyChange`统一收口后转发到本组件的`public`方法：

- **`ApplyControlChange`**：求值目标市民姓名，`UForeverPopulaceFrameworkComponent::FindOrSpawnCitizenByName`（找不到则强制生成，不看距离），`APlayerController::Possess`切换操控权，
  移动模式/Input Mapping切换由`ACitizenElement::PossessedBy`自动完成；`Citizen::ActivateStats`实例化被操控市民的动态属性（饱食度）；
  最后`UForeverBuildingFrameworkComponent::RequestFreezeUntilLodSettled()`冻结世界直到建筑近处LOD队列清空，避免玩家先掉到没有细节的地面上。
  这一套在公开的`PossessCitizenByName(name)`里，剧情脚本的change_control和死亡复活(`UForeverDeathFrameworkComponent::Revive`)共用。
  **开车/坐车中换人**(2026-12-15，只在`ApplyControlChange`里)：先强制下车再切换，原来的角色用`UForeverPopulaceFrameworkComponent::WalkHomeFromHere`从下车的地方走回家；目标找不到就不下车，目标就是自己时只下车。
  **步行中换人**(2026-12-27)：换走前记下旧角色(`ACitizenElement`)的位置并结束它的Core行走；玩家在房间里就把旧市民的`currentRoom`设为玩家当前房间，否则清掉房间/绿化并写回旧角色脚底的3D坐标，不再留着玩家接手前的旧房间。
- **`BroadcastToEveryone(event)`**：已经填好字段的事件发给全部Script(含主线)，`player_decease`/`player_revive`用。
- **`ApplyStartPuzzle`**：求值小游戏id和可选`param`（没写就是空串，不求值），转给`AForeverPlayerController::GetPuzzleWidget()->StartPuzzle(id, param)`；只有返回true(真的启动成功)才记下启动脚本的稳定键`puzzleOwnerKey`。启动被界面状态拒绝或Puzzle构造失败时旧局还活着，结果仍发给旧脚本；新局成功顶替旧局不算给旧脚本发结果(用户确认等同关闭按钮退出)。
  `param`是每次启动由剧情传入的动态参数（经`Puzzle::SetParam`→`PuzzleMod::SetParam`），跟`config.json` `puzzle_mods`的静态args是两回事，也不进存档（谜题进行中不能存档）。
- **`ApplyEnterVehicle` / `ApplyBoardVehicle` / `ApplyLeaveVehicle` / `ApplyForceLeave`**：求值载具名后转发给`UForeverTrafficFrameworkComponent`的同名方法（`ApplyForceLeave`的载具名可为空，`bForce=true`）。
- **`ApplyOpenShop`**：由执行Change的Job脚本反查所属组织，打开商店界面并让它记住该组织（购买时付款给它）。
- **`ApplySpawnActor`**（`spawn_actor`，2026-11-18；2026-12-10改）：求值`assetPath`/`animPath`(`UModAssetSubsystem`加载；给网格就用引擎的网格Actor，`ModProp::ActorClassOf`/`SetupActor`)/`position`/`direction`(+X朝向)/`scale`/`speed`/`lifetime`，`SpawnActorDeferred`生成。`Instigator`=触发这次执行的Actor(`GetEventSender()`，是Pawn就用它，否则用它的Instigator)，没有就是玩家当前操控的Pawn。生成后`RegisterActorOwner(actor, context)`登记它属于执行这个Change的脚本；`speed`>0且Actor带`UProjectileMovementComponent`时在`FinishSpawning`之前写`InitialSpeed`；`lifetime`>0时`SetLifeSpan`。加载不到类/位置无效：打Warning跳过。
- **`ApplyPayWage`**：该组织给被操控市民发一笔工资（`Economy::PayWage`，代扣所得税）。玩家有没有真的去上班不影响每日工资结算，这是手动打工额外拿的一份。

## Dialog展示：排队 + 分支选项

`ShowDialog(dialog, context)`把`dialog->GetDialogs()`展平成`FPendingItem`队列（`pendingQueue`）：

- **求值必须在`EnqueueDialog`里同步完成，不能延迟到显示的那一刻**——`context.local`指向调用方栈上的运行时`Event`，函数返回后就是悬垂指针。普通台词当场`EvaluateText`存成`speaker`/`content`/`label`/`background`；
  分支选项当场求值每个`Option::GetOption()`的显示文本，原始`Option`（连同嵌套`dialogs`/`changes`）整份拷贝存进`FPendingItem`供选中后使用。入队的`context`强制清空`local`（`self`/`system`指向长期存活的Script，不受影响），
  代价是分支选项的嵌套内容没法再引用`local.`前缀变量；真需要时得把值提前求值烘焙进某个Script的变量池，而不是延长Event的生命周期。
- **condition**：`Dialog`自己的`condition`为假则整段不展示（求值时机是入队这一刻，所以同一个里程碑里排在前面的changes已生效）；分支的`Option::GetCondition()`为假的选项不出现，全被过滤则整个分支跳过。
  因此`SelectDialogOption(index)`的`index`是过滤后选项数组的下标。
- 队列为空时入队立刻显示；非空则排到队尾——多个Script同时广播`game_start`都命中对话时会一条条弹出，不互相覆盖。
- `AdvanceDialog()`关闭当前台词、推进到下一项；带`label`的台词播完后广播`speaking_finish`（先弹出队首再广播再显示下一项，广播命中的里程碑若又弹对话会排到队尾）。
- `SelectDialogOption(index)`执行被选中`Option`的`GetChanges()`，把它的`GetDialogs()`插到队头紧接着播放（多个嵌套Dialog保持相对顺序，`insertCursor`递增）。队首不是分支或`index`越界时no-op。
- `ShowCurrentItem()`按队首是台词还是分支调`ShowLine`/`ShowOptions`，并切`UIOnly`输入模式（避免Pawn的Enhanced Input同时响应，例如空格同时绑了Jump和"推进对话"）；
  `widgetToFocus`必须是当前显示的Widget，因为空格推进走`NativeOnKeyDown`需要键盘焦点（见`UI/SectionSpeakingWidget.h`）。
  **焦点规则(2026-11-28)**：后台对话不碰焦点；前台对话抢焦点，结束时还给对话前的状态。
  - 从"没有前台对话"进入时(`bForegroundDialogActive`由false变true)记下对话前的`bShowMouseCursor`和Slate键盘焦点控件(`savedFocus`，弱引用)。
  - 队列清空时：`bForegroundDialogActive`为false(只有后台台词)就直接返回，输入模式/鼠标/焦点/MeetOption都不碰——否则在手机里回复短信触发的后台对话会把手机的焦点抢走。
  - 前台对话刚结束：隐藏两个Widget、MeetOption恢复`Visible`；对话期间别人接管了焦点(当前键盘焦点不在两个对话Widget里、也不是游戏视口，比如分支选项里`open_shop`/`start_puzzle`打开了商店/小游戏)就不动；
    否则对话前在UI里(鼠标显示且原控件还可见，比如手机)就`FInputModeUIOnly`+`SetKeyboardFocus`还给原控件，对话前在游戏里就调`AForeverPlayerController::RestoreGameInputOf`(没有独占mod界面时切回`GameOnly`并显式`SetFocusToGameViewport()`，
    UI点击会把Slate焦点转到按钮上，光改`SetInputMode`不会抢回来，鼠标隐藏后Look收不到鼠标移动；有独占mod界面时回到它的GameAndUI)。
    原控件是游戏视口本身(对话开始时正按着Alt显示鼠标)也算"在游戏里"。
  - 判断"之前在UI还是游戏"靠`bShowMouseCursor`：所有面板打开时都是显示鼠标+UIOnly，关闭时都走`RestoreGameInput`(隐藏鼠标+GameOnly，有独占mod界面时是显示鼠标+GameAndUI)。
  对话展示期间`MeetOptionWidget`临时`Collapsed`，前台对话播完恢复`Visible`。
- `IsDialogActive()`（队列非空）为真时不允许存档，对话队列的中间状态不进存档。

### 对话历史(2026-12-13)

对话进队列(`EnqueueDialog`求值)的那一刻就写进Core的`Story::GetDialogHistory()`，没播完、被跳时间清掉的也在。数据结构和搜索见`Core/story/dialog_history.md`，面板见`UI/DialogHistoryWidget.md`。
- **分组**：`ProcessScriptActions`按`Script::FindDialogMilestone`把同一批动作里同一个milestone的连续几段对话交给同一个`FDialogHistoryGroupRef`(`ShowDialog`的第三个参数)；换了milestone、或者查不到milestone(mod注入的)就另开一组。每次`MatchEvent`各是一批，所以同一个milestone再触发一次就是新组。直接调`ShowDialog`不传组时，这段对话自己一组。组在第一条要记的前景内容出现时才建(`BeginGroup`)。
- **来源**：`ShowDialog`第一次处理这一组时`ResolveHistorySource`：`context.local`是`option_dialog`时按`OptionDialog`同样的顺序查点的对象，取显示名——市民(名字)、载具(`Vehicle::GetDisplayName`)、门/电梯轿厢/电梯门口(`GetInteractName`)、物品(`Asset::GetDisplayName`)，连同点的选项记进组里；查不到就留空(界面上算"其他"，标题显示第一句)。
- **记录**：`EnqueueDialog`的`bParentRecord`(顶层true)和`Dialog`/台词/选项的`record`逐层取"与"(规则见`Dependence/story/dialog.md`"历史记录")。台词：背景的`AddBackground`，前景的`AddLine`；死亡期间被丢掉的后台台词不记。分支：只把要记的选项交给`AddOptions`，`FPendingItem::optionHistory`记每个选项在历史选项里的下标(-1=不记)、`historyLine`记这一行。
- **选中**：`SelectDialogOption`在选中的选项记过时`ChooseOption`标出；嵌套对话沿用这一组(`FPendingItem::history`)，`bParentRecord`传选中选项记没记。

### 跳时间清空对话(2026-12-13)

`ClearDialogsForTimeSkip()`：`AForeverFrameworkActor::BeginTimeSkip`一开始调用(睡觉、jump_time、强制睡觉、死亡复活都走它)。做的事和`AbortDialogsForDeath`一样(两条队列、背景计时器、两路语音、三个对话控件、前景对话占的输入和焦点)，不广播`speaking_finish`；前景对话收起过MeetOption的再把它露出来(玩家死着时不碰，由死亡流程管)。死亡期间攒下、等复活再播的前景对话也一起清掉。跳的过程中新触发的对话照常排队，跳完播。被清掉的内容在对话历史里查得到；带选项的对话由脚本设计成选了选项或speaking_finish之后才清option，打断了回去重新对话即可(见`Dependence/story/dialog.md`)。

### 玩家死亡期间(2026-11-28)

`IsPlayerDead()`(问`UForeverDeathFrameworkComponent`，慢镜头/结算界面/跳时间复活都算)为真时：
- 死亡接管时`AbortDialogsForDeath()`：清空`pendingQueue`和`backgroundQueue`、停后台计时器和两条语音、收起三个对话控件；前台对话正在显示的话把输入还给游戏(`RestoreGameInputOf`)，`savedFocus`作废(对话前开着的手机等面板已经被`CloseGameplayPanels`关掉)。被丢掉的台词不广播`speaking_finish`。
- 死亡期间`EnqueueDialog`直接丢掉后台台词；前台的照常入队，但`ShowCurrentItem`一进来就返回，不显示。复活后`ResumeDialogsAfterRevive()`从队首开始显示。
- `ApplyStartPuzzle`/`ApplyOpenShop`打Warning后不执行，`OptionDialog`直接返回。

### 后台对话

对话list里普通台词可写`"background": 秒数`(大于0)：屏幕上方的`UBackgroundSpeakingWidget`显示，不抢操控（不切输入模式、不显示鼠标、不藏MeetOption），只靠计时结束。和前台是两个独立显示槽，可同时显示。

- **等待规则**：后台等前台，前台不等后台（f1 f2 b3 f3：f2结束后b3和f3同时出现）。
- **实现**：后台条目照常按序排在`pendingQueue`；`ShowCurrentItem`开头把队首连续的后台条目转进`backgroundQueue`（能排到队首说明前面的前台都播完了），再显示下一条前台。整个list都是后台条目时不会弹出前台界面。
- **时长**(2026-11-29)：这一句有语音且解析得到时，显示时长=语音时长+0.4秒(`PlayVoice`返回`USoundBase::GetDuration()`，循环/未知时长当没有)；没有语音或解析不到才用脚本里的`background`秒数(`background>0`仍是"这是后台台词"的标记)。`speaking_finish`在这一句到时撤下时才发。
- **前后台互斥靠脚本**：引擎里前台不等后台，要避免两边同时说话，就在脚本里用`speaking_finish`的label串起来(后台最后一句带label，下一段前台等这个label；新手教学`tutorial.script`的写法)。
- **计时**：`ShowCurrentBackground`用世界计时器`backgroundTimer`，跟随时间缩放，暂停时冻结；同一句重复调用(条目id没变)直接返回，不重设计时器；到时`AdvanceBackground`弹出队首、先显示下一条再广播`speaking_finish`（避免广播命中的里程碑往`backgroundQueue`追加台词时重复启动计时）。控件没配置时照样计时推进队列。
- 后台对话不算`IsDialogActive()`（不阻止存档），存档时丢弃；`TogglePause`也不因它拒绝暂停。
- 带`interrupt`的后台台词轮到它时不排到`backgroundQueue`队尾，而是打断正在播的那句，见下面"打断"。

### 打断(2026-11-30)

台词写`"interrupt": true`(`Dependence/story/dialog.md`"打断")：**轮到它时**不等别的对话。同一个Dialog里仍按顺序走，排在它前面的条目(包括后台等前台的规则)要先走完。
- **入队**(`EnqueueDialog`)：开头连续带`interrupt`的那几句插到`pendingQueue`队头，顺序不变；从第一句不带的开始，后面全部(带不带`interrupt`都一样)照常插到`insertIndex`，后面带`interrupt`的句子等走到队首时才打断。
  - 插到队头时，原来正在显示的前台台词或分支被挤到后面，相当于塞回队列；之后从头显示，语音从头播，因为前台本来就要玩家点击确认读完。
  - `EnqueueDialog`有插队头时返回true，`ShowDialog`据此`ShowCurrentItem()`。`SelectDialogOption`的嵌套对话走同一个`EnqueueDialog`，末尾本来就会`ShowCurrentItem()`。死亡期间照常入队、不显示。
- **前台**：轮到它时它就是`pendingQueue`队首，和普通台词一样显示。区别只在开头那几句能插到别的对话前面。
- **后台**：`ShowCurrentItem`把队首连续的后台台词转进`backgroundQueue`时，带`interrupt`的(连续几句一组，保持顺序)交给`InterruptBackground`插到`backgroundQueue`队首，不带的照常排队尾。
  - 当前有后台台词在播(队首`id==backgroundVoiceItem`且`backgroundTimer`开着)时，先取它的剩余时长`GetTimerRemaining`和已播时长`GetTimerElapsed`。
  - 剩余不到`kBackgroundInterruptMinRemaining`(2秒)：直接弹掉作废。它带label照样广播`speaking_finish`，算它播完了。`InterruptBackground`只返回label，由`ShowCurrentItem`转移完、后台换好之后再广播，然后重新读`pendingQueue`队首显示前台，免得广播嵌套改动正在转移的队列。
  - 否则留在原处，于是排到插队条目后面：`FPendingItem::remaining`=剩余时长，`voiceOffset`累加已播时长。重播时`ShowCurrentBackground`显示`remaining`秒，语音用`PlayVoice(..., voiceOffset)`接着播(文件语音由`ResolveVoice`裁掉前面的PCM，程序化声音不认`SpawnSound2D`的`StartTime`；UE资产才用`StartTime`)。
  - 死亡期间后台台词入队时就丢了，不会走到这里。
- 例子：别的对话还在排队时来了一段`f1 f2 b3(interrupt)`，f1、f2排队尾；f2点掉以后b3转进后台，打断正在播的后台台词。来的是`b1(interrupt) f2`时，b1立刻打断后台，f2排队尾。

### 对话语音

`EnqueueDialog`把求值后的`voice`存进`FPendingItem::voice`，每一项入队时分配编号`id`。`PlayVoice(slot, voice)`先停掉这个槽位的语音，再用`UForeverVoiceSubsystem::ResolveVoice`拿声音、`UGameplayStatics::SpawnSound2D`播放(2D、非UI声音，暂停游戏时跟着暂停；组件播完自动销毁，槽位是弱引用)。
- **前台**(`foregroundVoice`)：`ShowCurrentItem`里队首那一项的`id`变了才重播(这个函数会对同一项重复调用)——是台词就播它的语音，是分支或队列空了就只停。所以点击/空格前进、选了选项、对话结束都会立刻停掉上一句。不会因为语音播完自动前进。
- **后台**(`backgroundVoice`)：`ShowCurrentBackground`同样按`id`播；队列空了停掉。显示时长见上面"时长"，切下一句时没播完的语音被停掉。被打断后塞回的那句从`voiceOffset`秒接着播(见"打断")。
- `EndPlay`两个都停。语音不存档、不影响`IsDialogActive`。

## 计时器

计时器的归属解析、模式解析、到期取项和 `TimeUpEvent` 触发已经全部在 Core 的 `ScriptRuntime`（`Core/story/runtime.md`"计时器"）；本组件的 `ApplyCreateTimer`/`ApplyRemoveTimer`/`ResolveJumpTarget`/`FireExpiredTimers`/`DrainExpiredTimers` 只是转发并包 `CORE_GUARD`。计时器本体和存档仍在 `Story`（见`Core/story/story.md`"计时器"）。

- **归属**：计时器按归属脚本的稳定键（`FindScriptKey`/`FindScriptByKey`，键与`ScriptSaveCodec::CollectScripts`一致）存放，到时只发`TimeUpEvent`给归属脚本，不广播；归属对象不在了就丢弃。
  归属查找和模式解析都在 Core 的 `ScriptRuntime::ResolveTimerOwner` / `ApplyCreateTimer`（`Core/story/runtime.md`）：按 `Script::FindByStableKey` O(1) 查脚本，不再在UE维护 `FindScriptKeySlow`/`scriptKeyCache`。
- **`mode`**：`absolute`（默认，`time`是完整日期，过去时间忽略并警告）、`relative`（当前时间加偏移）、`real`（现实秒数，`Story::CreateRealTimer`，由`AdvanceRealTimers`推进）、`next`（日期是相对天数，钟点是绝对钟点，钟点早于当前钟点就再晚一天）。
  relative/real/next的`time`用`ParseTimerOffset`解析为"天数+钟点"，支持`[Y年]M月D日[ H:M:S]`、`YYYY-MM-DD[ H:M:S]`、纯`H:M:S`；日期按相对天数算（年月日减0年1月1日，日期不限范围，1月40日=39天），所以不用`Time`类解析（它会校验日期范围）。
- 每帧最多处理`kMaxStoryTimersPerFrame`(16)个到时计时器，8点/9点这类几千个岗位脚本同时到时，多出的留到后面几帧。
- `remove_timer`只删执行它的脚本自己名下的同名计时器。

## 依赖关系

- 依赖：`Core/story/story.h`/`script.h`/`dialog.h`/`change.h`/`event.h`/`script.h`、`Core/society/society.h`/`organization.h`/`job.h`/`economy.h`、`Core/populace/populace.h`/`citizen.h`/`scheduler.h`、
  `Core/traffic/traffic.h`/`vehicle.h`、`Core/map/map.h`/`door.h`/`cabin.h`/`front.h`/`zone.h`/`building.h`/`room.h`、`Core/player/player.h`/`asset.h`、`Core/common/implement.h`（`RequestImplement`）、
  `Framework/ForeverFrameworkActor.h`（聚合各domain指针+`ApplyChange`统一入口）、`Framework/ForeverPopulaceFrameworkComponent.h`（`FindOrSpawnCitizenByName`）、
  `Framework/ForeverBuildingFrameworkComponent.h`（`RequestFreezeUntilLodSettled`）、`Framework/ForeverTrafficFrameworkComponent.h`（载具Change）、`Framework/ForeverAssetFrameworkComponent.h`（按名查资产Actor）、
  `UI/SectionSpeakingWidget.h`/`BackgroundSpeakingWidget.h`/`SectionOptionWidget.h`/`MeetOptionWidget.h`/`PuzzleWidget.h`/`ShopWidget.h`、`Player/ForeverPlayerController.h`（持有上述Widget）。
- 被依赖：`Framework/ForeverFrameworkActor.cpp`（`ApplyChange`把各类Change转发进来；广播天气/全局消息/计时器/系统时间）、`UI/MeetOptionWidget.h`（`OptionDialog`）、`Player/ForeverWeaponComponent.h`（`BroadcastCitizenDecease`）、
  `UI/SectionSpeakingWidget.h`/`SectionOptionWidget.h`（`AdvanceDialog`/`SelectDialogOption`）、`UForeverPopulaceFrameworkComponent`（`BroadcastNpcArrive`）、`UForeverTrafficFrameworkComponent`（`BroadcastToVehicle`）、
  建筑/房间/园区的Trigger盒（`BroadcastPlayerLocation`）、`UPuzzleWidget`（`NotifyPuzzleFinished`）。

## 跳时间相关
- `ResolveJumpTarget(change, context, out)`：jump_time目标时刻(和create_timer共用匿名函数`ResolveTimerTarget`)，返回是否需要跳。
- `DrainExpiredTimers(maxIterations)`：把到期的game计时器全部发完(不推进real计时器)，供跳时间每一步使用；`FireExpiredTimers`也走同一个`FireTimerBatch`。

- **`BroadcastCitizenInjured(event)`**：受伤事件，发给主脚本和受伤者自己的Scheduler脚本(同`BroadcastCitizenDecease`)。
- **`BroadcastFleeStart(name, from, destination)` / `BroadcastFleeEnd(name, from, reason)`**：只发给逃跑者自己的Scheduler脚本。

## 短信、党首事件、system.player.name(2026-11-28)
- **`ApplySendSms`**：求值`send_sms`的各字段，用`FindScriptKey(context.self)`记下执行它的脚本，存进`player->GetSms()`。
- **`DeliverSms(controlled)`**：排空`SmsStore`的待投递队列(一帧最多8轮)。收件人是`controlled`(玩家操控的市民)时只在左上角提示"收到 X 的短信"；否则发`receive_sms`给收件人自己的Scheduler/Job脚本(收件人死亡/离城不发)，回复还发给原短信的发件脚本(`FindScriptByKey`，和`NotifyPuzzleFinished`同一套)。规则见`Core/player/sms.md`。
- **`BroadcastPartyLeader(event, citizen, controlled)`**：`party_leader`事件(`action=elected/ended`)发给主线剧情脚本，`citizen`不是玩家操控的市民时也发给他的Scheduler脚本。
- **`UpdatePlayerName(name)`**：每帧同步给`Player::SetControlledName`(手机短信的"我")，变化时写系统变量`system.player.name`(脚本给玩家发短信用`"to":"$$system.player.name"`)。
- **`UpdatePlayerLocation(address, vehicle)`**(2026-11-29)：`AForeverFrameworkActor::Tick`每帧在`UpdatePlayerName`后调，第一次和变化时写`system.player.address`(`Player::GetCurrentRoom()->GetAddress()`，不在房间里为空；驾驶时是车所在的房间)和`system.player.vehicle`(玩家Possess的`AVehicleElement`对应Core `Vehicle::GetName()`，驾驶或搭乘都算，步行为空)。`system.player.room`是房间名(不唯一)，要判断"到没到某个房间"用`address`和`record_object`拿到的地址比；进出房间事件只发给房间自己的脚本，主线脚本用`real`计时器轮询这两个变量(新手教学的写法)。2026-12-11加了第三个参数`position`(玩家Pawn的世界坐标)：写`system.player.position`="(x, y, z)"和`.x/.y/.z`(UE厘米，同其它vec3)，挪动超过10厘米才重写，没有Pawn时不动；`record_object`的`nearest`按它找最近的。
- **`ReclaimDialogFocus()`**(2026-11-29)：手机/背包开着时脚本弹出前台对话(回复短信触发`receive_sms`、使用物品触发`use_asset`)，对话开始时记下的焦点是那个面板；面板关闭时它自己切回`GameOnly`+视口焦点，对话就收不到空格/点击，剧情卡住。所以`UPhoneWidget::ClosePhone`/`UInventoryWidget::ClosePanel`在切回游戏后调静态版`ReclaimDialogFocus(this)`：有前台对话就清掉`savedFocus`/`bSavedCursor`(对话结束回游戏)并`ShowCurrentItem()`重新切UIOnly、把焦点给当前台词/分支；没有对话什么都不做。别的会和脚本对话同时开着的面板关闭时也照这样调。
- **`ForEachScript(includeMain, category, visit)`**(2026-11-29)：从`BroadcastToAllScripts`抽出来的全部脚本遍历(顺序：主线、组织/岗位、市民Scheduler、载具、门、电梯、建筑、房间、园区、资产)，先把要访问的脚本全部收成快照，收完再逐个访问：访问里执行的Change可能往这些容器里加东西(`spawn_npc`加市民、`grant_vehicle`加车、资产脚本改容器内容)，边遍历边访问迭代器会失效；访问期间新建的脚本不在这一轮里(它们的`game_start`由补发队列管)。`visit(script, asset)`的asset只对资产脚本非空(`BroadcastToAllScripts`据此处理资产的`game_start`只发一次)。**`GetActiveTasks()`**用它拼出所有脚本的`Script::GetTask()`，给Tab暂停页的"当前目标"(`UI/PausePanelWidget.md`)。

## 载具动作(actor_event，2026-12-10)

`NotifyVehicleAction(vehicle, action, position, direction)`：`AVehicleElement::SendVehicleAction`调用，构造`ActorEvent(action)`(`$$local.name`/`vehicle`/`position`/`direction`)，用`BroadcastToVehicle`只发给这辆车自己的脚本。事件说明见`Dependence/story/event.md`。

## 任意Actor直接执行Change / 发事件（2026-12-10）

`UForeverChangeLibrary`(蓝图函数库，`Mod/ForeverChangeLibrary.md`)的实现都在这里：

- **所属脚本**：`actorStates`(`TMap<TWeakObjectPtr<AActor>, FActorScriptState>`)记每个Actor的所属脚本键(`FindScriptKey`的稳定键)和局部变量。`RegisterActorOwner`由`ApplySpawnActor`和`UForeverAssetFrameworkComponent::ApplySpawnEffect`在生成Actor时调。第一次给某个Actor建记录时挂它的`OnDestroyed`(`OnScriptActorDestroyed`)，销毁时删记录；`EndPlay`整张清掉。Actor上不加任何组件。
- **`ResolveActorScript(caller)`**：登记过的按键`FindScriptByKey`(脚本已经没了=空)；没登记的，`AVehicleElement`取`Vehicle::GetScript()`、`AAssetElement`取`Asset::GetScript()`；都不是返回空。
- **局部变量**：`SetActorLocal`三个重载(字符串/数字/向量)、`ClearActorLocals`。名字叫`name`的警告并忽略(被`ActorEvent`的事件名占用，登记了也读不到)。用的时候`FillActorLocals`填进一个`ActorEvent`当`$$local`(向量走`SetVec3`，同时有字符串形式和分量)。
- **`ApplyActorChange(caller, json)`**：JSON是一个对象或数组，`Script::ParseChanges`解析；解析结果按文本存在`actorChangeCache`里，`EndPlay`时统一`delete`。不能用完就删：有的Change执行后还会被别处留着指针(对话、延迟执行的)。解析失败(`GuardData`接住`DataException`)打Warning、返回false，并把空结果也缓存，同一段写错的文本不会每帧重新解析重新报。执行时`context.self`=所属脚本(可以为空，表达式里`$$self`读不到)，逐个交给`AForeverFrameworkActor::ApplyChange`。
- **`ApplyChangeAs(caller, scriptKey, json)`**(2026-12-10)：`ApplyActorChange`的本体。`scriptKey`非空时`$$self`直接按这个稳定键`FindScriptByKey`，为空时按`caller`解析(=`ApplyActorChange`)；`caller`可以为空(没有局部变量、没有事件发送者)。mod界面(`UModWidget::ApplyChange`)用它：界面只存脚本键和所有者Actor，不存脚本指针。
- **`EvaluateAs(caller, scriptKey, expression, out)`**(2026-12-15)：求值一个脚本表达式，mod界面读脚本变量(`UModWidget::EvaluateXxx`)用。变量归属和`ApplyChangeAs`共用`MakeActorContext`。解析结果按文本存在`expressionCache`(超过`kMaxCachedExpressions`=256条整张清空，`EndPlay`清)，界面可以每帧调。语法错误、求值时的数据错误(`GuardData`)返回false，同一段文本只打一次Warning；求值错误下次照常重试。
- **`ApplyOpenWidget`/`ApplyCloseWidget`**(`open_widget`/`close_widget`，2026-12-10)：求值`widget`路径(只写包路径时补`.<名>_C`)，`LoadClass<UModWidget>`(加载不到或不是`UModWidget`子类打Warning跳过)，交给`AForeverPlayerController::ShowModWidget(nullptr, 类, modal, FindScriptKey(context.self))`/`HideModWidgetsOfClass`。见`UI/ModWidget.md`。
- **`SendActorEvent(caller, name)`**：所属脚本为空返回false；否则构造`ActorEvent(name)`+局部变量，`BroadcastToScript`。
- **`GetEventSender()`**：上面两个入口和`NotifyVehicleAction`执行期间，`eventSender`(弱指针，`TGuardValue`设置/恢复，支持嵌套)记着是哪个Actor触发的，`ApplySpawnActor`用它定`Instigator`。
- 原来弹射物专用的`NotifyProjectileHit`和`UForeverProjectileBridgeComponent`的静态委托已删除。

## 对话与生命周期(2026-12-25)

- 前台台词/分支的 `USectionSpeakingWidget`/`USectionOptionWidget` 通过 `UForeverUISubsystem` 入栈，不再由本组件保存/恢复 Slate 焦点；对话中打开商店/小游戏后关闭会回到对话。`AbortDialogsForDeath`/跳时间清空时把两个控件出栈。
- `FPendingItem` 记 `ownerScript`(只比指针值)；`Script` 析构通过 `Script::SetDestroyedCallback` 通知本组件：移掉队列里属于它的条目、置正在执行选项的 `FDialogExecution.cancelled`，随后按队列头是否变化刷新前台/后台。`SelectDialogOption` 每条 Change 前后检查取消标记并跳过剩余 Change/嵌套对话；执行中的本地副本不靠队列清理兜底。
