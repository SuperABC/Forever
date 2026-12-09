#pragma once

#include "society/organization_mod.h"


class BurgerFactoryOrganization : public OrganizationMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("organization")
	BurgerFactoryOrganization();

	static const char* GetId() { return "organization_burger_factory"; }
	virtual const char* GetType() const override { return "organization_burger_factory"; }
	virtual const char* GetName() override;

	static float GetPower() { return 1.f; }
	static const std::unordered_map<std::string, std::pair<int, int>>& GetRequirements();

	virtual void DesignJobsForRoom(const std::string& componentType, const std::string& componentName,
		const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) override;
	virtual void MonthlySettle(const OrganizationMonthlyState& state) override;

public:
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
