#include "vehicle_speedboat.h"

using namespace std;

int SpeedboatVehicle::count = 0;

SpeedboatVehicle::SpeedboatVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* SpeedboatVehicle::GetName() {
	name = "SpeedboatVehicle" + to_string(id);
	return name.data();
}

void SpeedboatVehicle::SetProperty() {
	// 快艇(UE单位，约7.7m x 2.5m)。
	sizeX = 774.f; sizeY = 252.f; sizeZ = 263.f;

	// 可驾驶的船：蓝图继承ABoatElement(见Forever/Element/BoatElement.md)。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Boat_Speed.BP_Boat_Speed_C";

	// 脚本：只有最基础的"驾驶"选项，没有公交船，见Resource/Story/vehicle_boat.script。
	milestoneNames = { "vehicle_boat" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	// 下船点(船体局部坐标，船头+X)：左舷(-Y)外，抬高一些落入水里(玩家落水后自动进入游泳)。
	exitOffsetX = 0.f;
	exitOffsetY = -220.f;
	exitOffsetZ = 150.f;

	drivable = true;
	boardable = false; // 没有航线，不能当乘客搭乘
	capacity = 0;
}
