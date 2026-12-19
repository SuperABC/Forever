#include "vehicle_tank.h"

using namespace std;

int TankVehicle::count = 0;

TankVehicle::TankVehicle() : id(count++) {
}

const char* TankVehicle::GetName() {
	name = "TankVehicle" + to_string(id);
	return name.data();
}

void TankVehicle::SetProperty() {
	// UE单位。车体(不含伸出去的炮管)的实际包围盒，见UE/Sample/Scripts/TANK.md。
	sizeX = 634.f; sizeY = 320.f; sizeZ = 262.f;

	// 驾驶蓝图在Sample自己的UE插件里(父类是主程序的AVehicleElement)，由UE/Sample/Scripts/make_tank_blueprints.py生成。
	blueprintPath = "/Sample/T-34-85/Actor/BP_TankElement.BP_TankElement_C"; // 目录名是早先沿用下来的，模型已经换成自己建的中型坦克

	// vehicle_basic：主程序自带的"上车"等选项；vehicle_tank：本mod的开炮脚本(Resource/vehicle_tank.script)。
	milestoneNames = { "vehicle_basic", "vehicle_tank" };

	// 下车点(车身局部坐标)：车体左侧(-Y)履带外面。
	exitOffsetX = 0.f;
	exitOffsetY = -270.f;
	exitOffsetZ = 100.f;

	drivable = true;
}
