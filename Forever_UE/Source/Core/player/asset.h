#pragma once

#include "player/asset_mod.h"
#include "player/asset_factory.h"

#include <string>
#include <unordered_map>
#include <vector>
#include "class.h"

class Script;

// 物品"放在地上"时的摆位(房间里Room::assets、室外Player::worldAssets的物品都有)。位置是地图单位(1=10米，UE侧乘除1000)，
// 旋转是度。UE层在实体被销毁/存档前把场景里的实际位置写回来，之后按它重新生成实体(速度不存，从静止开始模拟)。
struct AssetGround {
	float x = 0.f, y = 0.f, z = 0.f;
	float pitch = 0.f, yaw = 0.f, roll = 0.f;
	// true=z是"网格底面该落的高度"(房间mod布局时给的)，UE层生成实体时按网格包围盒把原点抬到合适的位置；
	// 实体第一次把实际位置写回来之后变成false，之后x/y/z就是实体原点的位置。
	bool restOnBottom = false;
};

// 固定物品的规格(没有AssetMod的物品)：显示网格、三轴缩放、脚本描述。见asset.md"固定物品"。
struct AssetFixtureDesc {
	std::string type;
	std::string assetPath;
	std::string animPath;
	float scaleX = 1.f, scaleY = 1.f, scaleZ = 1.f;
	std::string scriptModName;
	std::vector<std::string> milestoneNames;
};


// Asset：物品/资产的实例——照抄Storage的"factory+mod+自己的可变状态"模式，不是照抄老工程
// "类型定义和某个背包里的一份库存混一起"的Asset。AssetMod是类型定义(照抄一份到自己的字段
// 里，不持有mod的可变状态)，count/contents这些"这一份具体是多少/装着什么"是Asset自己的。
//
// 堆叠：count代表"这一份的数量"，子弹120发是1个Asset实例(count=120)，不是120个实例，
// 见asset.md"堆叠"一节。
//
// 容器：volume>0即为容器，可以AddContent，一个容器本身还能被装进另一个容器(没有限制)。
class Asset {
	// 存档：PlayerSaveCodec直接读写私有字段(player.md)。
	friend class PlayerSaveCodec;
public:
	// id需要在config.json的"asset_mods"里启用，否则mod为空、IsValid()返回false。
	// 名字取mod->GetName()(mod保证全局唯一)，不再由调用方传入；读档时PlayerSaveCodec
	// 用友元把name覆写回存档里的名字。
	Asset(AssetFactory* factory, const std::string& id);
	// 固定物品：没有AssetMod(mod为空)，mobility=Fixed，IsValid()恒为true。uniqueName由调用方保证全局唯一且读档后稳定
	// (房间布局生成的用"<房间地址> <type><序号>")。desc里的脚本描述两项都空就没有脚本。
	Asset(const AssetFixtureDesc& desc, const std::string& uniqueName);
	virtual ~Asset(); // 递归delete contents，delete script；虚析构：EstateAsset/VehicleAsset按Asset*释放

	// 每种已启用的物品mod在世界里显示的网格(UE加载界面预热用)。网格路径只有建了mod实例、调过SetProperty才有，
	// 所以每个id临时建一个实例读完就销毁。mod的命名计数器会因此跳过一个号，不恢复：计数器只用来保证名字唯一，
	// 跳号不影响唯一。assetPath为空(UE用Cube占位)的也列出来。
	struct RegisteredMesh {
		std::string id;
		std::string assetPath;
		std::string animPath;
		float meshScale = 1.f;
	};
	static std::vector<RegisteredMesh> CollectRegisteredMeshes(AssetFactory& factory);

	bool IsValid() const;

	const std::string& GetName() const;
	const std::string& GetType() const; // = id，供WeaponFactory/Industry按同一个id反查

