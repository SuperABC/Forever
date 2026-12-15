#include "industry/industry.h"

#include "common/utility.h"
#include "common/random.h"

#include "common/registry.h"

#include "map/component.h"
#include "map/room.h"

#include <algorithm>
#include <memory>
#include <cmath>
#include <vector>
#include "common/error.h"
#include "map/map.h"
#include "common/save.h"
#include "common/implement.h"
#include "industry/product.h"

using namespace std;

Industry::Industry() :
	productFactory(Registry::Get().GetProductFactory()),
	storageFactory(Registry::Get().GetStorageFactory()),
	manufactureFactory(Registry::Get().GetManufactureFactory()) {
}

Industry::~Industry() {
	for (auto& [name, manufacture] : manufactures) delete manufacture;
	for (auto& [name, storage] : storages) delete storage;
	for (auto& [type, product] : products) delete product;
}

Product* Industry::CreateProduct(const string& modId) {
	Product* product = new Product(&productFactory, modId);
	if (!product->IsValid()) {
		if (warnedUnavailable.insert("product:" + modId).second) {
			debugf(DebugLevel::Warning, "Product %s is skipped: %s.\n", modId.c_str(), product->GetInvalidReason().c_str());
		}
		delete product;
		return nullptr;
	}

	// 目录key是product的type(FindProduct的查询键)，不假定mod id等于type。
	auto it = products.find(product->GetType());
	if (it != products.end()) {
		delete product;
		return it->second;
	}

	products.insert_or_assign(product->GetType(), product);
	return product;
}

void Industry::Init(const vector<Component*>& components) {
	vector<string> ids = productFactory.GetRegisteredIds();
	sort(ids.begin(), ids.end());
	for (const string& id : ids) CreateProduct(id);

	for (Component* component : components) {
		if (!component) continue;
		for (Room* room : component->GetRooms()) {
			if (!room) continue;
			if (room->IsStorage() && !room->StorageType().empty()) {
				Storage* storage = CreateStorage(room->StorageType(), room->GetName());
				if (storage) {
					storageRooms[storage] = room;
					roomStorages[room] = storage;
				}
			}
			if (room->IsManufacture()) {
				for (const string& type : room->ManufactureTypes()) {
					Manufacture* manufacture = CreateManufacture(type, room->GetName() + "#" + type);
					if (!manufacture) continue;
					manufactureRooms[manufacture] = room;
					storageRooms[manufacture->GetInputCache()] = room;
					storageRooms[manufacture->GetOutputCache()] = room;
				}
			}
		}
	}
}

void Industry::SeedInitialStock() {
	for (auto& [name, manufacture] : manufactures) manufacture->SeedOutputCache();
}

vector<Product*> Industry::GetProducts() const {
	vector<Product*> result;
	for (const auto& [type, product] : products) result.push_back(product);
	return result;
}

Room* Industry::GetStorageRoom(const Storage* storage) const {
	auto it = storageRooms.find(storage);
	return it != storageRooms.end() ? it->second : nullptr;
}

Storage* Industry::GetRoomStorage(const Room* room) const {
	auto it = roomStorages.find(room);
	return it != roomStorages.end() ? it->second : nullptr;
}

Room* Industry::GetManufactureRoom(const Manufacture* manufacture) const {
	auto it = manufactureRooms.find(manufacture);
	return it != manufactureRooms.end() ? it->second : nullptr;
}

Product* Industry::FindProduct(const string& type) const {
	auto it = products.find(type);
	return it != products.end() ? it->second : nullptr;
}

Storage* Industry::CreateStorage(const string& modId, const string& name) {
	auto it = storages.find(name);
	if (it != storages.end()) {
		if (Room* owner = GetStorageRoom(it->second)) roomStorages.erase(owner);
		storageRooms.erase(it->second);
		delete it->second;
		storages.erase(it);
	}

	Storage* storage = new Storage(&storageFactory, modId, name);
	if (!storage->IsValid()) {
		if (warnedUnavailable.insert("storage:" + modId).second) {
			debugf(DebugLevel::Warning, "Storage mod %s is not available (no loaded dll provides it or it is not enabled in the config): %s and every other room that asks for it get no storage.\n", modId.c_str(), name.c_str());
		}
		delete storage;
		return nullptr;
	}

	storages.insert_or_assign(name, storage);
	return storage;
}

