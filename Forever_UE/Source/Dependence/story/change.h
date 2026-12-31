#pragma once

#include "../common/utility.h"
#include "../common/error.h"
#include "expression.h"

#include <string>


#undef GetMessage
#undef GetObject


// 封闭变化词表：ChangeKind、脚本类型名和 JSON 分派都以这一份清单为准，不开放给 Mod 扩充。
// 数值不稳定(中间插入新种类后面的都会变)，不要写进存档，持久化用GetType()的名字。
#define FOREVER_CHANGE_LIST(X) \
	X(ForRange, for_range) \
	X(PlaceHolder, place_holder) \
	X(GlobalMessage, global_message) \
	X(DebugPrint, debug_print) \
	X(SetValue, set_value) \
	X(GlobalSetting, global_setting) \
	X(RemoveValue, remove_value) \
	X(DeactivateMilestone, deactivate_milestone) \
	X(AddOption, add_option) \
	X(RemoveOption, remove_option) \
	X(SpawnNpc, spawn_npc) \
	X(RemoveNpc, remove_npc) \
	X(NPCRevive, npc_revive) \
	X(NPCTeleport, npc_teleport) \
	X(NPCNavigate, npc_navigate) \
	X(AssignTask, assign_task) \
	X(TeleportPlayer, teleport_player) \
	X(OpenShop, open_shop) \
	X(StartPuzzle, start_puzzle) \
	X(PayWage, pay_wage) \
	X(EnterVehicle, enter_vehicle) \
	X(ShowRoute, show_route) \
	X(VisualizeNavigation, visualize_navigation) \
	X(VehicleCommand, vehicle_command) \
	X(VehicleNavigate, vehicle_navigate) \
	X(LeaveVehicle, leave_vehicle) \
	X(BoardVehicle, board_vehicle) \
	X(ForceLeave, force_leave) \
	X(SetDoor, set_door) \
	X(RecordObject, record_object) \
	X(RegisterDoor, register_door) \
	X(JumpTime, jump_time) \
	X(CreateTimer, create_timer) \
	X(RemoveTimer, remove_timer) \
	X(LaunchElevator, launch_elevator) \
	X(Music, music) \
	X(PlayerSleep, player_sleep) \
	X(ChangeWeather, change_weather) \
	X(ChangeWind, change_wind) \
	X(ChangeControl, change_control) \
	X(PickAsset, pick_asset) \
	X(GrantAsset, grant_asset) \
	X(DeductAsset, deduct_asset) \
	X(DropAsset, drop_asset) \
	X(SpawnEffect, spawn_effect) \
	X(SoundEffect, sound_effect) \
	X(SpawnActor, spawn_actor) \
	X(DestroyAsset, destroy_asset) \
	X(SingleDamage, single_damage) \
	X(SatisfyService, satisfy_service) \
	X(AreaDamage, area_damage) \
	X(CitizenFlee, citizen_flee) \
	X(SendSms, send_sms) \
	X(RequestGet, request_get) \
	X(RequestPost, request_post) \
	X(OpenWidget, open_widget) \
	X(CloseWidget, close_widget) \
	X(GrantVehicle, grant_vehicle) \
	X(TransferMoney, transfer_money) \
	X(HireNpc, hire_npc)

enum class ChangeKind : int {
#define X(kind, name) kind,
	FOREVER_CHANGE_LIST(X)
#undef X
};

// 种类 <-> 脚本里的类型名("set_value"这种)，由FOREVER_CHANGE_LIST展开。名字不认识返回false。
const std::string& ChangeKindName(ChangeKind kind);
bool FindChangeKind(const std::string& name, ChangeKind& outKind);

// 变化基类：纯数据类，执行逻辑在各域的ApplyChange里按GetKind()分派，见change.md。
class Change {
public:
	// 种类由子类构造函数传进来(各子类传自己的静态常量Kind)，之后不变。
	explicit Change(ChangeKind kind);

	virtual ~Change();

	ChangeKind GetKind() const { return kind; }

	// 脚本里的类型名，由种类查表得到。
	const std::string& GetType() const;

	// 普通Change的JSON解析入口：按种类调用对应子类的ParseJson；for_range和request_get/request_post由Script::BuildChanges单独解析。
	static Change* ParseJson(ChangeKind kind, const JsonValue& obj);

	const std::string& GetCondition() const;

	void SetCondition(const std::string& condition);

private:
	ChangeKind kind;

	// 控制条件
	std::string condition;

};

// 范围循环
class ForRangeChange : public Change {
public:
	ForRangeChange(std::string var, std::string from, std::string to, std::string step,
		std::vector<const Change*> changes);

	virtual ~ForRangeChange();

	static constexpr ChangeKind Kind = ChangeKind::ForRange;

	std::string GetVar() const;

	const std::string& GetFrom() const;

	const std::string& GetTo() const;

	const std::string& GetStep() const;

	const std::vector<const Change*>& GetChanges() const;

	// 可选的提前结束条件(布尔表达式，空=不提前结束)：每轮开始、循环变量写好之后求值，为真就结束整个循环。
	void SetUntil(std::string until);
	const std::string& GetUntil() const;

private:
	// 循环变量名
	std::string var;

	// 提前结束条件表达式
	std::string until;

	// 起始表达式
	std::string from;

	// 终止表达式
	std::string to;

	// 步长表达式
	std::string step;

	// 循环体变化列表：本体归ForRangeChange自己持有，析构时delete
	std::vector<const Change*> changes;

};

// 占位符
class PlaceHolderChange : public Change {
public:
	PlaceHolderChange();

	PlaceHolderChange(std::string label);

	virtual ~PlaceHolderChange();

	static constexpr ChangeKind Kind = ChangeKind::PlaceHolder;
	static Change* ParseJson(const JsonValue& obj);

	void SetLabel(std::string label);

	const std::string& GetLabel() const;

private:
	// 标签
	std::string label;

};

// 全局广播
class GlobalMessageChange : public Change {
public:
	GlobalMessageChange();

	GlobalMessageChange(std::string message, std::string category = std::string());

	virtual ~GlobalMessageChange();

	static constexpr ChangeKind Kind = ChangeKind::GlobalMessage;
	static Change* ParseJson(const JsonValue& obj);

	void SetMessage(std::string message);

	const std::string& GetMessage() const;

	// 接收方的脚本类别(字面量，可用逗号分隔多个)：main/organization/job/citizen/vehicle/door/elevator/building/room/zone/asset。
	// 空=所有脚本都收(要遍历全城每个脚本，慢)。
	void SetCategory(std::string category);

	const std::string& GetCategory() const;

private:
	// 消息内容
	std::string message;

	// 接收方类别，见SetCategory
	std::string category;

};

// 调试打印：只用于开发期调试输出，不是游戏内广播消息（和GlobalMessageChange同形状但语义不同，
// 所以单独成类型）。在Forever层执行，见change.md
class DebugPrintChange : public Change {
public:
	DebugPrintChange();

	DebugPrintChange(std::string message);

	virtual ~DebugPrintChange();

