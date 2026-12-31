#include "vehicle_boat.h"

using namespace std;

int BoatVehicle::count = 0;

BoatVehicle::BoatVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* BoatVehicle::GetName() {
	name = "BoatVehicle" + to_string(id);
	return name.data();
}

void BoatVehicle::SetProperty() {
	// 拖网渔船(UE单位，约22m x 6.5m，高度含桅杆)。
	sizeX = 2224.f; sizeY = 654.f; sizeZ = 1092.f;

	// 可驾驶的船：蓝图继承ABoatElement(见Forever/Element/BoatElement.md)。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Boat_Trawler.BP_Boat_Trawler_C";

	// 脚本：只有最基础的"驾驶"选项，没有公交船，见Resource/Story/vehicle_boat.script。
	milestoneNames = { "vehicle_boat" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	// 下船点(船体局部坐标，船头+X)：船舷左侧(-Y)半宽外再加一点，抬高一些落入水里(玩家落水后自动进入游泳)；
	exitOffsetX = 0.f;
	exitOffsetY = -450.f;
	exitOffsetZ = 300.f;

	drivable = true;
	boardable = false; // 没有航线，不能当乘客搭乘
	capacity = 0;
}
