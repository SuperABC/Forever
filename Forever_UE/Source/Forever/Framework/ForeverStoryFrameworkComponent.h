#pragma once

#include "CoreMinimal.h"
#include <memory>
#include <unordered_map>
#include <string>
#include <vector>
#include "Framework/ForeverFrameworkComponent.h"

#include "story/dialog.h"

#include "ForeverStoryFrameworkComponent.generated.h"

class Story;
class SWidget;
class UAudioComponent;
class Change;
class ChangeControlChange;
class StartPuzzleChange;
class OpenWidgetChange;
class CloseWidgetChange;
class PayWageChange;
class CreateTimerChange;
class JumpTimeChange;
class RemoveTimerChange;
class Script;
class Citizen;
class Organization;
class Room;
class Container;
class EnterVehicleChange;
class BoardVehicleChange;
class LeaveVehicleChange;
class ForceLeaveChange;
class SendSmsChange;
class Vehicle;
class Asset;
struct ScriptContext;

class RequestImplement;
class Event;
class ActorEvent;
class PuzzleResultEvent;
class CitizenDeceaseEvent;
class CitizenInjuredEvent;
class Weapon;
class ACitizenElement;

// 一次开火的结果(UForeverWeaponComponent射线求交之后填)，NotifyWeaponFire把它变成weapon_fire事件的local变量，字段含义见WeaponFireEvent。
struct FWeaponFireInfo
{
	std::string shooter;   // 开火市民姓名
	std::string sufferer;  // 被击中的(活着的)市民姓名，没有则空
	std::string part;      // head/body/legs，没有则空
	float distance = 0.f;  // 摄像机到hit的距离
	int32 pellet = 0;      // 这一发里第几颗弹丸(从0开始)；脚本里只想每次开火做一次的事(开火声)用$$local.pellet == 0
	FVector asset = FVector::ZeroVector;     // 武器模型位置
	FVector fire = FVector::ZeroVector;      // 枪口
	FVector hit = FVector::ZeroVector;       // 射线交点，没打中是射程终点
	FVector direction = FVector::ForwardVector; // 出射单位方向
	FVector normal = FVector::UpVector;      // 命中面法线，没打中朝上
};