	static constexpr ChangeKind Kind = ChangeKind::DebugPrint;
	static Change* ParseJson(const JsonValue& obj);

	void SetMessage(std::string message);

	const std::string& GetMessage() const;

private:
	// 打印内容
	std::string message;

};

// 变量赋值
class SetValueChange : public Change {
public:
	SetValueChange();

	SetValueChange(std::string variable, std::string value);

	virtual ~SetValueChange();

	static constexpr ChangeKind Kind = ChangeKind::SetValue;
	static Change* ParseJson(const JsonValue& obj);

	void SetVariable(std::string variable);

	std::string GetVariable() const;

	void SetValue(std::string value);

	const std::string& GetValue() const;

private:
	// 变量名
	std::string variable;

	// 值表达式
	std::string value;

};

// 全局设置修改
class GlobalSettingChange : public Change {
public:
	GlobalSettingChange();

	GlobalSettingChange(std::string setting, std::string value);

	virtual ~GlobalSettingChange();

	static constexpr ChangeKind Kind = ChangeKind::GlobalSetting;
	static Change* ParseJson(const JsonValue& obj);

	void SetSetting(std::string setting);

	std::string GetSetting() const;

	void SetValue(std::string value);

	const std::string& GetValue() const;

private:
	// 设置名
	std::string setting;

	// 值表达式
	std::string value;

};

// 移除变量。recursive是布尔表达式源码，为真时连同变量下面展平出来的x.a、x[0].b一起删，空=false(只删它自己)。
class RemoveValueChange : public Change {
public:
	RemoveValueChange();

	RemoveValueChange(std::string variable, std::string recursive = std::string());

	virtual ~RemoveValueChange();

	static constexpr ChangeKind Kind = ChangeKind::RemoveValue;
	static Change* ParseJson(const JsonValue& obj);

	void SetVariable(std::string variable);

	std::string GetVariable() const;

	const std::string& GetRecursive() const;

private:
	// 变量名
	std::string variable;
	// 是否递归(布尔表达式源码，空=false)
	std::string recursive;

};

// 停用里程碑
class DeactivateMilestoneChange : public Change {
public:
	DeactivateMilestoneChange();

	DeactivateMilestoneChange(std::string milestone);

	virtual ~DeactivateMilestoneChange();

	static constexpr ChangeKind Kind = ChangeKind::DeactivateMilestone;
	static Change* ParseJson(const JsonValue& obj);

	void SetMilestone(std::string milestone);

	std::string GetMilestone() const;

private:
	// 里程碑名称
	std::string milestone;

};

// 添加选项
class AddOptionChange : public Change {
public:
	AddOptionChange();

	AddOptionChange(std::string name, std::string option, std::string category = std::string());

	virtual ~AddOptionChange();

	static constexpr ChangeKind Kind = ChangeKind::AddOption;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetOption(std::string option);

	const std::string& GetOption() const;

	// 目标类别(字面量，不是表达式)：citizen/vehicle/door/elevator/asset。空=不指定，每个域各按名字试一遍(慢，且名字要全局唯一)。
	void SetCategory(std::string category);

	const std::string& GetCategory() const;

private:
	// 目标名称
	std::string name;

	// 选项文本
	std::string option;

	// 目标类别，见SetCategory
	std::string category;

};

// 移除选项
class RemoveOptionChange : public Change {
public:
	RemoveOptionChange();

	RemoveOptionChange(std::string name, std::string option, std::string category = std::string());

	virtual ~RemoveOptionChange();

	static constexpr ChangeKind Kind = ChangeKind::RemoveOption;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetOption(std::string option);

	const std::string& GetOption() const;

	// 目标类别(字面量，不是表达式)：citizen/vehicle/door/elevator/asset。空=不指定，每个域各按名字试一遍(慢，且名字要全局唯一)。
	void SetCategory(std::string category);

	const std::string& GetCategory() const;

private:
	// 目标名称
	std::string name;

	// 选项文本
	std::string option;

	// 目标类别，见SetCategory
	std::string category;

};

// 生成NPC
class SpawnNpcChange : public Change {
public:
	SpawnNpcChange();

	SpawnNpcChange(std::string avatar, std::string name, std::string gender, std::string birthday, std::string height, std::string weight,
		std::string nick, std::string deposit, std::string phone, std::string home, std::vector<std::string> jobs, std::string scheduler,
		std::string simulation = std::string(), std::string exclusive = std::string());

	virtual ~SpawnNpcChange();

	static constexpr ChangeKind Kind = ChangeKind::SpawnNpc;
	static Change* ParseJson(const JsonValue& obj);

	void SetAvatar(std::string avatar);

	const std::string& GetAvatar() const;

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetGender(std::string gender);

	const std::string& GetGender() const;

	void SetBirthday(std::string birthday);

	const std::string& GetBirthday() const;

	void SetHeight(std::string height);

	const std::string& GetHeight() const;

	void SetWeight(std::string weight);

	const std::string& GetWeight() const;

	void SetNick(std::string nick);

	const std::string& GetNick() const;

	void SetDeposit(std::string deposit);

	const std::string& GetDeposit() const;

	void SetPhone(std::string phone);

	const std::string& GetPhone() const;

	void SetHome(std::string home);

	const std::string& GetHome() const;

	void SetJobs(std::vector<std::string> jobs);

	const std::vector<std::string>& GetJobs() const;

	void SetScheduler(std::string scheduler);

	const std::string& GetScheduler() const;

	void SetSimulation(std::string simulation);
	const std::string& GetSimulation() const;

	void SetExclusive(std::string exclusive);
	const std::string& GetExclusive() const;

private:
	// 形象标识
	std::string avatar;

	// 姓名
	std::string name;

	// 性别
	std::string gender;

	// 生日
	std::string birthday;

	// 身高
	std::string height;

	// 体重
	std::string weight;

	// 昵称
	std::string nick;

	// 存款金额
	std::string deposit;

	// 手机号
	std::string phone;

	// 住所
	std::string home;

	// 职业类型标识列表
	std::vector<std::string> jobs;

	// 调度类型标识
	std::string scheduler;

	// 是否参与社会模拟的布尔表达式，空=false
	std::string simulation;

	// 是否独占home的布尔表达式，空=false：真=住进去之前把那里的普通住户搬走
	std::string exclusive;

};

// 移除NPC
class RemoveNpcChange : public Change {
public:
	RemoveNpcChange();

	RemoveNpcChange(std::string name, std::string inherit = std::string());

	virtual ~RemoveNpcChange();

	static constexpr ChangeKind Kind = ChangeKind::RemoveNpc;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetInherit(std::string inherit);

	const std::string& GetInherit() const;

private:
	// NPC姓名
	std::string name;

	// 财产是否按自然死亡的规则继承的布尔表达式，空=false(按离城结算，钱带出城)
	std::string inherit;

};

// 复活市民：isDead清除、血量恢复。复活后没有房间也没有位置，需要后续npc_teleport把他放到某个房间。
class NPCReviveChange : public Change {
public:
	NPCReviveChange();

	NPCReviveChange(std::string name, std::string health);

