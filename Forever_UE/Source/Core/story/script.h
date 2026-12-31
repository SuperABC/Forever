#pragma once

#include "class.h"

#include "story/script_mod.h"
#include "story/script_factory.h"
#include "common/utility.h"

#include "story/milestone.h"

#include <deque>
#include <string>
#include <vector>
#include <unordered_map>
#include "common/archive.h"
#include <utility>

// 剧情脚本：Script->Milestone->Event/Dialog/Change架构的顶层持有者，自己就是一份Container
// 变量池（self.前缀路由的目标）。不假设全局唯一，设计见script.md。
// 脚本的所有者种类：脚本由哪类对象创建并持有。供"对自己操作"的Change(add_option/remove_option/assign_task/open_shop/
// pay_wage)直接拿到所有者，不用按名字/脚本指针去全图查找，见script.md"所有者"一节。
enum class ScriptOwnerKind { None, Door, ElevatorCabin, ElevatorFront, Citizen, Vehicle, Asset, Organization, Job, Weapon };

class Script : public Container {
	// 存档：ScriptSaveCodec直接读写私有字段(script.md)。
	friend class ScriptSaveCodec;
public:
	Script() = delete;

	// id=ScriptMod的id。**id为空=这个脚本没有ScriptMod**：ScriptMod只是"匹配出一批动作之后改写它们"的C++钩子，
	// 脚本的内容(里程碑)来自.script文件，不需要钩子的脚本就不带mod，WrapScript原样放行。
	// id非空但没注册/没启用时抛DataException(点了名的mod拿不到是配置错误)。
	Script(ScriptFactory* factory, const std::string& id);

	~Script(); // 有mod时走factory->DestroyScript(mod)释放mod实例

	std::string GetType() const;

	std::string GetName() const;

	ScriptMod* GetMod() const; // 没有ScriptMod的脚本返回nullptr

	// 所有者：创建这份脚本的对象(Door*/ElevatorCabin*/ElevatorFront*/Citizen*/Vehicle*/Asset*/Organization*/Job*，void*由kind决定类型)。
	// parent只有Job用：它所属的Organization*。创建脚本的地方在构造时设置，读档重建同样走这些构造函数。
	void SetOwner(ScriptOwnerKind kind, void* owner, void* parent = nullptr);
	void SetOwnerParent(void* parent);
	ScriptOwnerKind GetOwnerKind() const;
	void* GetOwner() const;
	void* GetOwnerParent() const;

	// 稳定键(ScriptSaveCodec::CollectScripts的键，计时器/小游戏归属用)的缓存，第一次算出后记在这里，
	// 之后"对自己建计时器"不用任何查找。空=还没算。创建后键不会变(组织/岗位/市民只增不删)。
	const std::string& GetStableKey() const;
	void SetStableKey(std::string key) const;
	// 按稳定键直接查脚本：SetStableKey时登记、析构时摘除。键的格式由创建者按ScriptSaveCodec的约定设定。
	static Script* FindByStableKey(const std::string& key);

	const ValueType* FindValue(const std::string& name) const override;
	// 只给Story的系统变量池(system.)打开：之后读system.random每次返回一个新的非负整数[0, 2^30)，
	// 从core.story种子流取(CoreTest同种子可复现，UE里事件顺序有扰动不保证一致)。
	void SetRandomSource(bool value) { randomSource = value; }

	// ---- 运行时补发game_start(script.md"运行时补发game_start") ----
	// 开局全员广播开始前(主线广播之后；或读档恢复完脚本)打开：之后构造的每个Script都登记进待补发队列，析构时自动摘掉；
	// UE层每帧用PopPendingStart逐个取出补发game_start(迁入/出生的市民、扩招的岗位、新分配的载具……)。关闭时清空队列。
	static void SetStartQueueEnabled(bool enabled);
	static bool IsStartQueueEnabled();
	// 取出最早登记的一个，没有返回nullptr。逐个取(而不是一次取走整批)：补发时脚本里的Change可能删掉队列里后面的脚本，析构会把它摘掉。
	static Script* PopPendingStart();

