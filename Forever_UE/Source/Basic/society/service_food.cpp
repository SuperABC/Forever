#include "service_food.h"

#include "service_common.h"

#include <algorithm>

using namespace std;

// 每天需求：0岁0.4份，到15岁线性涨到1份，之后一直是1份，和财富无关。
#define FOOD_DAILY_NEWBORN 0.4f
#define FOOD_DAILY_ADULT 1.f
#define FOOD_ADULT_AGE 15
// 多少天没吃到饭百分数掉到0(需求上限=这么多天的每天需求)。
#define FOOD_EMPTY_DAYS 2.f
// 预算=整户财富(全体成员余额+存款+国债)摊到多少天。
#define FOOD_BUDGET_DAYS 30

int FoodService::count = 0;

FoodService::FoodService() : id(count++) {
}

const char* FoodService::GetName() {
	name = "FoodService" + to_string(id);
	return name.data();
}

void FoodService::SetProperty() {
	statusName = "饱食度";
	online = false;
	personalFluctuation = 0.2f; // 每人每天的需求上下浮动20%，吃饭比较稳定
	cityFluctuation = 0.1f;     // 全城每天的旺淡，上下10%
}

float FoodService::DailyDemand(int64_t wealth, int age) const {
	(void)wealth;
	if (age >= FOOD_ADULT_AGE) return FOOD_DAILY_ADULT;
	const float ratio = static_cast<float>(max(0, age)) / FOOD_ADULT_AGE;
	return FOOD_DAILY_NEWBORN + (FOOD_DAILY_ADULT - FOOD_DAILY_NEWBORN) * ratio;
}

int64_t FoodService::Budget(int64_t wealth) const {
	return wealth / FOOD_BUDGET_DAYS;
}

// 线性：需求0=100%，需求达到FOOD_EMPTY_DAYS天的量=0%。
float FoodService::DemandToPercent(float demand, float dailyDemand) const {
	if (dailyDemand <= 0.f) return 100.f;
	return clamp(100.f * (1.f - demand / EmptyDemandCap(FOOD_EMPTY_DAYS, dailyDemand)), 0.f, 100.f);
}

float FoodService::PercentToDemand(float percent, float dailyDemand) const {
	if (dailyDemand <= 0.f) return 0.f;
	return (1.f - clamp(percent, 0.f, 100.f) / 100.f) * EmptyDemandCap(FOOD_EMPTY_DAYS, dailyDemand);
}

// 按有效需求上限扣，保证充分休息一天正好增加dailyDemand(见DecayDemandPercent)；不需要吃的人(每天需求0)不扣。
float FoodService::DecayPercent(float percent, double seconds, float dailyDemand) const {
	return DecayDemandPercent(percent, seconds, dailyDemand, FOOD_EMPTY_DAYS);
}
