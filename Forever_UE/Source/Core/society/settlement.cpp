#include "society/settlement.h"

#include "common/random.h"
#include "common/utility.h"

#include "society/society.h"
#include "society/organization.h"
#include "industry/industry.h"
#include "map/room.h"
#include "populace/household.h"
#include "populace/citizen.h"

#include <algorithm>
#include <cmath>


using namespace std;

namespace {
	// 一笔钱平均分成n份，余数（分）依次多给前几份，保证总额不变。
	vector<int64_t> SplitEvenly(int64_t amount, size_t parts) {
		vector<int64_t> shares(parts, parts ? amount / static_cast<int64_t>(parts) : 0);
		for (size_t i = 0; parts && i < static_cast<size_t>(amount % static_cast<int64_t>(parts)); i++) shares[i]++;
		return shares;
	}

	constexpr float kCitizenFundsMean = 1000000.f;  // 1万元(2026-12-12从5000元调高)
	constexpr float kCitizenFundsStddev = 300000.f; // 3000元(2026-12-12从2000元调高)
}

void Settlement::InitFunds(Society& society, const vector<Citizen*>& citizens, const Time& now) {
	CORE_RANDOM_SCOPE("core.society");
	Ledger& ledger = society.GetLedger();

	for (Citizen* citizen : citizens) {
		if (!citizen) continue;
		// 未成年人没有花钱的地方(吃饭、服务、房租都由户里的成年人付)，开局不分钱；成年搬出时由家里的成年人给一笔，见populace/demography.md。
		if (citizen->GetAge(now) < society.GetPolicy().adultAge) continue;
		float funds = max(0.f, GetRandomNormal(kCitizenFundsMean, kCitizenFundsStddev));
		ledger.Transfer(Holder::Outside(), Holder::Of(citizen), static_cast<int64_t>(llround(funds)), Flow::INJECTION);
	}

	for (Organization* organization : society.GetOrganizations()) {
		if (!organization || !organization->GetMod()) continue;
		ledger.Transfer(Holder::Outside(), Holder::Of(organization), organization->GetMod()->initialFunds, Flow::INJECTION);
	}

	// 开局注资总额记作三重负反馈的基准(出口阈值/税率/补助都按它折算)。
	ledger.SetInitialInjection(-ledger.Balance(Holder::Outside()));
}

void Settlement::InitFunds(Society& society, Citizen* citizen, int64_t amountCents, bool resetBaseline) {
	CORE_RANDOM_SCOPE("core.society");
	if (!citizen) return;
	Ledger& ledger = society.GetLedger();
	if (amountCents < 0) {
		amountCents = static_cast<int64_t>(llround(max(0.f, GetRandomNormal(kCitizenFundsMean, kCitizenFundsStddev))));
	}
	ledger.Transfer(Holder::Outside(), Holder::Of(citizen), amountCents, Flow::INJECTION);
	if (resetBaseline) ledger.SetInitialInjection(-ledger.Balance(Holder::Outside()));
}

