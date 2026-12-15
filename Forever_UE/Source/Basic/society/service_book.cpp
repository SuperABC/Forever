#include "service_book.h"

#include "service_common.h"

#include <algorithm>

using namespace std;

// 每天需求：不满6岁0份；按本人财富(分)走S形饱和曲线(见service_common.h，2026-12-12取代原来2000元/1万元三档跳变)。
#define SVC_MIN_AGE 6
#define SVC_DAILY_LOW (1.f / 60)     // 没钱时的需求(原穷人值)
#define SVC_DAILY_HIGH (1.f / 7)    // 上限，钱再多也只会接近它(原富人值)
#define SVC_WEALTH_MID 1000000  // 1万元时需求正好在两者中间
#define SVC_EXPONENT 2          // S形陡峭程度
// 多少天没享受到这项服务百分数掉到0(需求上限=这么多天的每天需求)。
#define SVC_EMPTY_DAYS 30.f
// 预算=整户财富(全体成员余额+存款+国债)摊到多少天。
#define SVC_BUDGET_DAYS 30

int BookService::count = 0;

BookService::BookService() : id(count++) {
}

const char* BookService::GetName() {
	name = "BookService" + to_string(id);
	return name.data();
}

void BookService::SetProperty() {
	statusName = "阅读";
	online = false;
	personalFluctuation = 0.5f; // 每人每天的需求上下浮动50%
	cityFluctuation = 0.2f;     // 全城每天的旺淡，上下20%
}

float BookService::DailyDemand(int64_t wealth, int age) const {
	if (age < SVC_MIN_AGE) return 0.f;
	return SaturatingDemand(wealth, SVC_DAILY_LOW, SVC_DAILY_HIGH, SVC_WEALTH_MID, SVC_EXPONENT);
}

int64_t BookService::Budget(int64_t wealth) const {
	return wealth / SVC_BUDGET_DAYS;
}

// 线性：需求0=100%，需求达到SVC_EMPTY_DAYS天的量=0%。
float BookService::DemandToPercent(float demand, float dailyDemand) const {
	if (dailyDemand <= 0.f) return 100.f;
	return clamp(100.f * (1.f - demand / (SVC_EMPTY_DAYS * dailyDemand)), 0.f, 100.f);
}

float BookService::PercentToDemand(float percent, float dailyDemand) const {
	if (dailyDemand <= 0.f) return 0.f;
	return (1.f - clamp(percent, 0.f, 100.f) / 100.f) * SVC_EMPTY_DAYS * dailyDemand;
}

// 每天固定扣100/SVC_EMPTY_DAYS个百分点(和每天需求多少无关)；不需要的人(每天需求0)不扣。
float BookService::DecayPercent(float percent, double seconds, float dailyDemand) const {
	if (dailyDemand <= 0.f) return percent;
	return max(0.f, percent - static_cast<float>(seconds / 86400.0 * 100.0 / SVC_EMPTY_DAYS));
}
