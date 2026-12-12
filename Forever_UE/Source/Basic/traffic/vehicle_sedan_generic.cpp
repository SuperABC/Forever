#include "vehicle_sedan_generic.h"

using namespace std;

int SedanGenericVehicle::count = 0;

SedanGenericVehicle::SedanGenericVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* SedanGenericVehicle::GetName() {
	name = "SedanGenericVehicle" + to_string(id);
	return name.data();
}

void SedanGenericVehicle::SetProperty() {
	// 外观：继承AVehicleElement的蓝图类，骨骼网格/轮骨在蓝图里设，这里只存资源路径，见vehicle_sedan_generic.md。
	blueprintPath = "/Game/3rdParty/Generic_Sedan_Car/Actor/BP_GenericSedanElement.BP_GenericSedanElement_C";

	// 没有ScriptMod，"靠近弹出上车选项"完全靠milestone触发，见Resource/Story/vehicle_basic.script。
	milestoneNames = { "vehicle_basic" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	drivable = true;

	// 车身尺寸(UE单位cm)：sizeX=车长，Core据此算倒车出库距离(2倍车长)，见vehicle.md"车位"。取骨骼网格体的包围盒。
	sizeX = 499.f;
	sizeY = 212.f;
	sizeZ = 150.f;
}
