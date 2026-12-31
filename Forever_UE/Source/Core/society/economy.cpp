#include "society/economy.h"

#include <atomic>

#include "common/error.h"
#include "common/utility.h"
#include "story/change.h"
#include "story/expression.h"

#include "common/random.h"
#include "common/registry.h"

#include "society/society.h"
#include "society/organization.h"
#include "society/job.h"
#include "society/emigration.h"
#include "society/service.h"
#include "industry/industry.h"
#include "map/component.h"
#include "map/room.h"
#include "map/building.h"
#include "map/map.h"
#include "traffic/traffic.h"
#include "populace/citizen.h"
#include "populace/populace.h"
#include "populace/household.h"
#include "populace/scheduler.h"
#include "story/script.h"
#include "player/player.h"
#include "player/asset.h"
#include "industry/product.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>


using namespace std;

namespace {
	// 选服务档位时质量的权重指数：买得起的各档按 质量^它 随机选。越大越集中在最好的一档，1=按质量成正比。
	constexpr double kTierPreference = 2.0;

	// 出口负反馈系数 f = 0.5·e^(−k·(r−1))，r=注资比(城里全部的钱/开局注资，开局为1)，商品出口和服务出口共用。
	// 开局f=0.5；城里的钱每多开局的1倍，出口乘e^(−k)。没有硬上限：出口一路降到和进口+离城带走的钱相当时自然平衡。
	// 2026-12-12从1/(1+r)换成指数(1/(1+r)衰减太慢，平衡点要到r≈21)。
	constexpr double kExportDecay = 0.5;
	double ExportFactor(double injectionRatio) {
		return 0.5 * exp(-kExportDecay * (injectionRatio - 1.0));
	}

	// 增发：总股本最多涨到初始发行量的4倍（是否增发、增发多少由mod在MonthlySettle里决定）。
	constexpr int64_t kMaxShareMultiple = 4;

	// 月结时让mod看一眼现状并就地调整岗位计划/分红率/增发股数，再按计划对账岗位。
	void SettleOrganization(Society& society, Organization* organization, int64_t balance, int64_t profit,
		MonthlyReport& report) {
		OrganizationMod* mod = organization->GetMod();
		vector<Room*> rooms = organization->WorkspaceRooms();
		vector<string> names;
		names.reserve(rooms.size());
		for (const Room* room : rooms) names.push_back(room->GetName());
		vector<RoomState> roomStates(rooms.size());
		for (size_t i = 0; i < rooms.size(); i++) {
			roomStates[i].room = names[i].c_str();
			roomStates[i].capacity = rooms[i]->WorkspaceCapacity();
		}

		OrganizationMonthlyState state;
		state.balance = balance;
		state.profit = profit;
		state.initialFunds = mod->initialFunds;
		state.totalShares = organization->GetTotalShares();
		state.treasuryShares = organization->TreasuryShares();
		state.sharePrice = society.GetMarket().Price(society.GetLedger(), organization);
		state.employees = organization->EmployeeCount();
		state.positions = organization->OpenPositionCount();
		state.rooms = roomStates.data();
		state.roomCount = static_cast<int>(roomStates.size());

		mod->issueShares = 0;
		MOD_CALL(mod, mod->MonthlySettle(state));
		// 没有岗位计划的mod（外部Mod、不设计岗位的组织）不动岗位。
		if (!mod->vacancies.empty()) {
			Organization::JobChange change = organization->ReconcileJobs();
			report.positionsOpened += change.opened;
			report.positionsClosed += change.closed;
			report.dismissed += change.dismissed;
		}
	}

	// 一笔钱平均分成n份，余数（分）依次多给前几份，总额不变。
	vector<int64_t> SplitEvenly(int64_t amount, size_t parts) {
		vector<int64_t> shares(parts, parts ? amount / static_cast<int64_t>(parts) : 0);
		for (size_t i = 0; parts && i < static_cast<size_t>(amount % static_cast<int64_t>(parts)); i++) shares[i]++;
		return shares;
	}

	struct Provider {
		Organization* organization = nullptr;
		ServiceOffer offer;
		int quota = 0;
		int sold = 0;
		int64_t revenue = 0;
		int exported = 0; // 出口到城外的份数(组织开了exportServices)
	};

	// 组织名下的仓库：组织占用的Component里的房间生成的Storage。
	vector<Storage*> StoragesOf(const Organization* organization, const Industry& industry) {
		vector<Storage*> storages;
		for (const Component* component : organization->GetComponents()) {
			if (!component) continue;
			for (const Room* room : component->GetRooms()) {
				if (Storage* storage = industry.GetRoomStorage(room)) storages.push_back(storage);
			}
		}
		return storages;
	}

	int StockOf(const vector<Storage*>& storages, const string& type) {
		float total = 0.f;
		for (const Storage* storage : storages) total += storage->GetAmount(type);
		return total > 0.f ? static_cast<int>(total + 1e-4f) : 0;
	}
}

DailyReport Economy::Daily(Society& society, Industry& industry, const std::vector<Room*>& rooms,
	const std::vector<Citizen*>& citizens, const Time& time, RequestHandle* request,
	const Citizen* protectedCitizen, Map* map, Traffic* traffic) {
	DailyReport report;

	// 跨月先把上个月的分红结掉，再开始今天的日结。
	int monthKey = time.GetYear() * 12 + time.GetMonth();
	if (society.GetLastMonthKey() == 0) {
		society.SetLastMonthKey(monthKey);
	}
	else if (monthKey != society.GetLastMonthKey()) {
		report.month = Monthly(society, rooms, time, protectedCitizen, report, map, traffic);
		society.SetLastMonthKey(monthKey);
	}

	UpdateBankruptcies(society, citizens, time, report);
	report.hired = society.MatchUnemployed(citizens, time);
	SyncIndustry(society, industry);

	report.goods = Settlement::SettleGoods(society, industry);
	RunServices(society, industry, rooms, request, time, report, protectedCitizen);
	report.rent = Settlement::PayRents(society, rooms, time);
	PayWages(society, report);
	PaySubsidies(society, citizens, time, report);

	// 金融：国债到期还本，市民存取款/挂股票单，撮合成交，最后政府账户为负时发债/印钞补缺口。
	Treasury& treasury = society.GetTreasury();
	treasury.AdvanceDay();
	report.bondRepaid = treasury.RepayMatured(society.GetLedger());
	report.invest = Investor::Daily(society, citizens, time, treasury.GetDay());
	report.stock = society.GetMarket().Clear(society.GetLedger(), treasury, society.GetOrganizations());
	FundGovernment(society, citizens, time, report);
	return report;
}

