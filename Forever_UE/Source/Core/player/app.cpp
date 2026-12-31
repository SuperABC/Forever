#include "app.h"

#include "common/random.h"
#include "common/error.h"
#include "player/sms.h"
#include "player/navigation.h"
#include <algorithm>


using namespace std;

App::App(AppFactory* factory, const string& id) :
	factory(factory),
	mod(factory->CreateApp(id)) {
	if (!mod) {
		THROW_EXCEPTION(DataException, "App " + id + " mod is null.\n");
	}
}

App::App(AppMod* builtin) :
	factory(nullptr),
	mod(builtin) {
	if (!mod) {
		THROW_EXCEPTION(DataException, "Builtin app is null.\n");
	}
}

App::~App() {
	if (factory) factory->DestroyApp(mod);
	else delete mod;
}

string App::GetType() const {
	return mod->GetType();
}

string App::GetName() const {
	return mod->GetName();
}

string App::GetDisplay() const {
	return mod->GetDisplay();
}

bool App::ShowOnDesktop() const {
	return mod->showOnDesktop;
}

void App::Init(Canvas* canvas, RequestHandle* request) {
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	MOD_CALL(mod, mod->Init(canvas, request));
}

void App::Loop(Canvas* canvas, int ms, RequestHandle* request) {
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	MOD_CALL(mod, mod->Loop(canvas, ms, request));
}

void App::Back(Canvas* canvas, RequestHandle* request) {
	MOD_CALL(mod, mod->Back(canvas, request));
}

void App::Refresh(Canvas* canvas, RequestHandle* request) {
	MOD_CALL(mod, mod->Refresh(canvas, request));
}

void App::Exit(RequestHandle* request) {
	MOD_CALL(mod, mod->Exit(request));
}


const vector<string>& BuiltinApps::GetIds() {
	static const vector<string> ids = { SmsApp::GetId(), NavigationApp::GetId() };
	return ids;
}

bool BuiltinApps::IsBuiltin(const string& id) {
	const vector<string>& ids = GetIds();
	return find(ids.begin(), ids.end(), id) != ids.end();
}

AppMod* BuiltinApps::Create(const string& id) {
	if (id == SmsApp::GetId()) return new SmsApp();
	if (id == NavigationApp::GetId()) return new NavigationApp();
	return nullptr;
}
