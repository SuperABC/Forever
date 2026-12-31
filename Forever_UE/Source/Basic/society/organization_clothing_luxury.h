#pragma once

#include "society/organization_mod.h"


// 高档服装店(2026-12-12)，设计见organization_clothing_luxury.md。
class LuxuryClothingOrganization : public OrganizationMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("organization")
	LuxuryClothingOrganization();

	static const char* GetId() { return "organization_clothing_luxury"; }
	virtual const char* GetType() const override { return "organization_clothing_luxury"; }
	virtual const char* GetName() override;

	static float GetPower() { return 1.f; }
	static const std::unordered_map<std::string, std::pair<int, int>>& GetRequirements();

	virtual void DesignJobsForRoom(const std::string& componentType, const std::string& componentName,
		const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) override;
	virtual void MonthlySettle(const OrganizationMonthlyState& state) override;
	virtual void CollectServices(Container* script, const std::vector<std::string>& stockTypes,
		RequestHandle* request) override;
	virtual void ApplyServiceUsage(const std::string& name, int count, Container* script) override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
