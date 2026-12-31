#pragma once

#include "class.h"

#include "society/service_mod.h"
#include "society/service_factory.h"

#include <cstdint>
#include <string>


// 一个service实例：独占一个ServiceMod，加上注册时的大类和(夹紧后的)权重。不保存运行时状态，市民的需求值在Citizen上。
// 所有对mod的调用都包MOD_CALL并在这个实例自己的随机流里执行，返回值在这里做合法化(见service.md)。
class Service {
public:
	Service(ServiceFactory* factory, ServiceMod* mod, const std::string& id, const std::string& category, float power);
	~Service(); // 走工厂的deleter释放mod

	Service(const Service&) = delete;
	Service& operator=(const Service&) = delete;

	ServiceMod* GetMod() const { return mod; }
	// 注册id(service_<name>)。
	const std::string& GetId() const { return id; }
	const std::string& GetCategory() const { return category; }
	// 权重，已夹到[0,1](ClampModWeight)。
	float GetPower() const { return power; }
	std::string GetStatusName() const;
	bool IsOnline() const;

	// 每天增加多少需求(不为负的有限值)。
	float DailyDemand(int64_t wealth, int age) const;
	// 波动幅度，夹到[0,1]，语义见ServiceMod。
	float PersonalFluctuation() const;
	float CityFluctuation() const;
	// 预算=f(整户余额)，分。
	int64_t Budget(int64_t balance) const;
	// 需求值 -> 百分数，夹到[0,100]。
	float DemandToPercent(float demand, float dailyDemand) const;
	// 百分数 -> 需求值，不为负。
	float PercentToDemand(float percent, float dailyDemand) const;
	// 玩家的百分数按游戏秒数扣减，夹到[0,100]。
	float DecayPercent(float percent, double seconds, float dailyDemand) const;
	// 需求上限=PercentToDemand(0, daily)。每天有需求的人至少能攒到1份，否则只需零头的人永远买不到；
	// daily为0的人仍没有需求，上限保持0。
	float MaxDemand(float dailyDemand) const {
		const float maxDemand = PercentToDemand(0.f, dailyDemand);
		return dailyDemand > 0.f ? (maxDemand < 1.f ? 1.f : maxDemand) : maxDemand;
	}

private:
	ServiceMod* mod;
	ServiceFactory* factory;
	std::string id;
	std::string category;
	float power;
};