void Economy::FundGovernment(Society& society, const vector<Citizen*>& citizens, const Time& now,
	DailyReport& report) {
	Ledger& ledger = society.GetLedger();
	const GovernmentPolicy& policy = society.GetPolicy();
	int64_t shortfall = -ledger.Balance(Holder::Government());
	if (shortfall <= 0) return;

	// 先向市民发国债，利率比存款高。募集的钱进政府账户，但同时记国债负债，不会抬高净头寸。
	report.bondIssued = Investor::SubscribeBonds(society, citizens, now, shortfall,
		policy.depositRateBp + policy.bondPremiumBp, policy.bondTermDays);
	// 按账户重新算缺口，不能减去发行额：用存款认购的那部分只是存款变成国债，政府一进一出，没有真的进账。
	shortfall = -ledger.Balance(Holder::Government());

	// 国债补不满的缺口直接印钞：城市外账户直接打给政府，没有负债，净头寸随之回升。
	if (shortfall > 0) {
		ledger.Transfer(Holder::Outside(), Holder::Government(), shortfall, Flow::PRINT_MONEY);
		report.moneyPrinted = shortfall;
	}
}

void Economy::RunServices(Society& society, Industry& industry, const vector<Room*>& rooms,
	RequestHandle* request, const Time& now, DailyReport& report, const Citizen* protectedCitizen) {
	Ledger& ledger = society.GetLedger();

	vector<string> stockTypes;
	for (Product* product : industry.GetProducts()) stockTypes.push_back(product->GetType());

	// 当日送货目的地(只是给脚本的视觉任务数据，不影响实际物流)：组织自己的仓库发往别的建筑、且目的建筑有停车位的城内流向，
	// 按目的建筑合并(一栋建筑一天一趟)。只看目的建筑有没有停车位，不看房间类型。
	struct DeliveryDestination {
		const Building* building;
		string address; // 目的存储房间地址(LocateRoom可解析)
		int quantity;
	};
	unordered_map<const Organization*, vector<DeliveryDestination>> deliveries;
	for (const GoodsFlow& flow : industry.GetFlows()) {
		if (!flow.from || !flow.to || flow.quantity <= 0) continue;
		const Room* fromRoom = industry.GetStorageRoom(flow.from);
		const Room* toRoom = industry.GetStorageRoom(flow.to);
		if (!fromRoom || !toRoom) continue;
		const Building* fromBuilding = fromRoom->GetParentBuilding();
		const Building* toBuilding = toRoom->GetParentBuilding();
		if (!toBuilding || toBuilding == fromBuilding) continue;
		bool hasParking = false;
		for (const Room* candidate : toBuilding->GetRooms()) {
			if (candidate && !candidate->GetParkingSlots().empty()) { hasParking = true; break; }
		}
		if (!hasParking) continue;
		Holder owner = society.OwnerOf(fromRoom);
		if (owner.kind != Holder::ORGANIZATION || !owner.ref) continue;
		vector<DeliveryDestination>& list = deliveries[static_cast<const Organization*>(owner.ref)];
		auto found = std::find_if(list.begin(), list.end(), [&](const DeliveryDestination& d) { return d.building == toBuilding; });
		if (found != list.end()) found->quantity += flow.quantity;
		else list.push_back({ toBuilding, toRoom->GetAddress(), flow.quantity });
	}

	// 一、把各组织仓库里的货物写进它的script：self.stock.<货物类型> = 整数库存。
	unordered_map<Organization*, unordered_map<string, int>> before;
	vector<Organization*> sellers;
	for (Organization* organization : society.GetOrganizations()) {
		if (!organization->GetMod() || !organization->GetScript() || organization->IsBankrupt()) continue;
		sellers.push_back(organization);
		// 在岗人数写进脚本(self.employees)，供没有库存的服务型组织按人数算产能。
		int employees = 0;
		for (const Job* job : organization->GetJobs()) {
			if (job && job->IsOpen() && job->GetOccupant()) employees++;
		}
		organization->GetScript()->SetValue("employees", ValueType(employees));
		// 当日送货目的地：self.delivery.count、self.delivery[i].address、self.delivery[i].quantity(脚本用$$(表达式)按下标读)。
		{
			Script* script = organization->GetScript();
			const vector<DeliveryDestination> empty;
			auto listIt = deliveries.find(organization);
			const vector<DeliveryDestination>& list = listIt != deliveries.end() ? listIt->second : empty;
			const ValueType* oldCount = script->FindValue("delivery.count");
			int previous = oldCount && std::holds_alternative<int>(*oldCount) ? std::get<int>(*oldCount) : 0;
			script->SetValue("delivery.count", ValueType(static_cast<int>(list.size())));
			for (int i = 0; i < static_cast<int>(list.size()); i++) {
				script->SetValue("delivery[" + to_string(i) + "].address", ValueType(list[i].address));
				script->SetValue("delivery[" + to_string(i) + "].quantity", ValueType(list[i].quantity));
			}
			for (int i = static_cast<int>(list.size()); i < previous; i++) {
				script->RemoveValue("delivery[" + to_string(i) + "].address", false);
				script->RemoveValue("delivery[" + to_string(i) + "].quantity", false);
			}
		}
		vector<Storage*> storages = StoragesOf(organization, industry);
		for (const string& type : stockTypes) {
			int stock = StockOf(storages, type);
			before[organization][type] = stock;
			organization->GetScript()->SetValue("stock." + type, ValueType(stock));
		}
	}

	// 二、收集全城组织当日能提供的服务，按服务类型归类。
	map<string, vector<Provider>> providers;
	for (Organization* organization : sellers) {
		OrganizationMod* mod = organization->GetMod();
		MOD_CALL(mod, mod->CollectServices(organization->GetScript(), stockTypes, request));
		for (const ServiceOffer& offer : mod->services) {
			if (offer.capacity <= 0) continue;
			Provider provider;
			provider.organization = organization;
			provider.offer = offer;
			providers[offer.type].push_back(provider);
		}
	}

	// 三、市民的需求(service mod声明，按大类)：未被操控的市民每人每个大类记一个需求值，大类今天有供给者时先涨当天的
	// DailyDemand(不超过上限)，再按整数部分去买；今天没有供给者的大类不涨(没有理发店就没有理发需求)。玩家(protectedCitizen)
	// 不在这里涨也不在这里买，他的需求值由Society::TickPlayerServices按百分数推进。
	// 选档：单位预算=Budget(整户余额)÷整户今天这个大类要买的总份数，Budget用这个市民所属的service；在"质量->当日最低单价"
	// 档位表里单价<=单位预算的各档中随机选一档，权重=质量的kTierPreference次方：多数时候去最好的，偶尔去便宜的；
	// 一档都够不着就取最低档(账户允许为负)。选好之后再问这个市民的scheduler要不要改(SchedulerMod::SelectService)。
	struct Need {
		Household* household;
		Citizen* citizen;
		int quantity;
		float tier;    // 选定的质量档(这一轮愿意接受的最高质量)
		float maxTier; // 买得起的最高质量档，选定的档卖完了退到它再分一轮
		int remaining;
	};
	map<string, vector<Need>> needs;
	const vector<Society::ServiceCategory>& categories = society.GetServiceCategories();
	vector<map<float, int64_t>> tierPrices(categories.size()); // 每个大类：质量 -> 当日该质量的最低单价
	for (size_t c = 0; c < categories.size(); c++) {
		for (const Provider& provider : providers[categories[c].id]) {
			auto it = tierPrices[c].find(provider.offer.quality);
			if (it == tierPrices[c].end() || provider.offer.unitPrice < it->second) tierPrices[c][provider.offer.quality] = provider.offer.unitPrice;
		}
	}
	vector<vector<ServiceOption>> tierOptions(categories.size()); // 同一份档位表，按质量从低到高，交给scheduler看
	for (size_t c = 0; c < categories.size(); c++) {
		for (const auto& [quality, price] : tierPrices[c]) tierOptions[c].push_back({ price, quality });
	}
	// 需求波动(ServiceMod::personalFluctuation/cityFluctuation)：全城系数每种服务今天抽一次，个人系数每人每种服务抽一次，
	// 都只乘在今天涨的需求上；上限和玩家的百分数仍按不波动的DailyDemand算。
	auto fluctuate = [](float amplitude) {
		if (amplitude <= 0.f) return 1.f;
		CORE_RANDOM_SCOPE("core.service");
		constexpr int kSteps = 1 << 30;
		return 1.f + amplitude * (2.f * static_cast<float>(GetRandom(kSteps)) / kSteps - 1.f);
	};
	auto pickTier = [](const map<float, int64_t>& tiers, int64_t unitBudget, float& maxTier) {
		vector<pair<float, double>> affordable; // 质量从低到高 -> 权重
		double total = 0.0;
		for (const auto& [quality, price] : tiers) {
			if (price > unitBudget) continue;
			maxTier = quality;
			affordable.push_back({ quality, pow(max(0.0, static_cast<double>(quality)), kTierPreference) });
			total += affordable.back().second;
		}
		if (affordable.size() < 2 || total <= 0.0) return maxTier;
		CORE_RANDOM_SCOPE("core.service");
		constexpr int kSteps = 1 << 30;
		double pick = total * GetRandom(kSteps) / kSteps;
		for (const auto& [quality, weight] : affordable) {
			pick -= weight;
			if (pick < 0.0) return quality;
		}
		return maxTier;
	};
	unordered_map<const Service*, float> cityFactors;
	for (size_t c = 0; c < categories.size(); c++) {
		if (tierPrices[c].empty()) continue;
		for (const Service* service : categories[c].services) cityFactors[service] = fluctuate(service->CityFluctuation());
	}
	for (const Room* room : rooms) {
		if (!room || !room->IsResidence()) continue;
		for (Household* household : room->GetHouseholds()) {
			if (household->HasStoryMember()) continue; // 剧情角色只由脚本安排，不自动买服务
			vector<Citizen*> members;
			int64_t wealth = 0; // 整户财富：全体成员的余额+存款+国债本金(同DailyDemand的财富口径；只看活期时投资逻辑把钱都转走了，高档服务没人买得起)
			for (Citizen* member : household->GetMembers()) {
				if (!member || !member->IsActive()) continue;
				wealth += society.WealthOf(member);
				if (member != protectedCitizen) members.push_back(member);
			}
			for (size_t c = 0; c < categories.size(); c++) {
				if (tierPrices[c].empty()) continue; // 今天没有供给者：不涨需求
				const string& category = categories[c].id;
				vector<pair<Citizen*, int>> buys;
				int householdQuantity = 0;
				for (Citizen* member : members) {
					Service* service = society.AssignedService(member, c);
					const float daily = service->DailyDemand(society.WealthOf(member), member->GetAge(now));
					const float grown = daily * cityFactors[service] * fluctuate(service->PersonalFluctuation());
					const float demand = min(society.GetServiceDemand(member, c) + grown, service->MaxDemand(daily));
					member->SetServiceDemand(category, demand);
					const int quantity = static_cast<int>(floor(demand));
					if (quantity <= 0) continue;
					buys.push_back({ member, quantity });
					householdQuantity += quantity;
				}
				for (const auto& [member, quantity] : buys) {
					const int64_t unitBudget = society.AssignedService(member, c)->Budget(wealth) / householdQuantity;
					float maxTier = tierPrices[c].begin()->first;
					float tier = pickTier(tierPrices[c], unitBudget, maxTier);
					if (Scheduler* scheduler = member->GetScheduler()) {
						const vector<ServiceOption>& options = tierOptions[c];
						int assigned = 0;
						while (options[assigned].quality != tier) assigned++;
						tier = options[scheduler->SelectService(category, options, society.WealthOf(member), assigned)].quality;
						maxTier = max(maxTier, tier);
					}
					needs[category].push_back({ household, member, quantity, tier, maxTier, quantity });
				}
			}
		}
	}

	// 四、按质量档从高到低填充：供给按质量分组，从最高质量组往低处理；一组只能服务所选质量档>=该组质量的需求，
	// 高质量供给剩余不会去服务更低档的需求，也就不会提供超过预算的服务。同一组内多家提供者按份数比例分，
	// 需求按所选档从高到低依次领取。选的档(和更低的档)都卖完了的，第二轮放宽到买得起的最高档再分一次。
	// 还没买到的计入unmet，但份数留在市民的需求值里，下次再买。
	for (auto& [type, typeNeeds] : needs) {
		ServiceStat& stat = report.services[type];
		for (const Need& need : typeNeeds) stat.demand += need.quantity;

		vector<Provider>& typeProviders = providers[type];
		map<float, vector<Provider*>, greater<float>> groups;
		for (Provider& provider : typeProviders) groups[provider.offer.quality].push_back(&provider);

		for (int pass = 0; pass < 2; pass++) {
			vector<Need*> order;
			for (Need& need : typeNeeds) {
				if (pass == 1) need.tier = need.maxTier;
				if (need.remaining > 0) order.push_back(&need);
			}
			stable_sort(order.begin(), order.end(), [](const Need* a, const Need* b) { return a->tier > b->tier; });

			for (auto& [quality, group] : groups) {
				long long capacity = 0;
				for (const Provider* provider : group) capacity += provider->offer.capacity - provider->sold;
				long long demand = 0;
				for (const Need* need : order) {
					if (need->tier >= quality) demand += need->remaining;
				}
				if (capacity <= 0 || demand <= 0) continue;

				// 本组总售出份数按组内提供者份数比例分成quota，余数按小数部分从大到小逐份补。
				long long total = min(demand, capacity);
				long long assigned = 0;
				vector<pair<long long, size_t>> remainders;
				for (size_t i = 0; i < group.size(); i++) {
					long long scaled = total * (group[i]->offer.capacity - group[i]->sold);
					group[i]->quota = static_cast<int>(scaled / capacity);
					assigned += group[i]->quota;
					remainders.push_back({ scaled % capacity, i });
				}
				stable_sort(remainders.begin(), remainders.end(),
					[](const auto& a, const auto& b) { return a.first > b.first; });
				for (size_t k = 0; assigned < total && k < remainders.size(); k++, assigned++) {
					group[remainders[k].second]->quota++;
				}

				// 五、各条需求依次从本组配额里买：所在户的成年成员按各自财富(同选档预算的口径)等比例付款(2026-12-12起，之前均摊)。
				for (Need* need : order) {
					if (need->tier < quality || need->remaining <= 0) continue;
					vector<Citizen*> payers = need->household->GetAdults(now);
					if (payers.empty()) {
						for (Citizen* member : need->household->GetMembers()) {
							if (member && member->IsActive()) payers.push_back(member);
						}
					}
					for (Provider* provider : group) {
						if (need->remaining <= 0) break;
						int take = min(need->remaining, provider->quota);
						if (take <= 0) continue;

						int64_t cost = provider->offer.unitPrice * take;
						vector<int64_t> shares = society.SplitByWealth(cost, payers);
						for (size_t k = 0; k < payers.size(); k++) {
							society.Pay(Holder::Of(payers[k]), Holder::Of(provider->organization), shares[k], Flow::SERVICE_PURCHASE);
						}
						provider->quota -= take;
						provider->sold += take;
						provider->revenue += cost;
						need->remaining -= take;
						stat.soldByQuality[quality] += take;
					}
				}
			}
		}
		for (const Need& need : typeNeeds) {
			stat.unmet += need.remaining;
			// 买到几份，需求值就减几份。
			const int bought = need.quantity - need.remaining;
			if (bought > 0) {
				float demand = 0.f;
				need.citizen->FindServiceDemand(type, demand);
				need.citizen->SetServiceDemand(type, demand - static_cast<float>(bought));
			}
		}
	}

	// 六、服务出口(组织mod开了exportServices)：卖给市内之后，剩下的产能按
	//   出口份数 = 产能 × ln(2−x) × f，f=ExportFactor(注资比)
	// 卖到城外。x=当天卖给市内的份数/产能，市内卖得越多出口越少，卖光就不出口；ln(2−x)=ln(1+(1−x))≤1−x，所以不会超过剩下的产能。
	// f和商品出口同一个总量负反馈(SyncIndustry里出口阈值=1−f)：城里的钱越多，出口越少。
	// 单价=市内单价(2026-12-12从一半改成相等：份数已经被上面的公式限制，不在单价上再打折)，城市外付钱，不缴消费税。出口的份数也算用掉的，下面一并交给ApplyServiceUsage。
	const double exportFeedback = ExportFactor(ledger.InjectionRatio());
	for (auto& [type, typeProviders] : providers) {
		ServiceStat& stat = report.services[type];
		for (Provider& provider : typeProviders) {
			if (!provider.organization->GetMod()->exportServices || provider.offer.capacity <= 0) continue;
			const double domestic = static_cast<double>(provider.sold) / provider.offer.capacity;
			int exported = static_cast<int>(floor(provider.offer.capacity * log(2.0 - domestic) * exportFeedback));
			exported = min(exported, provider.offer.capacity - provider.sold);
			if (exported <= 0) continue;
			const int64_t revenue = provider.offer.unitPrice * exported;
			ledger.Transfer(Holder::Outside(), Holder::Of(provider.organization), revenue, Flow::SERVICE_EXPORT);
			provider.exported = exported;
			stat.exported += exported;
			stat.exportRevenue += revenue;
		}
	}

	// 七、组织扣除被用掉的服务（mod只改script变量，卖给市内的+出口的），再按变量值回写仓库库存。
	for (auto& [type, typeProviders] : providers) {
		ServiceStat& stat = report.services[type];
		for (Provider& provider : typeProviders) {
			if (provider.sold + provider.exported <= 0) continue;
			MOD_CALL(provider.organization->GetMod(), provider.organization->GetMod()->ApplyServiceUsage(provider.offer.name,
				provider.sold + provider.exported, provider.organization->GetScript()));
			// 消费税即时缴纳：卖方每笔销售当场把销售额的一部分交给政府。
			int64_t consumptionTax = society.GetPolicy().Tax(provider.revenue, society.GetPolicy().consumptionTaxPercent);
			society.GetLedger().Transfer(Holder::Of(provider.organization), Holder::Government(), consumptionTax, Flow::CONSUMPTION_TAX);
			stat.sold += provider.sold;
			stat.revenue += provider.revenue;
			stat.consumptionTax += consumptionTax;
		}
	}
	for (Organization* organization : sellers) {
		vector<Storage*> storages = StoragesOf(organization, industry);
		for (const string& type : stockTypes) {
			const ValueType* value = organization->GetScript()->FindValue("stock." + type);
			if (!value) continue;
			int removed = before[organization][type] - ToInt(*value);
			for (Storage* storage : storages) {
				if (removed <= 0) break;
				removed -= static_cast<int>(storage->Output(type, static_cast<float>(removed)));
			}
		}
	}
}

