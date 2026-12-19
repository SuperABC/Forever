#pragma once

#include "industry/product.h"
#include "industry/storage.h"
#include "industry/manufacture.h"

#include "common/class.h"
#include "common/handle.h"

#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "common/archive.h"

// 一笔货物流向。from/to为nullptr表示城市外：from为空=进口，to为空=出口，否则是城内流转。
// Industry只记录"谁给谁多少货"，不涉及任何金额，付款由Society按这份流水结算，见industry.md。
struct GoodsFlow {
	Storage* from = nullptr;
	Storage* to = nullptr;
	std::string product;
	int quantity = 0;

	bool IsImport() const { return from == nullptr; }
	bool IsExport() const { return to == nullptr; }
};

class Industry {
	friend class IndustrySaveCodec;
public:
	Industry();
	~Industry(); // delete全部products/storages/manufactures

	// 按config里启用的product mod建目录，再按各Component的Room生成Storage(Room::StorageType())和
	// Manufacture(Room::ManufactureTypes()里的manufacture mod id)。先建目录后建工坊，工坊展开
	// 配方要查目录。
	void Init(const std::vector<Component*>& components);

	// 新开局调用:每个工坊的产出cache放进半天的产量。读档恢复库存时不调用。
	void SeedInitialStock();

	Product* CreateProduct(const std::string& modId);
	Product* FindProduct(const std::string& type) const;
	std::vector<Product*> GetProducts() const; // 按type字典序

	Storage* CreateStorage(const std::string& modId, const std::string& name);
	void DestroyStorage(const std::string& name);
	Storage* FindStorageByName(const std::string& name) const;

	Manufacture* CreateManufacture(const std::string& modId, const std::string& name);
	void DestroyManufacture(const std::string& name);
	Manufacture* FindManufactureByName(const std::string& name) const;

	// 某个Storage(含工坊的两个cache)所在的Room，Init按Room生成的才有，手工创建的返回nullptr。
	Room* GetStorageRoom(const Storage* storage) const;
	// 房间按storageType生成的那个仓库（不含工坊cache），没有返回nullptr。
	Storage* GetRoomStorage(const Room* room) const;
	Room* GetManufactureRoom(const Manufacture* manufacture) const;

	const std::map<std::string, Storage*>& GetStorages() const { return storages; }
	const std::map<std::string, Manufacture*>& GetManufactures() const { return manufactures; }

	void Tick(const Time& currentTime, bool crossedDay, RequestHandle* request);

	// 当天Tick产生的货物流水，下一次Tick开始时清空。
	const std::vector<GoodsFlow>& GetFlows() const { return flows; }
	// 当天各工坊结算进产出cache的产量合计（product type->数量），下一次Tick开始时清空，报表用。
	const std::map<std::string, double>& GetDailyProduction() const { return dailyProduction; }

	// 独立仓库里某种货最多放多少(份)：按上个月城内各种货的消耗比例分它的容量，只在它收得下的货之间分；上个月没有记录
	// (开局第一个月)或这些货都没有消耗时均分。不收这种货返回0。见industry.md"独立仓库的存储上限"。
	float GetDepotLimit(const Storage& depot, const std::string& type) const;

	// 以下三个由Society/Economy每天同步进来，都是派生数据，不存档，语义见industry.md。
	void SetClosedRooms(const std::unordered_set<const Room*>& rooms) { closedRooms = rooms; }
	void SetExportKeepRatio(float ratio) { exportKeepRatio = ratio; }
	void SetStaffingRatios(const std::unordered_map<const Room*, float>& ratios) { staffingRatios = ratios; }
	// 停业房间/到岗率是按哪个输入版本算的(Economy::SyncIndustry用，派生数据，不存档)。
	uint64_t GetSyncedInputsVersion() const { return syncedInputsVersion; }
	void SetSyncedInputsVersion(uint64_t version) { syncedInputsVersion = version; }

	bool ApplyChange(const Change* change, const ScriptContext& context);

private:
	// 已经为"拿不到这个mod"打过警告的id：同一个mod缺失会影响很多房间，每个id只报一次。
	std::unordered_set<std::string> warnedUnavailable;
	float exportKeepRatio = 0.5f;

	void Distribute();
	void DistributeDemand(const std::vector<Storage*>& putOnly, const std::vector<std::vector<Storage*>>& sourceLevels);
	void DistributeSupply(const std::vector<Storage*>& takeOnly, const std::vector<Storage*>& takePut);

	// 跨月：上个月的消耗换成新的存储上限依据，独立仓库里超过新上限的货直接出口。
	void RollMonth(const Time& currentTime);
	// 工厂剩下的货全部存进独立仓库，直到每个仓库都到了这种货的上限。
	void StoreSurplus(const std::vector<Storage*>& takeOnly, const std::vector<Storage*>& depots);

	struct Demand {
		Storage* dest;
		int amount;
	};
	// candidates是能满足这批需求的product，importProduct是缺口进口时买哪一种。sourceLevels按先后：前一级拿完才拿后一级，
	// 同一级里各仓库按存量比例出货。
	void Fulfil(const std::vector<std::string>& candidates, const std::string& importProduct,
		std::vector<Demand>& demands, const std::vector<std::vector<Storage*>>& sourceLevels);

	void Record(Storage* from, Storage* to, const std::string& product, int quantity);

	ProductFactory& productFactory;
	StorageFactory& storageFactory;
	ManufactureFactory& manufactureFactory;

	// 全部用有序map：物流分配的先后顺序必须确定，才能让同一份数据每次跑出同一个结果。
	std::map<std::string, Product*> products;        // 目录，key=产品type
	std::map<std::string, Storage*> storages;         // key=name，普通仓库
	std::map<std::string, Manufacture*> manufactures; // key=name

	std::unordered_map<const Storage*, Room*> storageRooms;
	std::unordered_map<const Manufacture*, Room*> manufactureRooms;
	std::unordered_map<const Room*, Storage*> roomStorages;

	std::unordered_set<const Room*> closedRooms;
	uint64_t syncedInputsVersion = 0;
	std::unordered_map<const Room*, float> staffingRatios;
	bool IsClosed(const Storage* storage) const;

	// 城内供应的消耗(份)：从工坊/独立仓库运进商店仓库和工坊原料仓的数量，不含进口(进口不经过独立仓库)；这些仓库每天只补用掉的部分，
	// 所以就等于消耗里由城内供应的那部分。状态，进存档。
	int consumptionMonth = -1; // 正在累计的月份(年*12+月)，-1=还没开始
	std::map<std::string, long long> monthConsumption, lastMonthConsumption;

	std::vector<GoodsFlow> flows;
	std::map<std::string, double> dailyProduction;
};


class Map;
class Industry;

#define SAVE_SECTION_INDUSTRY "world.industry"

// 工业域的存档读写，见industry.md。
class IndustrySaveCodec {
public:
	static void Save(const Industry& industry, SaveArchive& archive);

	// 按存档重建Industry（map必须已经恢复）。没有工业段或段损坏时返回nullptr并给出error。
	static Industry* Load(const SaveArchive& archive, const Map& map, std::string& error);
};
