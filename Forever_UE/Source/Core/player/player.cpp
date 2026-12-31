#include "player/player.h"

#include "player/weapon.h"

#include "common/utility.h"
#include "common/registry.h"
#include "map/room.h"
#include "story/change.h"
#include "story/expression.h"

#include <algorithm>
#include <memory>
#include <cmath>
#include "common/error.h"
#include "player/asset.h"
#include "story/script.h"
#include "map/map.h"
#include "common/save.h"
#include <unordered_map>
#include "common/implement.h"
#include <variant>

using namespace std;

namespace {
	// 双手物品在leftHand/rightHand里是同一个指针；遍历手部内容时只取一次。
	vector<Asset*> UniqueHandAssets(const Player& player) {
		vector<Asset*> roots;
		if (player.GetLeftHand()) roots.push_back(player.GetLeftHand());
		if (player.GetRightHand() && player.GetRightHand() != player.GetLeftHand()) roots.push_back(player.GetRightHand());
		return roots;
	}
}

Player::Player() : assetFactory(Registry::Get().GetAssetFactory()) {
	WeaponFactory& weaponFactory = Registry::Get().GetWeaponFactory();
	for (const string& id : weaponFactory.GetRegisteredIds()) {
		Weapon* weapon = new Weapon(&weaponFactory, id);
		// GetRegisteredIds只列已启用的武器，正常都建得出来；建不出来(mod的创建函数没给实例)要说一声。
		if (!weapon->IsValid()) {
			debugf(DebugLevel::Warning, "Weapon mod %s could not create an instance, the weapon is skipped.\n", id.c_str());
			delete weapon;
			continue;
		}
		weapon->EnsureScript();
		weapons[id] = weapon;
	}
}

Weapon* Player::FindWeapon(const string& id) const {
	auto it = weapons.find(id);
	return it == weapons.end() ? nullptr : it->second;
}

Player::~Player() {
	delete time;

	delete leftHand;
	if (rightHand != leftHand) delete rightHand; // 双手物品两个槽指向同一件，只释放一次
	delete backPack;
	delete leftShoulder;
	delete rightShoulder;
	for (auto& [name, entry] : worldAssets) delete entry.asset;
	for (auto& [id, weapon] : weapons) delete weapon;
}

void Player::Init() {
	time = new Time();
	time->SetHour(kStartHour);
}

void Player::Tick(float delta) {
	day = time->GetDay();
	// 时钟按整毫秒走，零头留到下一帧：直接截断的话时钟速度会随帧率变，每帧不足1毫秒时还会完全不走。
	const double exactMs = static_cast<double>(delta) * 60.0 * 1000.0 * settings.GetDouble(GlobalSettings::kTimeFlowRatio, 1.0) + pendingMilliseconds;
	const double wholeMs = std::floor(exactMs);
	pendingMilliseconds = exactMs - wholeMs;
	int deltaMs = static_cast<int>(wholeMs);
	time->AddMilliseconds(deltaMs);
	TickWeather(deltaMs, *time, settings.GetDouble(GlobalSettings::kLatitude, 30.0));
}

bool Player::SetWeather(const string& name, float intensity) {
	const unsigned revision = weather.GetRevision();
	if (!weather.Set(name, intensity)) return false;
	if (weather.GetRevision() != revision) wind.Refresh(weather.GetIntensity());
	return true;
}

void Player::TickWeather(long long deltaMs, const Time& currentTime, double latitudeDegrees) {
	const unsigned revision = weather.GetRevision();
	weather.Tick(deltaMs, currentTime, latitudeDegrees);
	if (weather.GetRevision() != revision) wind.Refresh(weather.GetIntensity());
	else wind.Tick(deltaMs, weather.GetIntensity());
}

Time* Player::GetTime() const {
	return time;
}

void Player::SetTime(const Time& newTime) {
	day = time->GetDay();
	*time = newTime;
}

bool Player::CrossDay() {
	return day != time->GetDay();
}

float Player::GetHealth() const { return health; }
float Player::GetMaxHealth() const { return maxHealth; }

float Player::TakeDamage(float amount) {
	health = std::max(0.f, health - amount);
	return health;
}

float Player::Heal(float amount) {
	health = std::min(maxHealth, health + amount);
	return health;
}

bool Player::IsDead() const { return health <= 0.f; }

Asset* Player::CreateAsset(const string& id) {
	Asset* asset = new Asset(&assetFactory, id);
	if (!asset->IsValid()) {
		debugf(DebugLevel::Warning, "Asset mod %s is not available (no loaded dll provides it or it is not enabled in the config), no item is created.\n", id.c_str());
		delete asset;
		return nullptr;
	}
	return asset;
}

Asset* Player::SplitAsset(Asset* src, int n) {
	if (!src || !src->IsStackable() || n <= 0 || n >= src->GetCount()) return nullptr;
	Asset* piece = CreateAsset(src->GetType());
	if (!piece) return nullptr;
	piece->SetCount(n);
	src->SetCount(src->GetCount() - n);
	return piece;
}

void Player::DestroyAsset(Asset* asset) {
	delete asset;
}

vector<string> Player::SplitPath(const string& path) {
	vector<string> parts;
	size_t start = 0;
	while (start <= path.size()) {
		size_t pos = path.find('/', start);
		if (pos == string::npos) {
			parts.push_back(path.substr(start));
			break;
		}
		parts.push_back(path.substr(start, pos - start));
		start = pos + 1;
	}
	return parts;
}

Asset* Player::GetByPath(const string& path) const {
	vector<string> parts = SplitPath(path);
	if (parts.empty()) return nullptr;

	Asset* current = nullptr;
	size_t nextIndex = 1;

	if (parts[0] == "left") current = leftHand;
	else if (parts[0] == "right") current = rightHand;
	else if (parts[0] == "back") current = backPack;
	else if (parts[0] == "leftShoulder") current = leftShoulder;
	else if (parts[0] == "rightShoulder") current = rightShoulder;
	else if (parts[0] == "room") {
		if (!currentRoom || parts.size() < 2) return nullptr;
		const auto& roomAssets = currentRoom->GetAssets();
		auto it = roomAssets.find(parts[1]);
		current = (it != roomAssets.end()) ? it->second : nullptr;
		nextIndex = 2;
	} else {
		return nullptr;
	}

	if (current && current->GetCount() <= 0) return nullptr;
	for (size_t i = nextIndex; i < parts.size() && current; ++i) {
		const auto& contents = current->GetContents();
		auto it = contents.find(parts[i]);
		current = (it != contents.end()) ? it->second : nullptr;
		if (current && current->GetCount() <= 0) return nullptr;
	}
	return current && current->GetCount() > 0 ? current : nullptr;
}

