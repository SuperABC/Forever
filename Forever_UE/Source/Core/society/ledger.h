#pragma once

#include "class.h"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>


// 一个账户的持有者：城市外、政府、某个市民、某个组织。
struct Holder {
	enum Kind { OUTSIDE, GOVERNMENT, CITIZEN, ORGANIZATION };

	Kind kind = OUTSIDE;
	const void* ref = nullptr; // CITIZEN/ORGANIZATION时是对应对象的指针

	static Holder Outside() { return { OUTSIDE, nullptr }; }
	static Holder Government() { return { GOVERNMENT, nullptr }; }
	static Holder Of(const Citizen* citizen) { return { CITIZEN, citizen }; }
	static Holder Of(const Organization* organization) { return { ORGANIZATION, organization }; }

	bool operator==(const Holder& other) const { return kind == other.kind && ref == other.ref; }
};

// 脚本和请求里写的账户种类名("citizen"/"organization"/"government"/"outside")换成Kind，不认识返回false。
bool FindHolderKind(const std::string& name, Holder::Kind& kind);

// 每笔转账的类别，用于统计各类账户的收入/支出明细。
enum class Flow {
	INJECTION,        // 城市外注资（开局）
	GOODS_INTERNAL,   // 城内货款（批发）
	GOODS_IMPORT,     // 进口货款（付给城市外）
	GOODS_EXPORT,     // 出口货款（城市外付出）
	TARIFF,           // 关税
	SERVICE_PURCHASE, // 市民买服务（吃饭）
	CONSUMPTION_TAX,  // 消费税
	RENT,             // 房租
	RENT_TAX,         // 房租税
	WAGE,             // 工资
	INCOME_TAX,       // 所得税（工资、分红）
	PENSION,          // 养老金
	UNEMPLOYMENT,     // 失业补助
	MINOR_ALLOWANCE,  // 未成年补助
	CORPORATE_TAX,    // 企业税
	DIVIDEND,         // 分红
	RESTART_FUNDS,    // 重启集资
	DEBT_WRITE_OFF,   // 核销的旧负债（企业重启、离城市民的欠款）
	DEPOSIT,          // 市民存入政府
	WITHDRAW,         // 市民从政府取出存款
	DEPOSIT_INTEREST, // 存款利息（政府付给市民）
	STOCK_TRADE,      // 股票成交款（买方付给卖方）
	BOND_ISSUE,       // 国债认购款（市民付给政府）
	BOND_REPAY,       // 国债本金偿还（政府付给市民）
	BOND_INTEREST,    // 国债利息（政府付给市民）
	PRINT_MONEY,      // 印钞（城市外账户直接打给政府）
	EMIGRATE,         // 离城市民带走的正余额（付给城市外）
	INHERIT,          // 自然死亡市民的遗产（给在世配偶/子女，没有继承人时归政府），见populace/demography.md
	SERVICE_EXPORT,   // 服务出口（城市外付给出口服务的组织），见society/economy.md
	MOVE_OUT_FUNDS,   // 成年搬出时家里的成年人给的安家钱，见populace/demography.md
	SCRIPT_TRANSFER,  // 脚本转账(transfer_money)
	COUNT
};
const char* FlowName(Flow flow); // 中文名

// 全城账本：所有金额int64、单位分。资金只能经Transfer在两个账户之间转移，所以整个账本的
// 总和永远是0（城市外账户为负，等于对城内的净注资），Total()用来每日校验。详见ledger.md。
class Ledger {
	friend class SocietySaveCodec;
public:
	int64_t Balance(const Holder& party) const;

	// 开局外部给全城的注资总额(分，正数)，InitFunds注资完记下，是三重负反馈的基准。状态，随社会段存档。
	int64_t GetInitialInjection() const { return initialInjection; }
	void SetInitialInjection(int64_t value) { initialInjection = value; }
	// 当前全部注资(城市外账户余额取反)与开局注资之比x，范围[0,+inf)；没记过开局注资时返回1。
	double InjectionRatio() const;

	// from付给to amount分。amount<=0或者from==to不做任何事。不检查余额：账户可以变成负数
	// （企业资金为负即倒闭，由上层判断）。
	void Transfer(const Holder& from, const Holder& to, int64_t amount, Flow kind);

	// 累计流水：某类别、从某类账户到某类账户的累计金额（分），报表用月初/月末两次快照相减得到当月值。
	int64_t FlowTotal(Flow kind, Holder::Kind from, Holder::Kind to) const;
	const std::array<int64_t, static_cast<size_t>(Flow::COUNT) * 16>& GetFlowTotals() const { return flowTotals; }

	// 某个组织从开始到现在的经营收入/支出累计（分），按组织类型看盈亏的报表用(两次相减得到一段时期的值)。
	// 只算经营：货款、关税、服务、消费税、房租、工资；不算增发/买卖股票、分红、企业税、注资、重启集资、核销负债。
	// 不存档，读档后从0重新累计。
	struct Operating { int64_t income = 0, expense = 0; };
	Operating GetOperating(const Organization* organization) const;

	// 全部账户之和，正常情况下恒为0。
	int64_t Total() const;

	// 分类汇总，供报表使用。
	int64_t CitizensTotal() const;
	int64_t OrganizationsTotal() const;

	const std::unordered_map<const Citizen*, int64_t>& GetCitizenBalances() const { return citizens; }
	const std::unordered_map<const Organization*, int64_t>& GetOrganizationBalances() const { return organizations; }

private:
	int64_t& Slot(const Holder& party);

	std::array<int64_t, static_cast<size_t>(Flow::COUNT) * 16> flowTotals{}; // [类别][付款方类][收款方类]
	int64_t outside = 0;
	int64_t initialInjection = 0;
	int64_t government = 0;
	std::unordered_map<const Citizen*, int64_t> citizens;
	std::unordered_map<const Organization*, int64_t> organizations;
	std::unordered_map<const Organization*, Operating> operating; // 见GetOperating，不存档
};

// 分转成"元"的显示字符串，如 1234567 -> "12345.67元"。内部一律用分，只有显示时才除以100。
std::string FormatMoney(int64_t cents);