	AssetMobility GetMobility() const;
	float GetWeight() const;
	float GetSize() const;
	float GetVolume() const;
	bool GetBackpack() const;
	bool IsWeapon() const;
	const std::string& GetWeaponType() const; // IsWeapon()时激活它要装备的WeaponMod id
	bool IsUsable() const;                    // usable != 0
	int GetUsable() const;                    // mod的usable：0=不能用，N>0=每件能用N次，-1=无限次
	int GetUsesLeft() const;                  // 当前这一件(堆叠里最上面那件)还剩的次数；无限次/不能用时为0。随资产存档
	const std::string& GetProductType() const; // 零售查价用的Product类型，空=不能买
	bool IsThrowable() const;
	const std::string& GetAssetPath() const; // 空=沿用Cube占位
	const std::string& GetAnimPath() const;  // 骨骼网格的动画，空=静止
	// 给玩家看的名字(AssetMod::GetDisplay())；mod没重写、固定物品(没有mod)时退回GetName()。
	std::string GetDisplayName() const;
	float GetMeshScale() const;
	bool IsContainer() const; // volume > 0
	// 固定物品(没有AssetMod)：不能移动、不能进背包/上手/进容器。
	bool IsFixture() const;
	// 场景实体用的三轴缩放：固定物品是规格里的三个值；普通物品三轴都是meshScale。
	void GetMeshScale3(float& outX, float& outY, float& outZ) const;
	// 固定物品的规格(存档和测试用)，普通物品返回nullptr。
	const AssetFixtureDesc* GetFixtureDesc() const;

	// 放在地上时的摆位，见AssetGround。不在地上(在身上/容器里)时这个值没有意义。
	const AssetGround& GetGround() const;
	void SetGround(const AssetGround& value);

	// 脚本：mod的scriptModName/milestoneNames都空则为nullptr(见MakeScript)。选项(add_option/remove_option
	// 加的交互选项)照抄Vehicle::AddOption/RemoveOption。scriptStarted=这个脚本是否已经收到过game_start
	// (新建的资产在第一次变成场景物体/凭空给出时补发一次，见UForeverStoryFrameworkComponent::StartAssetScript)。
	Script* GetScript() const;
	const std::vector<std::string>& GetOptions() const;
	void AddOption(const std::string& option);
	void RemoveOption(const std::string& option);
	bool IsScriptStarted() const;
	void SetScriptStarted(bool value);

	// 在自己的contents里递归按名字找(不含自己)，找不到返回nullptr。
	Asset* FindDescendant(const std::string& name) const;

	int GetCount() const;
	void SetCount(int value);

	// 武器资产的弹匣余量：-1=还没用过(装备时给满弹匣)，>=0=这把枪上次放下时弹匣里的子弹数。
	// 由UForeverWeaponComponent在开火/换弹/读档时写回，装备时读出，所以切肩膀、捡起再装备都不会重新满弹匣。随Asset存档。
	int GetMagazineAmmo() const;
	void SetMagazineAmmo(int value);

	// 使用一次：IsUsable()==false或count<=0直接返回false；usable==-1(无限次)什么都不扣，返回false；
	// 否则剩余次数-1，降到0就用完这一件(count-1，剩余次数回满给下一件)，count降到0时返回true
	// (调用方负责从所在容器/槽位/房间移除+delete这个Asset)。
	bool Use();

	// 容器行为(仅IsContainer()==true时有意义，否则GetSpace()恒为0、AddContent恒失败)：
	float GetSpace() const; // volume - Σ(content->size * content->count)
	bool AddContent(Asset* content);                // 空间不够返回false，成功后独占持有
	Asset* RemoveContent(const std::string& name);   // 找不到返回nullptr，摘除不delete
	const std::unordered_map<std::string, Asset*>& GetContents() const;