	// 宿主监听“Script实例即将析构”(当前只有UE对话系统用：取消属于该脚本的待选项/执行中选项)。
	// 回调只能按指针身份清理，不能解引用或再调用该Script；CoreTest/ModTest不设置时无操作。
	using DestroyedCallback = void(*)(void* context, Script* script);
	static void SetDestroyedCallback(DestroyedCallback callback, void* context);
	static void ClearDestroyedCallback(void* context);

	void SetValue(const std::string& name, const ValueType& value) override;

	void RemoveValue(const std::string& name, bool recursive) override;

	std::string GetTask() const;

	// 转调mod->WrapScript，返回mod->actionStack这一层的引用(不能按值返回，跨DLL堆)；没有ScriptMod时原样返回actions的一份拷贝。
	// 读完必须AutoPop()，MatchEvent内部已配对处理。
	std::vector<ScriptAction>& WrapScript(const Event* event, const std::vector<ScriptAction>& actions,
		const ScriptContext& context, RequestHandle* request);

	void AutoPop();

	// 读取并缓存一份.script文件(已缓存则不重复读盘)。
	static void ReadScript(const std::string& path);

	// 清空.script文件缓存(释放解析出的Milestone)，下次ReadScript重新读盘——每局开始调一次，改过的脚本才会生效。
	// 还有Script实例活着时(它们引用着缓存里的Milestone)什么都不做并返回false。
	static bool ClearCache();

	// 顶层Dialog(milestone的dialogs里那几段，不含选项分支里嵌套的)属于哪个Milestone；不是脚本文件里的(mod注入的)返回nullptr。
	// UE层按它把同一个milestone一次触发的对话归成一组记进对话历史，见dialog_history.md。ClearCache时清空。
	static const Milestone* FindDialogMilestone(const Dialog* dialog);

	void ReadMilestones(const std::string& path);

	// 以下三个静态查询(内部先ReadScript)不需要任何Script实例，字段缺失/文件不存在返回空，见script.md。
	static const std::vector<std::string>& GetNameReserve(const std::string& path);

	static const std::unordered_map<std::string, ValueType>& GetGlobalSettings(const std::string& path);

	static const std::vector<std::string>& GetModDependences(const std::string& path);

	// 菜单只读顶层 mod_dependences 用：不构造里程碑、不写脚本缓存，失败返回 false 和原因，不抛异常。
	static bool TryReadModDependences(const std::string& path, std::vector<std::string>& outDependences,
		std::string& error);

	// 匹配事件，返回触发的动作列表(已经过WrapScript改写)；context.self会被强制设为this。
	std::vector<ScriptAction> MatchEvent(Event* event, ScriptContext context, RequestHandle* request);
	// 这个脚本现在对eventType这种事件有没有可能有反应：带ScriptMod的总是true(mod的WrapScript每个事件都要过一遍)，
	// 否则看激活的里程碑里有没有这种触发器。返回false时MatchEvent一定什么都不产出，把一个事件发给大量脚本时先用它跳过。
	bool ListensTo(const std::string& eventType) const;

	void DeactivateMilestone(const std::string& name);

	void ClearContext();

	// 把一个JSON数组(元素写法同.script里"changes"的条目)解析成Change。给不经过脚本文件、直接执行Change的调用方用
	// (UE层的UForeverChangeLibrary::ApplyChange)。返回的Change归调用方，用完delete。未知type/缺字段抛DataException。
	static std::vector<Change*> ParseChanges(const JsonValue& root);

private:
	// JSON分发：未实现的type字符串抛异常，见script.md。
	static std::vector<Event*> BuildEvent(const JsonValue& root);

	static std::vector<Change*> BuildChanges(const JsonValue& root);

	static std::vector<Dialog*> BuildDialogs(const JsonValue& root);

	static std::vector<std::string> BuildSubsequences(const JsonValue& root);

	ScriptMod* mod; // 可以为空，见构造函数
	std::vector<ScriptAction> passThrough; // 没有ScriptMod时WrapScript返回它
	ScriptFactory* factory;
	std::string type;
	std::string name;