void Economy::PayWages(Society& society, DailyReport& report) {
	Ledger& ledger = society.GetLedger();
	for (Organization* organization : society.GetOrganizations()) {
		OrganizationMod* mod = organization->GetMod();
		if (!mod || mod->wage <= 0 || organization->IsBankrupt()) continue; // 倒闭企业停发工资（员工在倒闭时已全部裁掉）
		for (Job* job : organization->GetJobs()) {
			Citizen* worker = job ? job->GetOccupant() : nullptr;
			if (!worker || !worker->IsActive()) continue;
			ledger.Transfer(Holder::Of(organization), Holder::Of(worker), mod->wage, Flow::WAGE);
			// 所得税即时缴纳：发工资时当场代扣。
			int64_t incomeTax = society.GetPolicy().Tax(mod->wage, society.GetPolicy().incomeTaxPercent);
			society.Pay(Holder::Of(worker), Holder::Government(), incomeTax, Flow::INCOME_TAX);
			report.wageIncomeTax += incomeTax;
			report.wages += mod->wage;
			report.wagesPaid++;
		}
	}
}

void Economy::PayWage(Society& society, Organization* organization, Citizen* worker, int64_t amountCents) {
	if (!organization || !worker || amountCents <= 0) return;
	Ledger& ledger = society.GetLedger();
	ledger.Transfer(Holder::Of(organization), Holder::Of(worker), amountCents, Flow::WAGE);
	int64_t incomeTax = society.GetPolicy().Tax(amountCents, society.GetPolicy().incomeTaxPercent);
	society.Pay(Holder::Of(worker), Holder::Government(), incomeTax, Flow::INCOME_TAX);
}