	virtual ~NPCReviveChange();

	static constexpr ChangeKind Kind = ChangeKind::NPCRevive;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);
	const std::string& GetName() const;

	void SetHealth(std::string health);
	const std::string& GetHealth() const;

private:
	std::string name;
	std::string health;
};

// 瞬移市民
class NPCTeleportChange : public Change {
public:
	NPCTeleportChange();

	NPCTeleportChange(std::string name, std::string destination);

	virtual ~NPCTeleportChange();

	static constexpr ChangeKind Kind = ChangeKind::NPCTeleport;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetDestination(std::string destination);

	const std::string& GetDestination() const;

private:
	// 市民姓名
	std::string name;

	// 目标房间名称
	std::string destination;

};

// NPC自动导航。mod（Basic的Job）构造时传的是已算好的姓名/房间地址，脚本里的npc_navigate写的是表达式，
// 执行端两种都兼容，见change.md。speed是表达式源码：走路速度倍率，1.0=按基准速度(180)走，下限0无上限，空串=1.0。
class NPCNavigateChange : public Change {
public:
	NPCNavigateChange();

	NPCNavigateChange(std::string name, std::string destination, std::string speed = std::string());

	virtual ~NPCNavigateChange();

	static constexpr ChangeKind Kind = ChangeKind::NPCNavigate;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetDestination(std::string destination);

	const std::string& GetDestination() const;

	const std::string& GetSpeed() const;

private:
	// NPC姓名
	std::string name;

	// 目标位置名称
	std::string destination;

	// 走路速度倍率(表达式源码)，空=1.0
	std::string speed;

};

// 组织派员工执行任务(单程)：员工从当前所在的建筑出发，走路或开组织的载具到destination房间；到了之后给组织脚本发task_complete，
// 去不成给组织脚本发task_failed，往返由脚本自己决定(到达后再派一个返程任务)。
// 字段都是表达式源码：task=任务类别标签(Core不解释，只写进员工脚本的task变量和各事件)；
// vehicles=备选交通方式的列表(JSON数组，每一项各自按表达式求值)，按顺序取第一个可行的：每项求值结果是载具category(如"truck"，
// 从员工当前所在建筑的停车位里找组织名下停着的这类车，并要求目的建筑有接受它的空闲车位)，空串=走路；列表为空等于只走路；
// worker=空串自动挑工位上的闲置员工，否则指定员工名(此时员工在哪都行，不要求在工位)；
// speed=走路速度倍率(表达式源码)：1.0=按基准速度(180)走，下限0无上限，空串=1.0，作用于任务里员工的所有走路段。
class AssignTaskChange : public Change {
public:
	AssignTaskChange();

	AssignTaskChange(std::string task, std::string destination, std::vector<std::string> vehicles, std::string worker,
		std::string speed = std::string());

	virtual ~AssignTaskChange();

	static constexpr ChangeKind Kind = ChangeKind::AssignTask;
	static Change* ParseJson(const JsonValue& obj);

	const std::string& GetTask() const;

	const std::string& GetDestination() const;

	const std::vector<std::string>& GetVehicles() const;

	const std::string& GetWorker() const;

	const std::string& GetSpeed() const;

private:
	std::string task;
	std::string destination;
	std::vector<std::string> vehicles;
	std::string worker;
	std::string speed;
};

// 瞬移角色
class TeleportPlayerChange : public Change {
public:
	TeleportPlayerChange();

	TeleportPlayerChange(std::string destination);

	virtual ~TeleportPlayerChange();

	static constexpr ChangeKind Kind = ChangeKind::TeleportPlayer;
	static Change* ParseJson(const JsonValue& obj);

	void SetDestination(std::string destination);

	const std::string& GetDestination() const;

private:
	// 目标房间名称
	std::string destination;

};

// 打开商店
class OpenShopChange : public Change {
public:
	OpenShopChange();

	OpenShopChange(std::string saler);

	virtual ~OpenShopChange();

	static constexpr ChangeKind Kind = ChangeKind::OpenShop;
	static Change* ParseJson(const JsonValue& obj);

	void SetSaler(std::string saler);

	const std::string& GetSaler() const;

private:
	// 售货员姓名
	std::string saler;

};

// 启动小游戏
class StartPuzzleChange : public Change {
public:
	StartPuzzleChange();

	StartPuzzleChange(std::string puzzle);

	StartPuzzleChange(std::string puzzle, std::string param);

	virtual ~StartPuzzleChange();

	static constexpr ChangeKind Kind = ChangeKind::StartPuzzle;
	static Change* ParseJson(const JsonValue& obj);

	void SetPuzzle(std::string puzzle);

	const std::string& GetPuzzle() const;

	void SetParam(std::string param);

	const std::string& GetParam() const;

private:
	// 小游戏类型标识
	std::string puzzle;

	// 剧情脚本传给小游戏的启动参数(表达式)
	std::string param;

};

// 给被玩家操控的市民发工资：由执行它的这个Job脚本所属岗位的组织支付(Flow::WAGE，代扣所得税)。
class PayWageChange : public Change {
public:
	PayWageChange();

	PayWageChange(std::string amount);
	virtual ~PayWageChange();

	static constexpr ChangeKind Kind = ChangeKind::PayWage;
	static Change* ParseJson(const JsonValue& obj);

	void SetAmount(std::string amount);
	const std::string& GetAmount() const;

private:
	// 工资金额(分)的表达式
	std::string amount;
};

// 进入载具
class EnterVehicleChange : public Change {
public:
	EnterVehicleChange();

	EnterVehicleChange(std::string vehicle);

	virtual ~EnterVehicleChange();

	static constexpr ChangeKind Kind = ChangeKind::EnterVehicle;
	static Change* ParseJson(const JsonValue& obj);

	void SetVehicle(std::string vehicle);

	const std::string& GetVehicle() const;

private:
	// 载具名称
	std::string vehicle;

};

// 给玩家显示"到某个房间怎么走"的导航线（UE-only效果，见UForeverTrafficFrameworkComponent::StartGuide）：
// 玩家步行就按人行道画，开车就按车道画（车到不了的房间画到建筑1楼外部连接点附近的车道），其它情况不画；
// 切换操控时自动刷新，玩家进入目标房间后消失。目前只支持房间地址。
// 开发调试：切换显示/隐藏某个市民或载具当前寻路轨迹(剩余路径折线，持续刷新)。target是姓名/载具名(表达式)，
// 先按载具名找，找不到再按市民姓名找。UE-only效果，见UForeverTrafficFrameworkComponent::ToggleRouteWatch。
class ShowRouteChange : public Change {
public:
	ShowRouteChange();

	ShowRouteChange(std::string target);

	virtual ~ShowRouteChange();

	static constexpr ChangeKind Kind = ChangeKind::ShowRoute;
	static Change* ParseJson(const JsonValue& obj);

	const std::string& GetTarget() const;

private:
	std::string target;
};

class VisualizeNavigationChange : public Change {
public:
	VisualizeNavigationChange();

	VisualizeNavigationChange(std::string address);

