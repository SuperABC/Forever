#include "building_storage_solid.h"

#include "building_style.h"
#include "building_yard.h"
#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	constexpr const char* kComponent = "component_storage";
	constexpr int kComponentId = 0;
	constexpr const char* kStorageRoom = "room_storage_solid";
	constexpr const char* kLayout = "preset_storage_solid_fg";
	// 装卸场停车位：模板里的停车位矩形(用户画的)上盖一个没有墙的room_empty单间(single 0)，车位挂在它名下，只停货车。
	constexpr const char* kParkingRoom = "room_empty";
	constexpr float kTruckSpacing = 0.5f;   // 一个货车车位5m宽

	// 尺寸(地图单位，1=10m)，朝北坐标系：宽=沿街方向，深=垂直于街。
	constexpr float kSideGap = 0.2f;        // 楼体四周和地块边线之间的空隙
	constexpr float kYardDepth = 2.f;       // 临街装卸场进深(和模板生成脚本gen_storage.py的YARD一致)
	constexpr float kMinHallDepth = 2.f;    // 库房最小进深
	constexpr float kBayWidth = 1.8f;       // 一间库房的目标开间(ArrangeRow按面积切，面积=开间×库房进深)
	constexpr int kMinBays = 2;
	constexpr float kFloorHeight = 0.8f;    // 单层8m高

	// 外墙每栋随机一种，屋面、装卸场固定。
	const std::initializer_list<building_style::Scheme> kSchemes = {
		{ { "storage", "SteelBlue" } },
		{ { "storage", "SteelWhite" } },
		{ { "storage", "SteelGrey" } },
		{ { "storage", "BrickRed" } },
	};

}

int StorageSolidBuilding::count = 0;

StorageSolidBuilding::StorageSolidBuilding() : id(count++) {
}

const char* StorageSolidBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void StorageSolidBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 有路的边里随机挑一条兜底(排序后随机，同seed可复现)；偏好长边临街(装卸场沿长边，库房间数多)，偏好边有路才采用。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		std::sort(candidates.begin(), candidates.end());
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	const int preferred = quad.GetSizeX() >= quad.GetSizeY() ? FACE_NORTH + GetRandom(2) : FACE_WEST + GetRandom(2);
	const int resolved = ResolvePreferredDirection(preferred, boundaryRoads);
	if (resolved >= 0) direction = resolved;

	const int facing = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;
	const bool swap = (facing == FACE_WEST || facing == FACE_EAST);
	const float bodyWidth = (swap ? quad.GetSizeY() : quad.GetSizeX()) - 2.f * kSideGap;
	const float bodyDepth = (swap ? quad.GetSizeX() : quad.GetSizeY()) - 2.f * kSideGap;
	const float hallDepth = bodyDepth - kYardDepth;

	// 放不下(库房太浅或连两间都摆不下)就留空地。
	basements = 0;
	if (hallDepth < kMinHallDepth || bodyWidth < kBayWidth * kMinBays) {
		layers = 0;
		return;
	}
	layers = 1;
	floorHeights.assign(1, kFloorHeight);
	footprint = BuildingFootprintSpec{ 0.5f, 0.5f, 1.f - 2.f * kSideGap / quad.GetSizeX(), 1.f - 2.f * kSideGap / quad.GetSizeY() };

	building_style::ApplyInterior(*this, building_style::Interior::Industry);
	building_style::ApplyScheme(*this, kSchemes);
	building_style::Set(*this, "roof", "RoofGrey");
	building_style::Set(*this, "yard", "OutdoorConcrete");
	gapMaterial = building_style::Material("OutdoorConcrete");
	AssignFloor(0, kLayout, direction);
	yard::Decorate(*this, quad, direction, kLayout, yard::Style::Industry, 0.7f);
	// 库房一整排按面积切：每间开间约kBayWidth，整栋一个仓储组件(一家仓储公司经营)。
	ArrangeRow(0, 0, kStorageRoom, kBayWidth * hallDepth * 100.f, kComponent, kComponentId);
	AssignRoom(0, 0, kParkingRoom, kComponent, kComponentId);
	AssignParking(0, 0, 0, kTruckSpacing, { "truck" });
}

void StorageSolidBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float StorageSolidBuilding::RandomAcreage() {
	return 4000.f * powf(1.f + GetRandom(1000) / 1000.f, 2); // 4000~16000(平方随机，同原中密度工业)
}

float StorageSolidBuilding::GetAcreageMin() {
	return 4000.f;
}

float StorageSolidBuilding::GetAcreageMax() {
	return 16000.f;
}

float StorageSolidBuilding::GetPower(AREA_TYPE area) {
	return area == AREA_INDUSTRY_MIDDLE ? 1.f : 0.f;
}