	// 一份.script文件解析出的全部内容(milestones+三个顶层字段)，都是纯JSON数据，不依赖Script实例。
	struct FileCache {
		std::vector<std::string> nameReserve;
		std::unordered_map<std::string, ValueType> globalSettings;
		std::vector<std::string> modDependences; // 这份脚本依赖的mod id(完整id)
		std::unordered_map<std::string, Milestone*> milestones;
	};

	// 脚本缓存：文件路径 -> 该文件解析出的全部内容（本体持有者）
	static std::unordered_map<std::string, FileCache> caches;
	// 当前存活的Script实例数，ClearCache据此判断能不能安全释放Milestone。
	static int liveCount;
	// 运行时新建脚本的game_start补发队列，见SetStartQueueEnabled。
	static bool startQueueEnabled;
	static std::deque<Script*> pendingStarts;

	std::unordered_map<std::string, MilestoneNode> milestones; // Milestone*引用缓存，不持有所有权
	std::vector<MilestoneNode*> actives; // 活动里程碑
	std::unordered_map<std::string, ValueType> variables;

	ScriptOwnerKind ownerKind = ScriptOwnerKind::None;
	void* owner = nullptr;
	void* ownerParent = nullptr;
	mutable std::string stableKey;
	bool randomSource = false;          // 见SetRandomSource
	mutable ValueType randomValue;      // system.random最近一次取到的值(FindValue返回它的地址)

};

// 按mod的scriptModName/milestoneNames创建Script，规则见script.md"MakeScript"。
Script* MakeScript(ScriptFactory* factory, const std::string& scriptModName, const std::vector<std::string>& milestoneNames);


class Map;
class Populace;
class Society;
class Traffic;
class Story;
class Player;
class Script;
struct SaveWorld;

// Change往脚本变量里写(set_value/remove_value/request_*/record_object/for_range的变量名)时统一用它找目标：返回要写的变量池，
// outKey=池里的变量名。脚本只能写自己的self.user.xxx和全局变量；self.下其它名字(name/address/task……)由程序维护，
// 和system./local.一样只读：打一条警告返回nullptr。context里没有对应的池也返回nullptr。who=Change类型，进警告。
Container* FindWritableVariable(const std::string& name, const ScriptContext& context, std::string& outKey, const char* who);

// 全部Script的运行时状态的存档读写(段名SAVE_SECTION_SCRIPTS，定义在common/save.h)：每个Script
// 的里程碑premise、活动里程碑、变量、ScriptMod自己的状态。Script本身不在这里创建——各自的持有者
// (门/组织/岗位/Scheduler/车辆/Story)读档时已经在各自构造流程里建好了Script(读同样的.script文件)，
// 这里按持有者的稳定键找到它、把状态覆盖回去。详见script.md。
class ScriptSaveCodec {
public:
	static void Save(const SaveWorld& world, SaveArchive& archive);

	// 缺脚本状态段或段损坏时返回false并给出原因(error)。
	static bool Load(const SaveArchive& archive, Map* map, Populace* populace, Society* society,
		Traffic* traffic, Story* story, std::string& error, Player* player = nullptr);

	// 持有者稳定键 -> Script：story.main/story.system、door:<门id>、org:<组织下标>、
	// job:<组织下标>:<岗位下标>、scheduler:<市民下标>、vehicle:<车名>、asset:<资产名>(玩家身上/地上/房间里带脚本的资产，含容器内容)。
	// 也供计时器用(Story的计时器按这个键记录归属，见story.h StoryTimer)。
	static std::vector<std::pair<std::string, Script*>> CollectScripts(Map* map, Populace* populace,
		Society* society, Traffic* traffic, Story* story, Player* player = nullptr);

	// 把当前世界里所有带脚本的持有者的稳定键重新登记到Script上(新建的世界开局调一次；
	// 之后运行时新增的组织/岗位/Scheduler由创建者直接设键，见script.md"实例、所有者与脚本缓存")。
	static void AssignStableKeys(Map* map, Populace* populace, Society* society, Traffic* traffic, Story* story,
		Player* player = nullptr);
	static std::string OrganizationKey(size_t index);
	static std::string JobKey(size_t organizationIndex, size_t jobIndex);
	static std::string SchedulerKey(size_t citizenIndex);
};
