#include "surface.h"

#include <deque>
#include <mutex>
#include <unordered_map>


using namespace std;

namespace {
	struct NameTable {
		mutex guard;
		deque<string> names{ string() }; // deque：增长时已有元素的引用不失效
		unordered_map<string, uint16_t> ids;
	};
	NameTable& Table() {
		static NameTable table;
		return table;
	}
}

uint16_t SurfaceNames::Intern(const string& value) {
	if (value.empty()) return 0;
	NameTable& table = Table();
	lock_guard<mutex> lock(table.guard);
	auto found = table.ids.find(value);
	if (found != table.ids.end()) return found->second;
	if (table.names.size() > UINT16_MAX) return 0; // 表满了当没指定，退回默认材质
	const uint16_t id = static_cast<uint16_t>(table.names.size());
	table.names.push_back(value);
	table.ids.emplace(value, id);
	return id;
}

const string& SurfaceNames::Get(uint16_t id) {
	NameTable& table = Table();
	lock_guard<mutex> lock(table.guard);
	return id < table.names.size() ? table.names[id] : table.names[0];
}

void SurfaceStyle::SetAllTags(const string& tag) {
	const uint16_t id = SurfaceNames::Intern(tag);
	for (uint16_t& value : tags) value = id;
}

bool SurfaceStyle::HasMaterial() const {
	for (uint16_t value : materials) if (value) return true;
	return false;
}

void SurfaceStyle::OverrideLike(int ref, const string& material) {
	const uint16_t id = SurfaceNames::Intern(material), tag = tags[ref];
	for (int side = 0; side < SURFACE_SIDE_COUNT; side++) {
		if (side == ref || (tag && tags[side] == tag)) materials[side] = id;
	}
}
