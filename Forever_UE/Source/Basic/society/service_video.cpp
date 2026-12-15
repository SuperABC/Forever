#include "service_video.h"

#include "service_common.h"

#include <algorithm>

using namespace std;

// 每天需求：不满18岁0份；18岁及以上按本人财富(分)走S形饱和曲线(见service_common.h，2026-12-12取代原来0/1/2份三档)：
// 2000元约0.04份，1万元2.5份，2万元约4.4份，上限5份。
#define VIDEO_ADULT_AGE 18
#define VIDEO_DAILY_LOW 0.f        // 没钱时的需求
#define VIDEO_DAILY_HIGH 5.f       // 上限，钱再多也只会接近它
#define VIDEO_WEALTH_MID 1000000   // 1万元时需求正好在两者中间
#define VIDEO_EXPONENT 3           // 比其他服务(2)陡：2000元压到0.1份以下，2万元到4份以上
// 多少天没看到视频百分数掉到0(需求上限=这么多天的每天需求)。
#define VIDEO_EMPTY_DAYS 4.f
// 预算=整户财富(全体成员余额+存款+国债)的千分之二再加10元(分)。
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
	personalFluctuation = 0.5f; // 每人每天的需求上下浮动50%
	cityFluctuation = 0.2f;     // 全城每天的旺淡，上下20%
}

float VideoService::DailyDemand(int64_t wealth, int age) const {
	if (age < VIDEO_ADULT_AGE) return 0.f;
	return SaturatingDemand(wealth, VIDEO_DAILY_LOW, VIDEO_DAILY_HIGH, VIDEO_WEALTH_MID, VIDEO_EXPONENT);
}

int64_t VideoService::Budget(int64_t wealth) const {
	return static_cast<int64_t>(static_cast<double>(wealth) * VIDEO_BUDGET_RATIO) + VIDEO_BUDGET_BASE;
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
