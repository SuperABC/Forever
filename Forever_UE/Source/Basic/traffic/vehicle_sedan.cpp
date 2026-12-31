#include "vehicle_sedan.h"

using namespace std;

int SedanVehicle::count = 0;

SedanVehicle::SedanVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* SedanVehicle::GetName() {
	name = "SedanVehicle" + to_string(id);
	return name.data();
}

void SedanVehicle::SetProperty() {
	// 外观：继承AVehicleElement的蓝图类，骨骼网格/轮骨在蓝图里设，这里只存资源路径，见vehicle_sedan.md。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Car_Exec.BP_Car_Exec_C";

	// 没有ScriptMod，"靠近弹出上车选项"完全靠milestone触发，见Resource/Story/vehicle_basic.script。
	milestoneNames = { "vehicle_basic" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	drivable = true;

	// 车身尺寸(UE单位cm)：sizeX=车长，Core据此算倒车出库距离(2倍车长)，见vehicle.md"车位"。取车身(不含后视镜)的包围盒。
	sizeX = 491.f;
	sizeY = 192.f;
	sizeZ = 150.f;
}
