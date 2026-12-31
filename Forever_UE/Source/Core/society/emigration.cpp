#include "society/emigration.h"

#include "society/society.h"
#include "society/organization.h"
#include "map/room.h"
#include "map/building.h"
#include "map/zone.h"
#include "map/map.h"
#include "populace/citizen.h"
#include "populace/household.h"
#include "traffic/traffic.h"

#include <algorithm>


using namespace std;

namespace {
	// 房主离城/被移除：其名下全城所有层级的房产直接转为政府公有。必须三层都清，
	// 不能只清房间——园区或建筑整体归他时，底层可能没单独写 owner。
	bool GiveEstatesToGovernment(Map& map, Citizen* citizen) {
		bool changed = false;
		for (auto& [name, zone] : map.GetZones()) {
			if (!zone || zone->GetOwner() != citizen) continue;
			zone->SetOwner(nullptr);
			zone->SetStated(true);
			changed = true;
		}
		for (auto& [name, building] : map.GetBuildings()) {
			if (!building) continue;
			if (building->GetOwner() == citizen) {
				building->SetOwner(nullptr);
				building->SetStated(true);
				changed = true;
			}
			for (Room* room : building->GetRooms()) {
				if (!room || room->GetOwner() != citizen) continue;
				room->SetOwner(nullptr);
				room->SetStated(true);
				changed = true;
			}
		}
		return changed;
	}
}

int64_t Emigration::NetWorth(const Society& society, const Citizen* citizen) {
	return society.WealthOf(citizen) + society.StockValueOf(citizen);
}

void Emigration::Liquidate(Society& society, Citizen* citizen) {
	Ledger& ledger = society.GetLedger();
	for (Organization* organization : society.GetOrganizations()) {
		society.GetMarket().SellAllToTreasury(ledger, organization, citizen);
	}
	society.GetTreasury().Withdraw(ledger, citizen, society.GetTreasury().DepositOf(citizen));
	society.GetTreasury().RedeemBonds(ledger, citizen);
}

void Emigration::Settle(Society& society, const vector<Room*>& rooms, Citizen* citizen, Map* map, Traffic* traffic) {
	Ledger& ledger = society.GetLedger();

	// 清算：股票按市价卖给组织库存股，存款取回，国债提前赎回。
	Liquidate(society, citizen);

	// 余额归零：欠款由城市外账户核销，剩下的钱被带走。
	int64_t balance = ledger.Balance(Holder::Of(citizen));
	if (balance < 0) ledger.Transfer(Holder::Outside(), Holder::Of(citizen), -balance, Flow::DEBT_WRITE_OFF);
	else if (balance > 0) ledger.Transfer(Holder::Of(citizen), Holder::Outside(), balance, Flow::EMIGRATE);

	if (map) {
		if (GiveEstatesToGovernment(*map, citizen)) {
			// EstateAsset不存档、按owner/stated推导；重建后此人名下的不动产资产消失，
			// 新归公的房产进Map::statedEstateAssets，随即交给政府资产列表。
			map->BuildEstateAssets();
			society.SetGovernmentAssets(map->GetStatedEstateAssets());
		}
	}
	else {
		// 只有不接地图的Core测试会走这里：至少清掉已知房间的房主，不冒充完整结算。
		for (Room* room : rooms) {
			if (!room || room->GetOwner() != citizen) continue;
			room->SetOwner(nullptr);
			room->SetStated(true);
		}
	}
	// 车不折价、不转给政府或继承人：先登记，等UE拆掉仍持有Vehicle*的场景对象后再删Core对象。
	if (traffic) traffic->QueueVehicleRemovalForOwner(citizen);
}

void Emigration::Depart(Society& society, const vector<Room*>& rooms, Citizen* citizen, Map* map, Traffic* traffic) {
	Settle(society, rooms, citizen, map, traffic);
	citizen->Depart();
	// 移出住户：整户都走了的房子变回空房，迁入的人能住进来。家(GetRoom)留着当记录。
	if (Room* home = citizen->GetRoom()) home->RemoveResident(citizen);
}

void Emigration::Remove(Society& society, const vector<Room*>& rooms, Citizen* citizen, Map* map, Traffic* traffic) {
	if (!citizen || !citizen->IsActive()) return;
	// 结算和离城完全一样，只是最后打的是removed而不是departed；只移这一个人，不连带整户。
	citizen->ClearPregnancy();
	citizen->SetPendingMoveOut(false);
	Settle(society, rooms, citizen, map, traffic);
	citizen->Remove();
	if (Room* home = citizen->GetRoom()) home->RemoveResident(citizen);
}

vector<Citizen*> Emigration::Monthly(Society& society, const vector<Room*>& rooms, const Time& now,
	const Citizen* protectedCitizen, Map* map, Traffic* traffic) {
	vector<Citizen*> departed;
	for (const Room* room : rooms) {
		if (!room || !room->IsResidence()) continue;
		// Depart会把人移出户、户空了就删掉，所以遍历户表和成员表的拷贝。
		const vector<Household*> households = room->GetHouseholds();
		for (Household* household : households) {
			if (protectedCitizen && household->Contains(protectedCitizen)) continue;
			if (household->HasStoryMember()) continue; // 剧情角色只由脚本安排，不会自己离城
			vector<Citizen*> adults = household->GetAdults(now);
			if (adults.empty()) continue;

			bool allNegative = true;
			for (const Citizen* adult : adults) {
				if (NetWorth(society, adult) >= 0) {
					allNegative = false;
					break;
				}
			}
			if (!allNegative) continue;

			const vector<Citizen*> members = household->GetMembers();
			for (Citizen* member : members) {
				if (!member || !member->IsActive()) continue;
				Depart(society, rooms, member, map, traffic);
				departed.push_back(member);
			}
		}
	}
	return departed;
}
