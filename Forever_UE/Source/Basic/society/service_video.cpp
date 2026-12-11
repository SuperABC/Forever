#include "service_video.h"

#include <algorithm>

using namespace std;

// 每天需求：不满18岁0份；18岁及以上按本人财富(分)：不到2000元0份，2000~5000元1份，超过5000元2份。
#define VIDEO_ADULT_AGE 18
#define VIDEO_WEALTH_LOW 200000
#define VIDEO_WEALTH_HIGH 500000
// 多少天没看到视频百分数掉到0(需求上限=这么多天的每天需求)。
#define VIDEO_EMPTY_DAYS 4.f
// 预算=整户余额的千分之二再加10元(分)。
#define VIDEO_BUDGET_RATIO 0.002
#define VIDEO_BUDGET_BASE 1000

int VideoService::count = 0;

VideoService::VideoService() : id(count++) {
}

const char* VideoService::GetName() {
	name = "VideoService" + to_string(id);
	return name.data();
}

void VideoService::SetProperty() {
	statusName = "短视频";
	online = true;
}

float VideoService::DailyDemand(int64_t wealth, int age) const {
	if (age < VIDEO_ADULT_AGE) return 0.f;
	if (wealth > VIDEO_WEALTH_HIGH) return 2.f;
	return wealth >= VIDEO_WEALTH_LOW ? 1.f : 0.f;
}

int64_t VideoService::Budget(int64_t balance) const {
	return static_cast<int64_t>(static_cast<double>(balance) * VIDEO_BUDGET_RATIO) + VIDEO_BUDGET_BASE;
}

// 线性：需求0=100%，需求达到VIDEO_EMPTY_DAYS天的量=0%。
float VideoService::DemandToPercent(float demand, float dailyDemand) const {
	if (dailyDemand <= 0.f) return 100.f;
	return clamp(100.f * (1.f - demand / (VIDEO_EMPTY_DAYS * dailyDemand)), 0.f, 100.f);
}

float VideoService::PercentToDemand(float percent, float dailyDemand) const {
	if (dailyDemand <= 0.f) return 0.f;
	return (1.f - clamp(percent, 0.f, 100.f) / 100.f) * VIDEO_EMPTY_DAYS * dailyDemand;
}

// 每天固定扣100/VIDEO_EMPTY_DAYS个百分点；不看视频的人(每天需求0)不扣，保持100%。
float VideoService::DecayPercent(float percent, double seconds, float dailyDemand) const {
	if (dailyDemand <= 0.f) return percent;
	return max(0.f, percent - static_cast<float>(seconds / 86400.0 * 100.0 / VIDEO_EMPTY_DAYS));
}
