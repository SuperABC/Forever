#include "vehicle_sedan_arcade.h"

using namespace std;

int SedanArcadeVehicle::count = 0;

SedanArcadeVehicle::SedanArcadeVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* SedanArcadeVehicle::GetName() {
	name = "SedanArcadeVehicle" + to_string(id);
	return name.data();
}

void SedanArcadeVehicle::SetProperty() {
	// 外观：继承AVehicleElement的蓝图类，骨骼网格/轮骨在蓝图里设，这里只存资源路径，见vehicle_sedan_arcade.md。
	blueprintPath = "/Game/3rdParty/Cars_for_Arcade_Demolition_Racing_Games/Actor/BP_VehicleElement.BP_VehicleElement_C";

	// 没有ScriptMod，"靠近弹出上车选项"完全靠milestone触发，见Resource/Story/vehicle_basic.script。
	milestoneNames = { "vehicle_basic" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	drivable = true;

	// 车身尺寸(UE单位cm)：sizeX=车长，Core据此算倒车出库距离(2倍车长)，见vehicle.md"车位"。占位值，按蓝图网格实际包围盒调。
	sizeX = 450.f;
	sizeY = 180.f;
	sizeZ = 150.f;
}
