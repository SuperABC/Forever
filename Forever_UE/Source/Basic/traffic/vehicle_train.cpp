#include "vehicle_train.h"

using namespace std;

int TrainVehicle::count = 0;

TrainVehicle::TrainVehicle(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* TrainVehicle::GetName() {
	name = "TrainVehicle" + to_string(id);
	return name.data();
}

void TrainVehicle::SetProperty() {
	sizeX = 2099.f; sizeY = 332.f; sizeZ = 430.f; // UE单位，车厢的包围盒(原点在轨道基准面=线路曲线的高度，车轮落在高57的轨顶上)

	// 车头是载具蓝图(2026-12-21)：骨骼网格SKM_Train_Coach，只做运动学(不注册Chaos)，第一视角在司机座位(Tools/Internal/Props/make_train_actor.py生成)。
	// 线路车和存车线上能开的车都用它；后面的车厢仍是主程序拼的只给网格的Actor(transitCars)。
	blueprintPath = "/Game/Asset/Basic/Vehicle/Actor/BP_Train_Coach.BP_Train_Coach_C";
	// 蓝图加载失败时退回只给网格的车头(静态网格，长边沿X)。
	transitMeshPath = "/Game/Asset/Basic/Vehicle/Mesh/SM_Train_Coach.SM_Train_Coach";
	// 四节编组：车头 + 两节中间车厢 + 尾车(车头网格掉头摆)。每节长约21米，原点沿轨道相距20.98米(端面折棚对折棚)。
	transitCars = {
		{ "/Game/Asset/Basic/Vehicle/Mesh/SM_Train_Coach_Middle.SM_Train_Coach_Middle", false },
		{ "/Game/Asset/Basic/Vehicle/Mesh/SM_Train_Coach_Middle.SM_Train_Coach_Middle", false },
		{ "/Game/Asset/Basic/Vehicle/Mesh/SM_Train_Coach.SM_Train_Coach", true },
	};
	transitCarSpacing = 2.098f;
	transitBoxMarginX = -100.f; // 触发盒每端缩进1米，相邻两节隔开2米(大于人的直径)；最靠端头的侧门也在盒子里

	// 脚本：停站时的上车/下车选项，见Resource/Story/vehicle_train.script。
	milestoneNames = { "vehicle_train" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本

	// 下车点(车身局部坐标)：车头+X，乘客从右侧(+Y)车身中段下。是估计值，不合适再调。
	exitOffsetX = 0.f;
	exitOffsetY = 290.f;
	exitOffsetZ = 100.f;

	boardable = true;
	capacity = 300; // 四节，每节70多个座位
}