vector<Economy::ShopItem> Economy::ListShopItems(Industry& industry, Player& player, const Organization* organization) {
	vector<ShopItem> items;
	if (!organization) return items;
	vector<Storage*> storages = StoragesOf(organization, industry);

	set<string> types;
	for (const Storage* storage : storages) {
		for (const auto& [type, amount] : storage->GetStock()) types.insert(type);
	}
	for (const string& type : types) {
		int stock = StockOf(storages, type);
		if (stock < 1) continue;
		Product* product = industry.FindProduct(type);
		if (!product) continue;
		string assetType = player.FindAssetTypeByProduct(type);
		if (assetType.empty()) continue;
		Asset* sample = player.CreateAsset(assetType);
		if (!sample) continue;

		ShopItem item;
		item.productType = type;
		item.assetType = assetType;
		item.price = product->GetRetailPrice();
		item.stock = stock;
		item.size = sample->GetSize();
		player.DestroyAsset(sample);
		items.push_back(item);
	}
	return items;
}

Economy::PurchaseResult Economy::PlayerPurchaseCart(Society& society, Industry& industry, Player& player,
	Organization* seller, Citizen* buyer, const vector<pair<string, int>>& cart) {
	if (!seller || !buyer) return PurchaseResult::Invalid;

	vector<Storage*> storages = StoragesOf(seller, industry);
	int64_t total = 0;
	vector<string> unitTypes;  // 每一件对应的productType
	vector<string> unitAssets; // 每一件对应的Asset类型
	vector<float> unitSizes;
	for (const auto& [productType, quantity] : cart) {
		if (quantity <= 0) continue;
		Product* product = industry.FindProduct(productType);
		string assetType = player.FindAssetTypeByProduct(productType);
		if (!product || assetType.empty() || quantity > StockOf(storages, productType)) return PurchaseResult::Invalid;
		Asset* sample = player.CreateAsset(assetType);
		if (!sample) return PurchaseResult::Invalid;
		float size = sample->GetSize();
		player.DestroyAsset(sample);

		total += product->GetRetailPrice() * quantity;
		for (int i = 0; i < quantity; i++) {
			unitTypes.push_back(productType);
			unitAssets.push_back(assetType);
			unitSizes.push_back(size);
		}
	}
	if (unitTypes.empty()) return PurchaseResult::Invalid;

	Ledger& ledger = society.GetLedger();
	if (society.SpendableOf(buyer) < total) return PurchaseResult::NoMoney;
	Player::CarryPlan plan = player.PlanCarry(unitSizes);
	if (!plan.feasible) return PurchaseResult::NoSpace;

	// 按方案把每一件放到容器/手上，只对放下的件收钱、扣库存。
	map<string, int> bought;
	int64_t charged = 0;
	for (size_t i = 0; i < unitTypes.size(); i++) {
		Asset* asset = player.CreateAsset(unitAssets[i]);
		if (!asset) continue;
		const Player::CarryTarget& target = plan.targets[i];
		bool placed = false;
		if (target.kind == Player::CarryTarget::Container) placed = target.container->AddContent(asset);
		else if (target.kind == Player::CarryTarget::RightHand) placed = player.AddByPath("right", asset);
		else if (target.kind == Player::CarryTarget::LeftHand) placed = player.AddByPath("left", asset);
		if (!placed) {
			player.DestroyAsset(asset);
			continue;
		}
		bought[unitTypes[i]]++;
		charged += industry.FindProduct(unitTypes[i])->GetRetailPrice();
	}

	for (const auto& [productType, quantity] : bought) {
		float remaining = static_cast<float>(quantity);
		for (Storage* storage : storages) {
			if (remaining <= 0.f) break;
			remaining -= storage->Output(productType, remaining);
		}
	}
	society.Pay(Holder::Of(buyer), Holder::Of(seller), charged, Flow::SERVICE_PURCHASE);
	int64_t consumptionTax = society.GetPolicy().Tax(charged, society.GetPolicy().consumptionTaxPercent);
	ledger.Transfer(Holder::Of(seller), Holder::Government(), consumptionTax, Flow::CONSUMPTION_TAX);
	return charged > 0 ? PurchaseResult::Success : PurchaseResult::NoSpace;
}