void Industry::DestroyStorage(const string& name) {
	auto it = storages.find(name);
	if (it == storages.end()) return;
	if (Room* owner = GetStorageRoom(it->second)) roomStorages.erase(owner);
	storageRooms.erase(it->second);
	delete it->second;
	storages.erase(it);
}

Storage* Industry::FindStorageByName(const string& name) const {
	auto it = storages.find(name);
	return it != storages.end() ? it->second : nullptr;
}

Manufacture* Industry::CreateManufacture(const string& modId, const string& name) {
	auto it = manufactures.find(name);
	if (it != manufactures.end()) {
		manufactureRooms.erase(it->second);
		storageRooms.erase(it->second->GetInputCache());
		storageRooms.erase(it->second->GetOutputCache());
		delete it->second;
		manufactures.erase(it);
	}

	Manufacture* manufacture = new Manufacture(&manufactureFactory, modId, name, this);
	if (!manufacture->IsValid()) {
		if (warnedUnavailable.insert("manufacture:" + modId).second) {
			debugf(DebugLevel::Warning, "Manufacture mod %s is not available (no loaded dll provides it or it is not enabled in the config): %s and every other room that asks for it get no production line.\n", modId.c_str(), name.c_str());
		}
		delete manufacture;
		return nullptr;
	}

	manufactures.insert_or_assign(name, manufacture);
	return manufacture;
}

void Industry::DestroyManufacture(const string& name) {
	auto it = manufactures.find(name);
	if (it == manufactures.end()) return;
	manufactureRooms.erase(it->second);
	storageRooms.erase(it->second->GetInputCache());
	storageRooms.erase(it->second->GetOutputCache());
	delete it->second;
	manufactures.erase(it);
}

Manufacture* Industry::FindManufactureByName(const string& name) const {
	auto it = manufactures.find(name);
	return it != manufactures.end() ? it->second : nullptr;
}

void Industry::Tick(const Time& currentTime, bool crossedDay, RequestHandle* request) {
	if (!crossedDay) return;
	flows.clear();

	// 阶段A：全体工坊先把上一轮算出的产量结算进各自的outputCache。
	dailyProduction.clear();
	for (auto& [name, manufacture] : manufactures) {
		manufacture->WorkAccount();
		for (const auto& [type, amount] : manufacture->GetLastProduced()) dailyProduction[type] += amount;
	}

	RollMonth(currentTime);

	// 阶段B：全城物流，先需求侧再供给侧。
	Distribute();

	// 阶段C：全体工坊用调配完之后的inputCache存量+outputCache剩余空间，算今天能产
	// 几批，为下一次跨天的WorkAccount()做准备。
	// 产能波动：同一种工坊(mod id)今天共用一个期望1的随机系数，像年景好坏；各厂各自随机的话全城加起来会互相抵消。
	map<string, float> outputFactors;
	for (auto& [name, manufacture] : manufactures) outputFactors.emplace(manufacture->GetType(), manufacture->GetOutputFluctuation());
	{
		CORE_RANDOM_SCOPE("core.industry");
		for (auto& [type, factor] : outputFactors) factor = GetRandomExponential(factor);
	}
	for (auto& [name, manufacture] : manufactures) {
		if (closedRooms.count(GetManufactureRoom(manufacture))) continue; // 停业的工坊不开工
		float staffing = 1.f;
		auto staffingIt = staffingRatios.find(GetManufactureRoom(manufacture));
		if (staffingIt != staffingRatios.end()) staffing = staffingIt->second;
		manufacture->StartProduce(0.5f * (1.f + staffing) * outputFactors[manufacture->GetType()]);
	}
}

