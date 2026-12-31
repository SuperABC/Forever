#include "vehicle_truck_reefer.h"

using namespace std;

int TruckReeferVehicle::count = 0;

TruckReeferVehicle::TruckReeferVehicle() : id(count++) {
}

const char* TruckReeferVehicle::GetName() {
	name = "TruckReeferVehicle" + to_string(id);
	return name.data();
}

void TruckReeferVehicle::SetProperty() {
	sizeX = 715.f; sizeY = 240.f; sizeZ = 341.f; // UE单位，车身包围盒(不含后视镜)

	// 驾驶蓝图：从AVehicleElement派生，轮子半径/重心在蓝图里填。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Truck_Reefer.BP_Truck_Reefer_C";

	// 脚本：靠近弹出"上车"，复用小汽车的vehicle_basic。
	milestoneNames = { "vehicle_basic" };

	// 下车点(车身局部坐标)：车头+X，驾驶室在前部，从左侧(-Y)车门下。
	exitOffsetX = 230.f;
	exitOffsetY = -230.f;
	exitOffsetZ = 100.f;

	drivable = true;
}