	virtual ~VisualizeNavigationChange();

	static constexpr ChangeKind Kind = ChangeKind::VisualizeNavigation;
	static Change* ParseJson(const JsonValue& obj);

	void SetAddress(std::string address);
	const std::string& GetAddress() const;

private:
	// 目标房间地址（Room::GetAddress()，表达式）
	std::string address;

};

// 给载具的Controller发运行指令（UE-only效果，见UForeverTrafficFrameworkComponent::StartVehicleLineRun/StopVehicleLineRun）：
//   command == "run"：随机选一条环线的随机站，先导航过去再沿环线循环；
//   command == "stop"：刹停并保持，本来挂在线路上的载具同时退出时刻表。
class VehicleCommandChange : public Change {
public:
	VehicleCommandChange();

	VehicleCommandChange(std::string vehicle, std::string command);

	virtual ~VehicleCommandChange();

	static constexpr ChangeKind Kind = ChangeKind::VehicleCommand;
	static Change* ParseJson(const JsonValue& obj);

	void SetVehicle(std::string vehicle);
	const std::string& GetVehicle() const;

	void SetCommand(std::string command);
	const std::string& GetCommand() const;

private:
	std::string vehicle;
	std::string command;

};

// 载具自动导航：让指定载具由Controller开到某个房间（UE-only效果，见UForeverTrafficFrameworkComponent::NavigateVehicle）。
// destination是房间地址(Room::GetAddress()，可以是表达式)，或字面量"random"=随机一个有车行节点的地下室房间（目前只有工厂）。
// 到达后给这辆车自己的script发vehicle_arrive事件，脚本里在那个事件里再发vehicle_navigate就是连续随机导航（压力测试）。
class VehicleNavigateChange : public Change {
public:
	VehicleNavigateChange();

	VehicleNavigateChange(std::string vehicle, std::string destination);

	virtual ~VehicleNavigateChange();

	static constexpr ChangeKind Kind = ChangeKind::VehicleNavigate;
	static Change* ParseJson(const JsonValue& obj);

	void SetVehicle(std::string vehicle);
	const std::string& GetVehicle() const;

	void SetDestination(std::string destination);
	const std::string& GetDestination() const;

private:
	// 载具名称（表达式）
	std::string vehicle;

	// 目标房间地址（表达式）或"random"
	std::string destination;

};

// 离开载具
class LeaveVehicleChange : public Change {
public:
	LeaveVehicleChange();

	LeaveVehicleChange(std::string vehicle);

	virtual ~LeaveVehicleChange();

	static constexpr ChangeKind Kind = ChangeKind::LeaveVehicle;
	static Change* ParseJson(const JsonValue& obj);

	void SetVehicle(std::string vehicle);

	const std::string& GetVehicle() const;

private:
	// 载具名称
	std::string vehicle;

};

// 搭乘载具(公交)：和EnterVehicleChange(驾驶)区别：搭乘只是坐进去，不能操控，载具自己运行，
// 视角可以用鼠标转。UE层执行(Possess载具Pawn)，见ForeverTrafficFrameworkComponent::ApplyBoardVehicle。
class BoardVehicleChange : public Change {
public:
	BoardVehicleChange();
	BoardVehicleChange(std::string vehicle);
	virtual ~BoardVehicleChange();

	static constexpr ChangeKind Kind = ChangeKind::BoardVehicle;
	static Change* ParseJson(const JsonValue& obj);

	void SetVehicle(std::string vehicle);
	const std::string& GetVehicle() const;

private:
	// 载具名称(表达式)
	std::string vehicle;
};

// 强制玩家下车(比如公交收班)：驾驶和搭乘都生效，不检查下车点是否被挡、不看是否在站。
// vehicle留空=玩家当前所在的任何载具；非空=只在玩家正在这辆载具里时才执行。
class ForceLeaveChange : public Change {
public:
	ForceLeaveChange();
	ForceLeaveChange(std::string vehicle);
	virtual ~ForceLeaveChange();

	static constexpr ChangeKind Kind = ChangeKind::ForceLeave;
	static Change* ParseJson(const JsonValue& obj);

	void SetVehicle(std::string vehicle);
	const std::string& GetVehicle() const;

private:
	// 载具名称(表达式，可空)
	std::string vehicle;
};

// 设置门禁(常开/常锁)
class SetDoorChange : public Change {
public:
	SetDoorChange();

	SetDoorChange(std::string name, std::string access);

	virtual ~SetDoorChange();

	static constexpr ChangeKind Kind = ChangeKind::SetDoor;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetAccess(std::string access);

	const std::string& GetAccess() const;

private:
	// 目标名称
	std::string name;

	// 门禁(布尔表达式)
	std::string access;

};

// 记录对象：按类别+mod type在地图上找一个对象，把它的地址写进变量，让脚本能拼出房间地址等
class RecordObjectChange : public Change {
public:
	RecordObjectChange();

	RecordObjectChange(std::string object, std::string kind, std::string policy, std::string variable);

	virtual ~RecordObjectChange();

	static constexpr ChangeKind Kind = ChangeKind::RecordObject;
	static Change* ParseJson(const JsonValue& obj);

	void SetObject(std::string object);
	const std::string& GetObject() const;
	void SetKind(std::string kind);
	const std::string& GetKind() const;
	void SetPolicy(std::string policy);
	const std::string& GetPolicy() const;
	void SetVariable(std::string variable);
	const std::string& GetVariable() const;

private:
	// 对象类别(表达式)
	std::string object;

	// mod type(表达式)
	std::string kind;

	// 选取策略(表达式)
	std::string policy;

	// 结果变量名
	std::string variable;

};

// 按人登记门禁例外：允许或不允许某个市民通过，优先于门本身的常开/常锁/仅主人
class RegisterDoorChange : public Change {
public:
	RegisterDoorChange();

	RegisterDoorChange(std::string name, std::string citizen, std::string pass);

	virtual ~RegisterDoorChange();

	static constexpr ChangeKind Kind = ChangeKind::RegisterDoor;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetCitizen(std::string citizen);

	const std::string& GetCitizen() const;

	void SetPass(std::string pass);

	const std::string& GetPass() const;

private:
	// 目标名称
	std::string name;

	// 市民名称
	std::string citizen;

	// 是否允许通过(布尔表达式)
	std::string pass;

};

// 跳过游戏时间：把游戏时钟快进到目标时刻，期间的计时器/经济/事件都照常发生。time和mode的含义同
// CreateTimerChange(absolute/relative/next，不支持real)；目标不晚于现在时什么都不做。
class JumpTimeChange : public Change {
public:
	JumpTimeChange();

	JumpTimeChange(std::string time, std::string mode = std::string());

	virtual ~JumpTimeChange();

	static constexpr ChangeKind Kind = ChangeKind::JumpTime;
	static Change* ParseJson(const JsonValue& obj);

	void SetTime(std::string time);
	const std::string& GetTime() const;

	void SetMode(std::string mode);
	const std::string& GetMode() const;

private:
	// 目标时刻(表达式)
	std::string time;

