#include "builtin_apps.h"

#include "player/app_sms.h"

#include <algorithm>


using namespace std;

const vector<string>& BuiltinApps::GetIds() {
	static const vector<string> ids = { SmsApp::GetId() };
	return ids;
}

bool BuiltinApps::IsBuiltin(const string& id) {
	const vector<string>& ids = GetIds();
	return find(ids.begin(), ids.end(), id) != ids.end();
}

AppMod* BuiltinApps::Create(const string& id) {
	if (id == SmsApp::GetId()) return new SmsApp();
	return nullptr;
}
