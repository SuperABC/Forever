#pragma once

#include "polit/party_mod.h"

#include <string>


// 民主党：较低的税和福利、较高的移民目标比例(2.0)，设计见party_democratic.md。
class DemocraticParty : public PartyMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("party")
	DemocraticParty();

	static const char* GetId() { return "party_democratic"; }
	virtual const char* GetType() const override { return "party_democratic"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override; // "民主党"
	virtual void SetProperty() override;

	virtual void Propose(const std::vector<PolicyValue>& current) override;
	virtual PartyCongress GetCongress(int year, int month) override;
	virtual void ChooseMeetingRoom(RequestHandle* request) override;
	virtual void AssignPowers(const PartyContext& context) override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
