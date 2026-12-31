#pragma once

#include "class.h"

#include "player/asset.h"
#include "player/asset_factory.h"
#include "player/weather.h"
#include "player/wind.h"
#include "player/music.h"
#include "player/sms.h"
#include "player/settings.h"

#include <string>
#include <unordered_map>
#include <vector>
#include "common/archive.h"


// 注意：这是"物件/道具/手机"domain（Asset/App/Puzzle/Weapon四个Mod扩展点）的Player类，
// 不是UE的AForeverPlayerController，两者是完全不同的东西。
//
// 承载全局时钟、天气、生命值、资产系统(五槽位+不动产/载具表+房外物品+路径寻址)，见player.md。

class Change;
class Weapon;
class Player {
	// 存档：PlayerSaveCodec直接读写私有字段(player.md)。
	friend class PlayerSaveCodec;
public:
	Player();
	~Player();

	// 开局钟点：新开局的时钟是populace当前年份1月1日的这个钟点(UE和测试建世界共用)。定在7点而不是正好上班的整点：
	// next模式计时器在"钟点等于现在"时排到明天，开局正好8点的话8点上班的人当天就不出门了，见player.md。
	static constexpr int kStartHour = 7;

	// 初始化玩家时钟：创建Time，默认设为kStartHour点（真正的起始日期由调用方随后SetTime决定）。
	void Init();

	// 时钟周期更新：按真实帧时长推进游戏时钟，流速是全局设置time_flow_ratio(默认1.0，1真实秒=1游戏分钟)，
	// 见player.md"time_flow_ratio"一节、settings.md。
	// @delta: 本帧时长（秒）
	void Tick(float delta);

	// 和其余域同一个约定：返回这个Change是不是本域认识的类型。目前认识change_weather、change_wind和
	// 玩家身上/地上资产的add_option/remove_option。
	bool ApplyChange(const Change* change, const ScriptContext& context);

	// 全局设置字典(任意键值，随存档)，见settings.md。时钟流速是其中的time_flow_ratio键(GlobalSettings::kTimeFlowRatio)。
	GlobalSettings& GetSettings() { return settings; }
	const GlobalSettings& GetSettings() const { return settings; }

	// 获取游戏时钟
	Time* GetTime() const;

	// 直接将游戏时钟设为绝对时间（脚本change_time瞬间跳变用）；会记录跳变前的天数，
	// 供CrossDay正确检测跨天。
	// @newTime: 目标绝对时间
	void SetTime(const Time& newTime);

	// 是否发生跨天（相对上一次Tick/SetTime时的天数）
	bool CrossDay();

	// 全局天气：Tick里随游戏时钟推进自动换天气的倒计时，change_weather在ApplyChange里处理。
	// UE层每帧用ConsumeChanged()取变化、广播weather_change事件，见weather.md。
	Weather& GetWeather() { return weather; }
	const Weather& GetWeather() const { return weather; }

	// 全局风力：有自己的倒计时(比天气快一倍)，天气一变也跟着重抽；change_wind在ApplyChange里处理，见wind.md。
	Wind& GetWind() { return wind; }
	const Wind& GetWind() const { return wind; }

	// 强制换天气(change_weather和UE的控制台命令共用)：名字合法才生效并重置自动换天气的倒计时，天气真的变了风也马上按新天气重抽。
	// @name: cloudy/rain/snow  @intensity: 强度，夹到0~1。名字不合法返回false(Weather自己打警告)。
	bool SetWeather(const std::string& name, float intensity);

	// 天气和风各推进deltaMs游戏毫秒：天气这一步变了，风马上按新天气重抽，否则风走自己的倒计时。
	// Tick里按帧调；UE跳时间时时钟是直接设的(SetTime)，由它按每一步的时长调这个。
	// @currentTime/@latitudeDegrees: 当前游戏时间/全局纬度，决定温带当前下的是雨还是雪
	void TickWeather(long long deltaMs, const Time& currentTime, double latitudeDegrees);

