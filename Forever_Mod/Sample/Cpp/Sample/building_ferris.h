#pragma once

#include "map/building_mod.h"


// 摩天轮：一栋没有房间的"建筑"，整座摩天轮是Sample插件里的一个Actor蓝图(/Sample/Ferris/Actor/BP_FerrisWheel)，
// 用AddDecoration摆出来；转轮一直在转，玩家从站台走进最低处的轿厢就被带着转一圈。详见building_ferris.md。
class FerrisBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	FerrisBuilding();

	static const char* GetId() { return "building_ferris"; }
	virtual const char* GetType() const override { return "building_ferris"; }
	virtual const char* GetName() override;

	// direction==-1时从boundaryRoads随机挑一个有路的方向回写(站台朝向靠它决定)。
	virtual void Layout(int& direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;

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
};