Asset* Player::RemoveByPath(const string& path) {
	vector<string> parts = SplitPath(path);
	if (parts.empty()) return nullptr;

	if (parts.size() == 1) {
		if (parts[0] == "left") {
			Asset* a = leftHand;
			leftHand = nullptr;
			if (a && a == rightHand) rightHand = nullptr; // 双手物品从任一只手取走时两个槽一起空
			return a;
		}
		if (parts[0] == "right") {
			Asset* a = rightHand;
			rightHand = nullptr;
			if (a && a == leftHand) leftHand = nullptr; // 双手物品从任一只手取走时两个槽一起空
			return a;
		}
		if (parts[0] == "back") { Asset* a = backPack; backPack = nullptr; return a; }
		if (parts[0] == "leftShoulder") { Asset* a = leftShoulder; leftShoulder = nullptr; return a; }
		if (parts[0] == "rightShoulder") { Asset* a = rightShoulder; rightShoulder = nullptr; return a; }
		return nullptr; // "room"单独一段不是具体某个资产，没法摘除
	}

	if (parts[0] == "room" && parts.size() == 2) {
		if (!currentRoom) return nullptr;
		return currentRoom->RemoveAsset(parts[1]);
	}

	string parentPath;
	for (size_t i = 0; i + 1 < parts.size(); ++i) {
		if (i > 0) parentPath += "/";
		parentPath += parts[i];
	}
	Asset* parent = GetByPath(parentPath);
	if (!parent) return nullptr;
	return parent->RemoveContent(parts.back());
}

bool Player::AddByPath(const string& path, Asset* asset) {
	if (!asset) return false;
	vector<string> parts = SplitPath(path);
	if (parts.empty()) return false;

	if (parts.size() == 1) {
		if (parts[0] == "left") {
			const bool handable = asset->GetMobility() == AssetMobility::Object || asset->GetMobility() == AssetMobility::Fixture;
			if (!handable || asset->GetCount() != 1) return false;
			if (asset->IsTwoHanded()) {
				if (leftHand || rightHand) return false;
				leftHand = rightHand = asset;
				return true;
			}
			if (leftHand) return false;
			leftHand = asset;
			return true;
		}
		if (parts[0] == "right") {
			const bool handable = asset->GetMobility() == AssetMobility::Object || asset->GetMobility() == AssetMobility::Fixture;
			if (!handable || asset->GetCount() != 1) return false;
			if (asset->IsTwoHanded()) {
				if (leftHand || rightHand) return false;
				leftHand = rightHand = asset;
				return true;
			}
			if (rightHand) return false;
			rightHand = asset;
			return true;
		}
		if (parts[0] == "back") {
			if (backPack || asset->GetMobility() != AssetMobility::Object || !asset->GetBackpack()) return false;
			backPack = asset;
			return true;
		}
		if (parts[0] == "leftShoulder") {
			if (leftShoulder || !asset->IsWeapon()) return false;
			leftShoulder = asset;
			return true;
		}
		if (parts[0] == "rightShoulder") {
			if (rightShoulder || !asset->IsWeapon()) return false;
			rightShoulder = asset;
			return true;
		}
		if (parts[0] == "room") {
			if (!currentRoom) return false;
			return currentRoom->AddAsset(asset);
		}
		return false;
	}

	Asset* container = GetByPath(path);
	if (!container) return false;
	return container->AddContent(asset);
}

int Player::CountByType(const string& type) const {
	return backPack ? backPack->CountByType(type) : 0;
}

bool Player::ConsumeByType(const string& type, int amount) {
	return backPack ? backPack->ConsumeByType(type, amount) : false;
}

namespace {
	// 子项按name排序，unordered_map的遍历顺序不确定，投掷物的扫描顺序必须稳定。
	vector<Asset*> SortedContents(const Asset* asset) {
		vector<Asset*> children;
		for (const auto& [name, content] : asset->GetContents()) children.push_back(content);
		sort(children.begin(), children.end(),
			[](const Asset* a, const Asset* b) { return a->GetName() < b->GetName(); });
		return children;
	}

	void CollectThrowablesFrom(const Asset* asset, vector<Player::ThrowableEntry>& out) {
		if (asset->IsThrowable() && asset->GetCount() > 0) {
			auto it = find_if(out.begin(), out.end(),
				[&](const Player::ThrowableEntry& e) { return e.type == asset->GetType(); });
			if (it == out.end()) out.push_back({ asset->GetType(), asset->GetCount(), asset->GetDisplayName(), asset->GetAssetPath(), asset->GetAnimPath(), asset->GetMeshScale() });
			else it->count += asset->GetCount();
		}
		for (const Asset* child : SortedContents(asset)) CollectThrowablesFrom(child, out);
	}

	// 深度优先找第一个该type的投掷物堆叠，outParent=它所在的容器(直接在手槽/背包槽上为nullptr)。
	Asset* FindThrowable(Asset* asset, Asset* parent, const string& type, Asset*& outParent) {
		if (asset->IsThrowable() && asset->GetType() == type && asset->GetCount() > 0) {
			outParent = parent;
			return asset;
		}
		for (Asset* child : SortedContents(asset)) {
			if (Asset* found = FindThrowable(child, asset, type, outParent)) return found;
		}
		return nullptr;
	}
}

vector<Player::ThrowableEntry> Player::CollectThrowables() const {
	vector<ThrowableEntry> entries;
	for (const Asset* root : UniqueHandAssets(*this)) {
		if (root) CollectThrowablesFrom(root, entries);
	}
	if (backPack) CollectThrowablesFrom(backPack, entries);
	return entries;
}

Asset* Player::TakeOneThrowable(const string& type) {
	vector<Asset**> roots = { &leftHand };
	if (rightHand != leftHand) roots.push_back(&rightHand);
	roots.push_back(&backPack);
	for (Asset** root : roots) {
		if (!*root) continue;

		Asset* parent = nullptr;
		Asset* found = FindThrowable(*root, nullptr, type, parent);
		if (!found) continue;

		if (found->GetCount() > 1) {
			return SplitAsset(found, 1);
		}

		// 整个堆叠只剩一个：直接摘出来交给调用方。
		if (parent) parent->RemoveContent(found->GetName());
		else {
			Asset* removed = *root;
			*root = nullptr;
			if (removed == leftHand) leftHand = nullptr;
			if (removed == rightHand) rightHand = nullptr;
		}
		return found;
	}
	return nullptr;
}

bool Player::AddWorldAsset(Asset* asset, const WorldAssetTransform& transform) {
	if (!asset || worldAssets.count(asset->GetName())) return false;
	asset->SetGround(transform);
	worldAssets[asset->GetName()] = { asset };
	return true;
}

Asset* Player::RemoveWorldAsset(const string& name) {
	auto it = worldAssets.find(name);
	if (it == worldAssets.end()) return nullptr;
	Asset* removed = it->second.asset;
	worldAssets.erase(it);
	return removed;
}

void Player::SetWorldAssetTransform(const string& name, const WorldAssetTransform& transform) {
	auto it = worldAssets.find(name);
	if (it != worldAssets.end() && it->second.asset) it->second.asset->SetGround(transform);
}

bool Player::HasThrowableInHand(const string& type) const {
	for (const Asset* hand : { leftHand, rightHand }) {
		if (hand && hand->IsThrowable() && hand->GetType() == type) return true;
	}
	return false;
}