bool Industry::IsClosed(const Storage* storage) const {
	return closedRooms.count(GetStorageRoom(storage)) > 0;
}

bool Industry::ApplyChange(const Change* change, const ScriptContext& context) {
	// 占位：Industry域目前没有需要处理的Change子类。
	return false;
}

namespace {
	// 浮点存量转成整数份数：货物按整份流转，+eps避免0.9999999这类累加误差少算一份。
	int Whole(float value) {
		return value > 0.f ? static_cast<int>(floor(value + 1e-4f)) : 0;
	}

	// total份按weights的比例分：先取整，剩下的按小数部分从大到小逐份补(同分按顺序)。total<=权重之和时每份都不超过自己的权重。
	vector<long long> SplitByWeight(long long total, const vector<long long>& weights) {
		vector<long long> shares(weights.size(), 0);
		long long sum = 0;
		for (long long weight : weights) sum += weight;
		if (total <= 0 || sum <= 0) return shares;
		long long assigned = 0;
		vector<pair<long long, size_t>> remainders;
		for (size_t i = 0; i < weights.size(); i++) {
			const long long scaled = weights[i] * total;
			shares[i] = scaled / sum;
			assigned += shares[i];
			remainders.push_back({ scaled % sum, i });
		}
		stable_sort(remainders.begin(), remainders.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
		for (size_t k = 0; assigned < total && k < remainders.size(); k++, assigned++) shares[remainders[k].second]++;
		return shares;
	}
}

void Industry::Record(Storage* from, Storage* to, const string& product, int quantity) {
	if (quantity <= 0) return;
	flows.push_back({ from, to, product, quantity });
	if (from && to && !to->IsDepot()) monthConsumption[product] += quantity; // 不算进口：进口直接进商店/工坊，不可能经过独立仓库
}

float Industry::GetDepotLimit(const Storage& depot, const string& type) const {
	const Product* target = FindProduct(type);
	if (!target || !depot.AcceptsCategory(target->GetCategories())) return 0.f;
	auto consumed = [&](const string& product) {
		auto it = lastMonthConsumption.find(product);
		return it != lastMonthConsumption.end() ? it->second : 0LL;
	};
	int kinds = 0;
	long long total = 0;
	for (const auto& [product, entry] : products) {
		if (!depot.AcceptsCategory(entry->GetCategories())) continue;
		kinds++;
		total += consumed(product);
	}
	const double share = total > 0 ? static_cast<double>(consumed(type)) / total : 1.0 / kinds;
	return static_cast<float>(depot.GetCapacity() * share);
}

void Industry::RollMonth(const Time& currentTime) {
	const int month = currentTime.GetYear() * 12 + currentTime.GetMonth();
	if (month == consumptionMonth) return;
	const bool first = consumptionMonth < 0;
	consumptionMonth = month;
	if (first) return;
	lastMonthConsumption = move(monthConsumption);
	monthConsumption.clear();

	for (auto& [name, storage] : storages) {
		if (!storage->IsDepot() || IsClosed(storage)) continue;
		for (const auto& [type, product] : products) {
			const int excess = Whole(storage->GetAmount(type) - GetDepotLimit(*storage, type));
			if (excess <= 0) continue;
			storage->Output(type, static_cast<float>(excess));
			Record(storage, nullptr, type, excess);
		}
	}
}

void Industry::Distribute() {
	// 遍历顺序固定：先storages(按name)，再manufactures(按name)的input、output。
	vector<Storage*> all;
	for (auto& [name, storage] : storages) all.push_back(storage);
	for (auto& [name, manufacture] : manufactures) {
		all.push_back(manufacture->GetInputCache());
		all.push_back(manufacture->GetOutputCache());
	}

	vector<Storage*> putOnly, takeOnly, takePut;
	for (Storage* storage : all) {
		if (IsClosed(storage)) continue; // 停业房间的仓库不参与物流
		if (storage->CanPut() && !storage->CanTake()) putOnly.push_back(storage);
		else if (storage->CanTake() && !storage->CanPut()) takeOnly.push_back(storage);
		else if (storage->IsDepot()) takePut.push_back(storage);
	}

	// 取货顺序：先工厂(只能取)，不够再找独立仓库(可取可放)，再不够进口。
	DistributeDemand(putOnly, { takeOnly, takePut });
	DistributeSupply(takeOnly, takePut);
}

void Industry::DistributeDemand(const vector<Storage*>& putOnly, const vector<vector<Storage*>>& sourceLevels) {
	// 先精确product需求：product id -> 各需求方的缺口。
	map<string, vector<Demand>> precise;
	for (Storage* dest : putOnly) {
		for (const auto& [productId, ratio] : dest->GetProductDemand()) {
			int target = Whole(ratio * dest->GetCapacity());
			int have = Whole(dest->GetAmount(productId));
			int amount = min(max(0, target - have), Whole(dest->GetSpace()));
			if (amount > 0) precise[productId].push_back({ dest, amount });
		}
	}
	for (auto& [productId, demands] : precise) {
		Fulfil({ productId }, productId, demands, sourceLevels);
	}

	// 再服务类型需求：某类服务下所有product的存量合计与目标的差额。
	vector<Product*> products = GetProducts();
	map<string, vector<Demand>> byType;
	for (Storage* dest : putOnly) {
		for (const auto& [serviceType, ratio] : dest->GetServiceTypeDemand()) {
			int have = 0;
			for (Product* product : products) {
				if (product->GetServiceType() == serviceType) have += Whole(dest->GetAmount(product->GetType()));
			}
			int target = Whole(ratio * dest->GetCapacity());
			int amount = min(max(0, target - have), Whole(dest->GetSpace()));
			if (amount > 0) byType[serviceType].push_back({ dest, amount });
		}
	}
	for (auto& [serviceType, demands] : byType) {
		vector<string> candidates;
		string importProduct;
		int64_t cheapest = 0;
		for (Product* product : products) {
			if (product->GetServiceType() != serviceType) continue;
			candidates.push_back(product->GetType());
			// 缺口进口买最便宜的那一种。
			if (importProduct.empty() || product->GetImportPrice() < cheapest) {
				importProduct = product->GetType();
				cheapest = product->GetImportPrice();
			}
		}
		if (candidates.empty()) continue;
		Fulfil(candidates, importProduct, demands, sourceLevels);
	}
}

void Industry::Fulfil(const vector<string>& candidates, const string& importProduct,
	vector<Demand>& demands, const vector<vector<Storage*>>& sourceLevels) {
	long long total = 0;
	vector<long long> wanted;
	for (const Demand& d : demands) {
		wanted.push_back(d.amount);
		total += d.amount;
	}
	if (total <= 0) return;

	// 逐级出货：前一级不够才轮到后一级；同一级里按存量比例分摊，不会总是先掏空名字靠前的那一家。
	struct Lot { Storage* source; string product; int amount; };
	vector<Lot> lots;
	long long missing = total;
	for (const vector<Storage*>& sources : sourceLevels) {
		vector<Lot> level;
		vector<long long> stocks;
		long long supply = 0;
		for (Storage* source : sources) {
			for (const string& product : candidates) {
				const int amount = Whole(source->GetAmount(product));
				if (amount <= 0) continue;
				level.push_back({ source, product, amount });
				stocks.push_back(amount);
				supply += amount;
			}
		}
		const long long taken = min(missing, supply);
		const vector<long long> shares = SplitByWeight(taken, stocks);
		for (size_t i = 0; i < level.size(); i++) {
			if (shares[i] <= 0) continue;
			level[i].amount = static_cast<int>(shares[i]);
			lots.push_back(level[i]);
		}
		missing -= taken;
	}

	// 内部供给按统一满足比例分给各需求方，没满足的部分直接进口(从城外直接进这一家，不经过独立仓库，不限量)。
	const vector<long long> share = SplitByWeight(total - missing, wanted);
	size_t next = 0;
	for (size_t i = 0; i < demands.size(); i++) {
		Storage* dest = demands[i].dest;
		int need = static_cast<int>(share[i]);
		int received = 0;
		while (need > 0 && next < lots.size()) {
			Lot& lot = lots[next];
			const int give = min({ need, lot.amount, Whole(dest->GetSpace()) });
			if (give <= 0) break; // 这一家装满了
			lot.source->Output(lot.product, static_cast<float>(give));
			dest->Input(lot.product, static_cast<float>(give));
			Record(lot.source, dest, lot.product, give);
			lot.amount -= give;
			need -= give;
			received += give;
			if (lot.amount <= 0) next++;
		}

		const int toImport = min(demands[i].amount - received, Whole(dest->GetSpace()));
		if (toImport > 0) {
			dest->Input(importProduct, static_cast<float>(toImport));
			Record(nullptr, dest, importProduct, toImport);
		}
	}
}

void Industry::DistributeSupply(const vector<Storage*>& takeOnly, const vector<Storage*>& takePut) {
	StoreSurplus(takeOnly, takePut);

	// 独立仓库放不下了(满了或到了这种货的上限)还剩的才谈得上出口：只出口超出exportKeepRatio*容量的部分，各货物按存量占比分摊这份超出量，其余留在工厂。
	for (Storage* src : takeOnly) {
		vector<string> types;
		float total = 0.f;
		for (const auto& [type, amount] : src->GetStock()) {
			types.push_back(type);
			total += amount;
		}
		sort(types.begin(), types.end());

		float movableRatio = total > 0.f ? max(0.f, (total - exportKeepRatio * src->GetCapacity()) / total) : 0.f;
		if (movableRatio <= 0.f) continue;

		for (const string& type : types) {
			const int amount = Whole(src->GetAmount(type) * movableRatio);
			if (amount <= 0) continue;
			src->Output(type, static_cast<float>(amount));
			Record(src, nullptr, type, amount);
		}
	}
}

void Industry::StoreSurplus(const vector<Storage*>& takeOnly, const vector<Storage*>& depots) {
	// 工厂内销之后剩下的货全部存进独立仓库，每个仓库每种货不超过GetDepotLimit(否则长期过剩的那种货会慢慢占满，别的货进不去)。
	// 各仓库按还能放多少的比例分；空间不够时各种货按数量比例缩减，不让名字靠前的货占满。
	struct Offer { vector<Storage*> sources; vector<long long> amounts; long long total = 0; };
	map<string, Offer> offers; // 产品 -> 各工厂剩多少
	for (Storage* src : takeOnly) {
		for (const auto& [type, stock] : src->GetStock()) {
			const int amount = Whole(stock);
			if (amount <= 0 || !FindProduct(type)) continue;
			Offer& offer = offers[type];
			offer.sources.push_back(src);
			offer.amounts.push_back(amount);
			offer.total += amount;
		}
	}
	if (offers.empty() || depots.empty()) return;

	vector<long long> space;
	for (Storage* depot : depots) space.push_back(Whole(depot->GetSpace()));
	map<string, vector<long long>> placed; // 产品 -> 每个仓库放多少
	map<string, vector<double>> wishes;
	vector<double> wishTotal(depots.size(), 0.0);
	map<string, vector<long long>> quota; // 产品 -> 每个仓库今天还能放多少这种货
	for (const auto& [type, offer] : offers) {
		for (size_t d = 0; d < depots.size(); d++) {
			quota[type].push_back(min<long long>(space[d], Whole(GetDepotLimit(*depots[d], type) - depots[d]->GetAmount(type))));
		}
	}
	for (const auto& [type, offer] : offers) {
		vector<double>& wish = wishes[type];
		wish.assign(depots.size(), 0.0);
		placed[type].assign(depots.size(), 0);
		double accepting = 0.0;
		for (long long room : quota[type]) accepting += static_cast<double>(room);
		if (accepting <= 0.0) continue;
		for (size_t d = 0; d < depots.size(); d++) {
			wish[d] = min(static_cast<double>(quota[type][d]), offer.total * (quota[type][d] / accepting));
			wishTotal[d] += wish[d];
		}
	}
	map<string, long long> remaining;
	for (const auto& [type, offer] : offers) remaining[type] = offer.total;
	vector<long long> room = space;
	auto place = [&](const string& type, size_t d, long long amount) {
		amount = min({ amount, remaining[type], room[d], quota[type][d] - placed[type][d] });
		if (amount <= 0) return;
		placed[type][d] += amount;
		remaining[type] -= amount;
		room[d] -= amount;
	};
	for (const auto& [type, wish] : wishes) {
		for (size_t d = 0; d < depots.size(); d++) {
			if (wish[d] <= 0.0) continue;
			place(type, d, static_cast<long long>(wish[d] * min(1.0, space[d] / wishTotal[d])));
		}
	}
	// 取整剩下的再依次补，保证仓库真的放不下了才轮到出口。
	for (const auto& [type, offer] : offers) {
		for (size_t d = 0; d < depots.size(); d++) place(type, d, remaining[type]);
	}

	// 每种货各工厂按剩货比例出，依次装进各仓库。
	for (const auto& [type, offer] : offers) {
		vector<long long> shares = SplitByWeight(offer.total - remaining[type], offer.amounts);
		size_t s = 0;
		for (size_t d = 0; d < depots.size(); d++) {
			long long left = placed[type][d];
			while (left > 0 && s < shares.size()) {
				const int give = static_cast<int>(min(left, shares[s]));
				if (give > 0) {
					offer.sources[s]->Output(type, static_cast<float>(give));
					depots[d]->Input(type, static_cast<float>(give));
					Record(offer.sources[s], depots[d], type, give);
					left -= give;
					shares[s] -= give;
				}
				if (shares[s] <= 0) s++;
			}
		}
	}
}


using namespace std;

namespace {
	int VersionOf(const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
	}

