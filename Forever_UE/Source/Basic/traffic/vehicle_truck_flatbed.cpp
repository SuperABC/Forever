#include "vehicle_truck_flatbed.h"

using namespace std;

int TruckFlatbedVehicle::count = 0;

TruckFlatbedVehicle::TruckFlatbedVehicle() : id(count++) {
}

const char* TruckFlatbedVehicle::GetName() {
	name = "TruckFlatbedVehicle" + to_string(id);
	return name.data();
}

void TruckFlatbedVehicle::SetProperty() {
	sizeX = 715.f; sizeY = 240.f; sizeZ = 272.f; // UE单位，车身包围盒(不含后视镜)

	// 驾驶蓝图：从AVehicleElement派生，轮子半径/重心在蓝图里填。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Truck_Flatbed.BP_Truck_Flatbed_C";

	// 脚本：靠近弹出"上车"，复用小汽车的vehicle_basic。
	milestoneNames = { "vehicle_basic" };

	// 下车点(车身局部坐标)：车头+X，驾驶室在前部，从左侧(-Y)车门下。
	exitOffsetX = 230.f;
	exitOffsetY = -230.f;
	exitOffsetZ = 100.f;

	drivable = true;
}