bool Player::ApplyChange(const Change* change, const ScriptContext& context) {
	switch (change->GetKind()) {
	// 脚本强制换天气：名字非法时Weather自己打警告并忽略；合法则重置自动换天气的倒计时。强度没写按0.5。
	case ChangeKind::ChangeWeather: {
		auto* changeWeather = static_cast<const ChangeWeatherChange*>(change);
		const float intensity = changeWeather->GetIntensity().empty() ? 0.5f
			: static_cast<float>(ToDouble(EvaluateExpression(changeWeather->GetIntensity(), context)));
		SetWeather(ToString(EvaluateExpression(changeWeather->GetWeather(), context)), intensity);
		return true;
	}

	// 脚本直接设风力：夹到0~1，重置自动变风的倒计时。
	case ChangeKind::ChangeWind: {
		auto* changeWind = static_cast<const ChangeWindChange*>(change);
		wind.Set(static_cast<float>(ToDouble(EvaluateExpression(changeWind->GetIntensity(), context))));
		return true;
	}

	// 全局设置：任意键，值是表达式求值结果(保留类型)，Core认的键(time_flow_ratio)不合法时警告并忽略，见settings.md。
	case ChangeKind::GlobalSetting: {
		auto* globalSetting = static_cast<const GlobalSettingChange*>(change);
		const string key = globalSetting->GetSetting();
		const string error = settings.Set(key, EvaluateExpression(globalSetting->GetValue(), context));
		if (!error.empty()) debugf(DebugLevel::Warning, "global_setting: %s, ignored.\n", error.c_str());
		return true;
	}

	// 音乐音轨：只改Core的音轨状态，UE层对照着播，见music.md。省略的字段不求值。
	case ChangeKind::Music: {
		auto* music = static_cast<const MusicChange*>(change);
		auto eval = [&context](const string& expression) {
			return expression.empty() ? string() : ToString(EvaluateExpression(expression, context));
		};
		const string loopText = eval(music->GetLoop());
		const string positionText = eval(music->GetPosition());
		const string error = this->music.Apply(eval(music->GetOp()), eval(music->GetTrack()), eval(music->GetAsset()),
			loopText == "true" || loopText == "1", positionText.empty() ? 0.0 : atof(positionText.c_str()));
		if (!error.empty()) debugf(DebugLevel::Warning, "%s\n", error.c_str());
		return true;
	}

	// add_option/remove_option作用在玩家身上/地上的资产上(房间里的由Map::ApplyChange处理)，名字全局唯一，
	// 找不到静默忽略，和其它域一样。
	case ChangeKind::AddOption: {
		auto* addOption = static_cast<const AddOptionChange*>(change);
		if (!addOption->GetCategory().empty() && addOption->GetCategory() != "asset") return false;
		if (Asset* asset = FindAssetByName(ToString(EvaluateExpression(addOption->GetName(), context)))) {
			asset->AddOption(ToString(EvaluateExpression(addOption->GetOption(), context)));
		}
		return true;
	}
	case ChangeKind::RemoveOption: {
		auto* removeOption = static_cast<const RemoveOptionChange*>(change);
		if (!removeOption->GetCategory().empty() && removeOption->GetCategory() != "asset") return false;
		if (Asset* asset = FindAssetByName(ToString(EvaluateExpression(removeOption->GetName(), context)))) {
			asset->RemoveOption(ToString(EvaluateExpression(removeOption->GetOption(), context)));
		}
		return true;
	}
	default:
		break;
	}
	return false;
}

Asset* Player::FindAssetByName(const string& name) const {
	for (Asset* slot : { leftHand, rightHand, backPack, leftShoulder, rightShoulder }) {
		if (!slot) continue;
		if (slot->GetCount() > 0 && slot->GetName() == name) return slot;
		if (Asset* found = slot->FindDescendant(name)) {
			if (found->GetCount() > 0) return found;
		}
	}
	for (const auto& [key, world] : worldAssets) {
		if (!world.asset) continue;
		if (world.asset->GetCount() > 0 && world.asset->GetName() == name) return world.asset;
		if (Asset* found = world.asset->FindDescendant(name)) {
			if (found->GetCount() > 0) return found;
		}
	}
	return nullptr;
}

Player::StoreResult Player::StoreAsset(Asset* asset) {
	if (!asset) return StoreResult::Failed;
	const bool handable = asset->GetMobility() == AssetMobility::Object || asset->GetMobility() == AssetMobility::Fixture;
	bool single = asset->GetCount() == 1 && handable;

	if (!backPack && single && asset->GetBackpack()) {
		backPack = asset;
		return StoreResult::AsBackpack;
	}
	// 背包里已有同type的非容器物品：并进去(堆叠)。
	if (backPack && asset->IsStackable() && !asset->IsContainer() && asset->GetSize() * asset->GetCount() <= backPack->GetSpace()) {
		for (const auto& [name, content] : backPack->GetContents()) {
			if (content && content != asset && content->IsStackable() && !content->IsContainer() && content->GetType() == asset->GetType()) {
				content->SetCount(content->GetCount() + asset->GetCount());
				return StoreResult::Merged;
			}
		}
	}
	if (backPack && asset->GetSize() * asset->GetCount() <= backPack->GetSpace() && backPack->AddContent(asset)) {
		return StoreResult::InBackpack;
	}
	if (single && asset->IsTwoHanded() && !leftHand && !rightHand) {
		leftHand = rightHand = asset;
		return StoreResult::RightHand; // 双手占用两只手，界面/调用方按rightHand判断即可
	}
	if (single && !asset->IsTwoHanded() && !rightHand) {
		rightHand = asset;
		return StoreResult::RightHand;
	}
	if (single && !asset->IsTwoHanded() && !leftHand) {
		leftHand = asset;
		return StoreResult::LeftHand;
	}
	return StoreResult::Failed;
}

bool Player::IsTwoHandedHeld() const {
	return (leftHand && leftHand->IsTwoHanded()) || (rightHand && rightHand->IsTwoHanded());
}

int Player::GetFreeHandCount() const {
	if (IsTwoHandedHeld()) return 0;
	return (leftHand ? 0 : 1) + (rightHand ? 0 : 1);
}

bool Player::CanStoreInHand(const Asset* asset) const {
	if (!asset || asset->GetCount() != 1) return false;
	const AssetMobility mobility = asset->GetMobility();
	if (mobility != AssetMobility::Object && mobility != AssetMobility::Fixture) return false;
	if (asset->IsTwoHanded()) return !leftHand && !rightHand;
	return !leftHand || !rightHand;
}

string Player::FindAssetTypeByProduct(const string& productType) {
	if (!productAssetTypesBuilt) {
		productAssetTypesBuilt = true;
		for (const string& id : assetFactory.GetRegisteredIds()) {
			Asset* asset = CreateAsset(id);
			if (!asset) continue;
			if (!asset->GetProductType().empty()) productAssetTypes.emplace(asset->GetProductType(), id);
			DestroyAsset(asset);
		}
	}
	auto it = productAssetTypes.find(productType);
	return it == productAssetTypes.end() ? string() : it->second;
}

