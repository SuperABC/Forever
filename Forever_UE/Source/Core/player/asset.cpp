#include "player/asset.h"

#include "common/error.h"

#include "common/registry.h"
#include "story/script.h"

#include <algorithm>
#include <vector>
#include "map/building.h"
#include "map/room.h"
#include "map/zone.h"
#include "traffic/vehicle.h"

using namespace std;

vector<Asset::RegisteredMesh> Asset::CollectRegisteredMeshes(AssetFactory& factory) {
	vector<RegisteredMesh> result;
	for (const string& id : factory.GetRegisteredIds()) {
		AssetMod* mod = factory.CreateAsset(id);
		if (!mod) continue; // 没启用
		MOD_CALL(mod, mod->SetProperty());
		result.push_back({ id, mod->assetPath, mod->animPath, mod->meshScale });
		factory.DestroyAsset(mod);
	}
	return result;
}

Asset::Asset(AssetFactory* factory, const string& id) :
	factory(factory), mod(nullptr) {
	mod = factory->CreateAsset(id);
	if (!mod) return;

	try {
		MOD_CALL(mod, mod->SetProperty());
		name = mod->GetName(); // mod保证全局唯一，拷贝一份：GetName()返回的是mod内部缓冲
		type = mod->GetType();
		mobility = mod->mobility;
		weight = mod->weight;
		size = mod->size;
		volume = mod->volume;
		backpack = mod->backpack;
		weaponFlag = mod->weapon;
		weaponType = mod->weaponType;
		usableUses = mod->usable;
		usesLeft = mod->usable > 0 ? mod->usable : 0;
		productType = mod->productType;
		throwableFlag = mod->throwable;
		assetPath = mod->assetPath;
		animPath = mod->animPath;
		meshScale = mod->meshScale;

		InitScript(mod->scriptModName, mod->milestoneNames);
	} catch (...) {
		delete script;
		script = nullptr;
		factory->DestroyAsset(mod);
		mod = nullptr; // 构造函数没完成不会调~Asset
		throw;
	}
}

Asset::Asset(const AssetFixtureDesc& desc, const string& uniqueName) :
	factory(nullptr), mod(nullptr) {
	builtin = true;
	mobility = AssetMobility::Fixed;
	name = uniqueName;
	type = desc.type;
	assetPath = desc.assetPath;
	animPath = desc.animPath;
	try {
		InitScript(desc.scriptModName, desc.milestoneNames); // 可能抛(脚本mod没启用/里程碑文件有错)，所以放在分配fixture之前
		fixture = new AssetFixtureDesc(desc);
	} catch (...) {
		delete fixture;
		fixture = nullptr;
		delete script;
		script = nullptr;
		throw;
	}
}

void Asset::InitScript(const string& scriptModName, const vector<string>& milestoneNames) {
	script = MakeScript(&Registry::Get().GetScriptFactory(), scriptModName, milestoneNames);
	if (script) {
		script->SetOwner(ScriptOwnerKind::Asset, this);
		script->SetStableKey("asset:" + name);
		script->SetValue("name", ValueType(name));
		script->SetValue("type", ValueType(type));
	}
}

Asset::Asset(AssetMobility builtinMobility, const string& builtinName, const string& builtinType) :
	factory(nullptr), mod(nullptr) {
	builtin = true;
	mobility = builtinMobility;
	name = builtinName;
	type = builtinType;
}

Asset::~Asset() {
	for (auto& [name, content] : contents) delete content;
	delete script;
	delete fixture;
	if (mod) factory->DestroyAsset(mod);
}

bool Asset::IsValid() const { return builtin || mod != nullptr; }

const string& Asset::GetName() const { return name; }
const string& Asset::GetType() const { return type; }

string Asset::GetDisplayName() const {
	if (!mod) return name;
	// 先拷走：mod的GetDisplay默认返回GetName()，两者可能是同一块mod内部缓冲。
	const char* display = mod->GetDisplay();
	const string text = display ? string(display) : string();
	// 没重写(默认退回mod自己现拼的实例名)时用Asset记下的名字：读档后Asset名是存档里的，mod实例名是新拼的。
	if (text.empty() || text == mod->GetName()) return name;
	return text;
}

AssetMobility Asset::GetMobility() const { return mobility; }
float Asset::GetWeight() const { return weight; }
float Asset::GetSize() const { return size; }
float Asset::GetVolume() const { return volume; }
bool Asset::GetBackpack() const { return backpack; }
bool Asset::IsWeapon() const { return weaponFlag; }
const string& Asset::GetWeaponType() const { return weaponType; }
bool Asset::IsUsable() const { return usableUses != 0; }
int Asset::GetUsable() const { return usableUses; }
int Asset::GetUsesLeft() const { return usesLeft; }
const std::string& Asset::GetProductType() const { return productType; }
bool Asset::IsThrowable() const { return throwableFlag; }
const string& Asset::GetAssetPath() const { return assetPath; }
const string& Asset::GetAnimPath() const { return animPath; }
float Asset::GetMeshScale() const { return meshScale; }
bool Asset::IsContainer() const { return volume > 0.f; }
bool Asset::IsFixture() const { return mobility == AssetMobility::Fixed; }

