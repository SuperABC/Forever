#include "vehicle_bus.h"

using namespace std;

int BusVehicle::count = 0;

BusVehicle::BusVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* BusVehicle::GetName() {
	name = "BusVehicle" + to_string(id);
	return name.data();
}

void BusVehicle::SetProperty() {
	sizeX = 1051.f; sizeY = 250.f; sizeZ = 312.f; // UE单位，车身包围盒(不含后视镜)

	// 线路公交和停车场公交是同一个载具蓝图(线路上远处运动学、近处交给BusController)，见vehicle_bus.md。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Bus_City.BP_Bus_City_C";

	// 脚本：上下车/驾驶选项，见Resource/Story/vehicle_bus.script。
	milestoneNames = { "vehicle_bus" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	// 下车点(车身局部坐标)：车头+X，乘客从右侧(+Y)靠前的车门下。是估计值，不合适再调。
	exitOffsetX = 440.f;
	exitOffsetY = 230.f;
	exitOffsetZ = 100.f;

	drivable = true;
	boardable = true;
	capacity = 30;
}