namespace {
	// 把一件资产和它里面嵌套的所有容器依次收进out。
	void CollectContainers(Asset* asset, vector<Asset*>& out) {
		if (!asset) return;
		if (asset->IsContainer()) out.push_back(asset);
		vector<string> names;
		for (const auto& [name, content] : asset->GetContents()) names.push_back(name);
		sort(names.begin(), names.end());
		for (const string& name : names) CollectContainers(asset->GetContents().at(name), out);
	}
}

Player::CarryPlan Player::PlanCarry(const vector<float>& sizes) const {
	CarryPlan plan;
	plan.targets.assign(sizes.size(), CarryTarget());
	plan.freeHands = GetFreeHandCount();

	vector<Asset*> containers;
	for (Asset* root : UniqueHandAssets(*this)) CollectContainers(root, containers);
	CollectContainers(backPack, containers);
	vector<float> spaces;
	for (const Asset* container : containers) {
		spaces.push_back(container->GetSpace());
		plan.containerSpace += spaces.back();
	}
	plan.hasContainer = !containers.empty();

	// 按size从大到小排(相同size按输入顺序，保证结果确定)。
	vector<size_t> order(sizes.size());
	for (size_t i = 0; i < order.size(); i++) order[i] = i;
	stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return sizes[a] > sizes[b]; });

	// k=手上拿几件(最大的k件)，从0试到空闲手数，第一个其余能装进容器的就是方案。
	for (int k = 0; k <= plan.freeHands && k <= static_cast<int>(order.size()); k++) {
		vector<float> left = spaces;
		vector<CarryTarget> targets(sizes.size());
		bool ok = true;
		for (size_t rank = static_cast<size_t>(k); rank < order.size() && ok; rank++) {
			size_t index = order[rank];
			ok = false;
			for (size_t c = 0; c < left.size(); c++) {
				if (sizes[index] <= left[c] + 1e-4f) {
					left[c] -= sizes[index];
					targets[index] = { CarryTarget::Container, containers[c] };
					ok = true;
					break;
				}
			}
		}
		if (!ok) continue;

		// 先占右手，再左手，和StoreAsset一致。
		vector<CarryTarget::Kind> hands;
		if (!rightHand) hands.push_back(CarryTarget::RightHand);
		if (!leftHand) hands.push_back(CarryTarget::LeftHand);
		for (int rank = 0; rank < k; rank++) targets[order[rank]] = { hands[rank], nullptr };
		plan.targets = targets;
		plan.feasible = true;
		return plan;
	}
	return plan;
}

int Player::CountOwned(const string& type) const {
	int total = 0;
	for (const Asset* slot : UniqueHandAssets(*this)) {
		if (slot) total += slot->CountByType(type);
	}
	if (backPack) total += backPack->CountByType(type);
	return total;
}

namespace {
	// 从一个容器的直接子项里摘(递归进子容器)，返回还差多少。子项按name排序保证顺序稳定。
	int TakeFromContainer(Player* player, Asset* container, const string& type, int remaining, vector<Asset*>& out) {
		vector<string> names;
		for (const auto& [name, content] : container->GetContents()) names.push_back(name);
		sort(names.begin(), names.end());
		for (const string& name : names) {
			if (remaining <= 0) break;
			const auto& contents = container->GetContents();
			auto it = contents.find(name);
			if (it == contents.end()) continue;
			Asset* content = it->second;
			if (content->GetType() == type) {
				if (content->GetCount() <= remaining) {
					remaining -= content->GetCount();
					out.push_back(container->RemoveContent(name));
				}
				else if (Asset* piece = player->SplitAsset(content, remaining)) {
					out.push_back(piece);
					remaining = 0;
				}
			}
			else if (content->IsContainer()) {
				remaining = TakeFromContainer(player, content, type, remaining, out);
			}
		}
		return remaining;
	}
}

bool Player::TakeOwned(const string& type, int amount, vector<Asset*>& out) {
	if (amount <= 0 || CountOwned(type) < amount) return false;
	int remaining = amount;
	vector<Asset**> slots = { &leftHand };
	if (rightHand != leftHand) slots.push_back(&rightHand);
	slots.push_back(&backPack);
	for (Asset** slot : slots) {
		if (remaining <= 0) break;
		Asset* asset = *slot;
		if (!asset) continue;
		if (asset->GetType() == type) {
			if (asset->GetCount() <= remaining) {
				remaining -= asset->GetCount();
				out.push_back(asset);
				*slot = nullptr;
				if (asset == leftHand) leftHand = nullptr;
				if (asset == rightHand) rightHand = nullptr;
			}
			else if (Asset* piece = SplitAsset(asset, remaining)) {
				out.push_back(piece);
				remaining = 0;
			}
		}
		else if (asset->IsContainer()) {
			remaining = TakeFromContainer(this, asset, type, remaining, out);
		}
	}
	return remaining <= 0;
}

bool Player::DeductOwned(const string& type, int amount, vector<Asset*>& out) {
	if (amount <= 0 || CountOwned(type) < amount) return false;
	int remaining = amount;

	auto deductFromContainer = [&](auto&& self, Asset* container) -> void {
		vector<string> names;
		for (const auto& [name, content] : container->GetContents()) names.push_back(name);
		sort(names.begin(), names.end());
		for (const string& name : names) {
			if (remaining <= 0) return;
			const auto& contents = container->GetContents();
			auto it = contents.find(name);
			if (it == contents.end() || !it->second) continue;
			Asset* content = it->second;
			if (content->GetCount() <= 0) continue;
			if (content->GetType() == type) {
				if (content->GetCount() <= remaining) {
					remaining -= content->GetCount();
					out.push_back(content);
					content->SetCount(0);
				}
				else if (Asset* piece = SplitAsset(content, remaining)) {
					out.push_back(piece);
					piece->SetCount(0);
					detachedZeroAssets.push_back(piece);
					remaining = 0;
				}
			}
			else if (content->IsContainer()) {
				self(self, content);
			}
		}
	};

	vector<Asset**> slots = { &leftHand };
	if (rightHand != leftHand) slots.push_back(&rightHand);
	slots.push_back(&backPack);
	for (Asset** slot : slots) {
		if (remaining <= 0) break;
		Asset* asset = *slot;
		if (!asset || asset->GetCount() <= 0) continue;
		if (asset->GetType() == type) {
			if (asset->GetCount() <= remaining) {
				remaining -= asset->GetCount();
				out.push_back(asset);
				asset->SetCount(0);
			}
			else if (Asset* piece = SplitAsset(asset, remaining)) {
				out.push_back(piece);
				piece->SetCount(0);
				detachedZeroAssets.push_back(piece);
				remaining = 0;
			}
		}
		else if (asset->IsContainer()) {
			deductFromContainer(deductFromContainer, asset);
		}
	}
	return remaining <= 0;
}