	// time的解释方式(表达式)，空=absolute
	std::string mode;
};

// 创建计时器
class CreateTimerChange : public Change {
public:
	CreateTimerChange();

	CreateTimerChange(std::string name, std::string time, std::string category, std::string label,
		std::string mode = std::string());

	virtual ~CreateTimerChange();

	static constexpr ChangeKind Kind = ChangeKind::CreateTimer;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

	void SetTime(std::string time);

	const std::string& GetTime() const;

	void SetCategory(std::string category);

	const std::string& GetCategory() const;

	void SetLabel(std::string label);

	const std::string& GetLabel() const;

	void SetMode(std::string mode);
	const std::string& GetMode() const;

private:
	// 计时器名称
	std::string name;

	// 目标时刻
	std::string time;

	// time的解释方式
	std::string mode;

	// 所属脚本类型
	std::string category;

	// 所属实体名称
	std::string label;

};

// 移除计时器
class RemoveTimerChange : public Change {
public:
	RemoveTimerChange();

	RemoveTimerChange(std::string name);

	virtual ~RemoveTimerChange();

	static constexpr ChangeKind Kind = ChangeKind::RemoveTimer;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

private:
	// 计时器名称
	std::string name;

};

// 启动电梯
class LaunchElevatorChange : public Change {
public:
	LaunchElevatorChange();

	LaunchElevatorChange(std::string building, std::string elevator, std::string command, std::string floor);

	virtual ~LaunchElevatorChange();

	static constexpr ChangeKind Kind = ChangeKind::LaunchElevator;
	static Change* ParseJson(const JsonValue& obj);

	void SetBuilding(std::string building);

	const std::string& GetBuilding() const;

	void SetElevator(std::string elevator);

	const std::string& GetElevator() const;

	void SetCommand(std::string command);

	const std::string& GetCommand() const;

	void SetFloor(std::string floor);

	const std::string& GetFloor() const;

private:
	// 建筑名称
	std::string building;

	// 电梯名称(轿厢或门口的交互名都行)
	std::string elevator;

	// 指令(floor为空时才用：从文字里解析楼层，如"前往3层"/"前往B1层")
	std::string command;

	// 目标楼层表达式(层号：0=1楼，负数=地下)，可选；非空时直接按它发车，不看command
	std::string floor;

};

// 音乐音轨：按轨道名播放/暂停/继续/停止/跳转(op="play|pause|resume|stop|seek")，和Post "music track"请求同一套，
// 由Player::ApplyChange改Core的音轨状态(MusicTracks)，UE层对照着播，见Core/player/music.md。全部字段都是表达式。
// asset：'/'开头=UE声音资产路径，否则=resource_paths里的.wav/.ogg/.mp3文件名(同对话语音)，只有play要；
// loop：play时是否循环(求值为"true"/"1"算真)；position：seek的秒数。
class MusicChange : public Change {
public:
	MusicChange();

	MusicChange(std::string track, std::string op, std::string asset, std::string loop, std::string position);

	virtual ~MusicChange();

	static constexpr ChangeKind Kind = ChangeKind::Music;
	static Change* ParseJson(const JsonValue& obj);

	const std::string& GetTrack() const { return track; }
	const std::string& GetOp() const { return op; }
	const std::string& GetAsset() const { return asset; }
	const std::string& GetLoop() const { return loop; }
	const std::string& GetPosition() const { return position; }

private:
	std::string track;
	std::string op;
	std::string asset;
	std::string loop;
	std::string position;
};

// 强制睡眠
class PlayerSleepChange : public Change {
public:
	PlayerSleepChange();

	PlayerSleepChange(std::string hour);

	virtual ~PlayerSleepChange();

	static constexpr ChangeKind Kind = ChangeKind::PlayerSleep;
	static Change* ParseJson(const JsonValue& obj);

	void SetHour(std::string hour);

	const std::string& GetHour() const;

private:
	// 睡眠时长（小时）
	std::string hour;

};

// 变化天气，见change.md"天气和风"
class ChangeWeatherChange : public Change {
public:
	ChangeWeatherChange();

	ChangeWeatherChange(std::string weather, std::string intensity);

	virtual ~ChangeWeatherChange();

	static constexpr ChangeKind Kind = ChangeKind::ChangeWeather;
	static Change* ParseJson(const JsonValue& obj);

	void SetWeather(std::string weather);

	const std::string& GetWeather() const;

	void SetIntensity(std::string intensity);

	const std::string& GetIntensity() const;

private:
	// 天气类型(表达式，结果是cloudy/rain/snow)
	std::string weather;
	// 强度(表达式，结果是0~1的数；空=0.5)
	std::string intensity;

};

// 变化风力，见change.md"天气和风"
class ChangeWindChange : public Change {
public:
	ChangeWindChange();

	ChangeWindChange(std::string intensity);

	virtual ~ChangeWindChange();

	static constexpr ChangeKind Kind = ChangeKind::ChangeWind;
	static Change* ParseJson(const JsonValue& obj);

	void SetIntensity(std::string intensity);

	const std::string& GetIntensity() const;

private:
	// 风力(表达式，结果是0~1的数)
	std::string intensity;

};

// 切换控制：把玩家的操控权切换到指定姓名的市民身上，只能在Forever层执行，见change.md
class ChangeControlChange : public Change {
public:
	ChangeControlChange();

	ChangeControlChange(std::string name);

	virtual ~ChangeControlChange();

	static constexpr ChangeKind Kind = ChangeKind::ChangeControl;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);

	const std::string& GetName() const;

private:
	// 市民姓名
	std::string name;

};

// 捡起地上的资产(放进玩家身上)：顺序是①没背包且它可背就背上、②有背包且放得下就放包里、③否则放右手/左手、
// ④都不行失败。堆叠资产整体考虑，不会只捡一部分。通常写在资产自己的脚本里响应“捡起”选项。结果通过
// get_asset事件发回执行这个Change的脚本。
class PickAssetChange : public Change {
public:
	PickAssetChange();
	PickAssetChange(std::string asset);
	virtual ~PickAssetChange();

	static constexpr ChangeKind Kind = ChangeKind::PickAsset;
	static Change* ParseJson(const JsonValue& obj);

	void SetAsset(std::string asset);
	const std::string& GetAsset() const;

private:
	std::string asset;
};

// 凭空给玩家一个或一组资产，放置顺序同PickAssetChange(没有场景里的Actor需要删除)。结果通过get_asset事件
// 发回执行这个Change的脚本。slot(可省略，表达式)指定放到哪：Player::AddByPath认的路径("leftShoulder"/
// "rightShoulder"/"back"/"left"/"right"或容器路径)，那个位置放不了就失败；省略则按上面的顺序自动放。
class GrantAssetChange : public Change {
public:
	GrantAssetChange();
	GrantAssetChange(std::string type, std::string count, std::string slot = std::string());
	virtual ~GrantAssetChange();

	static constexpr ChangeKind Kind = ChangeKind::GrantAsset;
	static Change* ParseJson(const JsonValue& obj);