RequestStatus Economy::FindHolder(const Society& society, const Map* map, const Populace* populace, const Player* player,
	const string& kind, const string& name, Holder& holder, string& error) {
	Holder::Kind holderKind;
	if (!FindHolderKind(kind, holderKind)) {
		error = "unknown account kind \"" + kind + "\" (citizen/organization/government/outside)";
		return RequestStatus::BadRequest;
	}
	switch (holderKind) {
	case Holder::GOVERNMENT:
		holder = Holder::Government();
		return RequestStatus::Ok;
	case Holder::OUTSIDE:
		holder = Holder::Outside();
		return RequestStatus::Ok;
	case Holder::CITIZEN: {
		if (!populace) {
			error = "no populace available";
			return RequestStatus::Unavailable;
		}
		const string citizenName = name.empty() && player ? player->GetControlledName() : name;
		if (citizenName.empty()) {
			error = "name is required (no controlled citizen)";
			return RequestStatus::BadRequest;
		}
		const Citizen* citizen = populace->FindCitizenByName(citizenName);
		if (!citizen) {
			error = "citizen not found: " + citizenName;
			return RequestStatus::NotFound;
		}
		holder = Holder::Of(citizen);
		return RequestStatus::Ok;
	}
	case Holder::ORGANIZATION:
		break;
	}
	if (name.empty()) {
		error = "name is required for an organization";
		return RequestStatus::BadRequest;
	}
	if (const Room* room = map ? map->LocateRoom(name) : nullptr) {
		holder = society.OwnerOf(room);
		if (holder.kind == Holder::ORGANIZATION) return RequestStatus::Ok;
		error = "no organization occupies the room: " + name; // OwnerOf把没人占用的房间归政府，这里不能悄悄换成政府
		return RequestStatus::NotFound;
	}
	for (const Organization* organization : society.GetOrganizations()) {
		OrganizationMod* mod = organization ? organization->GetMod() : nullptr;
		if (mod && name == mod->GetName()) {
			holder = Holder::Of(organization);
			return RequestStatus::Ok;
		}
	}
	error = "organization not found: " + name;
	return RequestStatus::NotFound;
}

