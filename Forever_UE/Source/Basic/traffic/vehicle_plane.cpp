#include "vehicle_plane.h"

using namespace std;

int PlaneVehicle::count = 0;

PlaneVehicle::PlaneVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* PlaneVehicle::GetName() {
	name = "PlaneVehicle" + to_string(id);
	return name.data();
}

void PlaneVehicle::SetProperty() {
	sizeX = 3000.f; sizeY = 2500.f; sizeZ = 800.f;

	// 停机位飞机和线路飞机是同一个载具蓝图(继承PlaneElement，见PlaneElement.md)；蓝图没有线路控制器，线路飞机一直是运动学的。
	blueprintPath = "/Game/3rdParty/Low-poly_Airplane/Actor/BP_PlaneElement.BP_PlaneElement_C";

	// 脚本：停机位里的飞机提供"驾驶"选项，线路上的飞机停靠跑道中点时提供"上车/下车"，见Resource/Story/vehicle_plane.script。
	milestoneNames = { "vehicle_plane" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	// 下车点(车身局部坐标)：机身左后方(-X后、-Y左)，避开机翼；是估计值，不合适再调。
	exitOffsetX = -300.f;
	exitOffsetY = -200.f;
	exitOffsetZ = 200.f; // 飞机原点比地面还低，100会让胶囊体底部陷进地形导致永远被挡，抬高后让人落地

	drivable = true;
	boardable = true; // 线路上的飞机可搭乘
	capacity = 150;
}