vector<Asset*> Player::TakeZeroAssets() {
	vector<Asset*> out;
	out.swap(detachedZeroAssets);
	auto pruneChildren = [&](auto&& self, Asset* container) -> void {
		vector<string> zeroChildren;
		for (const auto& [name, content] : container->GetContents()) {
			if (!content) continue;
			if (content->GetCount() <= 0) zeroChildren.push_back(name);
			else self(self, content);
		}
		for (const string& name : zeroChildren) {
			if (Asset* removed = container->RemoveContent(name)) out.push_back(removed);
		}
	};
	vector<Asset**> slots = { &leftHand };
	if (rightHand != leftHand) slots.push_back(&rightHand);
	slots.push_back(&backPack);
	slots.push_back(&leftShoulder);
	slots.push_back(&rightShoulder);
	for (Asset** slot : slots) {
		if (!*slot) continue;
		if ((*slot)->GetCount() <= 0) {
			out.push_back(*slot);
			if (*slot == leftHand) leftHand = nullptr;
			if (*slot == rightHand) rightHand = nullptr;
			*slot = nullptr;
		}
		else {
			pruneChildren(pruneChildren, *slot);
		}
	}
	return out;
}


using namespace std;

namespace {
	int VersionOf(const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
	}

	vector<const Asset*> SortedAssets(const unordered_map<string, Asset*>& m) {
		vector<string> names;
		for (auto& [name, asset] : m) names.push_back(name);
		sort(names.begin(), names.end());
		vector<const Asset*> assets;
		for (const string& name : names) assets.push_back(m.at(name));
		return assets;
	}

	// 物品的地面摆位(房间里的和室外的都写)：6个浮点+restOnBottom。
	void WriteGround(const AssetGround& ground, ByteWriter& w) {
		w.F32(ground.x); w.F32(ground.y); w.F32(ground.z);
		w.F32(ground.pitch); w.F32(ground.yaw); w.F32(ground.roll);
		w.U8(ground.restOnBottom ? 1 : 0);
	}

	AssetGround ReadGround(ByteReader& r) {
		AssetGround ground;
		ground.x = r.F32(); ground.y = r.F32(); ground.z = r.F32();
		ground.pitch = r.F32(); ground.yaw = r.F32(); ground.roll = r.F32();
		ground.restOnBottom = r.U8() != 0;
		return ground;
	}
}

void PlayerSaveCodec::WriteAsset(const Asset* asset, ByteWriter& w) {
	// 0=普通AssetMod物品。旧的无mod Fixed记录(w.U8(1))已废弃，不再写出。
	w.U8(0);
	w.Str(asset->type);
	w.Str(asset->name);
	w.I32(asset->count);
	w.I32(asset->usesLeft); // 多次使用物品当前这一件的剩余次数
	w.I32(asset->magazineAmmo); // 武器弹匣余量，-1=没用过
	SaveRefs::WriteModState(asset->mod, w);
	w.U32(static_cast<uint32_t>(asset->options.size()));
	for (const string& option : asset->options) w.Str(option);
	w.U8(asset->scriptStarted ? 1 : 0);
	vector<const Asset*> contents = SortedAssets(asset->contents);
	w.U32(static_cast<uint32_t>(contents.size()));
	for (const Asset* content : contents) WriteAsset(content, w);
}

	Asset* PlayerSaveCodec::ReadAsset(AssetFactory& factory, ByteReader& r) {
	if (r.U8() != 0) {
		// 旧的无mod Fixture：字段消费掉后丢弃(新系统只有AssetMod的Fixture)。
		(void)r.Str();
		const string fixtureName = r.Str();
		(void)r.Str();
		(void)r.Str();
		(void)r.F32(); (void)r.F32(); (void)r.F32();
		(void)r.Str();
		uint32_t milestoneCount = r.U32();
		for (uint32_t i = 0; i < milestoneCount && !r.Failed(); i++) (void)r.Str();
		uint32_t savedOptionCount = r.U32();
		for (uint32_t i = 0; i < savedOptionCount && !r.Failed(); i++) (void)r.Str();
		(void)r.U8();
		debugf(DebugLevel::Warning, "saved legacy fixture \"%s\" is no longer supported, dropped.\n", fixtureName.c_str());
		return nullptr;
	}
	string type = r.Str();
	string name = r.Str();
	int count = r.I32();
	int usesLeft = r.I32();
	int magazineAmmo = r.I32();
	Asset* asset = new Asset(&factory, type);
	bool valid = asset->IsValid();
	asset->name = name; // 覆写回存档里的名字，容器/房间/worldAssets的key都按它索引
	if (!SaveRefs::ReadModState(valid ? asset->mod : static_cast<AssetMod*>(nullptr), r)) {
		debugf(DebugLevel::Warning, "failed to parse saved state of asset mod %s.\n", type.c_str());
	}
	asset->SetCount(count); // 旧存档里不可堆叠物品可能被合并过；读档按新的stackable规则收成1
	asset->usesLeft = usesLeft;
	asset->magazineAmmo = magazineAmmo;
	uint32_t optionCount = r.U32();
	for (uint32_t i = 0; i < optionCount && !r.Failed(); i++) asset->options.push_back(r.Str());
	asset->scriptStarted = r.U8() != 0;
	// 构造时脚本里的name是mod生成的默认名，覆写成存档里的名字。
	if (asset->script) asset->script->SetValue("name", ValueType(name));
	uint32_t contentCount = r.U32();
	for (uint32_t i = 0; i < contentCount && !r.Failed(); i++) {
		Asset* content = ReadAsset(factory, r);
		// 直接放回去，不走AddContent的空间检查：存档里本来就是装得下的(mod改了尺寸也不丢东西)。
		if (content) asset->contents[content->name] = content;
	}
	if (!valid) {
		debugf(DebugLevel::Warning, "asset mod %s is not available, item %s dropped.\n", type.c_str(), name.c_str());
		delete asset;
		return nullptr;
	}
	return asset;
}

