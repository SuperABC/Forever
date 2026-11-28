#pragma once

#include <string>

#include "common/json.h"
#include "story/script_mod.h"

// 设计说明见script_test.md。
class TestScript : public ScriptMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("script")
	TestScript() : id(count++) { }

	static const char* GetId() { return "script_test"; }
	virtual const char* GetType() const override { return "script_test"; }
	virtual const char* GetName() override {
		name = "test" + std::to_string(id);
		return name.data();
	}

	virtual void WrapScript(const Event* event, const std::vector<ScriptAction>& actions,
		const ScriptContext& context, RequestHandle* request) override {
		AutoCopy(actions);
		if (!request) return;

		int controlIdx = FindLabel("control", context);
		if (controlIdx < 0) return;

		if (request->Get("random citizen") == RequestStatus::Ok) {
			controlChange.SetName(request->GetResponse()["name"].AsString());
			actionStack.back()[controlIdx] = static_cast<const Change*>(&controlChange);
		}
	}

	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }

private:
	static inline int count = 0;
	int id;
	std::string name;
	ChangeControlChange controlChange;
};
