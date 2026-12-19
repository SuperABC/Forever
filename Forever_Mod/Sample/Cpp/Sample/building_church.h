#pragma once

#include "map/building_mod.h"


// 教堂：用AddDecoration放一栋自己建的成品建筑模型(Sample插件里的/Sample/Model/Mesh/SM_Landmark_Hall，带钟楼的砖砌会堂)，
// 并和楼层/房间/行人导航融合，详见building_church.md。
class ChurchBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	ChurchBuilding();

	static const char* GetId() { return "building_church"; }
	virtual const char* GetType() const override { return "building_church"; }
	virtual const char* GetName() override;

	// direction==-1时从boundaryRoads随机挑一个有路的方向回写(模型朝向靠它决定)。
	virtual void Layout(int& direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;

	// 地块四角各种一棵柳树(Sample插件自己的树，见building_church.md"柳树")。
	virtual void LayoutTrees(const Quad& quad, const std::unordered_map<int, Road*>& boundaryRoads) override;

	static void Assign(const std::vector<Lot*>& lots, PlacementEmitFunc emit, void* context);
	static float RandomAcreage();
	static float GetAcreageMin();
	static float GetAcreageMax();
	static float GetPower(AREA_TYPE area);

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
	float treeInset = 0.f; // 柳树离地块边的距离(地图单位)，Layout()里按楼体和地块之间的空隙算；0=空隙太窄，不种
};