// Story域的UE层接线点：事件广播入口、Dialog排队展示、需要UE对象的Change执行、计时器。
// 详见ForeverStoryFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverStoryFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	// 前台剧情对话是否正在展示(队列非空)——对话进行中不允许存档：对话队列里的中间状态不进存档。
	// 后台对话不算(它不抢操控，存档时直接丢弃)。
	bool IsDialogActive() const { return pendingQueue.Num() > 0; }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 由AForeverFrameworkActor在Story::Init()跑完后调用一次。story生命周期由调用方持有。
	void Init(Story* inStory);

	// 广播一次GameStartEvent：主线走Story::BroadcastGameStart，其余所有挂了Script的对象走
	// BroadcastToAllScripts(includeMain=false)，否则它们的game_start milestone永远不会触发。
	// 匹配出的Dialog交给ShowDialog、Change转发给ApplyChange。
	void BroadcastGameStart();

	// 把游戏时钟写进系统变量system.time.year/month/day/hour/minute/second(全局设置字典有变化时也写system.setting.<键>)，剧情脚本的表达式里用
	// (比如spawn_npc的birthday "$$system.time.year-17+年8月31日")。AForeverFrameworkActor::Tick
	// 每帧在Player::Tick推进时钟之后调用一次；开局广播game_start之前也调用，保证第一个事件就能读到。
	void UpdateSystemTime();

	// 当前操控的市民姓名(AForeverFrameworkActor::Tick每帧调，name取GetPlayerCitizen)：同步给Core的Player::SetControlledName
	// (手机短信app的"我")，变化时写系统变量system.player.name(脚本给玩家发短信用"to":"$$system.player.name")。
	void UpdatePlayerName(const std::string& name);

	// 玩家所在房间的地址(Player::GetCurrentRoom()->GetAddress()，不在房间里为空)和所在载具名(驾驶或搭乘，步行为空)：
	// AForeverFrameworkActor::Tick每帧调，第一次和变化时写系统变量system.player.address/system.player.vehicle。
	// 和system.player.room(房间名，不唯一)不同，address可以直接和record_object拿到的地址比较，脚本用real计时器轮询判断"到没到"。
	// position是玩家当前操控的Pawn的世界坐标(UE厘米)，写成system.player.position="(x, y, z)"+.x/.y/.z(同其它vec3)，
	// 挪动超过10厘米才重写；record_object的policy "nearest"按它找最近的。没有Pawn时传nullptr，保持上次的值。
	void UpdatePlayerLocation(const std::string& address, const std::string& vehicle, const FVector* position = nullptr);

	// 所有脚本(主线在最前)里active里程碑的goal/description，拼成"目标：…\n详细内容：…"多行文字(Script::GetTask)，没有就返回空串。
	// Tab暂停页打开时调一次(要遍历全部脚本，别每帧调)。
	std::string GetActiveTasks();

	// 手机/背包这类面板关闭时调用(它们先自己切回游戏输入)：要是前台对话正在进行(比如回复短信/使用物品触发的对话)，
	// 把输入和键盘焦点重新交给当前台词/分支并显示鼠标，否则对话收不到空格和点击，剧情卡住。
	// 同时把"对话结束后还焦点"的去向改成回到游戏(原来记的那个面板已经关了)。没有前台对话时什么都不做。
	void ReclaimDialogFocus();

	// 从任意控件/Actor找到本组件再调ReclaimDialogFocus，面板的Close函数用。
	static void ReclaimDialogFocus(const UObject* worldContext);

	// 玩家点击MeetOption选项时调用：构造OptionDialogEvent，匹配主线Script和name对应目标
	// (市民/车辆/门/资产/电梯)自己的Script，见.md。
	// @name: 对话目标（市民）姓名字面量
	// @option: 被点击的选项文本字面量
	void OptionDialog(const FString& name, const FString& option);

	// 市民死亡时调用：构造CitizenDeceaseEvent，匹配主线Script + 死者自己的Scheduler Script
	// (死亡只销毁UE侧Actor，Core里的Citizen和Scheduler还在)。
	// 为什么不做通用广播见Source/Forever/Player/ForeverWeaponComponent.md。
	// @name: 死者姓名字面量
	// @reason: 死亡原因字面量（玩家用武器击杀时是"player"，武器种类见CitizenDeceaseEvent::weapon）
	void BroadcastCitizenDecease(const FString& name, const FString& reason);

	// 市民真正走到一个新房间时调用(UForeverPopulaceFrameworkComponent::ReportArrival)：
	// 构造npc_arrive事件，只发给这个市民自己的Scheduler脚本和Job脚本(不广播)，有嵌套深度保护。
	void BroadcastNpcArrive(Citizen* citizen, Room* room);
	// 同上，到达的是绿化区某个圆(address=Green::GetCircleAddress)。
	void BroadcastNpcArrive(Citizen* citizen, const std::string& address);

	// 党代会开始/结束(meeting_start/meeting_end)：只发给这个党员自己的Scheduler脚本，由脚本里程碑决定去会议室/回家，见citizen_common.script。
	void BroadcastMeeting(Citizen* citizen, bool bStart, const std::string& party, const std::string& address);

	// 党首当选/卸任(party_leader_elected/party_leader_ended)：发给主线剧情脚本，这个人不是玩家操控的市民时也发给他自己的Scheduler脚本。
	void BroadcastPartyLeader(Event& event, Citizen* citizen, const Citizen* controlled);

	// send_sms：求值字段，记下执行它的脚本(FindScriptKey)，存进Core的SmsStore(Core/player/sms.md)。投递在DeliverSms。
	void ApplySendSms(const SendSmsChange* change, const ScriptContext& context);
	// 排空SmsStore的待投递队列(AForeverFrameworkActor::Tick和跳时间每一步调)：收件人是controlled时只在屏幕左上角提示，
	// 否则发receive_sms给收件人自己的Scheduler/Job脚本(死亡/离城的不发)，回复还发给原短信的发件脚本。一次最多排8轮，
	// 防止脚本收到短信又发短信停不下来。
	void DeliverSms(const Citizen* controlled);

	// 员工接到组织派的任务(assign_task发起成功后)：execute_task事件只发给该员工的Job脚本。
	void BroadcastExecuteTask(Citizen* citizen, const std::string& task, const std::string& destination);
	// 任务结果：只发给派任务的组织自己的脚本(见TaskCompleteEvent/TaskFailedEvent)。origin=这一段出发时员工所在房间地址。
	void BroadcastTaskComplete(Organization* organization, const std::string& task, const std::string& destination,
		const std::string& worker, const std::string& origin);
	void BroadcastTaskFailed(Organization* organization, const std::string& task, const std::string& destination,
		const std::string& worker, const std::string& origin, const std::string& reason);

	// 同上，但直接发一个已经填好击杀信息(凶手/武器/部位/伤害/可见/死亡地址)的事件，武器击杀用。
	void BroadcastCitizenDecease(CitizenDeceaseEvent& event);

	// 市民受伤(单体/范围伤害都发，不含致死那一击)：发给主脚本和受伤市民自己的Scheduler脚本，同citizen_decease。
	void BroadcastCitizenInjured(CitizenInjuredEvent& event);

	// 逃跑开始/结束：只发给这个市民自己的Scheduler脚本。reason见FleeEndEvent(far/lost/interrupted)。
	// destination=开始逃跑时要回到的房间地址，见FleeStartEvent。
	void BroadcastFleeStart(const std::string& name, const std::string& from, const std::string& destination);
	void BroadcastFleeEnd(const std::string& name, const std::string& from, const std::string& reason);

	// 执行global_message这个Change时调用(AForeverFrameworkActor::ApplyChange)：构造GlobalMessageEvent，
	// 广播给所有挂了Script的东西(含主线，范围同game_start)。嵌套深度超过kMaxGlobalMessageDepth时
	// 丢弃并警告，防止两个里程碑互相触发无限递归。
	// @message: 已经求值好的消息文本
	// @category: 接收方脚本类别(逗号分隔，见GlobalMessageChange::SetCategory)，空=全部
	void BroadcastGlobalMessage(const std::string& message, const std::string& category = std::string());

	// 天气变了(自动随机换或脚本change_weather)时由AForeverFrameworkActor::Tick调用：广播
	// WeatherChangeEvent给所有脚本(含主线)，范围和global_message一样。读档不广播。
	// @weather: 变化后的天气名(cloudy/rain/snow)
	// @intensity: 变化后的强度(0~1)
	void BroadcastWeatherChange(const std::string& weather, double intensity);

	// 已经填好字段的事件发给所有脚本(含主线)，范围同weather_change。玩家死亡/复活(player_decease/player_revive)用。
	void BroadcastToEveryone(Event& event);

	// 让玩家操控叫这个名字的市民(change_control和死亡复活共用)：找/生成它的Actor、Possess、激活动态属性、冻结世界等建筑LOD建完。
	// 找不到(不存在/死了/离城)返回nullptr。
	ACitizenElement* PossessCitizenByName(const FString& name);

	// 一句带label的台词播完(玩家点击/空格推进离开这一句)时由AdvanceDialog调用：广播
	// SpeakingFinishEvent给所有脚本(含主线)，范围和global_message一样。
	void BroadcastSpeakingFinish(const std::string& label);

	// 玩家进出园区/建筑/房间(各自的Trigger碰撞盒Overlap回调里调用)：先更新系统变量
	// system.player.zone/building/room(进入时写名字；离开时只有当前值还是这个名字才清空，
	// 避免"先进B后离开A"的回调顺序把刚写进去的B清掉)，再把事件**只发给target**(被进出的那个
	// zone/building/room自己的Script，target为空=它没挂脚本，不发给任何人)，不再广播给其它脚本。
	// kind是"zone"/"building"/"room"。
	void BroadcastPlayerLocation(Event& event, const std::string& kind, const std::string& name, bool entering,
		Script* target);

	// 计时器(见Core/story/story.md"计时器")：create_timer/remove_timer由AForeverFrameworkActor::
	// ApplyChange转发到这里，FireExpiredTimers每帧在Story::Tick之后调用。
	void ApplyCreateTimer(const CreateTimerChange* change, const ScriptContext& context);
	void ApplyRemoveTimer(const RemoveTimerChange* change, const ScriptContext& context);
	void FireExpiredTimers(float deltaSeconds);
	// 跳时间用：把已到时的计时器全部发完(不推进real计时器)，最多maxIterations批(每批kMaxStoryTimersPerFrame个)，
	// 超过说明有计时器在同一时刻反复重置自己，打警告后放弃。
	void DrainExpiredTimers(int32 maxIterations);
	// jump_time的目标时刻：和create_timer同一套mode/time解析(不支持real)。返回true才需要跳(目标晚于现在)；
	// 过去的绝对时间、不往前的偏移都静默返回false。
	bool ResolveJumpTarget(const JumpTimeChange* change, const ScriptContext& context, Time& outTarget);

	// ChangeControlChange的实际执行：把玩家操控权切换到指定姓名的市民身上。Core层不认识
	// Actor/Controller，所以不在Story::ApplyChange里处理；由AForeverFrameworkActor::ApplyChange转发到这里。
	// @change: 待执行的切换控制变化
	// @context: 变量路由上下文，用于求值change->GetName()
	void ApplyControlChange(const ChangeControlChange* change, const ScriptContext& context);

	// StartPuzzleChange的实际执行：让AForeverPlayerController持有的PuzzleWidget开始一局小游戏
	// (Core层不知道UMG Widget，理由同ApplyControlChange)，并记下启动它的脚本。
	// @change: 待执行的开始小游戏变化
	// @context: 变量路由上下文，用于求值change->GetPuzzle()
	void ApplyStartPuzzle(const StartPuzzleChange* change, const ScriptContext& context);

	// 小游戏结束时由UPuzzleWidget::EndPuzzle调用：给启动它的那个脚本(ApplyStartPuzzle记下的)发
	// puzzle_result事件，事件里是已展平的结果字段，脚本里用local.<字段名>读，用来在小游戏结束后
	// 按成绩发工资之类。
	// @event: 已经SetFromJson好的结果事件
	void NotifyPuzzleFinished(PuzzleResultEvent& event);

	// open_shop：找到执行这个Change的Job脚本所属的岗位和组织，打开商店界面并让它记录这个组织
	// (购买时付款给它)。
	void ApplyOpenShop(const ScriptContext& context);

	// pay_wage：由执行这个Change的Job脚本所属组织，给被玩家操控的市民发一笔工资(Flow::WAGE，
	// 代扣所得税)。玩家有没有真的去上班不影响每日工资结算，这是玩家手动打工额外拿的一份。
	void ApplyPayWage(const PayWageChange* change, const ScriptContext& context);

	// spawn_actor：求值蓝图类路径/位置/朝向/缩放/初速度/存活时间，生成Actor，并登记它属于执行这个Change的脚本
	// (RegisterActorOwner)。Instigator=触发这次执行的Actor(GetEventSender)，没有就是玩家当前操控的Pawn。
	void ApplySpawnActor(const SpawnActorChange* change, const ScriptContext& context);

	// open_widget/close_widget：求值界面蓝图类路径(写法同spawn_actor)，交给AForeverPlayerController显示/关闭。
	// 显示出来的界面属于执行这个Change的脚本(界面里ApplyChange的$$self)。
	void ApplyOpenWidget(const OpenWidgetChange* change, const ScriptContext& context);
	void ApplyCloseWidget(const CloseWidgetChange* change, const ScriptContext& context);

	// ---- 任意Actor直接执行Change / 给脚本发事件(UForeverChangeLibrary的实现，见Mod/ForeverChangeLibrary.md) ----

	// 登记actor属于哪个脚本(spawn_actor/spawn_effect生成时调)：之后这个actor调ApplyActorChange时$$self是这个脚本，
	// SendActorEvent发回这个脚本。actor销毁时自动清掉。
	void RegisterActorOwner(AActor* actor, const ScriptContext& context);
	// caller所属的脚本：登记过的(RegisterActorOwner)；否则caller本身是载具/物品就是它自己的脚本；都不是返回nullptr。
	Script* ResolveActorScript(AActor* caller);
	// caller的局部变量($$local.name)：ApplyActorChange/SendActorEvent时提供给表达式/事件。一直保留到再次设置、ClearActorLocals或actor销毁。
	// 向量同时提供"(x, y, z)"字符串和.x/.y/.z分量(规则同weapon_fire的vec3)。
	void SetActorLocal(AActor* caller, const FString& name, const FString& value);
	void SetActorLocal(AActor* caller, const FString& name, double value);
	void SetActorLocal(AActor* caller, const FString& name, const FVector& value);
	void ClearActorLocals(AActor* caller);
	// 立即执行changeJson描述的Change(一个对象或一个数组，写法同.script的"changes"条目)。$$self=caller所属的脚本(没有就查不到)，
	// $$local=caller的局部变量。解析结果按文本缓存。JSON写错/类型不认识：打Warning，返回false。
	bool ApplyActorChange(AActor* caller, const FString& changeJson);
	// 同ApplyActorChange，但$$self可以直接用脚本的稳定键指定(scriptKey，open_widget打开的界面用)；scriptKey为空时
	// 按caller解析。caller可以为空(没有局部变量、没有事件发送者)。
	bool ApplyChangeAs(AActor* caller, const FString& scriptKey, const FString& changeJson);
	// 求值一个脚本表达式(写法同Change的字段)，caller/scriptKey的含义和看到的变量同ApplyChangeAs，mod界面读脚本变量用。
	// 解析结果按文本缓存，可以每帧调。语法错误/求值出错(除以零)返回false、out不变，同一段文本只报一次日志。
	bool EvaluateAs(AActor* caller, const FString& scriptKey, const FString& expression, ValueType& out);
	// 给caller所属的脚本发actor_event(name + caller的局部变量)。caller不属于任何脚本返回false。
	bool SendActorEvent(AActor* caller, const FString& name);
	// 正在处理的事件/Change是哪个Actor触发的(ApplyActorChange/SendActorEvent/NotifyVehicleAction期间有效)，没有返回nullptr。
	AActor* GetEventSender() const { return eventSender.Get(); }

	// EnterVehicleChange的实际执行：求值载具名后转发给UForeverTrafficFrameworkComponent::ApplyEnterVehicle
	// (查找/隐藏原pawn/Possess都在那边)。
	// @change: 待执行的进入载具变化
	// @context: 变量路由上下文，用于求值change->GetVehicle()
	void ApplyEnterVehicle(const EnterVehicleChange* change, const ScriptContext& context);

	// board_vehicle(搭乘线路公交)/leave_vehicle(下车)/force_leave(强制下车)的实际执行，同样只能在UE层做，
	// 真正的逻辑在UForeverTrafficFrameworkComponent::ApplyBoardVehicle/ApplyLeaveVehicle。
	void ApplyBoardVehicle(const BoardVehicleChange* change, const ScriptContext& context);
	void ApplyLeaveVehicle(const LeaveVehicleChange* change, const ScriptContext& context);
	void ApplyForceLeave(const ForceLeaveChange* change, const ScriptContext& context);

	// 把一个事件只发给这辆载具自己的Script(enter_stop/leave_stop/enter_vehicle/leave_vehicle)，匹配出的
	// Dialog/Change交给ProcessScriptActions。内部现场构造RequestImplement。
	void BroadcastToVehicle(Event& event, Vehicle* vehicle);

	// 资产(Asset)脚本：新建的资产(凭空给出/第一次变成场景物体)若有脚本且还没收过game_start，补发一次
	// GameStartEvent给它自己的脚本(脚本里一般在这时add_option)，并置scriptStarted。含容器内容。
	void StartAssetScript(Asset* asset);

	// 运行时新建的脚本(开局广播/读档恢复之后才建的：迁入/出生的市民、扩招的岗位、新分配的载具……)补发game_start，
	// 队列在Core(Script::PopPendingStart)。AForeverFrameworkActor每帧和跳时间的每一步在StepWorld之后调。
	// 物品脚本不走这里(StartAssetScript有自己的scriptStarted)；武器脚本开局也不发game_start，这里同样跳过。
	void StartPendingScripts();

	// get_asset/lose_asset事件分发：对root及其递归容器内的每一件资产各发一次(根资产是容器时容器本身和里面
	// 所有的都要发)。sender非空(来自pick/grant/deduct/drop这些Change)=发给执行Change的那个脚本；sender为空
	// (背包界面里的移动)=发给该资产自己的脚本(没有脚本则不发)。同时在屏幕左上角显示“获取/失去 xxx”。
	// result是"success"或"fail"。
	void NotifyAssetEvent(Asset* root, bool bGet, const std::string& result, Script* sender);

	// 投掷：资产被扔出去之后发throw_asset事件，只发给这件资产自己的脚本(没有脚本则不发)。thrower=投掷者姓名。
	void NotifyThrowAsset(Asset* asset, const std::string& thrower = std::string());
	// 使用：背包里"使用"一件可用资产时发use_asset事件，只发给这件资产自己的脚本(没有脚本则不发)，同步处理完才返回，
	// 所以调用方可以在这之后再扣数量/销毁资产。user=使用者姓名。
	void NotifyUseAsset(Asset* asset, const std::string& user);

	// 开火：一次射线(霰弹每颗弹丸各一次)发一个weapon_fire事件，只发给这把武器自己的脚本(没有脚本则不发)。
	void NotifyWeaponFire(Weapon* weapon, const FWeaponFireInfo& info);

	// 载具动作(AVehicleElement::SendVehicleAction)：给这辆车自己的脚本发actor_event事件(没有脚本就不发)，
	// $$local：name=action、vehicle=载具名、position/direction(vec3，发出动作的插槽的世界位置和朝向)。sender=发出动作的载具Actor。
	void NotifyVehicleAction(Vehicle* vehicle, AActor* sender, const std::string& action, const FVector& position, const FVector& direction);

	// 没有具体资产实例的失败(身上没有指定类型/数量不足)：只按类型发一个事件给sender。
	void NotifyAssetResult(bool bGet, const std::string& type, const std::string& result, Script* sender);

	// 把匹配出的Dialog求值并展平进pendingQueue展示：队列空时立刻显示，否则排到队尾(不打断、不并发)。
	// 求值必须在这次调用里同步完成，因为context.local指向调用方栈上的Event，返回后即悬垂；
	// 入队的context会清掉local，详见.md"Dialog展示"一节。
	// @dialog: 待展示的对话（引用，不持有所有权，本体挂在触发它的Milestone上）
	// @context: 变量路由上下文，只在这次调用同步使用
	// @historyGroup: 对话历史里的组，同一个milestone一次触发的几段对话传同一个(ProcessScriptActions做)；空=这段自己一组
	// 对话历史里的一组(见Core/story/dialog_history.md)：group=-1表示还没建，第一条要记的前景内容出现时才建；
	// 来源(option_dialog点的对象)在第一次ShowDialog时从context.local解析，之后同组沿用。
	struct FDialogHistoryGroupRef {
		int32 group = -1;
		bool bSourceResolved = false;
		std::string sourceKind;
		std::string sourceName;
		std::string option;
	};
	void ShowDialog(const Dialog* dialog, const ScriptContext& context, FDialogHistoryGroupRef* historyGroup = nullptr);

	// SectionSpeaking点击/空格后调用：关闭当前台词(带label则广播speaking_finish)，推进到下一项。队列为空时no-op。
	void AdvanceDialog();

	// SectionButton点击后调用：执行被选中Option的GetChanges()(转发ApplyChange)，并把它的GetDialogs()
	// 展平插到队头紧接着播放，然后推进显示。队首不是分支或index越界时no-op。
	// @index: 入队时过滤condition之后的选项数组下标
	void SelectDialogOption(int32 index);

	// 玩家死了(UForeverDeathFrameworkComponent::HandlePlayerDeath)：中止正在播的前台/后台对话(剩下的台词和分支都丢掉，
	// 不广播speaking_finish)，收起对话控件、停掉语音，前台对话抢过去的输入还给游戏。见.md"玩家死亡期间"。
	void AbortDialogsForDeath();
	// 开始跳时间(AForeverFrameworkActor::BeginTimeSkip)：清掉所有前景/背景对话(同AbortDialogsForDeath，不广播speaking_finish)，
	// 前景对话收起的MeetOption重新露出来。清掉的内容在对话历史里能查到。见.md"跳时间清空对话"。
	void ClearDialogsForTimeSkip();
	// 复活之后(UForeverDeathFrameworkComponent::Revive)：显示死亡期间压着没播的前台对话。
	void ResumeDialogsAfterRevive();