	// 音乐音轨(按轨道名独立)：Post "music track"请求和music change都改它，UE层每帧对照着播并回写进度，见music.md。随存档。
	MusicTracks& GetMusic() { return music; }
	const MusicTracks& GetMusic() const { return music; }

	// 全城短信库(send_sms和手机短信app都改它)，随存档，见sms.md。
	SmsStore& GetSms() { return sms; }
	const SmsStore& GetSms() const { return sms; }

	// 玩家导航目标：地址(房间/绿化区/建筑/园区，见map.md"寻址")。所有发起/取消导航的入口都只改它(脚本visualize_navigation、
	// M地图点选/清除、手机导航app、T键测试)，UE交通组件每帧比对generation，变了就按地址重新规划或清掉导航线；到达时UE清掉。
	// generation每次Set/Clear加一，从0开始(0=从没设过)。地址随存档，读档后generation非0，UE据此重新规划，见player.md"导航目标"。
	struct NavigationTarget {
		std::string address;
		uint64_t generation = 0;
	};
	void SetNavigationTarget(const std::string& address) { navigation.address = address; navigation.generation++; }
	void ClearNavigationTarget() { navigation.address.clear(); navigation.generation++; }
	const NavigationTarget& GetNavigationTarget() const { return navigation; }

	// 当前操控的市民姓名(手机里的"我")。Core自己不知道操控的是谁，由UE层每帧同步(AForeverFrameworkActor::Tick)，不存档。
	void SetControlledName(const std::string& name) { controlledName = name; }
	const std::string& GetControlledName() const { return controlledName; }

	// Player自己的生命值字段和接口还保留并随存档，但已经没有调用方；现在实际的伤害和
	// 治疗走Citizen::TakeDamage/Heal/IsDead(武器致死经Citizen)，见player.md"生命值"。
	// 伤害/治疗量传负数没有意义，调用方保证传正数，这里不做防御性纠正。
	float GetHealth() const;
	float GetMaxHealth() const;
	// @amount: 扣除的生命值(正数)，返回值是扣除后的剩余生命值(已clamp到[0, maxHealth])
	float TakeDamage(float amount);
	// @amount: 恢复的生命值(正数)，返回值是恢复后的生命值(已clamp到[0, maxHealth])
	float Heal(float amount);
	bool IsDead() const;

	// ---- 资产系统 ----
	// 创建一个Asset实例，id需要在config.json的"asset_mods"数组里启用，否则返回nullptr。
	// 独占持有权转交给调用方（调用方负责走AddByPath/AddContent等接口把它放进某个槽位/
	// 容器/房间，否则要自己delete）。
	// 名字由mod的GetName()给出(全局唯一)。
	Asset* CreateAsset(const std::string& id);
	// 从src堆叠里拆出n个(0<n<src->count)：新建一个同type的实例(名字由它的mod保证唯一)，
	// count=n，src->count减n。失败返回nullptr、不改动src。所有权交给调用方。
	Asset* SplitAsset(Asset* src, int n);
	// 调用方确认这个Asset已经不在任何槽位/容器/房间表里之后调用——内部走
	// factory->DestroyAsset(mod)+delete this，不能跳过这个方法直接delete（见
	// AssetFactory跨DLL new/delete安全的约定）。
	void DestroyAsset(Asset* asset);

