#pragma once

#include "common/mod.h"

#include <string>
#include <vector>

// 设计见vehicle_mod.md。
class VehicleMod {
public:
	VehicleMod() = default;
	virtual ~VehicleMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。载具的由Vehicle::GetDisplayName读(对话历史来源名、事件的$$local.vehicle字段、调度短信)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填下面的字段(不在构造函数里),Core创建实例后立刻调一次。
	virtual void SetProperty() {}

	// 继承AVehicleElement的蓝图类资源路径(Dependence层不能持有UClass),为什么是蓝图类路径见vehicle_mod.md。
	std::string blueprintPath;

	// Script配置,驱动"靠近车辆弹出上车选项",见vehicle_mod.md。
	std::string scriptModName; // 空=无自定义ScriptMod；和milestoneNames都空则实例没有Script(GetScript()==nullptr)，见MakeScript
	std::vector<std::string> milestoneNames;

	// 下车点:车身局部坐标偏移(UE单位,X前/Y右/Z上),默认车身左侧;exitOffsetZ原因见vehicle_mod.md。
	float exitOffsetX = 0.f;
	float exitOffsetY = -200.f;
	float exitOffsetZ = 100.f;

	// 车型分类不是实例字段:子类提供static const char* GetCategory(),经RegisterVehicle注册,见vehicle_mod.md。

	// 操控/搭乘:boardable=线路车辆能否搭乘(UE层board_vehicle据此决定能不能上);drivable/capacity目前Core和UE层都没有读取
	// (能不能驾驶实际由车辆脚本给不给"驾驶"选项决定)。
	bool drivable = false;
	bool boardable = false;
	int capacity = 0;

	// 立方体占位尺寸(UE单位):线路车没有blueprintPath、transitMeshPath也为空时,主程序按它缩放Cube。
	float sizeX = 100.f;
	float sizeY = 100.f;
	float sizeZ = 100.f;

	// 线路车没有blueprintPath时用的网格(静态或骨骼网格):主程序拼一个只显示这个网格、一直运动学的载具,非空时不再用立方体占位。
	// 有blueprintPath的线路车直接用载具蓝图,不读这项。
	std::string transitMeshPath;

	// 只修正transitMeshPath加载出的mesh:缩放和朝向修正(yawOffsetDegrees叠加在模型局部旋转上,Actor朝向仍由行驶方向决定)。
	struct VehicleMeshTransform {
		float scale = 1.f;            // 统一缩放系数(相对模型原始大小，1=不缩放)
		float yawOffsetDegrees = 0.f; // 模型正前方相对行驶方向的夹角修正，角度制
	};
	VehicleMeshTransform meshTransform;

	// 线路车(只给网格的，transitMeshPath)车头后面拖着的车厢，按从前往后的顺序；空=只有一节。每节一个网格，约定同transitMeshPath
	// (原点在车厢中心线上、车头朝+X，缩放和朝向修正也用meshTransform)；reversed=掉头摆(尾车可以直接用车头的网格)。
	// 相邻两节的原点沿轨道相距transitCarSpacing(地图单位)。Core沿线路往后量出每节的位置(Vehicle::GetCarPoses)，主程序每帧摆。
	struct TransitCar {
		std::string meshPath;
		bool reversed = false;
	};
	std::vector<TransitCar> transitCars;
	float transitCarSpacing = 0.f;

	// 线路车(只给网格的)的触发盒(玩家走进去弹出这辆车的选项)沿车长方向每一端比模型长出多少(UE单位)，负数=比模型短。每节车厢各有一个。
	// 多节车厢要填成负数，让相邻两节的盒子隔开；重叠的话人站在连接处会同时弹出两节的选项(比如两个"上车")。
	float transitBoxMarginX = 150.f;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
