#include "room_villa.h"

using namespace std;

int VillaRoom::count = 0;

VillaRoom::VillaRoom() : id(count++) {
}

const char* VillaRoom::GetName() {
	name = "VillaRoom" + to_string(id);
	return name.data();
}

void VillaRoom::SetProperty() {
	// 一栋别墅只有这一个住宅房间，整栋楼的6个名额都记在它身上。
	isResidence = true;
	residenceCapacity = 6;
	rent = 12000; // 每日房租120元：按住宅每个名额20元(room_residence)乘6，占位值
	// 不摆家具(不重写Layout)：别墅户型固定，家具由别墅建筑自己摆，见building_residence_low.md"家具"。
}
