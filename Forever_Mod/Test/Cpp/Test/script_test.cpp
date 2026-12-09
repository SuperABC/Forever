#include "script_test.h"


int TestScript::count = 0;

TestScript::TestScript() : id(count++) {
}

const char* TestScript::GetName() {
	name = "test" + std::to_string(id);
	return name.data();
}

void TestScript::WrapScript(const Event* event, const std::vector<ScriptAction>& actions,
	const ScriptContext& context, RequestHandle* request) {
	AutoCopy(actions);
	if (!request) return;

	int controlIdx = FindLabel("control", context);
	if (controlIdx < 0) return;

	if (request->Get("random citizen") == RequestStatus::Ok) {
		controlChange.SetName(request->GetResponse()["name"].AsString());
		actionStack.back()[controlIdx] = static_cast<const Change*>(&controlChange);
	}
}
