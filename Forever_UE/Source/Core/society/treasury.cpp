#include "society/treasury.h"

#include "populace/citizen.h"

#include <algorithm>


using namespace std;

int64_t Treasury::DepositOf(const Citizen* citizen) const {
	auto it = deposits.find(citizen);
	return it != deposits.end() ? it->second : 0;
}

int64_t Treasury::TotalDeposits() const {
	int64_t total = 0;
	for (const auto& [citizen, amount] : deposits) total += amount;
	return total;
}

int64_t Treasury::BondsOf(const Citizen* citizen) const {
	int64_t total = 0;
	for (const Bond& bond : bonds) {
		if (bond.holder == citizen) total += bond.principal;
	}
	return total;
}

int64_t Treasury::TotalBonds() const {
	int64_t total = 0;
	for (const Bond& bond : bonds) total += bond.principal;
	return total;
}

int64_t Treasury::NetPosition(const Ledger& ledger) const {
	return ledger.Balance(Holder::Government()) - TotalDeposits() - TotalBonds();
}

void Treasury::Deposit(Ledger& ledger, Citizen* citizen, int64_t amount) {
	if (!citizen || amount <= 0) return;
	ledger.Transfer(Holder::Of(citizen), Holder::Government(), amount, Flow::DEPOSIT);
	deposits[citizen] += amount;
}

int64_t Treasury::Withdraw(Ledger& ledger, const Citizen* citizen, int64_t amount) {
	auto it = deposits.find(citizen);
	if (it == deposits.end() || amount <= 0) return 0;
	int64_t taken = min(amount, it->second);
	ledger.Transfer(Holder::Government(), Holder::Of(citizen), taken, Flow::WITHDRAW);
	it->second -= taken;
	if (it->second <= 0) deposits.erase(it);
	return taken;
}

int64_t Treasury::SpendableOf(const Ledger& ledger, const Citizen* citizen) const {
	return ledger.Balance(Holder::Of(citizen)) + DepositOf(citizen);
}

void Treasury::Pay(Ledger& ledger, const Holder& from, const Holder& to, int64_t amount, Flow kind) {
	// 和Ledger::Transfer同样的无效条件：什么都不付的时候也不能去动存款。
	if (amount <= 0 || from == to) return;
	if (from.kind == Holder::CITIZEN) {
		const int64_t cash = ledger.Balance(from);
		if (cash < amount) Withdraw(ledger, static_cast<const Citizen*>(from.ref), amount - cash);
	}
	ledger.Transfer(from, to, amount, kind);
}

void Treasury::Subscribe(Ledger& ledger, Citizen* citizen, int64_t amount, int rateBp, int termDays) {
	if (!citizen || amount <= 0) return;
	Pay(ledger, Holder::Of(citizen), Holder::Government(), amount, Flow::BOND_ISSUE);
	bonds.push_back({ citizen, amount, rateBp, day + termDays });
}

int64_t Treasury::RedeemBonds(Ledger& ledger, Citizen* citizen) {
	int64_t total = 0;
	for (size_t i = 0; i < bonds.size();) {
		if (bonds[i].holder != citizen) {
			i++;
			continue;
		}
		ledger.Transfer(Holder::Government(), Holder::Of(citizen), bonds[i].principal, Flow::BOND_REPAY);
		total += bonds[i].principal;
		bonds.erase(bonds.begin() + i);
	}
	return total;
}

void Treasury::Inherit(const Citizen* citizen, const vector<Citizen*>& heirs) {
	const int64_t count = static_cast<int64_t>(heirs.size());
	// 第i个继承人分到的份额：平分，零头给第一个。
	auto shareOf = [count](int64_t amount, size_t i) { return amount / count + (i == 0 ? amount % count : 0); };

	if (auto it = deposits.find(citizen); it != deposits.end()) {
		const int64_t amount = it->second;
		deposits.erase(it);
		for (size_t i = 0; i < heirs.size(); i++) {
			if (const int64_t share = shareOf(amount, i); share > 0) deposits[heirs[i]] += share;
		}
	}

	vector<Bond> kept;
	kept.reserve(bonds.size());
	for (const Bond& bond : bonds) {
		if (bond.holder != citizen) {
			kept.push_back(bond);
			continue;
		}
		for (size_t i = 0; i < heirs.size(); i++) {
			if (const int64_t share = shareOf(bond.principal, i); share > 0) kept.push_back({ heirs[i], share, bond.rateBp, bond.maturityDay });
		}
	}
	bonds.swap(kept);
}

int64_t Treasury::RepayMatured(Ledger& ledger) {
	int64_t total = 0;
	for (size_t i = 0; i < bonds.size();) {
		if (bonds[i].maturityDay > day) {
			i++;
			continue;
		}
		ledger.Transfer(Holder::Government(), Holder::Of(bonds[i].holder), bonds[i].principal, Flow::BOND_REPAY);
		total += bonds[i].principal;
		bonds.erase(bonds.begin() + i);
	}
	return total;
}

Treasury::Interest Treasury::PayInterest(Ledger& ledger, const GovernmentPolicy& policy) {
	Interest result;
	auto pay = [&](Citizen* citizen, int64_t interest, Flow flow, int64_t& sum) {
		if (interest <= 0) return;
		ledger.Transfer(Holder::Government(), Holder::Of(citizen), interest, flow);
		int64_t tax = policy.Tax(interest, policy.incomeTaxPercent);
		// 从刚到手的利息里代扣，不会动到存款，所以不走Pay(Pay可能改存款表，而外面正在遍历它)。
		ledger.Transfer(Holder::Of(citizen), Holder::Government(), tax, Flow::INCOME_TAX);
		sum += interest;
		result.tax += tax;
	};
	for (const auto& [citizen, amount] : deposits) {
		int64_t interest = amount * policy.depositRateBp / 10000 / 12;
		pay(const_cast<Citizen*>(citizen), interest, Flow::DEPOSIT_INTEREST, result.deposit);
	}
	for (const Bond& bond : bonds) {
		int64_t interest = bond.principal * bond.rateBp / 10000 / 12;
		pay(bond.holder, interest, Flow::BOND_INTEREST, result.bond);
	}
	return result;
}