private:
	// 玩家扮演的市民正处在死亡流程里(慢镜头/结算界面/跳时间复活)。
	bool IsPlayerDead() const;

	// 弹出并发送最多maxCount个到时计时器，返回是否有过到时的(FireExpiredTimers/DrainExpiredTimers共用)。
	bool FireTimerBatch(size_t maxCount);

	// 把event广播给组织/岗位/市民Scheduler/车辆/门的全部Script(includeMain为true时连主线也算)，
	// 匹配出的Dialog/Change交给ProcessScriptActions。BroadcastGameStart和BroadcastGlobalMessage共用。
	// category(逗号分隔的脚本类别，空=全部)只给global_message用，限定遍历哪几类脚本。
	void BroadcastToAllScripts(Event& event, RequestImplement& requestImplement, bool includeMain, const std::string& category = std::string());

	// 按BroadcastToAllScripts的顺序遍历全部Script(category同上，空=全部；includeMain控制主线)。visit的第二个参数
	// 是资产脚本的所属资产(别的为nullptr)。全部脚本先收成快照再逐个访问(visit里的Change可能改动这些容器)。BroadcastToAllScripts和GetActiveTasks共用。
	void ForEachScript(bool includeMain, const std::string& category, const TFunctionRef<void(Script*, Asset*)>& visit);

	// 只把event发给一个Script(进出事件用)，匹配出的Dialog/Change交给ProcessScriptActions。
	void BroadcastToScript(Event& event, Script* script, RequestImplement& requestImplement);

	// 计时器归属：Script* <-> ScriptSaveCodec::CollectScripts的稳定键。找不到返回空串/nullptr。
	std::string FindScriptKey(const Container* script) const;
	// FindScriptKey没缓存时的查找(固定脚本/org/job/scheduler直接扫，其余走scriptKeyCache/CollectScripts)。
	std::string FindScriptKeySlow(const Container* script) const;
	Script* FindScriptByKey(const std::string& key) const;
	// Script* -> 键的缓存。第一次(或脚本是新建的)查不到时用CollectScripts整张重建一次；命中后要用FindScriptByKey核对，
	// 所以脚本被销毁/地址复用不会返回错键，也不需要在增删脚本时手动失效。
	mutable std::unordered_map<const Container*, std::string> scriptKeyCache;
	// create_timer的category/label指定的目标脚本(category为空时就是self)。
	const Container* ResolveTimerOwner(const std::string& category, const std::string& label, const Container* self) const;

	// ---- 任意Actor执行Change/发事件的状态 ----
	// 一个局部变量：字符串、数字或向量。
	struct FActorLocal {
		enum class EKind : uint8 { String, Number, Vector } kind = EKind::String;
		FString text;
		double number = 0.0;
		FVector vector = FVector::ZeroVector;
	};
	struct FActorScriptState {
		std::string ownerKey;               // 所属脚本的稳定键(FindScriptKey)，空=没登记
		TMap<FString, FActorLocal> locals;
		bool bDestroyHooked = false;        // 已经挂了OnDestroyed
	};
	TMap<TWeakObjectPtr<AActor>, FActorScriptState> actorStates;
	FActorScriptState& GetActorState(AActor* actor);
	UFUNCTION()
	void OnScriptActorDestroyed(AActor* actor);
	// 把caller的局部变量填进一个ActorEvent(当$$local用)。
	void FillActorLocals(AActor* caller, ActorEvent& event);
	// ApplyChangeAs/EvaluateAs共用的变量归属：填好locals(caller的局部变量)并组成上下文。locals要活得比返回值久。
	ScriptContext MakeActorContext(AActor* caller, const FString& scriptKey, ActorEvent& locals);
	// EvaluateAs按文本缓存的解析结果，超过kMaxCachedExpressions条整张清空(蓝图可能不停拼出新的文本)。
	struct FCachedExpression;
	std::unordered_map<std::string, std::shared_ptr<FCachedExpression>> expressionCache;
	static constexpr int32 kMaxCachedExpressions = 256;
	// ApplyActorChange解析出的Change按JSON文本缓存：有的Change执行后还会被保留指针(对话、延迟执行的)，不能用完就delete；
	// EndPlay时统一释放。
	std::unordered_map<std::string, std::vector<Change*>> actorChangeCache;
	// 见GetEventSender。
	TWeakObjectPtr<AActor> eventSender;

	// get_asset/lose_asset事件处理里又执行Change再触发事件的嵌套深度，超过上限丢弃并警告，防止互相触发。
	int32 assetEventDepth = 0;
	static constexpr int32 kMaxAssetEventDepth = 8;

	// 当前这局小游戏是哪个脚本启动的(稳定键，见FindScriptKey)，结束时给它发puzzle_result。
	std::string puzzleOwnerKey;

	// 上次写进system.player.name的值(UpdatePlayerName只在变化时写)。
	std::string playerNameWritten;
	// 上次写进system.player.address/vehicle的值；playerLocationWritten=false时不管值是否相同先写一次(没写过的变量读出来是0不是"")。
	std::string playerAddressWritten;
	std::string playerVehicleWritten;
	bool playerLocationWritten = false;
	FVector playerPositionWritten = FVector::ZeroVector;
	bool playerPositionWrittenOnce = false;

	// 全局设置字典同步进system.setting.*的进度(UpdateSystemTime里，字典的变更计数变了才重写)。
	bool settingsSynced = false;
	uint64 settingsSyncedCount = 0;

	// npc_arrive处理里又执行npc_teleport等再触发npc_arrive的嵌套深度，超过上限丢弃并警告。
	int32 npcArriveDepth = 0;
	static constexpr int32 kMaxNpcArriveDepth = 8;

	// BroadcastGlobalMessage当前的嵌套深度，见那边的注释。
	int32 globalMessageDepth = 0;
	static constexpr int32 kMaxGlobalMessageDepth = 8;

	// 队列里的一项：要么是一条已求值好的台词，要么是一个分支（已求值好的选项文本+原始Option
	// 拷贝，供SelectDialogOption执行）。
	struct FPendingItem {
		bool bBranch = false;

		// bBranch为false时有效
		FString speaker;
		FString content;
		// 大于0时是后台对话(显示秒数)：排在pendingQueue里等前面的前台条目播完，轮到队首时由
		// ShowCurrentItem转进backgroundQueue，见ForeverStoryFrameworkComponent.md"后台对话"。
		float background = 0.f;
		// 打断：轮到它时不等别的对话。开头的插到pendingQueue队头，后台的转进backgroundQueue时插队首，见ForeverStoryFrameworkComponent.md"打断"。
		bool bInterrupt = false;
		// 后台台词被打断后塞回队列：remaining>0时重播只显示这么多秒(不再按语音时长重算)，语音从voiceOffset秒接着播。
		float remaining = 0.f;
		float voiceOffset = 0.f;
		// 台词的label(已求值)，非空时这一句播完广播speaking_finish
		std::string label;
		// 台词的语音(已求值)：'/'开头=UE声音资产路径，否则=resource_paths里的.wav/.ogg文件名，空=没有语音。
		// 见Player/ForeverVoiceSubsystem.md。
		FString voice;
		// 入队时分配的编号：ShowCurrentItem会对同一项重复调用(无副作用)，语音只在显示的那一项换了时才重新播。
		uint64 id = 0;
		// 这条对话的主人脚本。脚本销毁通知到达时用它(只比指针值，不解引用)清队列/取消执行。
		Script* ownerScript = nullptr;

		// bBranch为true时有效，三个数组下标一一对应；optionHistory是这个选项在对话历史选项列表里的下标，-1=不记
		TArray<FString> optionTexts;
		TArray<Option> options;
		TArray<int32> optionHistory;

		// 对话历史里的组(选中选项后嵌套对话沿用)和行(分支=选项那一行，-1=没记，选中时标出)。
		FDialogHistoryGroupRef history;
		int32 historyLine = -1;

		// 求值/执行这一项时用的上下文——self/system取自ShowDialog传入的context，local强制清空。
		ScriptContext context;
	};

	// 一次选项分支执行期间的取消标记：主人Script析构时由HandleScriptDestroyed立即置位，
	// SelectDialogOption在每条Change前后检查。地址只在这次同步执行期间登记在activeDialogExecutions。
	struct FDialogExecution {
		const Script* ownerScript = nullptr;
		bool cancelled = false;
	};
	TArray<FDialogExecution*> activeDialogExecutions;
	int32 dialogSelectDepth = 0;
	bool bDialogsInvalidatedDuringSelect = false;
	void HandleScriptDestroyed(Script* script);
	static void ScriptDestroyedCallback(void* context, Script* script);
	void RefreshDialogsAfterInvalidation();

	// 把dialog->GetDialogs()展平成若干FPendingItem，插入pendingQueue的insertIndex位置，求值在这里同步完成。
	// 开头连续带interrupt的台词不走insertIndex，插到pendingQueue队头；后面的(不管带不带interrupt)照常插到insertIndex。
	// @insertIndex: 0表示插到队头（SelectDialogOption的嵌套对话用），
	// pendingQueue.Num()表示追加到队尾（ShowDialog用）
	// @return 是否有台词插到了队头(调用方要ShowCurrentItem刷新显示/转走后台台词)
	// @history: 对话历史的组(按需建组)；@bParentRecord: 外层的record(逐层取"与"，顶层true)
	bool EnqueueDialog(const Dialog* dialog, const ScriptContext& context, int32 insertIndex,
		FDialogHistoryGroupRef& history, bool bParentRecord);
	// context.local是option_dialog时，解析点的对象的种类和显示名(市民/载具/门/电梯/物品)，查不到留空。
	void ResolveHistorySource(const ScriptContext& context, FDialogHistoryGroupRef& history) const;

	// 显示pendingQueue最前面那一项（不弹出，弹出由AdvanceDialog/SelectDialogOption做）；
	// 队列为空时：前台对话刚结束才隐藏两个Widget并把焦点还给对话前的状态(只有后台台词时什么都不碰)。
	// 找不到AForeverPlayerController/Widget时静默no-op。
	void ShowCurrentItem();

	// 前台对话(台词或分支)正在显示。从false变true时记下对话前的鼠标显示和键盘焦点，结束时还原。
	bool bForegroundDialogActive = false;
	bool bSavedCursor = false;
	TWeakPtr<SWidget> savedFocus;

	// 后台对话：显示backgroundQueue队首并开始计时；队列为空就隐藏后台对话控件。
	void ShowCurrentBackground();
	// 计时到：弹出队首(带label就广播speaking_finish)，显示下一条。
	void AdvanceBackground();
	// 后台打断(ShowCurrentItem把带interrupt的后台台词从pendingQueue转过来时调用)：items插到backgroundQueue队首。
	// 正在播的那句剩余不到kBackgroundInterruptMinRemaining秒就作废，返回它的label由调用方广播speaking_finish；
	// 否则塞回第items.Num()位并记下剩余时长和语音进度，返回空。
	std::string InterruptBackground(TArray<FPendingItem>&& items);
	static constexpr float kBackgroundInterruptMinRemaining = 2.f;

	Story* story = nullptr;

	TArray<FPendingItem> pendingQueue;

	// 已经放行的后台台词，按顺序一条条计时播放，和pendingQueue互不阻塞。
	TArray<FPendingItem> backgroundQueue;
	FTimerHandle backgroundTimer;

	// 正在播的对话语音(2D)：前台一条、后台一条，各自换句/结束时停掉。
	UPROPERTY()
	TWeakObjectPtr<UAudioComponent> foregroundVoice;
	UPROPERTY()
	TWeakObjectPtr<UAudioComponent> backgroundVoice;
	// 两条语音各自对应的队列项编号(0=没有)，同一项重复显示不重播。
	uint64 foregroundVoiceItem = 0;
	uint64 backgroundVoiceItem = 0;
	uint64 nextItemId = 0;
	// 停掉slot上正在播的语音，再播voice(空=只停)。
	// 返回语音时长(秒，整段的)，没有语音/解析不到/时长未知返回0。后台台词用它决定显示多久。
	// @startTime 从第几秒开始播(被打断后塞回的后台台词接着播)
	float PlayVoice(TWeakObjectPtr<UAudioComponent>& slot, const FString& voice, float startTime = 0.f);
	static void StopVoice(TWeakObjectPtr<UAudioComponent>& slot);
};
