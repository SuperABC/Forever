#include "name.h"

#include "common/random.h"
#include "common/error.h"


using namespace std;

Name::Name(NameFactory* factory, const string& nameId) :
	mod(factory->CreateName(nameId)),
	factory(factory),
	type(),
	name() {
	if (!mod) {
		THROW_EXCEPTION(DataException, "Name " + nameId + " mod is null.\n");
	}

	type = mod->GetType();
	name = mod->GetName();
}

Name::~Name() {
	factory->DestroyName(mod);
}

string Name::GetType() const {
	return type;
}

string Name::GetName() const {
	return name;
}

NameMod* Name::GetMod() const {
	return mod;
}

string Name::GetSurname(const string& fullName) const {
	string result;
	MOD_CALL(mod, mod->GetSurname(fullName, [&](const string& value) { result = value; }));
	return result;
}

namespace {
	// 姓名唯一是硬要求：重试到上限仍然没有可用的名字就抛异常退出本局，不静默返回撞名结果，
	// 也不能放弃(出生的孩子不能删掉)，见name.md。
	constexpr int kMaxRetryAttempts = 1000;
}

string Name::GenerateName(bool allowMale, bool allowFemale, bool allowNeutral, const TakenFn& taken) const {
	string result;
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	for (int attempt = 0; attempt < kMaxRetryAttempts; attempt++) {
		MOD_CALL(mod, mod->GenerateName(allowMale, allowFemale, allowNeutral, [&](const string& value) { result = value; }));
		if (result.empty()) return result;
		if (reserve.find(result) == reserve.end() && !(taken && taken(result))) return result;
	}
	THROW_EXCEPTION(ModException,
		"Name generator could not produce an unused name after " + to_string(kMaxRetryAttempts) + " attempts.\n");
}

string Name::GenerateName(const string& surname,
	bool allowMale, bool allowFemale, bool allowNeutral, const TakenFn& taken) const {
	string result;
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	for (int attempt = 0; attempt < kMaxRetryAttempts; attempt++) {
		MOD_CALL(mod, mod->GenerateName(surname, allowMale, allowFemale, allowNeutral, [&](const string& value) { result = value; }));
		if (result.empty()) return result;
		if (reserve.find(result) == reserve.end() && !(taken && taken(result))) return result;
	}
	THROW_EXCEPTION(ModException,
		"Name generator could not produce an unused name with surname \"" + surname + "\" after " + to_string(kMaxRetryAttempts) + " attempts.\n");
}

void Name::ReserveName(const string& value) {
	reserve.insert(value);
}