bool Economy::ApplyTransferMoney(Society& society, const Map* map, const Populace* populace, const Player* player,
	const TransferMoneyChange& change, const ScriptContext& context) {
	auto find = [&](const string& kind, const string& nameSource, Holder& holder) {
		const string name = nameSource.empty() ? string() : ToString(EvaluateExpression(nameSource, context));
		string error;
		if (FindHolder(society, map, populace, player, kind, name, holder, error) != RequestStatus::Ok) {
			debugf(DebugLevel::Warning, "transfer_money: %s, skipped.\n", error.c_str());
			return false;
		}
		// 死亡、离城的市民账户已经结清，再转进去的钱就永远没人用了。
		if (holder.kind == Holder::CITIZEN && !static_cast<const Citizen*>(holder.ref)->IsActive()) {
			debugf(DebugLevel::Warning, "transfer_money: citizen %s is dead or departed, skipped.\n",
				static_cast<const Citizen*>(holder.ref)->GetName().c_str());
			return false;
		}
		return true;
	};
	Holder from, to;
	if (!find(change.GetFrom(), change.GetFromName(), from) || !find(change.GetTo(), change.GetToName(), to)) return false;
	if (from == to) {
		debugf(DebugLevel::Warning, "transfer_money: payer and receiver are the same account, skipped.\n");
		return false;
	}

	// 金额按double求值：脚本的整数只有32位(约2147万元)，大额算出来是double。上限挡住inf和溢出(2^53以内double能精确表示到分)。
	constexpr double kMaxAmount = 9007199254740992.0;
	const double amount = ToDouble(EvaluateExpression(change.GetAmount(), context));
	if (!(amount >= 0.5 && amount <= kMaxAmount)) {
		debugf(DebugLevel::Warning, "transfer_money: amount \"%s\" is not a positive number of cents, skipped.\n", change.GetAmount().c_str());
		return false;
	}
	society.Pay(from, to, static_cast<int64_t>(llround(amount)), Flow::SCRIPT_TRANSFER);
	return true;
}

bool Economy::ApplyHireNpc(Society& society, const Map* map, const Populace* populace, const Player* player,
	const HireNpcChange& change, const ScriptContext& context) {
	const string name = ToString(EvaluateExpression(change.GetName(), context));
	const string workplace = ToString(EvaluateExpression(change.GetWorkplace(), context));
	Citizen* citizen = populace ? populace->FindCitizenByName(name) : nullptr;
	if (!citizen || !citizen->IsActive()) {
		debugf(DebugLevel::Warning, "hire_npc: citizen \"%s\" not found, dead or departed, skipped.\n", name.c_str());
		return false;
	}
	Holder holder;
	string error;
	if (FindHolder(society, map, populace, player, "organization", workplace, holder, error) != RequestStatus::Ok) {
		debugf(DebugLevel::Warning, "hire_npc: %s, %s skipped.\n", error.c_str(), name.c_str());
		return false;
	}
	Organization* organization = nullptr;
	for (Organization* candidate : society.GetOrganizations()) {
		if (candidate == holder.ref) organization = candidate;
	}
	const Citizen* controlled = player && !player->GetControlledName().empty() ? populace->FindCitizenByName(player->GetControlledName()) : nullptr;
	if (!society.HireCitizen(citizen, organization, map ? map->LocateRoom(workplace) : nullptr, controlled)) {
		debugf(DebugLevel::Warning, "hire_npc: the organization at \"%s\" is bankrupt or has no position to give, %s skipped.\n",
			workplace.c_str(), name.c_str());
		return false;
	}
	return true;
}

void Economy::PaySubsidies(Society& society, const vector<Citizen*>& citizens, const Time& now,
	DailyReport& report) {
	Ledger& ledger = society.GetLedger();
	const GovernmentPolicy& policy = society.GetPolicy();

	for (Citizen* citizen : citizens) {
		if (!citizen || !citizen->IsActive() || !citizen->IsInSimulation()) continue;
		int age = citizen->GetAge(now);
		if (age < policy.adultAge) {
			// 未成年补助发给户里的成年人(均摊)，因为吃饭房租都是成年人付；户里没有成年人时才发给孩子自己。
			int64_t allowance = policy.Allowance(policy.minorAllowance);
			vector<Citizen*> guardians;
			if (citizen->GetHousehold()) guardians = citizen->GetHousehold()->GetAdults(now);
			if (guardians.empty()) {
				ledger.Transfer(Holder::Government(), Holder::Of(citizen), allowance, Flow::MINOR_ALLOWANCE);
			}
			else {
				vector<int64_t> shares = SplitEvenly(allowance, guardians.size());
				for (size_t k = 0; k < guardians.size(); k++) {
					ledger.Transfer(Holder::Government(), Holder::Of(guardians[k]), shares[k], Flow::MINOR_ALLOWANCE);
				}
			}
			report.minorAllowance += allowance;
			report.minorCount++;
		}
		else if (age >= policy.retirementAge) {
			int64_t allowance = policy.Allowance(policy.pension);
			ledger.Transfer(Holder::Government(), Holder::Of(citizen), allowance, Flow::PENSION);
			report.pensions += allowance;
			report.pensionCount++;
		}
		else if (!citizen->GetJob()) {
			int64_t allowance = policy.Allowance(policy.unemploymentBenefit);
			ledger.Transfer(Holder::Government(), Holder::Of(citizen), allowance, Flow::UNEMPLOYMENT);
			report.unemployment += allowance;
			report.unemploymentCount++;
		}
	}
}

