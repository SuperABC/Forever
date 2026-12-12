#include "room_storage_solid.h"

using namespace std;

int SolidStorageRoom::count = 0;

SolidStorageRoom::SolidStorageRoom() : id(count++) {
}

const char* SolidStorageRoom::GetName() {
	name = "SolidStorageRoom" + to_string(id);
	return name.data();
}

void SolidStorageRoom::SetProperty() {
	isStorage = true;
	storageType = "storage_solid"; // 收所有带solid标签的货，可取可放(独立仓库)
	// 每个库房1名仓管员(仓储组织按这个容纳量定员，见organization_storage.cpp)。
	isWorkspace = true;
	workspaceCapacity = 1;
	rent = 1000; // 每日房租10元(仓库，2026-12-11从20元改)
}
