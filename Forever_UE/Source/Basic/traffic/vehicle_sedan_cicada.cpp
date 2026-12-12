#include "vehicle_sedan_cicada.h"

using namespace std;

int SedanCicadaVehicle::count = 0;

SedanCicadaVehicle::SedanCicadaVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* SedanCicadaVehicle::GetName() {
	name = "SedanCicadaVehicle" + to_string(id);
	return name.data();
}

void SedanCicadaVehicle::SetProperty() {
	// 外观：继承AVehicleElement的蓝图类，骨骼网格/轮骨在蓝图里设，这里只存资源路径，见vehicle_sedan_cicada.md。
	blueprintPath = "/Game/3rdParty/Cicada_-_Retro_Cartoon_Car/Actor/BP_CicadaElement.BP_CicadaElement_C";

	// 没有ScriptMod，"靠近弹出上车选项"完全靠milestone触发，见Resource/Story/vehicle_basic.script。
	milestoneNames = { "vehicle_basic" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	drivable = true;

	// 车身尺寸(UE单位cm)：sizeX=车长，Core据此算倒车出库距离(2倍车长)，见vehicle.md"车位"。取骨骼网格体的包围盒。
	sizeX = 374.f;
	sizeY = 194.f;
	sizeZ = 205.f;
}