GoodsSettlementReport Settlement::SettleGoods(Society& society, const Industry& industry) {
	GoodsSettlementReport report;
	Ledger& ledger = society.GetLedger();
	const GovernmentPolicy& policy = society.GetPolicy();

	for (const GoodsFlow& flow : industry.GetFlows()) {
		const Product* product = industry.FindProduct(flow.product);
		if (!product || flow.quantity <= 0) continue;
		report.goodsFlows++;

		if (flow.IsImport()) {
			Holder buyer = society.OwnerOf(industry.GetStorageRoom(flow.to));
			int64_t cost = product->GetImportPrice() * flow.quantity;
			// 进口价已经含关税：税率是对不含税价的25%，对应含税进口价的25/125=20%。本地进口方总共只付
			// 进口价，其中关税那一份付给政府，其余付给城市外。
			int64_t tariff = policy.Tariff(cost);
			ledger.Transfer(buyer, Holder::Outside(), cost - tariff, Flow::GOODS_IMPORT);
			ledger.Transfer(buyer, Holder::Government(), tariff, Flow::TARIFF);
			report.importCost += cost;
			report.tariff += tariff;
		}
		else if (flow.IsExport()) {
			Holder seller = society.OwnerOf(industry.GetStorageRoom(flow.from));
			int64_t revenue = product->GetExportPrice() * flow.quantity;
			ledger.Transfer(Holder::Outside(), seller, revenue, Flow::GOODS_EXPORT);
			report.exportRevenue += revenue;
		}
		else {
			Holder seller = society.OwnerOf(industry.GetStorageRoom(flow.from));
			Holder buyer = society.OwnerOf(industry.GetStorageRoom(flow.to));
			// 存进独立仓库按出口价(这批货本来要出口，工厂不吃亏)，其余按批发价：独立仓库赚的就是这两个价的差。
			int64_t payment = (flow.to->IsDepot() ? product->GetExportPrice() : product->GetWholesalePrice()) * flow.quantity;
			ledger.Transfer(buyer, seller, payment, Flow::GOODS_INTERNAL);
			report.internalPaid += payment;
		}
	}
	return report;
}

RentReport Settlement::PayRents(Society& society, const vector<Room*>& rooms, const Time& now) {
	RentReport report;
	Ledger& ledger = society.GetLedger();
	const GovernmentPolicy& policy = society.GetPolicy();

	for (const Room* room : rooms) {
		if (!room || room->Rent() <= 0) continue;
		int64_t rent = room->Rent();

		Holder landlord = Holder::Government();
		if (!room->GetStated() && room->GetOwner()) landlord = Holder::Of(room->GetOwner());

		if (room->IsResidence()) {
			// 剧情角色的户不付房租，也不占份额：合住的普通住户照旧按自己的户数分。
			vector<Household*> households;
			for (Household* household : room->GetHouseholds()) {
				if (!household->HasStoryMember()) households.push_back(household);
			}
			if (households.empty()) continue; // 没人住(或只住着剧情角色)不收租
			if (households.size() > 1) report.multiHouseholdRooms++;

			vector<int64_t> householdShares = SplitEvenly(rent, households.size());
			for (size_t i = 0; i < households.size(); i++) {
				// 户里的成年人按各自财富等比例分摊(同服务付款，2026-12-12起，之前均摊)；没有成年人（理论上不会发生）时由全体成员分摊。
				vector<Citizen*> payers = households[i]->GetAdults(now);
				if (payers.empty()) {
					for (Citizen* member : households[i]->GetMembers()) {
						if (member && member->IsActive()) payers.push_back(member);
					}
				}
				if (payers.empty()) continue; // 全家离城或去世的户不付房租
				vector<int64_t> shares = society.SplitByWealth(householdShares[i], payers);
				for (size_t k = 0; k < payers.size(); k++) society.Pay(Holder::Of(payers[k]), landlord, shares[k], Flow::RENT);
			}
		}
		else {
			Holder payer = society.OwnerOf(room);
			// 没有组织经营的空置房间不收租(同住宅没人住不收)：OwnerOf找不到组织时返回政府，不能让政府替空房付租。
			if (payer.kind != Holder::ORGANIZATION) continue;
			// 倒闭停业的企业不付房租。
			if (static_cast<const Organization*>(payer.ref)->IsBankrupt()) continue;
			ledger.Transfer(payer, landlord, rent, Flow::RENT);
		}
		report.rentPaid += rent;
		report.paidRooms++;

		// 房租税即时缴纳：房东（政府自己收租不需要交税）把房租收入的一部分交给政府。
		if (landlord.kind != Holder::GOVERNMENT) {
			int64_t tax = policy.Tax(rent, policy.rentTaxPercent);
			society.Pay(landlord, Holder::Government(), tax, Flow::RENT_TAX);
			report.rentTax += tax;
		}
	}
	return report;
}
