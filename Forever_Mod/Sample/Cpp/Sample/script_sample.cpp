#include "script_sample.h"


int SampleScript::count = 0;

SampleScript::SampleScript() : id(count++) {
}

const char* SampleScript::GetName() {
	name = "sample" + std::to_string(id);
	return name.data();
}

void SampleScript::WrapScript(const Event* event, const std::vector<ScriptAction>& actions,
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
