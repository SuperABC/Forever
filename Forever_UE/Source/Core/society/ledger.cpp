#include "society/ledger.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>


using namespace std;

namespace {
	// 经营性的资金往来(GetOperating)：组织自己做生意的收支，不含股权、融资、利润税和外部注资。
	bool IsOperatingFlow(Flow kind) {
		switch (kind) {
		case Flow::GOODS_INTERNAL:
		case Flow::GOODS_IMPORT:
		case Flow::GOODS_EXPORT:
		case Flow::TARIFF:
		case Flow::SERVICE_PURCHASE:
		case Flow::SERVICE_EXPORT:
		case Flow::CONSUMPTION_TAX:
		case Flow::RENT:
		case Flow::RENT_TAX:
		case Flow::WAGE:
			return true;
		default:
			return false;
		}
	}
}

bool FindHolderKind(const string& name, Holder::Kind& kind) {
	if (name == "citizen") kind = Holder::CITIZEN;
	else if (name == "organization") kind = Holder::ORGANIZATION;
	else if (name == "government") kind = Holder::GOVERNMENT;
	else if (name == "outside") kind = Holder::OUTSIDE;
	else return false;
	return true;
}

int64_t& Ledger::Slot(const Holder& party) {
	switch (party.kind) {
	case Holder::GOVERNMENT: return government;
	case Holder::CITIZEN: return citizens[static_cast<const Citizen*>(party.ref)];
	case Holder::ORGANIZATION: return organizations[static_cast<const Organization*>(party.ref)];
	default: return outside;
	}
}

int64_t Ledger::Balance(const Holder& party) const {
	switch (party.kind) {
	case Holder::GOVERNMENT: return government;
	case Holder::CITIZEN: {
		auto it = citizens.find(static_cast<const Citizen*>(party.ref));
		return it != citizens.end() ? it->second : 0;
	}
	case Holder::ORGANIZATION: {
		auto it = organizations.find(static_cast<const Organization*>(party.ref));
		return it != organizations.end() ? it->second : 0;
	}
	default: return outside;
	}
}

double Ledger::InjectionRatio() const {
	if (initialInjection <= 0) return 1.0;
	return max(0.0, static_cast<double>(-outside) / static_cast<double>(initialInjection));
}

const char* FlowName(Flow flow) {
	switch (flow) {
	case Flow::INJECTION: return "城市外注资";
	case Flow::GOODS_INTERNAL: return "城内货款";
	case Flow::GOODS_IMPORT: return "进口货款";
	case Flow::GOODS_EXPORT: return "出口货款";
	case Flow::TARIFF: return "关税";
	case Flow::SERVICE_PURCHASE: return "买饭(服务)";
	case Flow::CONSUMPTION_TAX: return "消费税";
	case Flow::RENT: return "房租";
	case Flow::RENT_TAX: return "房租税";
	case Flow::WAGE: return "工资";
	case Flow::INCOME_TAX: return "所得税";
	case Flow::PENSION: return "养老金";
	case Flow::UNEMPLOYMENT: return "失业补助";
	case Flow::MINOR_ALLOWANCE: return "未成年补助";
	case Flow::CORPORATE_TAX: return "企业税";
	case Flow::DIVIDEND: return "分红";
	case Flow::RESTART_FUNDS: return "重启集资";
	case Flow::DEBT_WRITE_OFF: return "核销负债";
	case Flow::DEPOSIT: return "存款";
	case Flow::WITHDRAW: return "取款";
	case Flow::DEPOSIT_INTEREST: return "存款利息";
	case Flow::STOCK_TRADE: return "股票成交";
	case Flow::BOND_ISSUE: return "国债认购";
	case Flow::BOND_REPAY: return "国债还本";
	case Flow::BOND_INTEREST: return "国债利息";
	case Flow::PRINT_MONEY: return "印钞";
	case Flow::EMIGRATE: return "离城带走";
	case Flow::INHERIT: return "遗产";
	case Flow::SERVICE_EXPORT: return "服务出口";
	case Flow::MOVE_OUT_FUNDS: return "安家钱";
	case Flow::SCRIPT_TRANSFER: return "脚本转账";
	default: return "?";
	}
}

int64_t Ledger::FlowTotal(Flow kind, Holder::Kind from, Holder::Kind to) const {
	return flowTotals[static_cast<size_t>(kind) * 16 + static_cast<size_t>(from) * 4 + static_cast<size_t>(to)];
}

void Ledger::Transfer(const Holder& from, const Holder& to, int64_t amount, Flow kind) {
	if (amount <= 0) return;
	if (from == to) return;
	flowTotals[static_cast<size_t>(kind) * 16 + static_cast<size_t>(from.kind) * 4 + static_cast<size_t>(to.kind)] += amount;
	Slot(from) -= amount;
	Slot(to) += amount;
	if (IsOperatingFlow(kind)) {
		if (from.kind == Holder::ORGANIZATION) operating[static_cast<const Organization*>(from.ref)].expense += amount;
		if (to.kind == Holder::ORGANIZATION) operating[static_cast<const Organization*>(to.ref)].income += amount;
	}
}

Ledger::Operating Ledger::GetOperating(const Organization* organization) const {
	auto it = operating.find(organization);
	return it != operating.end() ? it->second : Operating();
}

int64_t Ledger::CitizensTotal() const {
	int64_t total = 0;
	for (const auto& [citizen, balance] : citizens) total += balance;
	return total;
}

int64_t Ledger::OrganizationsTotal() const {
	int64_t total = 0;
	for (const auto& [organization, balance] : organizations) total += balance;
	return total;
}

int64_t Ledger::Total() const {
	return outside + government + CitizensTotal() + OrganizationsTotal();
}

string FormatMoney(int64_t cents) {
	char buffer[64];
	int64_t absolute = cents < 0 ? -cents : cents;
	snprintf(buffer, sizeof(buffer), "%s%lld.%02lld元", cents < 0 ? "-" : "",
		static_cast<long long>(absolute / 100), static_cast<long long>(absolute % 100));
	return buffer;
}
