#pragma once

#include "class.h"
#include "common/step.h"
#include "story/script.h"
#include "story/change.h"
#include "story/dialog.h"

#include <functional>
#include <string>
#include <vector>

class Event;
class RequestHandle;
class Asset;

// 脚本执行时唯一需要UE做的那部分效果。Core只定义接口；UE在Forever层实现一个适配器，
// 由AForeverFrameworkActor/StoryFrameworkComponent在开局时注入；CoreTest注入记录用实现。
// 所有参数是Core/Dependence类型，Core不认识Actor/UMG/音频。回调只在游戏线程、在发起它的
// 脚本执行栈内同步调用；实现方不要保存 Dialog*/ScriptContext* 这类只在本次调用活着的指针，
// 需要排队(对话、动画)时当场拷成自己的数据。
class ScriptHost {
public:
	virtual ~ScriptHost() = default;

	// 动作列表里轮到一段对话。newGroup表示这是对话历史里新的一组的开头(同批连续同milestone为同组)。
	virtual void ShowDialog(const Dialog* dialog, const ScriptContext& context, bool newGroup) = 0;

	// 一个需要UE效果才能完成的Change。Core已经处理了condition/for_range/global_message、纯Core状态和
	// 各域ApplyChange；只剩这里转给UE。实现可以复用原先AForeverFrameworkActor里的effect分支，
	// 禁止再回到ScriptRuntime::ApplyChange里重复执行同一个Change。
	virtual void ApplyEffectChange(const Change* change, const ScriptContext& context) = 0;
	// 宿主是否完全接管了这条Change(包括其中与Core状态有关的那部分)。默认false=Core走自己的无UE默认实现；
	// UE适配器返回true，沿用原来的异步Actor/UMG实现。纯Core能做的事最终都要在Core有默认分支，host只覆盖表现。
	virtual bool HandlesEffectChange(const Change* change) const { return false; }

	// npc_navigate请求。返回true表示宿主接管了(UE用异步线程池寻路+Actor表现，维持原来的时序)；
	// 返回false时Core走默认的同步寻路：当场算路并写Citizen::BeginWalk，之后由AdvanceWalks推进、到点广播npc_arrive。
	// CoreTest不覆盖，直接测默认同步实现。
	virtual bool RequestWalk(Citizen* citizen, Room* destination, Green* greenDest, int greenCircle) { return false; }
};

// Core侧的脚本运行时：统一执行动作/Change、广播事件、查稳定键和计时器。不依赖UE。
class ScriptRuntime {
public:
	ScriptRuntime(const WorldDomains& domains, ScriptHost& host);

	const WorldDomains& GetDomains() const { return domains; }
	Story* GetStory() const { return domains.story; }

	// 一批动作：Dialog交给host展示(按milestone维护历史分组)，Change交给ApplyChange执行。
	void ProcessScriptActions(const std::vector<ScriptAction>& actions, const ScriptContext& context);

	// 执行一条Change：condition、for_range、global_message、纯Core的Change和七个域的ApplyChange都在这里；
	// 只有需要UE效果的才转host.ApplyEffectChange。每条指令的数据错误用GuardData只跳这一条。
	void ApplyChange(const Change* change, const ScriptContext& context);

	// 广播引擎。所有广播入口最终走这里；request为空时用当前WorldDomains现场构造RequestImplement。
	void BroadcastToScript(Event& event, Script* script, RequestHandle* request = nullptr);
	void BroadcastToAllScripts(Event& event, bool includeMain, const std::string& category = std::string(),
		RequestHandle* request = nullptr);
	void BroadcastToEveryone(Event& event);
	void BroadcastGameStart();
	void StartPendingScripts();
	void BroadcastGlobalMessage(const std::string& message, const std::string& category = std::string());

	// 按当前UE/测试相同的顺序先收快照再访问：主线、组织/岗位、市民Scheduler、载具、门/电梯、建筑/房间/园区、资产。
	void ForEachScript(bool includeMain, const std::string& category,
		const std::function<void(Script*, Asset*)>& visit);
	std::string GetActiveTasks();

	// 计时器(时间解释、归属解析、创建/删除、到时触发、跳时间排空)。计时器本体存在Story里。
	void ApplyCreateTimer(const CreateTimerChange* change, const ScriptContext& context);
	void ApplyRemoveTimer(const RemoveTimerChange* change, const ScriptContext& context);
	bool ResolveJumpTarget(const JumpTimeChange* change, const ScriptContext& context, Time& outTarget);
	void FireExpiredTimers(double deltaSeconds);
	void DrainExpiredTimers(int maxIterations);
	// 默认同步步行的推进：对正在走路的市民调Citizen::AdvanceWalk(nowSeconds)，到点后广播npc_arrive。
	// 不依赖UE，也没有异步寻路；UE用RequestWalk覆盖后自己的行走Tick仍负责推进。
	void AdvanceWalks(double nowSeconds);
	// 无UE默认的车辆行驶推进：对在行驶的Core Vehicle调AdvanceDrive，到站时预定车位转成Parked并广播vehicle_arrive。
	// UE宿主接管VehicleNavigate时仍由它自己的载具Controller/替身驱动，不会走默认时间线。
	void AdvanceVehicles(double nowSeconds);

private:
	void ApplyChangeUnguarded(const Change* change, const ScriptContext& context);
	void BroadcastToScriptImpl(Event& event, Script* script, RequestHandle* request);
	Script* ResolveTimerOwner(const std::string& category, const std::string& label, const ScriptContext& context);
	bool FireTimerBatch(size_t maxCount);
	void ApplyCoreEffectChange(const Change* change, const ScriptContext& context);
	bool CoreRequestWalk(Citizen* citizen, Room* destination, Green* greenDest, int greenCircle);
	void BroadcastNpcArrive(Citizen* citizen, const std::string& address);

	WorldDomains domains;
	ScriptHost& host;
	int globalMessageDepth = 0;
	int npcArriveDepth = 0;
	double coreWalkClockSeconds = 0.0;
	static constexpr int kMaxGlobalMessageDepth = 8;
	static constexpr int kMaxNpcArriveDepth = 8;
	static constexpr size_t kMaxStoryTimersPerFrame = 16;
};