MonthlyReport Economy::Monthly(Society& society, const vector<Room*>& rooms, const Time& now,
	const Citizen* protectedCitizen, DailyReport& dailyReport, Map* map, Traffic* traffic) {
	MonthlyReport report;
	report.settled = true;
	Ledger& ledger = society.GetLedger();
	const GovernmentPolicy& policy = society.GetPolicy();

	unordered_set<const Organization*> paidThisMonth;
	// 先让mod看当月利润并调整岗位计划/分红率/增发股数（MonthlySettle），再对账岗位。
	// 可分配利润 = min(当月利润, 账户超过初始资金的部分)：先缴企业税，税后按mod的分红率取一部分、按持股数分给股东
	// （库存股的那份留在企业），留存的利润不会下个月再被当成利润重复征税/分红。少于初始资金不分红。
	// 股东拿到分红时当场缴所得税（税收一律即时缴纳）。
	for (Organization* organization : society.GetOrganizations()) {
		OrganizationMod* mod = organization->GetMod();
		if (!mod || organization->IsBankrupt()) continue;
		int64_t balance = ledger.Balance(Holder::Of(organization));
		int64_t last = organization->GetLastSettledBalance();
		int64_t profit = balance - (last == Organization::kUnsettled ? mod->initialFunds : last);
		SettleOrganization(society, organization, balance, profit, report);

		int64_t base = min(profit, balance - mod->initialFunds);
		const vector<Organization::Shareholder>& shareholders = organization->GetShareholders();
		if (base <= 0 || shareholders.empty()) continue;
		paidThisMonth.insert(organization);

		int64_t corporateTax = policy.Tax(base, policy.corporateTaxPercent);
		ledger.Transfer(Holder::Of(organization), Holder::Government(), corporateTax, Flow::CORPORATE_TAX);
		report.corporateTax += corporateTax;

		// 税后利润只发分红率那一部分，其余留在企业账户（抬高净资产，股价随之上涨）。
		float payoutRatio = max(0.f, min(1.f, mod->dividendPayoutRatio));
		int64_t distributable = static_cast<int64_t>(static_cast<double>(base - corporateTax) * payoutRatio);
		int64_t paid = 0;
		for (const Organization::Shareholder& shareholder : shareholders) {
			int64_t dividend = distributable * shareholder.shares / organization->GetTotalShares();
			if (dividend <= 0) continue;
			ledger.Transfer(Holder::Of(organization), Holder::Of(shareholder.citizen), dividend, Flow::DIVIDEND);
			int64_t incomeTax = policy.Tax(dividend, policy.incomeTaxPercent);
			society.Pay(Holder::Of(shareholder.citizen), Holder::Government(), incomeTax, Flow::INCOME_TAX);
			report.dividendIncomeTax += incomeTax;
			paid += dividend;
		}
		report.dividends += paid;
		society.GetMarket().RecordDividend(organization, static_cast<double>(distributable) / organization->GetTotalShares());
	}
	// 本月没有分红的组织（亏损、低于初始资金、倒闭）记0，免得沿用过期的股息率。
	for (Organization* organization : society.GetOrganizations()) {
		if (!paidThisMonth.count(organization)) society.GetMarket().RecordDividend(organization, 0.0);
	}

	// 增发：mod在MonthlySettle里给出本月增发的股数，按当前股价向老股东配售，募到的钱进企业账户。
	IssueShares(society, report);

	// 记下月结完成后的余额，下个月的当月利润从它算起。
	for (Organization* organization : society.GetOrganizations()) {
		if (!organization->IsBankrupt()) organization->SetLastSettledBalance(ledger.Balance(Holder::Of(organization)));
	}

	// 存款和国债结息（政府付息，市民当场缴所得税）。
	report.interest = society.GetTreasury().PayInterest(ledger, policy);

	// 离城检查：一户里所有在场的成年人净资产都为负，整户搬走。
	vector<Citizen*> departed = Emigration::Monthly(society, rooms, now, protectedCitizen, map, traffic);
	report.departedCitizens = static_cast<int>(departed.size());
	unordered_set<const Household*> households;
	for (Citizen* citizen : departed) households.insert(citizen->GetHousehold());
	report.departedHouseholds = static_cast<int>(households.size());
	dailyReport.departed.insert(dailyReport.departed.end(), departed.begin(), departed.end());
	return report;
}

void Economy::IssueShares(Society& society, MonthlyReport& report) {
	Ledger& ledger = society.GetLedger();
	const GovernmentPolicy& policy = society.GetPolicy();
	for (Organization* organization : society.GetOrganizations()) {
		OrganizationMod* mod = organization->GetMod();
		if (!mod || organization->IsBankrupt() || mod->issueShares <= 0) continue;
		// mod在MonthlySettle里要求的增发股数，总股本最多涨到初始的kMaxShareMultiple倍。
		int64_t total = organization->GetTotalShares();
		int64_t price = society.GetMarket().Price(ledger, organization);
		if (price <= 0) continue;
		int64_t issue = min(mod->issueShares, Organization::kTotalShares * kMaxShareMultiple - total);
		mod->issueShares = 0;
		if (issue <= 0) continue;

		// 新股先全部进库存股；老股东按持股比例优先认购，认购额受现金+存款（扣掉备用金）限制，认不完的留在库存股里等市场买。
		organization->SetTotalShares(total + issue);
		int64_t sold = 0;
		vector<Organization::Shareholder> holders = organization->GetShareholders();
		for (const Organization::Shareholder& holder : holders) {
			int64_t entitlement = issue * holder.shares / total;
			int64_t spendable = max<int64_t>(0, society.SpendableOf(holder.citizen) - policy.reserve);
			int64_t take = min(entitlement, spendable / price);
			if (take <= 0) continue;
			society.Pay(Holder::Of(holder.citizen), Holder::Of(organization), take * price, Flow::STOCK_TRADE);
			organization->AdjustShares(holder.citizen, take);
			sold += take;
		}
		report.sharesIssued += issue;
		report.sharesSubscribed += sold;
		report.issueProceeds += sold * price;
	}
}

namespace {
	// 停业房间/到岗率输入的版本号，从1开始(Industry新建时记的是0，第一次一定重算)。
	std::atomic<uint64_t> industryInputsVersion{ 1 };
}

void Economy::MarkIndustryInputsChanged() {
	industryInputsVersion.fetch_add(1, std::memory_order_relaxed);
}