	void SetAssetType(std::string type);
	const std::string& GetAssetType() const;
	void SetCount(std::string count);
	const std::string& GetCount() const;
	void SetSlot(std::string slot);
	const std::string& GetSlot() const;

private:
	std::string type;
	std::string count;
	std::string slot;
};

// 扣除玩家一个或一组资产(递归左右手和背包)：身上够数才扣，否则整体失败。成功对每件被扣的资产、失败对
// 要求的类型发lose_asset事件给执行这个Change的脚本。
class DeductAssetChange : public Change {
public:
	DeductAssetChange();
	DeductAssetChange(std::string type, std::string count);
	virtual ~DeductAssetChange();

	static constexpr ChangeKind Kind = ChangeKind::DeductAsset;
	static Change* ParseJson(const JsonValue& obj);

	void SetAssetType(std::string type);
	const std::string& GetAssetType() const;
	void SetCount(std::string count);
	const std::string& GetCount() const;

private:
	std::string type;
	std::string count;
};

// 强制玩家把身上的资产丢到附近地面：数量判定同DeductAssetChange，不够整体失败。lose_asset事件同上。
class DropAssetChange : public Change {
public:
	DropAssetChange();
	DropAssetChange(std::string type, std::string count);
	virtual ~DropAssetChange();

	static constexpr ChangeKind Kind = ChangeKind::DropAsset;
	static Change* ParseJson(const JsonValue& obj);

	void SetAssetType(std::string type);
	const std::string& GetAssetType() const;
	void SetCount(std::string count);
	const std::string& GetCount() const;

private:
	std::string type;
	std::string count;
};


// 在一件资产的位置生成一次特效(纯视觉)。asset可省略(=执行这个Change的脚本所属的资产，规则同PickAssetChange)，
// 位置取这件资产在场景里的Actor；effect是特效蓝图类路径(表达式，如"/Sample/Effect/BP_GrenadeExplosion")，
// 留空=不生成任何特效，路径加载不出来也不生成(打一条Warning)；scale是整体缩放(表达式，留空=1)。
class SpawnEffectChange : public Change {
public:
	SpawnEffectChange();
	SpawnEffectChange(std::string effect, std::string scale, std::string asset, std::string position = std::string(),
		std::string normal = std::string());
	virtual ~SpawnEffectChange();

	static constexpr ChangeKind Kind = ChangeKind::SpawnEffect;
	static Change* ParseJson(const JsonValue& obj);

	void SetEffect(std::string effect);
	const std::string& GetEffect() const;
	void SetScale(std::string scale);
	const std::string& GetScale() const;
	void SetAsset(std::string asset);
	const std::string& GetAsset() const;
	// position：特效位置，表达式求值得到"(x, y, z)"字符串(如$$local.hit)；留空=asset字段(缺省=执行脚本所属资产)的位置。
	// 没有场景实体的脚本(武器脚本)必须填position。normal同格式，特效朝向(命中面法线)，留空=朝上。
	void SetPosition(std::string position);
	const std::string& GetPosition() const;
	void SetNormal(std::string normal);
	const std::string& GetNormal() const;

private:
	std::string effect;
	std::string scale;
	std::string asset;
	std::string position;
	std::string normal;
};

// 播放一次音效(纯听觉)。sound是UE音效资产路径(表达式，如"/Game/Asset/Core/Sound/pistol"，不含'.'自动补"<名>"对象名)，
// 留空=不播放，加载不到不播放(打一条Warning)；位置规则同SpawnEffectChange：position非空时按"(x, y, z)"字符串解析
// (如$$local.fire)，留空=asset字段(缺省=执行脚本所属资产)的位置，都没有则跳过。volume/pitch是倍率表达式，留空=1。
class SoundEffectChange : public Change {
public:
	SoundEffectChange();
	SoundEffectChange(std::string sound, std::string position = std::string(), std::string asset = std::string(),
		std::string volume = std::string(), std::string pitch = std::string());
	virtual ~SoundEffectChange();

	static constexpr ChangeKind Kind = ChangeKind::SoundEffect;
	static Change* ParseJson(const JsonValue& obj);

	void SetSound(std::string sound);
	const std::string& GetSound() const;
	void SetPosition(std::string position);
	const std::string& GetPosition() const;
	void SetAsset(std::string asset);
	const std::string& GetAsset() const;
	void SetVolume(std::string volume);
	const std::string& GetVolume() const;
	void SetPitch(std::string pitch);
	const std::string& GetPitch() const;

private:
	std::string sound;
	std::string position;
	std::string asset;
	std::string volume;
	std::string pitch;
};

// 在场景里放一个东西(通用，不限于火箭弹：以后任何"脚本在某处放一个东西"都用它)。assetPath是Actor蓝图、静态网格或骨骼网格的
// 路径(表达式，如"/Sample/Actor/BP_Weapon_RpgRocket"，见common/mod.md"资产路径规则")，给网格就生成一个只有这个网格的Actor；
// animPath是骨骼网格的动画(表达式，留空=静止)。加载不到不生成(打一条Warning)；position是"(x, y, z)"
// 表达式(如$$local.fire，必填，缺省/无效跳过)；direction同格式，Actor的+X轴朝向(如$$local.direction，留空=不旋转)；
// scale整体缩放(表达式，留空=1)；speed初速度(表达式，UE单位/秒，留空=用蓝图里的值；只对带UProjectileMovementComponent的Actor有效)；
// lifetime存活秒数(表达式，留空或<=0=不限，到时间自动销毁)。
// 生成的Actor"属于"执行这个Change的脚本：它(以及它的蓝图)之后调UForeverChangeLibrary::ApplyChange时$$self就是这个脚本，
// SendScriptEvent发的actor_event也发回这个脚本。Instigator是触发这次执行的Actor(载具开火=这辆车)，没有就是玩家当前操控的Pawn。
// 之后怎么运动/出特效/什么时候回调都是Actor自己的事。
class SpawnActorChange : public Change {
public:
	SpawnActorChange();
	SpawnActorChange(std::string assetPath, std::string position, std::string direction = std::string(), std::string scale = std::string(),
		std::string speed = std::string(), std::string lifetime = std::string(), std::string animPath = std::string());
	virtual ~SpawnActorChange();

	static constexpr ChangeKind Kind = ChangeKind::SpawnActor;
	static Change* ParseJson(const JsonValue& obj);

	void SetAssetPath(std::string assetPath);
	const std::string& GetAssetPath() const;
	void SetAnimPath(std::string animPath);
	const std::string& GetAnimPath() const;
	void SetPosition(std::string position);
	const std::string& GetPosition() const;
	void SetDirection(std::string direction);
	const std::string& GetDirection() const;
	void SetScale(std::string scale);
	const std::string& GetScale() const;
	void SetSpeed(std::string speed);
	const std::string& GetSpeed() const;
	void SetLifetime(std::string lifetime);
	const std::string& GetLifetime() const;

private:
	std::string assetPath;
	std::string animPath;
	std::string position;
	std::string direction;
	std::string scale;
	std::string speed;
	std::string lifetime;
};