	static std::vector<std::string> SplitPath(const std::string& path);
	// 按路径查询/摘除/写入——"left"/"right"/"back"/"leftShoulder"/"rightShoulder"是五个
	// 槽位，"room"是当前房间，多段路径(比如"back/PistolAmmo")按'/'切分后先解析到容器
	// 再进GetContents()查。
	Asset* GetByPath(const std::string& path) const;
	Asset* RemoveByPath(const std::string& path); // 从槽位/容器/房间摘除，不delete
	// 放入规则：
	// - left/right(手)：要求mobility==Object、count==1且当前槽位为空（武器也可以拿在手上，
	//   只是不能激活，激活仍然只走肩膀）。
	// - back：要求mobility==Object、asset->GetBackpack()==true且槽位为空(不检查count)。
	// - leftShoulder/rightShoulder：要求asset->IsWeapon()==true且当前槽位为空（只能放
	//   武器）。
	// - room：要求GetCurrentRoom()!=nullptr，转发给currentRoom->AddAsset(asset)。
	// - 多段路径：GetByPath找到容器，container->AddContent(asset)，无mobility限制。
	bool AddByPath(const std::string& path, Asset* asset);

	Asset* GetLeftHand() const { return leftHand; }
	Asset* GetRightHand() const { return rightHand; }
	// 双手物品拿在手里时leftHand和rightHand指向同一个Asset，所以rightHand!=nullptr仍表示右手被占用。
	bool IsTwoHandedHeld() const;
	int GetFreeHandCount() const;
	// 能否现在拿到手里：可拿类别、单件(手只能拿count==1)、双手物品还要两手都空。
	bool CanStoreInHand(const Asset* asset) const;
	Asset* GetBackPack() const { return backPack; }
	Asset* GetLeftShoulder() const { return leftShoulder; }
	Asset* GetRightShoulder() const { return rightShoulder; }

	// 真实物理位置(不是剧情/场景语义)，由BuildingElement的Room重叠检测回调维护，见
	// Source/Forever/Element/BuildingElement.cpp的OnRoomOverlapBegin/End。
	Room* GetCurrentRoom() const { return currentRoom; }
	void SetCurrentRoom(Room* room) { currentRoom = room; }

	// 转发到backPack(不存在返回0/false)——供ForeverWeaponComponent换弹时查/扣备弹。
	int CountByType(const std::string& type) const;
	bool ConsumeByType(const std::string& type, int amount);

	// ---- 脚本驱动的物品收纳/扣除(pick_asset/grant_asset/deduct_asset/drop_asset) ----
	// 把一件资产放到玩家身上，不处理它原来的位置(调用方先把它从房间/地面摘下来；失败时自己放回去)。
	// 顺序：①没有背包且它是可背的(GetBackpack、Object、count==1)就背上；②有背包且空间够(size*count，
	// 堆叠整体算)放进背包；③否则右手空放右手、再左手空放左手(手只收Object且count==1的单件)；④都不行失败，
	// 不改变任何状态。②之前先看背包里(直接子项)有没有同type的非容器物品：有且空间够就并进去堆叠(和背包界面往
	// 容器里拖同类物品一致)，返回Merged——此时asset的数量已加到那一组上，asset本身已无用，由调用方在用完
	// (比如发事件)之后销毁；脚本里的资产Change在执行脚本所属资产时不能立刻delete，见UForeverAssetFrameworkComponent::QueueDelete。
	enum class StoreResult { Failed, AsBackpack, InBackpack, RightHand, LeftHand, Merged };
	StoreResult StoreAsset(Asset* asset);

	// 零售用：哪个Asset类型的productType等于这个Product类型(没有返回空串)。首次调用时临时创建每个已启用的
	// Asset读一下再销毁，结果缓存。
	std::string FindAssetTypeByProduct(const std::string& productType);

	// 一批待携带的物品(每个元素=一件的size，都按count=1的Object算)放到身上的方案：先全部装进容器(背包、手里的容器，
	// 含其中嵌套的容器，每个容器是一个箱子，容量=自己的GetSpace())，装不下就把最大的拿在一只空手上，再不行第二大
	// 拿在另一只空手上，还不行就不可行。装箱用First-Fit-Decreasing(多箱装箱是NP难的，这是启发式近似；只有一个
	// 背包时是精确的)。
	struct CarryTarget {
		enum Kind { Container, LeftHand, RightHand, None };
		Kind kind = None;
		Asset* container = nullptr; // kind==Container时的目标容器
	};
	struct CarryPlan {
		bool feasible = false;
		bool hasContainer = false;  // 身上是否有任何容器(有的话个数不受限，只受体积限)
		int freeHands = 0;          // 空闲的手(0~2)
		float containerSpace = 0.f; // 所有容器剩余空间之和
		std::vector<CarryTarget> targets; // 与输入sizes一一对应；不可行时全为None
	};
	CarryPlan PlanCarry(const std::vector<float>& sizes) const;

