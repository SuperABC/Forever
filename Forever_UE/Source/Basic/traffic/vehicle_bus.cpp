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
	sizeX = 786.f; sizeY = 312.f; sizeZ = 347.f; // UE单位，PAZ_652模型的实际包围盒

	// 线路公交和停车场公交是同一个载具蓝图(线路上远处运动学、近处交给BusController)，见vehicle_bus.md。
	blueprintPath = "/Game/3rdParty/PAZ_652/Actor/BP_BusElement.BP_BusElement_C";

	// 脚本：上下车/驾驶选项，见Resource/Story/vehicle_bus.script。
	milestoneNames = { "vehicle_bus" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	// 下车点(车身局部坐标)：车头+X，乘客从右侧(+Y)靠前的车门下。是估计值，不合适再调。
	exitOffsetX = 250.f;
	exitOffsetY = 250.f;
	exitOffsetZ = 100.f;

	drivable = true;
	boardable = true;
	capacity = 30;
}