// 销毁地上(房间根或Player::worldAssets)的一件资产：场景里的Actor和Asset本身都删掉，Asset的脚本/计时器随之消失。
// asset可省略(=执行这个Change的脚本所属的资产)。执行时只登记，下一帧才真正销毁(同一个里程碑里后面的Change
// 还要用这件资产的脚本)。身上/背包/容器里的资产不处理。
class DestroyAssetChange : public Change {
public:
	DestroyAssetChange();
	DestroyAssetChange(std::string asset);
	virtual ~DestroyAssetChange();

	static constexpr ChangeKind Kind = ChangeKind::DestroyAsset;
	static Change* ParseJson(const JsonValue& obj);

	void SetAsset(std::string asset);
	const std::string& GetAsset() const;

private:
	std::string asset;
};

// 单体伤害：对一个目标扣血，扣完是否致死(产生击杀)由UE层处理。目标现在只支持市民(姓名)，以后同一个Change也会支持载具。
// target：目标名字(表达式，如$$local.sufferer)，必须是场景里已实例化(有Actor)的目标，否则跳过。damage：伤害数值(表达式)，
// 距离衰减/部位倍率都在脚本里用表达式和condition算。source：凶手(开火/投掷者)姓名，weapon：武器种类，part：命中部位
// (head/body/legs)，这三个只用于击杀信息(CitizenDeceaseEvent)，都可省略。
class SingleDamageChange : public Change {
public:
	SingleDamageChange();
	SingleDamageChange(std::string target, std::string damage, std::string source, std::string weapon, std::string part);
	virtual ~SingleDamageChange();

	static constexpr ChangeKind Kind = ChangeKind::SingleDamage;
	static Change* ParseJson(const JsonValue& obj);

	void SetTarget(std::string target);
	const std::string& GetTarget() const;
	void SetDamage(std::string damage);
	const std::string& GetDamage() const;
	void SetSource(std::string source);
	const std::string& GetSource() const;
	void SetWeapon(std::string weapon);
	const std::string& GetWeapon() const;
	void SetPart(std::string part);
	const std::string& GetPart() const;

private:
	std::string target;
	std::string damage;
	std::string source;
	std::string weapon;
	std::string part;
};

// 满足服务需求：一个市民在category大类的需求值减少count份(不低于0)，状态百分数随之上升(按这个市民所属service的换算)。
// target：市民姓名(表达式，如$$local.user)，留空=玩家当前操控的市民。category：大类(表达式，如"\"food\"")。count：份数(数值表达式)。
// 用于可用资产(汉堡)的脚本：use_asset事件里$$local.user就是使用者。见Core/society/service.md。
class SatisfyServiceChange : public Change {
public:
	SatisfyServiceChange();
	SatisfyServiceChange(std::string target, std::string category, std::string count);
	virtual ~SatisfyServiceChange();

	static constexpr ChangeKind Kind = ChangeKind::SatisfyService;
	static Change* ParseJson(const JsonValue& obj);

	void SetTarget(std::string target);
	const std::string& GetTarget() const;
	void SetCategory(std::string category);
	const std::string& GetCategory() const;
	void SetCount(std::string count);
	const std::string& GetCount() const;

private:
	std::string target;
	std::string category;
	std::string count;
};

// 范围伤害：以position为中心、radius为半径，对范围内已实例化(有Actor)的市民造成伤害。每个市民的伤害 =
// damage * (1 - dist^power)，dist是该市民到中心的距离与radius的比值(超出半径=0)，power默认1(线性衰减)。
// occlusion为真时，从中心到该市民连一条线，被挡住就不受伤。position是"(x, y, z)"字符串表达式(如$$local.hit)，
// 留空=执行脚本所属资产的位置。radius/damage/power是数值表达式，occlusion是布尔表达式。source/weapon含义同SingleDamageChange。
class AreaDamageChange : public Change {
public:
	AreaDamageChange();
	AreaDamageChange(std::string position, std::string radius, std::string damage, std::string occlusion, std::string power,
		std::string source, std::string weapon);
	virtual ~AreaDamageChange();

	static constexpr ChangeKind Kind = ChangeKind::AreaDamage;
	static Change* ParseJson(const JsonValue& obj);

	void SetPosition(std::string position);
	const std::string& GetPosition() const;
	void SetRadius(std::string radius);
	const std::string& GetRadius() const;
	void SetDamage(std::string damage);
	const std::string& GetDamage() const;
	void SetOcclusion(std::string occlusion);
	const std::string& GetOcclusion() const;
	void SetPower(std::string power);
	const std::string& GetPower() const;
	void SetSource(std::string source);
	const std::string& GetSource() const;
	void SetWeapon(std::string weapon);
	const std::string& GetWeapon() const;

private:
	std::string position;
	std::string radius;
	std::string damage;
	std::string occlusion;
	std::string power;
	std::string source;
	std::string weapon;
};

// 市民逃跑：让name这个市民沿行人导航线远离from这个市民(不一定是玩家，任何市民都行)，4倍走路速度，
// 没有路线序列，逐个导航节点向"最背离目标"的方向推进，直到跑出实例化距离阈值或目标消失，之后发flee_end。
// 两个字段都是表达式源码，求值结果是市民姓名；被玩家占有/在车里的市民不逃。
class CitizenFleeChange : public Change {
public:
	CitizenFleeChange();

	CitizenFleeChange(std::string name, std::string from);

	virtual ~CitizenFleeChange();

	static constexpr ChangeKind Kind = ChangeKind::CitizenFlee;
	static Change* ParseJson(const JsonValue& obj);

	const std::string& GetName() const;

	const std::string& GetFrom() const;

private:
	std::string name;
	std::string from;
};

// 发短信：from(发件人，一般是非玩家操控的市民姓名，也可以是"10086"这种非市民名字)给to发一条content，
// options非空时收件人可以从中选一个回复(玩家在手机短信app里回)，回复以receive_sms事件送回执行这条Change的脚本。
// label给脚本自己区分短信种类，原样存、原样出现在receive_sms里。所有字段都是表达式源码，options每个元素各是一个表达式。
// UE层执行(要记下发短信的脚本key)，存储在Core的SmsStore(Core/player/sms.md)。
class SendSmsChange : public Change {
public:
	SendSmsChange();

	SendSmsChange(std::string from, std::string to, std::string content, std::vector<std::string> options, std::string label);

	virtual ~SendSmsChange();

	static constexpr ChangeKind Kind = ChangeKind::SendSms;
	static Change* ParseJson(const JsonValue& obj);

	const std::string& GetFrom() const;

	const std::string& GetTo() const;

	const std::string& GetContent() const;

	const std::vector<std::string>& GetOptions() const;

	const std::string& GetLabel() const;

private:
	std::string from;
	std::string to;
	std::string content;
	std::vector<std::string> options;
	std::string label;
};