	// 左右手和背包(递归容器)里指定类型的总数；不含肩膀。
	int CountOwned(const std::string& type) const;
	// 摘下amount个指定类型的物品(必要时拆堆叠)交给调用方(out)，所有权转给调用方。数量不够返回false且不改
	// 变任何状态。被摘下的件如果是容器，里面的东西跟着一起走。
	bool TakeOwned(const std::string& type, int amount, std::vector<Asset*>& out);
	// 脚本deduct_asset用：真正扣完时不全立即摘出槽位，而是把原Asset留在原处、数量置0，
	// 由TakeZeroAssets在帧末安全点统一摘除销毁，避免事件回调返回后调用方手里还拿着已释放的Asset*。
	// 不足整堆的拆分件不在槽位里，直接放进detachedZeroAssets等同一清理。
	bool DeductOwned(const std::string& type, int amount, std::vector<Asset*>& eventAssets);
	// 摘除并返回Player持有的所有数量<=0的资产(含DeductOwned拆出的零数量件)；真实delete由调用方做。
	std::vector<Asset*> TakeZeroAssets();

	// 按名字找资产(手/肩/背及其容器内容、estate、worldAssets)；找不到返回nullptr。房间里的见Map::FindAssetByName。
	Asset* FindAssetByName(const std::string& name) const;

	// 常驻武器对象：构造Player时给每个已启用的weapon mod各建一个Weapon(连同它的脚本，稳定键"weapon:<id>")，
	// 不随装备/换枪增删、不进存档，Player析构才销毁。这样换枪后还在飞的投射物仍能找到武器脚本。
	// UForeverWeaponComponent装备时从这里取(不持有)。id未启用返回nullptr。
	Weapon* FindWeapon(const std::string& id) const;

	// ---- 投掷物 ----
	struct ThrowableEntry {
		std::string type;
		int count = 0;
		std::string display; // 取自该type第一个堆叠的Asset::GetDisplayName()，投掷列表显示用
		// 取自该type第一个堆叠，供UE侧显示投掷预览模型(同type的资产网格相同)。
		std::string assetPath;
		std::string animPath;
		float meshScale = 1.f;
	};
	// 汇总身上所有投掷物，按type合并。扫描顺序固定：左手 -> 右手 -> 背包，每个位置先看资产
	// 本身是不是投掷物，再递归进它的contents(子项按name排序，保证顺序确定)——所以手里拿着
	// 的容器、背包里嵌套容器里的投掷物都能找到。返回顺序=各type第一次出现的顺序。
	std::vector<ThrowableEntry> CollectThrowables() const;
	// 按同样的扫描顺序找到第一个该type的堆叠，取出一个单位：count>1时count-1并新建一个
	// count=1的Asset返回；count==1时把整个Asset从手槽/父容器摘出返回。取不到返回nullptr。
	// 返回的Asset所有权交给调用方(用完走DestroyAsset)。
	Asset* TakeOneThrowable(const std::string& type);
	// 仅判断手槽里"直接拿着"该type的资产；在手持容器里面的不算(那只手仍被容器占用)。
	bool HasThrowableInHand(const std::string& type) const;

