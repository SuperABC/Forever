#pragma once

#include <string>

#include "common/json.h"
#include "story/script_mod.h"

// 设计说明见script_test.md。
class TestScript : public ScriptMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("script")
	TestScript();

	static const char* GetId() { return "script_test"; }
	virtual const char* GetType() const override { return "script_test"; }
	virtual const char* GetName() override;

	virtual void WrapScript(const Event* event, const std::vector<ScriptAction>& actions,
		const ScriptContext& context, RequestHandle* request) override;

	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }

private:
	static int count;
	int id;
	std::string name;
	ChangeControlChange controlChange;
};
