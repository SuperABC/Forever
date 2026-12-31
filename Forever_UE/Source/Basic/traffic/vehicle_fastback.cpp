#include "vehicle_fastback.h"

using namespace std;

int FastbackVehicle::count = 0;

FastbackVehicle::FastbackVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* FastbackVehicle::GetName() {
	name = "FastbackVehicle" + to_string(id);
	return name.data();
}

void FastbackVehicle::SetProperty() {
	// 外观：继承AVehicleElement的蓝图类，骨骼网格/轮骨在蓝图里设，这里只存资源路径，见vehicle_fastback.md。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Car_Fastback.BP_Car_Fastback_C";

	// 没有ScriptMod，"靠近弹出上车选项"完全靠milestone触发，见Resource/Story/vehicle_basic.script。
	milestoneNames = { "vehicle_basic" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	drivable = true;

	// 车身尺寸(UE单位cm)：sizeX=车长，Core据此算倒车出库距离(2倍车长)，见vehicle.md"车位"。取车身(不含后视镜)的包围盒。
	sizeX = 466.f;
	sizeY = 193.f;
	sizeZ = 143.f;
}
