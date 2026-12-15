#include "storage_solid.h"

using namespace std;

int SolidStorage::count = 0;

SolidStorage::SolidStorage() : id(count++) {
}

const char* SolidStorage::GetName() {
	name = "SolidStorage" + to_string(id);
	return name.data();
}

void SolidStorage::SetProperty() {
	// 固体仓库(2026-12-08)：收所有带solid标签的货(小麦/牛肉/汉堡)，可取可放=独立仓库，见storage_solid.md。
	categories = { "solid" };
	capacity = 1000.f; // 单个库房房间的容量(2026-12-15从500翻倍)
	canTake = true;
	canPut = true;
}