void Economy::SyncIndustry(Society& society, Industry& industry) {
	const uint64_t version = industryInputsVersion.load(std::memory_order_relaxed);
	if (industry.GetSyncedInputsVersion() != version) {
		industry.SetSyncedInputsVersion(version);
		unordered_set<const Room*> closed;
		for (const Organization* organization : society.GetOrganizations()) {
			if (!organization->IsBankrupt()) continue;
			for (const Component* component : organization->GetComponents()) {
				if (!component) continue;
				for (const Room* room : component->GetRooms()) closed.insert(room);
			}
		}
		industry.SetClosedRooms(closed);

		// 到岗率：房间里开放岗位上的在岗人数/房间容量(容量=满编，只统计有开放岗位的房间)，工坊产能按它走。
		// 扩招超编时大于1，产能随之升高；容量为0的房间退回按开放岗位数算。
		unordered_map<const Room*, int> open, filled;
		for (const Organization* organization : society.GetOrganizations()) {
			for (const Job* job : organization->GetJobs()) {
				if (!job || !job->IsOpen() || !job->GetPosition()) continue;
				open[job->GetPosition()]++;
				if (job->GetOccupant()) filled[job->GetPosition()]++;
			}
		}
		unordered_map<const Room*, float> staffing;
		for (const auto& [room, count] : open) {
			int denominator = room->WorkspaceCapacity() > 0 ? room->WorkspaceCapacity() : count;
			staffing[room] = static_cast<float>(filled[room]) / denominator;
		}
		industry.SetStaffingRatios(staffing);
	}

	// 三重负反馈，都以开局外部注资为基准：
	// 1) 出口阈值 = 1-f，f=ExportFactor(x)，x=当前全部注资/开局注资：城里的钱越多，工坊产出仓留得越多，出口越少；
	// 2) 税率系数 = 1-atan(g)*2/pi，g=政府净头寸/开局注资（净头寸=政府账户−存款−国债本金，借款不抬高它，印钞会）：盈余降税(最低0)、负债加税(最高2倍)；
	// 3) 补助系数 = exp(g)：盈余多发、负债少发。
	const Ledger& ledger = society.GetLedger();
	double x = ledger.InjectionRatio();
	industry.SetExportKeepRatio(static_cast<float>(1.0 - ExportFactor(x)));
	double g = society.GovernmentNetRatio();
	GovernmentPolicy& policy = society.GetPolicy();
	policy.taxFactor = 1.0 - atan(g) / 3.14159265358979323846 * 2.0;
	policy.allowanceFactor = exp(g);
}

void Economy::UpdateBankruptcies(Society& society, const vector<Citizen*>& citizens, const Time& now,
	DailyReport& report) {
	CORE_RANDOM_SCOPE("core.society");
	Ledger& ledger = society.GetLedger();
	Treasury& treasury = society.GetTreasury();

	// 一、资金为负的企业倒闭。
	for (Organization* organization : society.GetOrganizations()) {
		if (!organization->IsBankrupt() && ledger.Balance(Holder::Of(organization)) < 0) {
			organization->SetBankrupt(true);
			report.dismissedByBankruptcy += organization->LayOffAll(); // 员工全部裁掉，重启后重新招聘
			report.newBankruptcies++;
		}
	}

	// 二、倒闭的企业：每个股东位都要找到一位活期余额加存款超过"初始资金×占股比例"的成年市民（同一人只担一个股东位），
	// 全部找到才重启。出资时活期不够的部分先从存款取。
	vector<Citizen*> adults;
	for (Citizen* citizen : citizens) {
		if (citizen && citizen->IsActive() && citizen->IsInSimulation() && citizen->GetAge(now) >= society.GetPolicy().adultAge) {
			adults.push_back(citizen);
		}
	}

	// 同类型组织今天营业中/倒闭中的家数(第一步判完倒闭之后数)，交给mod的RestartChance。
	unordered_map<string, pair<int, int>> typeCounts; // 类型 -> (营业, 倒闭)
	for (const Organization* organization : society.GetOrganizations()) {
		if (!organization->GetMod()) continue;
		auto& counts = typeCounts[organization->GetType()];
		if (organization->IsBankrupt()) counts.second++;
		else counts.first++;
	}

	for (Organization* organization : society.GetOrganizations()) {
		OrganizationMod* mod = organization->GetMod();
		if (!organization->IsBankrupt() || !mod) continue;
		if (mod->shareholders.empty()) continue;
		// 先按mod给的重启概率掷骰，掷不中今天就不试(2026-12-12起；之前凑得齐股东就当天重启)。
		const pair<int, int>& counts = typeCounts[organization->GetType()];
		const float chance = ClampModWeight(MOD_CALL(mod, mod->RestartChance(counts.first, counts.second)), "organization",
			organization->GetType(), "RestartChance");
		if (static_cast<float>(GetRandom(10000)) / 10000.f >= chance) continue;

		// 股东位按mod声明的占股比例（归一化），旧股东的持股作废。
		float weightSum = 0.f;
		for (float weight : mod->shareholders) weightSum += weight;
		if (weightSum <= 0.f) continue;

		unordered_set<const Citizen*> taken;
		vector<Citizen*> pickedCitizens;
		vector<float> pickedWeights;
		bool complete = true;
		for (float weight : mod->shareholders) {
			int64_t required = static_cast<int64_t>(static_cast<double>(mod->initialFunds) * weight / weightSum);
			vector<Citizen*> candidates;
			for (Citizen* citizen : adults) {
				if (!taken.count(citizen) && society.SpendableOf(citizen) > required) candidates.push_back(citizen);
			}
			if (candidates.empty()) {
				complete = false;
				break;
			}
			Citizen* picked = candidates[GetRandom(static_cast<int>(candidates.size()))];
			taken.insert(picked);
			pickedCitizens.push_back(picked);
			pickedWeights.push_back(weight);
		}
		if (!complete) continue;
		vector<Organization::Shareholder> chosen = Organization::SplitShares(pickedCitizens, pickedWeights);

		// 核销旧负债（城市外账户承担），股东按占股比例集齐初始资金，重新营业。
		int64_t debt = -ledger.Balance(Holder::Of(organization));
		if (debt > 0) {
			ledger.Transfer(Holder::Outside(), Holder::Of(organization), debt, Flow::DEBT_WRITE_OFF);
			report.debtWrittenOff += debt;
		}
		int64_t contributed = 0;
		for (size_t i = 0; i < chosen.size(); i++) {
			int64_t share = mod->initialFunds * chosen[i].shares / Organization::kTotalShares;
			if (i + 1 == chosen.size()) share = mod->initialFunds - contributed; // 最后一位补齐，总额正好等于初始资金
			society.Pay(Holder::Of(chosen[i].citizen), Holder::Of(organization), share, Flow::RESTART_FUNDS);
			contributed += share;
		}
		organization->SetShareholders(chosen);
		organization->SetTotalShares(Organization::kTotalShares); // 重启后重新发行，增发的股本作废
		society.GetMarket().ResetQuote(organization);
		organization->SetBankrupt(false);
		report.positionsReopened += organization->ReopenInitial().opened; // 岗位恢复到开局满编，由每天的再就业补人
		organization->SetLastSettledBalance(ledger.Balance(Holder::Of(organization)));
		report.restarts++;
		report.restartFunds += contributed;
	}

	for (const Organization* organization : society.GetOrganizations()) {
		if (organization->IsBankrupt()) report.bankruptTotal++;
	}
}