	// ---- 房间外的物品(室外) ----
	// 不在任何房间、也不在身上/容器里的物品(比如被扔出去的投掷物)归Player直接持有，key=
	// Asset::GetName()。摆位记在物品自己身上(Asset::GetGround()，地图单位+度，见asset.h的AssetGround)，
	// 和房间里的物品是同一套：UE侧在实体销毁/存档前把场景里的实际位置写回来，之后按它重新生成实体。
	// 物品落点即使最终在室内也照样记在这里，不转进Room::assets。
	using WorldAssetTransform = AssetGround;
	struct WorldAsset {
		Asset* asset = nullptr;
	};
	// 成功后Player独占持有asset，transform写进asset的地面摆位；同名已存在返回false(调用方仍持有asset)。固定物品拒绝。
	bool AddWorldAsset(Asset* asset, const WorldAssetTransform& transform);
	// 摘除不delete，调用方接手所有权。
	Asset* RemoveWorldAsset(const std::string& name);
	void SetWorldAssetTransform(const std::string& name, const WorldAssetTransform& transform);
	const std::unordered_map<std::string, WorldAsset>& GetWorldAssets() const { return worldAssets; }

private:
	// 游戏时钟（持有所有权）
	Time* time = nullptr;

	// 上一次Tick/SetTime时的游戏天数，用于跨天检测
	int day = -1;

	// 全局设置字典。time_flow_ratio默认1.0：1现实秒=1游戏分钟，一天(1440分钟)需要1440现实秒(24分钟)。
	GlobalSettings settings;
	// Tick里还没凑够1毫秒的零头(毫秒)，累加到下一帧；时钟只走整毫秒。不进存档(不到1毫秒)。
	double pendingMilliseconds = 0.0;

	// 天气(默认晴天，自动换天气的倒计时在Weather自己里面)和风力
	Weather weather;
	Wind wind;
	MusicTracks music;
	SmsStore sms;
	NavigationTarget navigation;
	std::string controlledName;

	// Player自己的生命值，默认100；实际生命值在Citizen上，见player.md"生命值"。
	float health = 100.f;
	float maxHealth = 100.f;

	// ---- 资产系统 ----
	AssetFactory& assetFactory;

	std::unordered_map<std::string, std::string> productAssetTypes; // FindAssetTypeByProduct的缓存
	bool productAssetTypesBuilt = false;

	Asset* leftHand = nullptr;
	Asset* rightHand = nullptr;
	Asset* backPack = nullptr;
	Asset* leftShoulder = nullptr;
	Asset* rightShoulder = nullptr;

	Room* currentRoom = nullptr;

	// 房间外的物品，Player独占持有，见上面"房间外的物品"一节。
	std::unordered_map<std::string, WorldAsset> worldAssets;
	std::unordered_map<std::string, Weapon*> weapons; // 见FindWeapon
	std::vector<Asset*> detachedZeroAssets; // DeductOwned拆出来的零数量件，下一次TakeZeroAssets一起返回
};


class Map;
class Player;
class Asset;
class AssetFactory;

#define SAVE_SECTION_PLAYER "world.player"

// 玩家域的存档读写：游戏时钟(含跨天判断用的day)、时间流速、生命值、5个身体槽位和房产里的
// 物品(整棵Asset树)、当前所在房间，以及散落在各个房间里的物品(Room::assets，物品属于玩家域)。
// 详见player.md。
class PlayerSaveCodec {
public:
	static void Save(const Player& player, const Map& map, SaveArchive& archive);

	// 按存档重建Player，并把房间里的物品放回map(map必须已经按同一份存档恢复)。存档里没有玩家段
	// 时返回nullptr、error为空；段损坏时返回nullptr并给出原因。
	static Player* Load(const SaveArchive& archive, Map& map, std::string& error);

private:
	static void WriteAsset(const Asset* asset, ByteWriter& w);
	// 读一棵Asset树；类型已经不可用(mod没了)的物品连同它装着的东西一起丢弃，返回nullptr。
	static Asset* ReadAsset(AssetFactory& factory, ByteReader& r);
};