void PlayerSaveCodec::Save(const Player& player, const Map& map, SaveArchive& archive) {
	ByteWriter w;

	w.U8(player.time ? 1 : 0);
	if (player.time) SaveRefs::WriteTime(*player.time, w);
	w.I32(player.day);
	w.F32(player.health);
	w.F32(player.maxHealth);

	const Asset* slots[] = { player.leftHand, player.rightHand, player.backPack, player.leftShoulder, player.rightShoulder };
	for (int i = 0; i < 5; i++) {
		const Asset* slot = slots[i];
		const bool aliasLeftHand = i == 1 && slot && slot == player.leftHand;
		w.U8(slot ? (aliasLeftHand ? 2 : 1) : 0);
		if (slot && !aliasLeftHand) WriteAsset(slot, w);
	}
	SaveRefs::WriteRoom(player.currentRoom, w);

	// 房间里的物品：只写有物品的房间，按(建筑名, 房间下标)排序。
	vector<string> buildingNames;
	for (auto& [name, building] : map.GetBuildings()) buildingNames.push_back(name);
	sort(buildingNames.begin(), buildingNames.end());
	vector<const Room*> rooms;
	for (const string& name : buildingNames) {
		for (const Room* room : map.GetBuilding(name)->GetRooms()) {
			if (room && !room->GetAssets().empty()) rooms.push_back(room);
		}
	}
	w.U32(static_cast<uint32_t>(rooms.size()));
	for (const Room* room : rooms) {
		SaveRefs::WriteRoom(room, w);
		vector<const Asset*> assets = SortedAssets(room->GetAssets());
		w.U32(static_cast<uint32_t>(assets.size()));
		for (const Asset* asset : assets) {
			WriteGround(asset->GetGround(), w);
			WriteAsset(asset, w);
		}
	}

	// 房间外的物品(被扔出去的投掷物等)：位置朝向+整棵Asset树，不存速度，读档后从静止开始模拟。
	vector<string> worldNames;
	for (auto& [name, entry] : player.worldAssets) worldNames.push_back(name);
	sort(worldNames.begin(), worldNames.end());
	w.U32(static_cast<uint32_t>(worldNames.size()));
	for (const string& name : worldNames) {
		const Player::WorldAsset& entry = player.worldAssets.at(name);
		WriteGround(entry.asset->GetGround(), w);
		WriteAsset(entry.asset, w);
	}

	// 天气：类型、强度、距下次自动换天气的剩余游戏毫秒；风：风力、距下次自动变风的剩余游戏毫秒。
	w.U8(static_cast<uint8_t>(player.weather.type));
	w.F32(player.weather.intensity);
	w.F64(static_cast<double>(player.weather.remainingMs));
	w.F32(player.wind.intensity);
	w.F64(static_cast<double>(player.wind.remainingMs));

	// 音乐音轨：轨道名、资产、声音类别、循环、暂停、进度(UE回写的实际进度)。段尾后加的，更早的存档没有它。
	w.U32(static_cast<uint32_t>(player.music.tracks.size()));
	for (const auto& [name, track] : player.music.tracks) {
		w.Str(name);
		w.Str(track.asset);
		w.Str(track.category);
		w.U8(track.loop ? 1 : 0);
		w.U8(track.paused ? 1 : 0);
		w.F64(track.position);
	}

	// 短信库：nextId + 全部短信(含发件脚本key，读档后回复照样能送回原脚本)。段尾后加的，更早的存档没有它。见sms.md。
	w.I64(player.sms.nextId);
	w.U32(static_cast<uint32_t>(player.sms.messages.size()));
	for (const SmsMessage& message : player.sms.messages) {
		w.I64(message.id);
		w.Str(message.from);
		w.Str(message.to);
		w.Str(message.content);
		w.Str(message.label);
		w.U32(static_cast<uint32_t>(message.options.size()));
		for (const string& option : message.options) w.Str(option);
		w.I32(message.reply);
		w.I64(message.replyTo);
		w.U8(message.read ? 1 : 0);
		SaveRefs::WriteTime(message.time, w);
		w.Str(message.senderScript);
	}

	// 全局设置字典：键 + 类型(0 int/1 double/2 bool/3 string) + 值，按键排序(std::map)。段尾后加的，更早的存档没有它。见settings.md。
	w.U32(static_cast<uint32_t>(player.settings.values.size()));
	for (const auto& [key, value] : player.settings.values) {
		w.Str(key);
		w.U8(static_cast<uint8_t>(value.index()));
		if (const int* i = get_if<int>(&value)) w.I32(*i);
		else if (const double* d = get_if<double>(&value)) w.F64(*d);
		else if (const bool* b = get_if<bool>(&value)) w.U8(*b ? 1 : 0);
		else w.Str(get<string>(value));
	}

	// 导航目标的地址(空=没有导航)，见player.md"导航目标"。
	w.Str(player.navigation.address);

	archive.SetBinary(SAVE_SECTION_PLAYER, VersionOf(SAVE_SECTION_PLAYER), w.Take());
}

