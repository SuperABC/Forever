#include "society/emigration.h"

#include "society/society.h"
#include "society/organization.h"
#include "map/room.h"
#include "populace/citizen.h"
#include "populace/household.h"

#include <algorithm>


using namespace std;

int64_t Emigration::NetWorth(const Society& society, const Citizen* citizen) {
	const Ledger& ledger = society.GetLedger();
	int64_t worth = ledger.Balance(Holder::Of(citizen)) + society.GetTreasury().DepositOf(citizen)
		+ society.GetTreasury().BondsOf(citizen);
	for (const Organization* organization : society.GetOrganizations()) {
		int64_t shares = organization->SharesOf(citizen);
		if (shares > 0) worth += shares * society.GetMarket().Price(ledger, organization);
	}
	return worth;
}

void Emigration::Liquidate(Society& society, Citizen* citizen) {
	Ledger& ledger = society.GetLedger();
	for (Organization* organization : society.GetOrganizations()) {
		society.GetMarket().SellAllToTreasury(ledger, organization, citizen);
	}
	society.GetTreasury().Withdraw(ledger, citizen, society.GetTreasury().DepositOf(citizen));
	society.GetTreasury().RedeemBonds(ledger, citizen);
}

void Emigration::Settle(Society& society, const vector<Room*>& rooms, Citizen* citizen) {
	Ledger& ledger = society.GetLedger();

	// 清算：股票按市价卖给组织库存股，存款取回，国债提前赎回。
	Liquidate(society, citizen);

	// 余额归零：欠款由城市外账户核销，剩下的钱被带走。
	int64_t balance = ledger.Balance(Holder::Of(citizen));
	if (balance < 0) ledger.Transfer(Holder::Outside(), Holder::Of(citizen), -balance, Flow::DEBT_WRITE_OFF);
	else if (balance > 0) ledger.Transfer(Holder::Of(citizen), Holder::Outside(), balance, Flow::EMIGRATE);

	for (Room* room : rooms) {
		if (room && room->GetOwner() == citizen) room->SetOwner(nullptr);
	}
}

void Emigration::Depart(Society& society, const vector<Room*>& rooms, Citizen* citizen) {
	Settle(society, rooms, citizen);
	citizen->Depart();
	// 移出住户：整户都走了的房子变回空房，迁入的人能住进来。家(GetRoom)留着当记录。
	if (Room* home = citizen->GetRoom()) home->RemoveResident(citizen);
}

void Emigration::Remove(Society& society, const vector<Room*>& rooms, Citizen* citizen) {
	if (!citizen || !citizen->IsActive()) return;
	// 结算和离城完全一样，只是最后打的是removed而不是departed；只移这一个人，不连带整户。
	citizen->ClearPregnancy();
	citizen->SetPendingMoveOut(false);
	Settle(society, rooms, citizen);
	citizen->Remove();
	if (Room* home = citizen->GetRoom()) home->RemoveResident(citizen);
}

vector<Citizen*> Emigration::Monthly(Society& society, const vector<Room*>& rooms, const Time& now,
	const Citizen* protectedCitizen) {
	vector<Citizen*> departed;
	for (const Room* room : rooms) {
		if (!room || !room->IsResidence()) continue;
		// Depart会把人移出户、户空了就删掉，所以遍历户表和成员表的拷贝。
		const vector<Household*> households = room->GetHouseholds();
		for (Household* household : households) {
			if (protectedCitizen && household->Contains(protectedCitizen)) continue;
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
				Depart(society, rooms, member);
				departed.push_back(member);
			}
		}
	}
	return departed;
}