	// 递归按type汇总/扣减数量(含自己直接持有的这一份+所有子容器)——供Player::CountByType/
	// ConsumeByType转发，也供UI显示汇总。
	int CountByType(const std::string& type) const;
	// 两阶段实现：先只读确认总量够不够，够了再真正扣减；不够返回false且不改动任何状态。
	bool ConsumeByType(const std::string& type, int amount);

protected:
	// Core内置资产(EstateAsset/VehicleAsset)用：没有AssetMod，名字/类型/分类由子类直接给，
	// 不拷贝mod字段，IsValid()恒为true。见asset.md/asset.md。
	Asset(AssetMobility builtinMobility, const std::string& builtinName, const std::string& builtinType);

private:
	// 递归消耗up to amount份type，返回实际消耗掉的数量(可能小于amount，调用方
	// (ConsumeByType)已经用CountByType提前确认过整体够不够，正常情况下总能凑够amount)。
	int ConsumeUpTo(const std::string& type, int amount);
	// 两个构造共用：按脚本描述建Script并填owner/稳定key/name/type变量；两项都空则没有脚本。
	void InitScript(const std::string& scriptModName, const std::vector<std::string>& milestoneNames);

	AssetFactory* factory;
	AssetMod* mod;
	std::string name;
	std::string type;

	AssetMobility mobility;
	bool builtin = false; // Core内置资产，没有mod
	float weight = 0.f;
	float size = 0.f;
	float volume = 0.f;
	bool backpack = false;
	bool weaponFlag = false;
	std::string weaponType;
	int usableUses = 0;
	int usesLeft = 0;
	std::string productType;
	bool throwableFlag = false;
	std::string assetPath;
	std::string animPath;
	float meshScale = 1.f;
	AssetFixtureDesc* fixture = nullptr; // 固定物品才有，独占持有
	AssetGround ground;

	int count = 1;
	int magazineAmmo = -1; // 见GetMagazineAmmo
	std::unordered_map<std::string, Asset*> contents; // 独占持有

	Script* script = nullptr; // 独占持有，可为空
	std::vector<std::string> options;
	bool scriptStarted = false;
};


// EstateAsset：不动产资产(AssetMobility::Estate)，Core内置的Asset子类，没有AssetMod——不动产没有mod
// 的概念，指向的是已经存在的Zone/Building/Room，本身不拥有它们。由Map持有，Map::BuildEstateAssets()
// 按归属(owner/stated)建立，挂到Citizen或政府(Society)的资产列表上。详见asset.md。
class EstateAsset : public Asset {
public:
	enum class Level { Zone, Building, Room };

	EstateAsset(Zone* zone, Citizen* owner);
	EstateAsset(Building* building, Citizen* owner);
	EstateAsset(Room* room, Citizen* owner);

	Level GetLevel() const { return level; }
	Zone* GetZone() const { return zone; }
	Building* GetBuilding() const { return building; }
	Room* GetRoom() const { return room; }

	// 所有者：私有归属是对应市民，公有(stated)为nullptr(即政府)。
	Citizen* GetOwner() const { return owner; }
	// 继承(自然死亡，见populace/demography.md)：只改资产自己记的所有者，对应Zone/Building/Room的owner和
	// 资产列表由调用方一起改。
	void SetOwner(Citizen* value) { owner = value; }

private:
	Level level;
	Zone* zone = nullptr;
	Building* building = nullptr;
	Room* room = nullptr;
	Citizen* owner = nullptr;
};


// VehicleAsset：载具资产(AssetMobility::Vehicle)，Core内置的Asset子类，没有AssetMod——载具之间的差异
// 已经由VehicleMod承担，不需要每个载具mod再配一个资产mod。指向一辆Vehicle，不拥有它(Vehicle归Traffic)。
// 资产本身由Traffic持有，挂在所有者(Citizen或Organization)的资产列表上。详见asset.md。
class VehicleAsset : public Asset {
public:
	VehicleAsset(Vehicle* vehicle, Citizen* ownerCitizen, Organization* ownerOrganization);

	Vehicle* GetVehicle() const { return vehicle; }
	Citizen* GetOwnerCitizen() const { return ownerCitizen; }
	// 继承(自然死亡，见populace/demography.md)：只改字段，调用方负责把资产从旧主人的资产列表挪到新主人的。
	void SetOwnerCitizen(Citizen* value) { ownerCitizen = value; }
	Organization* GetOwnerOrganization() const { return ownerOrganization; }

private:
	Vehicle* vehicle;
	Citizen* ownerCitizen;
	Organization* ownerOrganization; // 两者都空=政府(目前没有)
};
