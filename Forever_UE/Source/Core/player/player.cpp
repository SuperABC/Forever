#include "player/player.h"

#include "player/weapon.h"

#include "common/utility.h"
#include "common/registry.h"
#include "map/room.h"
#include "story/change.h"
#include "story/expression.h"

#include <algorithm>
#include <cmath>

using namespace std;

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
	delete rightHand;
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
	const double exactMs = static_cast<double>(delta) * 60.0 * 1000.0 * settings.GetDouble(GlobalSettings::kTimeFlowRatio, 10.0) + pendingMilliseconds;
	const double wholeMs = std::floor(exactMs);
	pendingMilliseconds = exactMs - wholeMs;
	int deltaMs = static_cast<int>(wholeMs);
	time->AddMilliseconds(deltaMs);
	weather.Tick(deltaMs, time->GetMonth());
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
	if (!src || n <= 0 || n >= src->GetCount()) return nullptr;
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

	for (size_t i = nextIndex; i < parts.size() && current; ++i) {
		const auto& contents = current->GetContents();
		auto it = contents.find(parts[i]);
		current = (it != contents.end()) ? it->second : nullptr;
	}
	return current;
}

Asset* Player::RemoveByPath(const string& path) {
	vector<string> parts = SplitPath(path);
	if (parts.empty()) return nullptr;

	if (parts.size() == 1) {
		if (parts[0] == "left") { Asset* a = leftHand; leftHand = nullptr; return a; }
		if (parts[0] == "right") { Asset* a = rightHand; rightHand = nullptr; return a; }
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
			if (leftHand || asset->GetMobility() != AssetMobility::Object || asset->GetCount() != 1) return false;
			leftHand = asset;
			return true;
		}
		if (parts[0] == "right") {
			if (rightHand || asset->GetMobility() != AssetMobility::Object || asset->GetCount() != 1) return false;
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
			if (it == out.end()) out.push_back({ asset->GetType(), asset->GetCount(), asset->GetMeshPath(), asset->GetMeshScale() });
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
	for (const Asset* root : { leftHand, rightHand, backPack }) {
		if (root) CollectThrowablesFrom(root, entries);
	}
	return entries;
}

Asset* Player::TakeOneThrowable(const string& type) {
	for (Asset** root : { &leftHand, &rightHand, &backPack }) {
		if (!*root) continue;

		Asset* parent = nullptr;
		Asset* found = FindThrowable(*root, nullptr, type, parent);
		if (!found) continue;

		if (found->GetCount() > 1) {
			return SplitAsset(found, 1);
		}

		// 整个堆叠只剩一个：直接摘出来交给调用方。
		if (parent) parent->RemoveContent(found->GetName());
		else *root = nullptr;
		return found;
	}
	return nullptr;
}

bool Player::AddWorldAsset(Asset* asset, const WorldAssetTransform& transform) {
	if (!asset || asset->IsFixture() || worldAssets.count(asset->GetName())) return false;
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
	// 脚本强制换天气：名字非法时Weather自己打警告并忽略；合法则重置自动换天气的倒计时。
	switch (change->GetKind()) {
	case ChangeKind::ChangeWeather: {
		auto* changeWeather = static_cast<const ChangeWeatherChange*>(change);
		weather.SetByName(ToString(EvaluateExpression(changeWeather->GetWeather(), context)));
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
		if (slot->GetName() == name) return slot;
		if (Asset* found = slot->FindDescendant(name)) return found;
	}
	for (const auto& [key, world] : worldAssets) {
		if (!world.asset) continue;
		if (world.asset->GetName() == name) return world.asset;
		if (Asset* found = world.asset->FindDescendant(name)) return found;
	}
	return nullptr;
}

Player::StoreResult Player::StoreAsset(Asset* asset) {
	if (!asset) return StoreResult::Failed;
	if (asset->IsFixture()) return StoreResult::Failed; // 固定物品不能进背包、不能上手
	bool single = asset->GetCount() == 1 && asset->GetMobility() == AssetMobility::Object;

	if (!backPack && single && asset->GetBackpack()) {
		backPack = asset;
		return StoreResult::AsBackpack;
	}
	// 背包里已有同type的非容器物品：并进去(堆叠)。
	if (backPack && !asset->IsContainer() && asset->GetSize() * asset->GetCount() <= backPack->GetSpace()) {
		for (const auto& [name, content] : backPack->GetContents()) {
			if (content && content != asset && !content->IsContainer() && content->GetType() == asset->GetType()) {
				content->SetCount(content->GetCount() + asset->GetCount());
				return StoreResult::Merged;
			}
		}
	}
	if (backPack && asset->GetSize() * asset->GetCount() <= backPack->GetSpace() && backPack->AddContent(asset)) {
		return StoreResult::InBackpack;
	}
	if (single && !rightHand) {
		rightHand = asset;
		return StoreResult::RightHand;
	}
	if (single && !leftHand) {
		leftHand = asset;
		return StoreResult::LeftHand;
	}
	return StoreResult::Failed;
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
	plan.freeHands = (leftHand ? 0 : 1) + (rightHand ? 0 : 1);

	vector<Asset*> containers;
	for (Asset* root : { backPack, leftHand, rightHand }) CollectContainers(root, containers);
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
	for (const Asset* slot : { leftHand, rightHand, backPack }) {
		if (slot) total += slot->CountByType(type);
	}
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
	for (Asset** slot : { &leftHand, &rightHand, &backPack }) {
		if (remaining <= 0) break;
		Asset* asset = *slot;
		if (!asset) continue;
		if (asset->GetType() == type) {
			if (asset->GetCount() <= remaining) {
				remaining -= asset->GetCount();
				out.push_back(asset);
				*slot = nullptr;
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