// 脚本向Core发一次请求(和mod用的RequestHandle是同一套，全部请求类型见Core/common/implement.md)，响应展平写进variable。
// request是请求类型字面量(两个词)；params是参数对象的JSON源码(字符串叶子是表达式，执行时求值)，空=没有参数；
// variable是接收变量名(前缀规则同set_value)，空=不写结果。variable本身写状态码，响应体展平在它下面，
// 写之前先清掉上一次的结果，见change.md"request_get / request_post"。
// JSON解析留在Script::BuildChanges(请求类型要对照Core的路由表校验)；执行时分别由Story::ApplyGetRequest/ApplyPostRequest处理。
class RequestGetChange final : public Change {
public:
	RequestGetChange();

	RequestGetChange(std::string request, std::string params, std::string variable);

	virtual ~RequestGetChange();

	static constexpr ChangeKind Kind = ChangeKind::RequestGet;

	const std::string& GetRequest() const;
	const std::string& GetParams() const;
	const std::string& GetVariable() const;

private:
	std::string request;
	std::string params;
	std::string variable;
};

class RequestPostChange final : public Change {
public:
	RequestPostChange();

	RequestPostChange(std::string request, std::string params, std::string variable);

	virtual ~RequestPostChange();

	static constexpr ChangeKind Kind = ChangeKind::RequestPost;

	const std::string& GetRequest() const;
	const std::string& GetParams() const;
	const std::string& GetVariable() const;

private:
	std::string request;
	std::string params;
	std::string variable;
};

// 按种类转型：种类对得上返回子类指针，否则nullptr。用法和dynamic_cast一样，但只比较一个整数
// (dynamic_cast要查运行时类型信息，对象来自别的dll时还会退化成比较类型名字符串)。
// 要处理多种Change的地方用switch (change->GetKind())，只认一两种的地方用它。
template <typename T>
const T* ChangeCast(const Change* change) {
	return change && change->GetKind() == T::Kind ? static_cast<const T*>(change) : nullptr;
}

// 在屏幕上显示一个mod插件里的界面蓝图(父类是主程序的UModWidget，见Forever/UI/ModWidget.md)。widget是蓝图类路径(表达式，
// 如"/Sample/UI/WBP_TankHud"，不含'.'自动补"_C")，加载不到或不是UModWidget的子类就不显示(打一条Warning)。
// modal(表达式，留空=true)：true=独占(显示鼠标、键盘焦点给界面指定的控件)，false=只是叠在画面上(HUD那种，不碰输入)。
// 这个界面"属于"执行这个Change的脚本：界面蓝图里调ApplyChange时$$self就是这个脚本。同一个类已经显示着就不重复开。
// 只在UE层执行。
class OpenWidgetChange : public Change {
public:
	OpenWidgetChange();
	OpenWidgetChange(std::string widget, std::string modal = std::string());
	virtual ~OpenWidgetChange();

	static constexpr ChangeKind Kind = ChangeKind::OpenWidget;
	static Change* ParseJson(const JsonValue& obj);

	void SetWidget(std::string widget);
	const std::string& GetWidget() const;
	void SetModal(std::string modal);
	const std::string& GetModal() const;

private:
	std::string widget;
	std::string modal;
};

// 关掉OpenWidgetChange(或蓝图)显示的界面：widget是蓝图类路径(表达式)，这个类正显示着的界面全部关掉；没有显示着就什么都不做。
// 只在UE层执行。
class CloseWidgetChange : public Change {
public:
	CloseWidgetChange();
	CloseWidgetChange(std::string widget);
	virtual ~CloseWidgetChange();

	static constexpr ChangeKind Kind = ChangeKind::CloseWidget;
	static Change* ParseJson(const JsonValue& obj);

	void SetWidget(std::string widget);
	const std::string& GetWidget() const;

private:
	std::string widget;
};

// 给发出这条Change的脚本的主人(市民的Scheduler脚本=这个市民，组织脚本=这个组织)分配一辆category种类的载具：
// 市民在家所在的建筑、组织在它的组合(Component)所在的建筑里找一个空闲且接受这个种类的车位，生成车辆(车型在这个种类已启用的
// 车型里随机)停进去，载具资产挂到主人名下。没有空车位或这个种类没有已启用车型就什么都不做。category是表达式(如"\"car\"")。
// 在Core的Traffic::ApplyChange执行，见change.md"grant_vehicle"。
class GrantVehicleChange : public Change {
public:
	GrantVehicleChange();
	GrantVehicleChange(std::string category);
	virtual ~GrantVehicleChange();

	static constexpr ChangeKind Kind = ChangeKind::GrantVehicle;
	static Change* ParseJson(const JsonValue& obj);

	void SetCategory(std::string category);
	const std::string& GetCategory() const;

private:
	std::string category;
};

// 转账：from付给to一笔钱，双方可以是市民、组织、政府、城外的任意组合，不扣税。
// from/to是账户种类，字面量(不是表达式)："citizen"/"organization"/"government"/"outside"，载入时检查。
// from_name/to_name是表达式：市民写姓名，留空=玩家当前操控的市民；组织写组织名($$self.name)或它占用的任意房间的地址
// (如岗位脚本的$$self.workplace)；政府和城外不用写。amount是金额表达式，单位分，必须大于0。
// 不检查余额：市民先用现金、不够取存款，还不够就记成负数。要先判断付不付得起，用request_get "account balance"查。
// 见change.md"transfer_money"。
class TransferMoneyChange : public Change {
public:
	TransferMoneyChange();
	TransferMoneyChange(std::string from, std::string fromName, std::string to, std::string toName, std::string amount);
	virtual ~TransferMoneyChange();

	static constexpr ChangeKind Kind = ChangeKind::TransferMoney;
	static Change* ParseJson(const JsonValue& obj);

	void SetFrom(std::string from);
	const std::string& GetFrom() const;
	void SetFromName(std::string fromName);
	const std::string& GetFromName() const;
	void SetTo(std::string to);
	const std::string& GetTo() const;
	void SetToName(std::string toName);
	const std::string& GetToName() const;
	void SetAmount(std::string amount);
	const std::string& GetAmount() const;

private:
	std::string from;
	std::string fromName;
	std::string to;
	std::string toName;
	std::string amount;
};

// 入职：让一个在场的市民到指定的公司上班，之后和普通员工一样由岗位脚本驱动上下班、领工资。
// name：市民姓名(表达式)。workplace：公司(表达式)，写它占用的任意房间的地址，或者组织名。
// 有空岗直接上岗，没有就顶替一名普通员工(不顶替不参与模拟的人和玩家)。写的是办公房间的地址时优先安排在那一间。
// 没有公司、公司倒闭、没有可安排的岗位都打警告、什么都不改；脚本用request_get "citizen workplace"确认有没有成功。
// 见change.md"hire_npc"。
class HireNpcChange : public Change {
public:
	HireNpcChange();
	HireNpcChange(std::string name, std::string workplace);
	virtual ~HireNpcChange();

	static constexpr ChangeKind Kind = ChangeKind::HireNpc;
	static Change* ParseJson(const JsonValue& obj);

	void SetName(std::string name);
	const std::string& GetName() const;
	void SetWorkplace(std::string workplace);
	const std::string& GetWorkplace() const;

private:
	std::string name;
	std::string workplace;
};