void Asset::GetMeshScale3(float& outX, float& outY, float& outZ) const {
	if (fixture) { outX = fixture->scaleX; outY = fixture->scaleY; outZ = fixture->scaleZ; }
	else { outX = outY = outZ = meshScale; }
}

const AssetFixtureDesc* Asset::GetFixtureDesc() const { return fixture; }
const AssetGround& Asset::GetGround() const { return ground; }
void Asset::SetGround(const AssetGround& value) { ground = value; }

Script* Asset::GetScript() const { return script; }
const vector<string>& Asset::GetOptions() const { return options; }

void Asset::AddOption(const string& option) {
	if (find(options.begin(), options.end(), option) == options.end()) options.push_back(option);
}

void Asset::RemoveOption(const string& option) {
	options.erase(remove(options.begin(), options.end(), option), options.end());
}

bool Asset::IsScriptStarted() const { return scriptStarted; }
void Asset::SetScriptStarted(bool value) { scriptStarted = value; }

Asset* Asset::FindDescendant(const string& childName) const {
	if (count <= 0) return nullptr;
	auto it = contents.find(childName);
	if (it != contents.end()) return it->second;
	for (const auto& [key, content] : contents) {
		if (Asset* found = content->FindDescendant(childName)) return found;
	}
	return nullptr;
}

int Asset::GetCount() const { return count; }
void Asset::SetCount(int value) { count = value; }
int Asset::GetMagazineAmmo() const { return magazineAmmo; }
void Asset::SetMagazineAmmo(int value) { magazineAmmo = value; }

bool Asset::Use() {
	if (usableUses == 0 || count <= 0) return false;
	if (usableUses < 0) return false; // 无限次：不消耗
	if (--usesLeft > 0) return false;
	// 这一件用完了：数量-1，下一件的剩余次数回满。
	count--;
	usesLeft = usableUses;
	return count <= 0;
}

float Asset::GetSpace() const {
	float occupied = 0.f;
	for (const auto& [name, content] : contents) occupied += content->size * content->count;
	return volume - occupied;
}

bool Asset::AddContent(Asset* content) {
	if (!content) return false;
	if (content->IsFixture()) return false; // 固定物品不能被装进任何容器
	if (contents.count(content->GetName())) return false; // 名字全局唯一，正常不会撞；防止覆盖泄漏旧物品
	if (content->size * content->count > GetSpace()) return false;
	contents.insert_or_assign(content->GetName(), content);
	return true;
}

Asset* Asset::RemoveContent(const string& name) {
	auto it = contents.find(name);
	if (it == contents.end()) return nullptr;
	Asset* removed = it->second;
	contents.erase(it);
	return removed;
}

const unordered_map<string, Asset*>& Asset::GetContents() const { return contents; }

int Asset::CountByType(const string& queryType) const {
	if (count <= 0) return 0;
	int total = (type == queryType) ? count : 0;
	for (const auto& [name, content] : contents) total += content->CountByType(queryType);
	return total;
}

bool Asset::ConsumeByType(const string& queryType, int amount) {
	if (amount <= 0) return true;
	if (CountByType(queryType) < amount) return false;
	ConsumeUpTo(queryType, amount);
	return true;
}

int Asset::ConsumeUpTo(const string& queryType, int amount) {
	if (amount <= 0) return 0;

	int consumed = 0;
	vector<string> toRemove;
	for (auto& [name, content] : contents) {
		if (consumed >= amount) break;
		if (content->type != queryType) continue;
		int take = min(amount - consumed, content->count);
		content->count -= take;
		consumed += take;
		if (content->count <= 0) toRemove.push_back(name);
	}
	for (const string& name : toRemove) {
		Asset* removed = RemoveContent(name);
		delete removed;
	}

	for (auto& [name, content] : contents) {
		if (consumed >= amount) break;
		if (content->IsContainer()) consumed += content->ConsumeUpTo(queryType, amount - consumed);
	}

	return consumed;
}


using namespace std;

EstateAsset::EstateAsset(Zone* zone, Citizen* owner) :
	Asset(AssetMobility::Estate, zone ? zone->GetAddress() : string(), "estate"),
	level(Level::Zone), zone(zone), owner(owner) {}

EstateAsset::EstateAsset(Building* building, Citizen* owner) :
	Asset(AssetMobility::Estate, building ? building->GetAddress() : string(), "estate"),
	level(Level::Building), building(building), owner(owner) {}

EstateAsset::EstateAsset(Room* room, Citizen* owner) :
	Asset(AssetMobility::Estate, room ? room->GetAddress() : string(), "estate"),
	level(Level::Room), room(room), owner(owner) {}


using namespace std;

VehicleAsset::VehicleAsset(Vehicle* vehicle, Citizen* ownerCitizen, Organization* ownerOrganization) :
	Asset(AssetMobility::Vehicle, vehicle ? vehicle->GetName() : string(), "vehicle"),
	vehicle(vehicle), ownerCitizen(ownerCitizen), ownerOrganization(ownerOrganization) {}