	void WriteStock(const unordered_map<string, float>& stock, ByteWriter& w) {
		vector<string> types;
		for (const auto& [type, amount] : stock) types.push_back(type);
		sort(types.begin(), types.end());
		w.U32(static_cast<uint32_t>(types.size()));
		for (const string& type : types) {
			w.Str(type);
			w.F32(stock.at(type));
		}
	}

	void ReadStock(unordered_map<string, float>& stock, ByteReader& r) {
		stock.clear();
		uint32_t count = r.U32();
		for (uint32_t i = 0; i < count && !r.Failed(); i++) {
			string type = r.Str();
			stock[type] = r.F32();
		}
	}
}

void IndustrySaveCodec::Save(const Industry& industry, SaveArchive& archive) {
	ByteWriter w;

	w.U32(static_cast<uint32_t>(industry.products.size()));
	for (const auto& [type, product] : industry.products) {
		w.Str(type);
		w.I64(product->GetWholesalePrice());
	}

	w.U32(static_cast<uint32_t>(industry.storages.size()));
	for (const auto& [name, storage] : industry.storages) {
		w.Str(name);
		WriteStock(storage->stock, w);
	}

	w.U32(static_cast<uint32_t>(industry.manufactures.size()));
	for (const auto& [name, manufacture] : industry.manufactures) {
		w.Str(name);
		WriteStock(manufacture->inputCache->stock, w);
		WriteStock(manufacture->outputCache->stock, w);

		vector<string> targets;
		for (const auto& [target, batches] : manufacture->pendingProduction) targets.push_back(target);
		sort(targets.begin(), targets.end());
		w.U32(static_cast<uint32_t>(targets.size()));
		for (const string& target : targets) {
			w.Str(target);
			w.I32(manufacture->pendingProduction.at(target));
		}
	}

	// 2026-12-15追加：城内消耗，独立仓库的存储上限按它算。旧存档没有这一段，从当月重新累计。
	w.I32(industry.consumptionMonth);
	for (const auto* consumption : { &industry.monthConsumption, &industry.lastMonthConsumption }) {
		w.U32(static_cast<uint32_t>(consumption->size()));
		for (const auto& [type, quantity] : *consumption) {
			w.Str(type);
			w.I64(quantity);
		}
	}

	archive.SetBinary(SAVE_SECTION_INDUSTRY, VersionOf(SAVE_SECTION_INDUSTRY), w.Take());
}

Industry* IndustrySaveCodec::Load(const SaveArchive& archive, const Map& map, string& error) {
	const SaveSection* section = archive.Find(SAVE_SECTION_INDUSTRY);
	if (!section) {
		error = "the save has no section '" SAVE_SECTION_INDUSTRY "'";
		return nullptr;
	}

	try {
		// Init(按地图生成仓库/工坊，会调mod)也可能抛异常，放进try里由guard统一释放。
		unique_ptr<Industry> guard(new Industry());
		Industry* industry = guard.get();
		industry->Init(map.GetAllComponents());
		ByteReader r(section->data);

		uint32_t productCount = r.U32();
		for (uint32_t i = 0; i < productCount && !r.Failed(); i++) {
			string type = r.Str();
			int64_t price = r.I64();
			if (Product* product = industry->FindProduct(type)) product->SetWholesalePrice(price);
		}

		// 存档里有、当前世界已经没有的仓库/工坊（mod变了）直接丢弃库存。
		uint32_t storageCount = r.U32();
		for (uint32_t i = 0; i < storageCount && !r.Failed(); i++) {
			string name = r.Str();
			Storage* storage = industry->FindStorageByName(name);
			unordered_map<string, float> stock;
			ReadStock(stock, r);
			if (storage) storage->stock = stock;
		}

		uint32_t manufactureCount = r.U32();
		for (uint32_t i = 0; i < manufactureCount && !r.Failed(); i++) {
			string name = r.Str();
			Manufacture* manufacture = industry->FindManufactureByName(name);
			unordered_map<string, float> input, output;
			ReadStock(input, r);
			ReadStock(output, r);
			unordered_map<string, int> pending;
			uint32_t pendingCount = r.U32();
			for (uint32_t k = 0; k < pendingCount && !r.Failed(); k++) {
				string target = r.Str();
				pending[target] = r.I32();
			}
			if (manufacture) {
				manufacture->inputCache->stock = input;
				manufacture->outputCache->stock = output;
				manufacture->pendingProduction = pending;
			}
		}

		if (!r.Failed() && !r.AtEnd()) {
			industry->consumptionMonth = r.I32();
			for (auto* consumption : { &industry->monthConsumption, &industry->lastMonthConsumption }) {
				const uint32_t count = r.U32();
				for (uint32_t i = 0; i < count && !r.Failed(); i++) {
					const string type = r.Str();
					(*consumption)[type] = r.I64();
				}
			}
		}

		if (r.Failed()) {
			error = "the industry section is truncated";
			return nullptr;
		}
		return guard.release();
	}
	catch (...) {
		error = "industry load failed: " + DescribeCurrentException().ToLine();
		return nullptr;
	}
}


// 产业类请求，见implement.md。




namespace {
	// GET product info {type} -> {retail_price, import_price, export_price, service_type, service_quality}
	RequestStatus GetProductInfo(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.industry, "industry", response);
		const string type = params["type"].AsString();
		Product* product = context.industry->FindProduct(type);
		if (!product) return Fail(response, RequestStatus::NotFound, "product not found: " + type);
		response["retail_price"] = static_cast<long long>(product->GetRetailPrice());
		response["import_price"] = static_cast<long long>(product->GetImportPrice());
		response["export_price"] = static_cast<long long>(product->GetExportPrice());
		response["service_type"] = product->GetServiceType();
		response["service_quality"] = static_cast<double>(product->GetServiceQuality());
		return RequestStatus::Ok;
	}
}

void RegisterIndustryRequests(RequestRoutes& routes) {
	routes.Get("product info", &GetProductInfo);
}
