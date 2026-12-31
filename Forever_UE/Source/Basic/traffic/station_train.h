#pragma once

#include "traffic/station_mod.h"
#include "map/geometry.h"

#include <string>
#include <vector>


// 火车轨道mesh：沿X轴延伸、轴心在中心，长约250cm=0.25地图单位(1地图单位=10m)。只用于车站内的连线；站外轨道(带底座的TrackBridge)在route_train.cpp里定义。
inline constexpr const char* kTrainTrackMesh = "/Game/Asset/Basic/Roadnet/Track/SM_Track_Single.SM_Track_Single";
inline constexpr float kTrainTrackUnit = 0.25f;

// 3楼有没有存车线(2026-12-21)：沿路、进深都够才用四排轨道的preset_station_train_depot_fu-(中间两排是存车线，有存车位)，
// 否则用原来两排轨道的preset_station_train_fu-(没有存车位)。TrainStation::Layout(轨道、存车线端口)和
// TrainStationBuilding::Layout(3楼模板、存车位)用同一个判断，两边必须一致。
// 沿路：车位0.12~0.88、车头顶着下游那端，四节编组约8.4，车尾要停在进站那端的变道段(0~0.1)之外，不然挡线路车。
// 进深：四排轨道相距0.1倍进深，要比轨道占用的冲突距离(0.35，一节车厢宽约0.33)宽出一截。
inline constexpr float kTrainDepotMinAlong = 11.f;
inline constexpr float kTrainDepotMinDepth = 5.f;
inline bool TrainStationHasDepot(int direction, float sizeX, float sizeY) {
	const bool alongY = direction == FACE_WEST || direction == FACE_EAST;
	return (alongY ? sizeY : sizeX) >= kTrainDepotMinAlong && (alongY ? sizeX : sizeY) >= kTrainDepotMinDepth;
}

class TrainStation : public StationMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("station")
	TrainStation();

	static const char* GetId() { return "station_train"; }
	virtual const char* GetType() const override { return "station_train"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;

	virtual void Layout(int direction, float sizeX, float sizeY) override;

	// 挂建筑的站点类型，不贴路——空实现，见station_mod.h StationMod::AssignRoads的约定。
	static void AssignRoads(const std::vector<Road*>& roads, RoadStationEmitFunc emit, void* context) {}

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
