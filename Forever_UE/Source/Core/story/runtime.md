# runtime.h / runtime.cpp

## 职责

`ScriptRuntime` 是 Core 侧唯一的脚本执行器：把 `Script::MatchEvent` 产出的 `ScriptAction` 执行成 Change/Dialog，负责全部脚本事件广播（含快照遍历、`category`、`game_start` 补发、`global_message` 递归）、计时器的创建/到期触发/跳时间排空，以及按稳定键直接找 `Script`。UE 的 `UForeverStoryFrameworkComponent` 只是接线和表现层，CoreTest 也直接使用同一份运行时。

## ScriptHost 边界

Core 不认识 Actor、UMG、音频和输入。`ScriptHost` 是 Core 定义的纯 C++ 接口，由持有 `WorldDomains` 的一方注入：

- `ShowDialog(const Dialog*, const ScriptContext&, bool newGroup)`：一段对话该展示了。`newGroup` 标出对话历史里新一组的开头（同一批动作里同 milestone 的连续对话为一组）。
- `ApplyEffectChange(const Change*, const ScriptContext&)`：一条没有在 Core 内完成的 Change，需要 UE 效果。调用前 Core 已经完成 condition、`for_range`、`global_message`、各域 `ApplyChange`；Core 不负责去重，host 实现不能再次调用 `ScriptRuntime::ApplyChange`。

UE 的适配器是 `FForeverScriptHost`（`ForeverStoryFrameworkComponent.cpp` 内的普通 C++ 类，不是 UObject），由 `UForeverStoryFrameworkComponent::Init(Story*)` 创建并和 `ScriptRuntime` 一起在一局结束时释放。CoreTest 用只记录 Dialog/UE-effect 次数的 `TestScriptHost`。回调在游戏线程、发起它的脚本执行栈内同步进行；`Dialog*`、`ScriptContext*` 只在本次调用有效，要延后使用必须当场拷贝。

- `RequestWalk(citizen,destination,greenDest,circle)` 默认返回 `false`：Core走同步寻路（见下）。UE 适配器覆盖它，转回 `UForeverPopulaceFrameworkComponent::RequestWalk/RequestWalkToGreen`，保持原来的线程池异步寻路、Actor接手、时间跳过快走和时间抖动表现；返回 `true` 表示宿主已接管。

## 默认同步步行

`npc_navigate` 的表达式求值（姓名、房间/绿化区、speed、`SetWalkSpeedScale`）已经在 `ScriptRuntime`。`ScriptHost::RequestWalk` 没被覆盖时（CoreTest/无UE），`CoreRequestWalk` 在Core里直接算路并写 Core 行走状态：

- 房间里：从当前房间 `GetNavigationNode` 到目的房间/绿化圆心节点，`Map::FindPedestrianPath` 得节点路径，转成 `Citizen::WalkPoint`，按基准步速 180cm/s×10/1000×`GetWalkSpeedFactor()` 调 `Citizen::BeginWalk`/`BeginWalkToGreen`，清 `CurrentRoom/CurrentGreen`。
- 已经在走：从 Core 记录的当前位置用 `PlanPedestrianRoute`/`PlanPedestrianRouteToGreen` 接到新目的地。
- 寻不到路：按无Actor的原逻辑直接落到目的地并广播 `npc_arrive`；绿化区默认落在圆心，不抽圆内随机点。
- `ScriptRuntime::AdvanceWalks(nowSeconds)` 对所有在走市民调 `Citizen::AdvanceWalk(now)`，到点后更新房间/绿化并广播 `npc_arrive`（Scheduler+Job脚本，深度上限8）。CoreTest 世界测试里用真实市民验证了“navigate -> IsWalking -> AdvanceWalks -> CurrentRoom 到目的地”的闭环。
- 目前的默认实现只覆盖普通步行（房间/绿化），不包含通勤/任务的开车段、逃跑、显式瞬移与时间跳过的虚拟时钟；这些仍由UE宿主覆盖 `RequestWalk` 走原实现。

## 执行与广播

- `ApplyChange` 用 `GuardData` 包每条指令，先判公共 `condition`；`for_range`（含 `self.user.` 变量、`until`、1000 次上限）、`global_message`、`hire_npc`、`transfer_money`、`request_get/post`、`create_timer/remove_timer` 和各域 `ApplyChange` 都在 Core 完成；需要 UE 的 Change 统一走 `host.ApplyEffectChange`。`AForeverFrameworkActor::ApplyChange` 只是转发到运行时，`ApplyScriptEffectChange` 是 host 回调回来走 UE 效果分支的入口。
- 广播：`ForEachScript` 先收快照，顺序为主线、组织/岗位、市民Scheduler、载具、门/电梯、建筑/房间/园区、资产（含容器）；`BroadcastToAllScripts` 对资产 `game_start` 置 `scriptStarted`，并用 `ListensTo` 跳过不监听的脚本；`BroadcastGlobalMessage` 的递归深度上限8也在 Core。UE 的各个 `Broadcast*` 方法只构造事件并调这里。
- `BroadcastGameStart`：主线通过 `Story::BroadcastGameStart`（回调内 `ProcessScriptActions`），随后打开 `Script` 的运行时补发队列，再广播其他全部脚本；`StartPendingScripts` 也在这里，跳过资产/武器脚本。
- `ProcessScriptActions`：Dialog 交给 host；Change 交给 `ApplyChange`。对话历史的组状态保存在 host，Core 只传 `newGroup`。

## 计时器

计时器的存储仍在 `Story`（游戏时间按 target 排序的 multimap、现实时间 vector、同名同归属替换/删除）。时间解释、归属解析和触发在运行时：

- `ResolveTimerOwner`：`category` 空=执行脚本；`global/main`、`citizen`、`vehicle`、`door`、`elevator`、`zone/building/room` 按 label 查对象取脚本；查不到告警。
- 解析 `absolute/relative/real/next`（`next` 时间不晚于当前钟点则加一天），`jump_time` 只往前跳、不支持 real。
- `FireExpiredTimers(deltaSeconds)` 推进现实计时器后每次最多取16个到期项；每项按键找归属脚本，只给它发 `TimeUpEvent`；归属脚本不在就丢。`DrainExpiredTimers` 不推进现实计时器，跳时间一步里反复取空到期项。

## 稳定键

`Script::SetStableKey` 在 Set 时登记全局 `stableKey → Script*`，析构时摘除；`Script::FindByStableKey` O(1) 查询。键由持有者创建脚本时直接设（Story 三个固定脚本、Vehicle/Door/Cabin/Front/Asset/Weapon 已如此；Organization/Job/Scheduler 以及建筑/房间/园区走同一套键格式），`ScriptSaveCodec::AssignStableKeys` 在新局/读档恢复完对象后兜底扫描一次；运行时新增组织/岗位/市民在创建点直接设键。`ScriptSaveCodec::CollectScripts` 只读脚本上的键，不再重新拼。UE 的 `FindScriptKey/FindScriptByKey` 已经只剩读键/查索引。

## 依赖关系

- 依赖：`common/step.h`（`WorldDomains`）、`story/{story,script,event,change,dialog,expression}`、各域的 `ApplyChange` 入口、`common/{implement,error,utility}`。
- 被谁依赖：`Forever/Framework/ForeverStoryFrameworkComponent.cpp`（`Init` 创建、广播/计时器/查找委托）、`Forever/Framework/ForeverFrameworkActor.cpp`（`ApplyChange` 转发与 host 效果回调）、`Test/Core/world_build.cpp`（CoreTest 世界生成和脚本执行）。