Player* PlayerSaveCodec::Load(const SaveArchive& archive, Map& map, string& error) {
	const SaveSection* section = archive.Find(SAVE_SECTION_PLAYER);
	if (!section) {
		error = "the save has no section '" SAVE_SECTION_PLAYER "'";
		return nullptr;
	}

	try {
		ByteReader r(section->data);
		// 失败路径由guard析构Player(时钟、身上的物品、房间外的物品)，成功才release。
		unique_ptr<Player> guard(new Player());
		Player* player = guard.get();
		// 房间里的物品放进了地图上的房间(房间持有)：失败时摘下来删掉，不然退回新开局时这些读到一半的
		// 物品还留在房间里。
		struct RoomAssetUndo {
			vector<pair<Room*, string>> added;
			bool released = false;
			~RoomAssetUndo() {
				if (released) return;
				for (auto& [room, name] : added) delete room->RemoveAsset(name);
			}
		} undo;
		if (r.U8() != 0) player->time = new Time(SaveRefs::ReadTime(r));
		else player->time = new Time();
		player->day = r.I32();
		player->health = r.F32();
		player->maxHealth = r.F32();

		Asset** slots[] = { &player->leftHand, &player->rightHand, &player->backPack, &player->leftShoulder, &player->rightShoulder };
		for (int i = 0; i < 5; i++) {
			const uint8_t saved = r.U8();
			if (i == 1 && saved == 2) {
				*slots[i] = player->leftHand; // 双手物品两槽是同一个指针，存档只写一份
			}
			else if (saved != 0) {
				*slots[i] = ReadAsset(player->assetFactory, r);
			}
		}
		player->currentRoom = SaveRefs::ReadRoom(map, r);

		uint32_t roomCount = r.U32();
		for (uint32_t i = 0; i < roomCount && !r.Failed(); i++) {
			Room* room = SaveRefs::ReadRoom(map, r);
			uint32_t assetCount = r.U32();
			for (uint32_t k = 0; k < assetCount && !r.Failed(); k++) {
				AssetGround ground = ReadGround(r);
				Asset* asset = ReadAsset(player->assetFactory, r);
				if (asset) asset->SetGround(ground);
				// 没有房间、或者房间里已经有同名物品(存档被改过)：这件没处放，丢掉。
				if (asset && room && room->AddAsset(asset)) undo.added.emplace_back(room, asset->GetName());
				else delete asset;
			}
		}

		// 房间外的物品。这一块是后加的，更早的存档没有它，读到末尾就当没有。
		if (!r.AtEnd()) {
			uint32_t worldCount = r.U32();
			for (uint32_t i = 0; i < worldCount && !r.Failed(); i++) {
				Player::WorldAssetTransform transform = ReadGround(r);
				Asset* asset = ReadAsset(player->assetFactory, r);
				if (asset && !player->AddWorldAsset(asset, transform)) delete asset;
			}
		}

		// 天气和风。读到末尾就当没有(保持晴天、微风+新抽的倒计时)；读档不触发weather_change，风也不因此重抽。
		if (!r.AtEnd()) {
			uint8_t weatherType = r.U8();
			float weatherIntensity = r.F32();
			double weatherRemaining = r.F64();
			float windIntensity = r.F32();
			double windRemaining = r.F64();
			if (!r.Failed() && weatherType <= static_cast<uint8_t>(Weather::Type::Snow)) {
				player->weather.type = static_cast<Weather::Type>(weatherType);
				player->weather.intensity = std::clamp(weatherIntensity, 0.f, 1.f);
				player->weather.remainingMs = static_cast<long long>(weatherRemaining);
				player->wind.intensity = std::clamp(windIntensity, 0.f, 1.f);
				player->wind.remainingMs = static_cast<long long>(windRemaining);
			}
		}

		// 音乐音轨。读档后都是"加载中"、带新的generation，UE层第一次对照时从存下的进度接着放。
		if (!r.AtEnd()) {
			uint32_t trackCount = r.U32();
			for (uint32_t i = 0; i < trackCount && !r.Failed(); i++) {
				string name = r.Str();
				MusicTracks::Track track;
				track.asset = r.Str();
				track.category = r.Str();
				track.loop = r.U8() != 0;
				track.paused = r.U8() != 0;
				track.position = r.F64();
				if (r.Failed() || name.empty() || track.asset.empty()) continue;
				track.generation = player->music.nextGeneration++;
				player->music.tracks[name] = track;
			}
		}

		// 短信库。
		if (!r.AtEnd()) {
			player->sms.nextId = r.I64();
			uint32_t messageCount = r.U32();
			for (uint32_t i = 0; i < messageCount && !r.Failed(); i++) {
				SmsMessage message;
				message.id = r.I64();
				message.from = r.Str();
				message.to = r.Str();
				message.content = r.Str();
				message.label = r.Str();
				uint32_t optionCount = r.U32();
				for (uint32_t k = 0; k < optionCount && !r.Failed(); k++) message.options.push_back(r.Str());
				message.reply = r.I32();
				message.replyTo = r.I64();
				message.read = r.U8() != 0;
				message.time = SaveRefs::ReadTime(r);
				message.senderScript = r.Str();
				if (r.Failed()) break;
				player->sms.messages.push_back(move(message));
			}
			if (player->sms.nextId < 1) player->sms.nextId = 1;
		}

		// 全局设置字典(含time_flow_ratio)。Core认的键照样过校验，不合法的丢掉保留默认值。
		if (!r.AtEnd()) {
			uint32_t settingCount = r.U32();
			for (uint32_t i = 0; i < settingCount && !r.Failed(); i++) {
				const string key = r.Str();
				const uint8_t type = r.U8();
				ValueType value;
				if (type == 0) value = ValueType(r.I32());
				else if (type == 1) value = ValueType(r.F64());
				else if (type == 2) value = ValueType(r.U8() != 0);
				else if (type == 3) value = ValueType(r.Str());
				else { error = "player section has a global setting of unknown type"; return nullptr; }
				if (r.Failed()) break;
				const string setError = player->settings.Set(key, value);
				if (!setError.empty()) debugf(DebugLevel::Warning, "Load: global setting dropped: %s.\n", setError.c_str());
			}
		}

		// 导航目标：有地址就恢复(generation变成非0)，读档后UE交通组件按它重新规划；地址找不到对象由UE打警告并清掉。
		const string navigationAddress = r.Str();
		if (!r.Failed() && !navigationAddress.empty()) player->SetNavigationTarget(navigationAddress);

		if (r.Failed()) {
			error = "player section is truncated";
			return nullptr;
		}
		undo.released = true;
		return guard.release();
	}
	catch (...) {
		error = "player load failed: " + DescribeCurrentException().ToLine();
		return nullptr;
	}
}


// 玩家域请求：游戏时钟、音乐音轨、全局设置、短信、截屏、导航目标，见implement.md。





namespace {
	// GET game time -> {date "YYYY-MM-DD", time "HH:mm"}
	RequestStatus GetGameTime(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		REQUIRE_DOMAIN(context.player->GetTime(), "game time", response);
		response["date"] = context.player->GetTime()->Format("YYYY-MM-DD");
		response["time"] = context.player->GetTime()->Format("HH:mm");
		return RequestStatus::Ok;
	}

	// ---- 音乐音轨(Core/player/music.md，和music change同一套) ----

	// GET music track {track} -> {asset, state(loading/playing/paused/ended/error), position, duration, loop}：UE回写的实际状态。
	RequestStatus GetMusicTrack(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string name = params["track"].AsString();
		const MusicTracks::Track* track = context.player->GetMusic().Find(name);
		if (!track) return Fail(response, RequestStatus::NotFound, "no track named \"" + name + "\"");
		response["asset"] = track->asset;
		response["state"] = MusicTracks::StatusName(track->status, track->paused);
		response["position"] = track->position;
		response["duration"] = track->duration;
		response["loop"] = track->loop;
		response["category"] = track->category;
		return RequestStatus::Ok;
	}

	// POST music track {track, op(play|pause|resume|stop|seek), asset?, loop?, position?}
	// play时音轨的声音类别=这个请求的来源(手机调app期间是"phone"，见RequestSourceScope)，请求里不能自己指定。
	RequestStatus PostMusicTrack(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		MusicTracks& music = context.player->GetMusic();
		const string op = params["op"].AsString();
		const string track = params["track"].AsString();
		if (op != "play" && !music.Find(track)) return Fail(response, RequestStatus::NotFound, "no track named \"" + track + "\"");
		const string error = music.Apply(op, track, params["asset"].AsString(),
			params["loop"].IsBool() && params["loop"].AsBool(), params["position"].IsNumeric() ? params["position"].AsDouble() : 0.0,
			context.source);
		if (!error.empty()) return Fail(response, RequestStatus::BadRequest, error);
		return RequestStatus::Ok;
	}

	// ---- 全局设置字典(Core/player/settings.md) ----

	// GET global setting {key} -> {value}(保留类型)
	RequestStatus GetGlobalSetting(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string key = params["key"].AsString();
		const ValueType* value = context.player->GetSettings().Find(key);
		if (!value) return Fail(response, RequestStatus::NotFound, "no global setting \"" + key + "\"");
		if (const int* i = get_if<int>(value)) response["value"] = *i;
		else if (const double* d = get_if<double>(value)) response["value"] = *d;
		else if (const bool* b = get_if<bool>(value)) response["value"] = *b;
		else response["value"] = get<string>(*value);
		return RequestStatus::Ok;
	}

	// POST global setting {key, value(JSON标量)}：Core认的键值不合法时400。
	RequestStatus PostGlobalSetting(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string key = params["key"].AsString();
		ValueType value;
		if (!GlobalSettings::FromJson(params["value"], value)) {
			return Fail(response, RequestStatus::BadRequest, "value of setting \"" + key + "\" must be a bool, number or string");
		}
		const string error = context.player->GetSettings().Set(key, value);
		if (!error.empty()) return Fail(response, RequestStatus::BadRequest, error);
		return RequestStatus::Ok;
	}

