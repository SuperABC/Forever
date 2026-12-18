#include "settings.h"

#include "common/json.h"

#include <cmath>


using namespace std;

namespace {
	// Core自己认的键：默认值 + 校验(把合法值规范化后写进out，不合法返回原因)。新增一个Core用到的设置就在这里加一行。
	struct KnownKey {
		const char* key;
		ValueType defaultValue;
		string (*validate)(const ValueType& value, ValueType& out);
	};

	string PositiveNumber(const ValueType& value, ValueType& out) {
		if (!holds_alternative<int>(value) && !holds_alternative<double>(value)) return "must be a number";
		const double number = ToDouble(value);
		if (!(number > 0.0) || !isfinite(number)) return "must be a positive number";
		out = ValueType(number);
		return string();
	}

	string Latitude(const ValueType& value, ValueType& out) {
		if (!holds_alternative<int>(value) && !holds_alternative<double>(value)) return "must be a number";
		const double number = ToDouble(value);
		if (!(number >= -90.0 && number <= 90.0)) return "must be between -90 (south pole) and 90 (north pole)";
		out = ValueType(number);
		return string();
	}

	const KnownKey kKnownKeys[] = {
		{ GlobalSettings::kTimeFlowRatio, ValueType(10.0), &PositiveNumber },
		{ GlobalSettings::kLatitude, ValueType(30.0), &Latitude },
	};

	const KnownKey* FindKnown(const string& key) {
		for (const KnownKey& known : kKnownKeys) if (key == known.key) return &known;
		return nullptr;
	}
}

GlobalSettings::GlobalSettings() {
	for (const KnownKey& known : kKnownKeys) values[known.key] = known.defaultValue;
}

string GlobalSettings::Set(const string& key, const ValueType& value) {
	if (key.empty()) return "setting key is empty";
	ValueType stored = value;
	if (const KnownKey* known = FindKnown(key)) {
		const string error = known->validate(value, stored);
		if (!error.empty()) return "setting \"" + key + "\" " + error + " (got \"" + ToString(value) + "\")";
	}
	auto it = values.find(key);
	if (it != values.end() && it->second == stored) return string();
	values[key] = stored;
	changeCount++;
	return string();
}

const ValueType* GlobalSettings::Find(const string& key) const {
	auto it = values.find(key);
	return it == values.end() ? nullptr : &it->second;
}

double GlobalSettings::GetDouble(const string& key, double fallback) const {
	const ValueType* value = Find(key);
	return value ? ToDouble(*value) : fallback;
}

int GlobalSettings::GetInt(const string& key, int fallback) const {
	const ValueType* value = Find(key);
	return value ? ToInt(*value) : fallback;
}

bool GlobalSettings::GetBool(const string& key, bool fallback) const {
	const ValueType* value = Find(key);
	return value ? ToBool(*value) : fallback;
}

string GlobalSettings::GetString(const string& key, const string& fallback) const {
	const ValueType* value = Find(key);
	return value ? ToString(*value) : fallback;
}

bool GlobalSettings::FromJson(const JsonValue& json, ValueType& out) {
	if (json.IsBool()) { out = ValueType(json.AsBool()); return true; }
	if (json.IsInt()) { out = ValueType(json.AsInt()); return true; }
	if (json.IsNumeric()) { out = ValueType(json.AsDouble()); return true; }
	if (json.IsString()) { out = ValueType(json.AsString()); return true; }
	return false;
}
