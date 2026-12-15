#include "society/service.h"

#include "common/error.h"
#include "common/random.h"

#include <algorithm>
#include <cmath>


using namespace std;

namespace {
	// mod返回的数不可信(NaN/无穷/负数)：一律按fallback处理，再夹到[low, high]。
	float Sanitize(float value, float low, float high, float fallback) {
		if (!std::isfinite(value)) return fallback;
		return min(high, max(low, value));
	}
}

Service::Service(ServiceFactory* factory, ServiceMod* mod, const string& id, const string& category, float power) :
	mod(mod), factory(factory), id(id), category(category), power(power) {
	if (!mod) THROW_EXCEPTION(DataException, "Service '" + id + "' has no mod instance.\n");
}

Service::~Service() {
	if (factory && mod) factory->DestroyService(mod);
}

string Service::GetStatusName() const {
	return mod->statusName;
}

bool Service::IsOnline() const {
	return mod->online;
}

float Service::DailyDemand(int64_t wealth, int age) const {
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	return Sanitize(MOD_CALL(mod, mod->DailyDemand(wealth, age)), 0.f, 1e6f, 0.f);
}

float Service::PersonalFluctuation() const { return Sanitize(mod->personalFluctuation, 0.f, 1.f, 0.f); }
float Service::CityFluctuation() const { return Sanitize(mod->cityFluctuation, 0.f, 1.f, 0.f); }

int64_t Service::Budget(int64_t balance) const {
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	return MOD_CALL(mod, mod->Budget(balance));
}

float Service::DemandToPercent(float demand, float dailyDemand) const {
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	return Sanitize(MOD_CALL(mod, mod->DemandToPercent(demand, dailyDemand)), 0.f, 100.f, 100.f);
}

float Service::PercentToDemand(float percent, float dailyDemand) const {
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	return Sanitize(MOD_CALL(mod, mod->PercentToDemand(percent, dailyDemand)), 0.f, 1e6f, 0.f);
}

float Service::DecayPercent(float percent, double seconds, float dailyDemand) const {
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	return Sanitize(MOD_CALL(mod, mod->DecayPercent(percent, seconds, dailyDemand)), 0.f, 100.f, percent);
}