	// ---- 短信(Core/player/sms.md)：owner一律是当前操控的市民 ----

	JsonValue MessageJson(const SmsMessage& message, const string& owner) {
		JsonValue item(DATA_OBJECT);
		item["id"] = static_cast<int>(message.id);
		item["from"] = message.from;
		item["to"] = message.to;
		item["content"] = message.content;
		item["label"] = message.label;
		item["mine"] = message.from == owner;
		item["read"] = message.read;
		item["reply"] = message.reply;
		item["reply_to"] = static_cast<int>(message.replyTo);
		item["date"] = message.time.Format("YYYY-MM-DD");
		item["time"] = message.time.Format("HH:mm");
		item["stamp"] = message.time.IsValid() ? static_cast<double>(Time::DaysBetween(Time(2000), message.time)) * 1440.0 +
			message.time.GetHour() * 60 + message.time.GetMinute() : 0.0; // 分钟数，app算相邻两条的间隔
		JsonValue options(DATA_ARRAY);
		for (const string& option : message.options) options.append(JsonValue(option));
		item["options"] = options;
		return item;
	}

	// 有操控的市民才能看会话/回复，没有返回503。
	#define REQUIRE_OWNER(owner, response) \
		do { if ((owner).empty()) return Fail((response), RequestStatus::Unavailable, "no controlled citizen"); } while (0)

	// GET sms changes -> {changes, owner}：变更计数，app每帧比较它决定要不要重新取数据。
	RequestStatus GetSmsChanges(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		response["changes"] = static_cast<long long>(context.player->GetSms().ChangeCount());
		response["owner"] = context.player->GetControlledName();
		return RequestStatus::Ok;
	}

	// GET sms unread -> {count}：桌面角标用，没有操控的市民时是0。
	RequestStatus GetSmsUnread(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		response["count"] = context.player->GetSms().Unread(context.player->GetControlledName());
		return RequestStatus::Ok;
	}

	// GET sms threads -> {owner, threads[{with, unread, pending, last}]}，最新在前。
	RequestStatus GetSmsThreads(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		JsonValue threads(DATA_ARRAY);
		for (const SmsStore::Thread& thread : context.player->GetSms().Threads(owner)) {
			JsonValue item(DATA_OBJECT);
			item["with"] = thread.other;
			item["unread"] = thread.unread;
			item["pending"] = thread.pending;
			item["last"] = MessageJson(*thread.last, owner);
			threads.append(item);
		}
		response["owner"] = owner;
		response["threads"] = threads;
		return RequestStatus::Ok;
	}

	// GET sms messages {with} -> {owner, messages[]}：和某人的全部短信，从旧到新。
	RequestStatus GetSmsMessages(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		JsonValue messages(DATA_ARRAY);
		for (const SmsMessage* message : context.player->GetSms().Conversation(owner, params["with"].AsString())) {
			messages.append(MessageJson(*message, owner));
		}
		response["owner"] = owner;
		response["messages"] = messages;
		return RequestStatus::Ok;
	}

	// POST sms read {with} -> {count}：把对方发来的标成已读。
	RequestStatus PostSmsRead(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		response["count"] = context.player->GetSms().MarkRead(owner, params["with"].AsString());
		return RequestStatus::Ok;
	}

	// POST sms reply {id, option} -> {id(新回复的id)}：没有这条404，回复过409，不是发给自己/没有选项/下标越界400。
	RequestStatus PostSmsReply(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		REQUIRE_DOMAIN(context.player->GetTime(), "game time", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		SmsStore& sms = context.player->GetSms();
		const int id = params["id"].AsInt();
		const SmsMessage* original = sms.Find(id);
		if (!original) return Fail(response, RequestStatus::NotFound, "no sms with id " + to_string(id));
		if (original->reply >= 0) return Fail(response, RequestStatus::Conflict, "sms " + to_string(id) + " was already replied");
		int64_t replyId = -1;
		const string error = sms.Reply(id, params["option"].AsInt(), owner, *context.player->GetTime(), &replyId);
		if (!error.empty()) return Fail(response, RequestStatus::BadRequest, error);
		response["id"] = static_cast<int>(replyId);
		return RequestStatus::Ok;
	}

	// ---- 截屏 ----

	// POST screen capture {name(文件名前缀)} -> {path}：UE层注入的截屏回调(RequestImplement::SetScreenshotHandler)，没注入503。
	RequestStatus PostScreenCapture(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		if (!context.screenshot) return Fail(response, RequestStatus::Unavailable, "screen capture is not supported here");
		const string path = context.screenshot(params["name"].AsString());
		if (path.empty()) return Fail(response, RequestStatus::Unavailable, "screen capture failed");
		response["path"] = path;
		return RequestStatus::Ok;
	}

	// ---- 导航目标(player.md"导航目标") ----

	// GET navigation target -> {address}(空串=没有导航)
	RequestStatus GetNavigationTarget(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		response["address"] = context.player->GetNavigationTarget().address;
		return RequestStatus::Ok;
	}

	// POST navigation start {address}：地址要能定位到房间/绿化区/建筑/园区之一，否则404；换掉当前的导航目标。
	RequestStatus PostNavigationStart(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		REQUIRE_DOMAIN(context.map, "map", response);
		const string address = params["address"].AsString();
		int circleIndex = -1;
		if (address.empty() || (!context.map->LocateRoom(address) && !context.map->LocateGreen(address, circleIndex)
			&& !context.map->LocateBuilding(address) && !context.map->LocateZone(address))) {
			return Fail(response, RequestStatus::NotFound, "no room/green/building/zone at address \"" + address + "\"");
		}
		context.player->SetNavigationTarget(address);
		return RequestStatus::Ok;
	}

	// POST navigation stop：取消当前导航(本来就没有也是200)。
	RequestStatus PostNavigationStop(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		if (!context.player->GetNavigationTarget().address.empty()) context.player->ClearNavigationTarget();
		return RequestStatus::Ok;
	}
}

void RegisterPlayerRequests(RequestRoutes& routes) {
	routes.Get("game time", &GetGameTime);
	routes.Get("music track", &GetMusicTrack);
	routes.Post("music track", &PostMusicTrack);
	routes.Get("global setting", &GetGlobalSetting);
	routes.Post("global setting", &PostGlobalSetting);
	routes.Get("sms changes", &GetSmsChanges);
	routes.Get("sms unread", &GetSmsUnread);
	routes.Get("sms threads", &GetSmsThreads);
	routes.Get("sms messages", &GetSmsMessages);
	routes.Post("sms read", &PostSmsRead);
	routes.Post("sms reply", &PostSmsReply);
	routes.Post("screen capture", &PostScreenCapture);
	routes.Get("navigation target", &GetNavigationTarget);
	routes.Post("navigation start", &PostNavigationStart);
	routes.Post("navigation stop", &PostNavigationStop);
}
