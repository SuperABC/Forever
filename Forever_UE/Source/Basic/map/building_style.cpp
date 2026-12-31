#include "building_style.h"

#include "door_style.h"
#include "window_style.h"

#include "common/utility.h"

#include <sstream>
#include <unordered_set>


namespace {
	const char* Pick(std::initializer_list<const char*> names) {
		return *(names.begin() + GetRandom(static_cast<int>(names.size())));
	}
	// 一种空间的墙、地、顶。
	void Space(BuildingMod& building, const char* space, const char* wall, const char* floor, const char* ceiling) {
		const std::string name = space;
		building.SetSurfaceMaterial("inside_" + name, building_style::Material(wall));
		building.SetSurfaceMaterial("floor_" + name, building_style::Material(floor));
		building.SetSurfaceMaterial("ceiling_" + name, building_style::Material(ceiling));
	}
}

namespace {
	const char* StairName(building_style::Stair kind) {
		using S = building_style::Stair;
		switch (kind) {
		case S::Office: return "Office";
		case S::Commerce: return "Commerce";
		case S::Villa: return "Villa";
		case S::Industrial: return "Industrial";
		default: return "Residence";
		}
	}
	const char* LineName(building_style::LineStair kind) {
		using L = building_style::LineStair;
		return kind == L::Villa ? "Villa" : kind == L::Public ? "Public" : "Residence";
	}
	const char* CabinName(building_style::Cabin kind) {
		using C = building_style::Cabin;
		return kind == C::Office ? "Office" : kind == C::Glass ? "Glass" : kind == C::Public ? "Public" : "Residence";
	}
	// 层高(地图单位，1=10米) -> 楼梯级数档
	const char* StairBand(float floorHeight) {
		return floorHeight <= 0.45f ? "22" : floorHeight <= 0.65f ? "34" : "52";
	}
	// Core的默认楼梯/坡道/轿厢(主程序C++也直接引用)，其余建筑部件只在Basic里用。
	const std::unordered_set<std::string> kCorePartMeshes = {
		"Box", "SM_Cabin_Residence", "SM_Ramp_Concrete", "SM_Stair_Return_Residence_22",
	};
	// 主程序C++/其它mod也用到的共用材质，其余建筑材质实例只在Basic里用。
	const std::unordered_set<std::string> kCoreMaterials = {
		"White", "Flagstone", "RoofGrey", "M_Building", "M_BuildingPart",
		"MI_Part_Concrete", "MI_Part_LacWhite", "MI_Part_LacYellow", "MI_Part_LightPanel", "MI_Part_MetalGrey",
		"MI_Part_MetalWhite", "MI_Part_Oak", "MI_Part_Quartz", "MI_Part_Steel", "MI_Part_SteelDark", "MI_Part_StoneGrey",
	};
	std::string PartMesh(const std::string& name) {
		const char* root = kCorePartMeshes.count(name) ? "/Game/Asset/Core/Building/Mesh/" : "/Game/Asset/Basic/Building/Mesh/";
		return std::string(root) + name + "." + name;
	}
}

void building_style::ApplyParts(BuildingMod& building, const Parts& parts) {
	for (auto& [level, spec] : building.floors) {
		const int index = level + building.basements;
		const float height = index >= 0 && index < static_cast<int>(building.floorHeights.size()) ? building.floorHeights[index] : 0.4f;
		const bool basement = level < 0;
		const std::string band = StairBand(height);
		spec.assets.stairMeshPath = (basement || parts.line == LineStair::None)
			? PartMesh(std::string("SM_Stair_Return_") + StairName(basement ? parts.basement : parts.stair) + "_" + band)
			: PartMesh(std::string("SM_Stair_Line_") + LineName(parts.line) + "_" + band);
		spec.assets.rampMeshPath = PartMesh(parts.ramp == Ramp::Epoxy ? "SM_Ramp_Epoxy" : "SM_Ramp_Concrete");
	}
	for (ElevatorSpec& elevator : building.elevators) elevator.cabinMeshPath = PartMesh(std::string("SM_Cabin_") + CabinName(parts.cabin));
}

std::string building_style::Material(const std::string& name) {
	const char* root = kCoreMaterials.count(name) ? "/Game/Asset/Core/Building/Material/" : "/Game/Asset/Basic/Building/Material/";
	return std::string(root) + name + "." + name;
}

void building_style::Set(BuildingMod& building, const char* tags, const char* material) {
	std::istringstream stream(tags);
	for (std::string tag; stream >> tag;) building.SetSurfaceMaterial(tag, Material(material));
}

void building_style::SetPavement(BuildingMod& building, const char* material) {
	building.SetSurfaceMaterial("pavement", Material(material));
	building.gapMaterial = Material(material);
}

void building_style::ApplyScheme(BuildingMod& building, std::initializer_list<Scheme> schemes) {
	const Scheme& scheme = *(schemes.begin() + GetRandom(static_cast<int>(schemes.size())));
	for (const auto& [structure, material] : scheme) building.SetSurfaceMaterial(std::string("outside_") + structure, Material(material));
}

void building_style::ApplyInterior(BuildingMod& building, Interior interior) {
	// 门：模板里门洞的标签 -> 门(房间mod没登记的标签也退回这里)。
	door_style::Register(building.doorSpecs);
	window_style::Register(building.windowSpecs);
	// 各类建筑共用的：屋面、女儿墙压顶、挑檐底面、露台、楼梯间、电梯井、车库、阳台。
	Set(building, "roof", Pick({ "RoofGrey", "RoofLight", "RoofGravel" }));
	Set(building, "coping", "Coping");
	Set(building, "soffit", "RenderWhite");
	Set(building, "terrace", "Flagstone");
	Set(building, "driveway yard", "Asphalt");
	Set(building, "outside_base", "ConcreteRough");
	Space(building, "stair", "WallWhite", "TerrazzoGrey", "CeilingWhite");
	Space(building, "elevator", "WallSteel", "TerrazzoGrey", "CeilingWhite");
	Space(building, "garage", "ConcreteFair", "EpoxyGrey", "ConcreteRough");
	Space(building, "balcony", "RenderWhite", "FloorTileGrey", "CeilingWhite");
	Space(building, "warehouse", "ConcreteFair", "FloorConcrete", "CeilingStrip");

	switch (interior) {
	case Interior::Residence:
		Space(building, "room", "WallWhite", Pick({ "FloorOak", "FloorWalnut" }), "CeilingWhite");
		Space(building, "corridor", "WallCream", "FloorTileGrey", "CeilingWhite");
		Space(building, "lobby", "MarbleBeige", "FloorMarble", "CeilingWhite");
		break;
	case Interior::Office:
		Space(building, "room", "WallWhite", Pick({ "CarpetGrey", "CarpetBlue" }), "CeilingMineral");
		Space(building, "corridor", "WallGrey", "FloorTileBeige", "CeilingMineral");
		Space(building, "lobby", Pick({ "MarbleWhite", "MarbleBeige" }), "FloorGranite", "CeilingStrip");
		break;
	case Interior::Commerce:
		Space(building, "room", "WallWhite", "FloorTileWhite", "CeilingMineral");
		Space(building, "corridor", "WallCream", "TerrazzoBeige", "CeilingStrip");
		Space(building, "lobby", "MarbleBeige", "FloorMarble", "CeilingStrip");
		Space(building, "market", "WallWhite", "TerrazzoLight", "CeilingStrip");
		break;
	case Interior::Station:
		Space(building, "room", "WallWhite", "FloorTileGrey", "CeilingMineral");
		Space(building, "corridor", "WallGrey", "FloorGranite", "CeilingStrip");
		Space(building, "lobby", "StoneBeige", "FloorGranite", "CeilingStrip");
		Space(building, "market", "WallWhite", "TerrazzoLight", "CeilingStrip");
		Space(building, "hangar", "ConcreteFair", "EpoxyGrey", "CeilingStrip");
		break;
	case Interior::Industry:
		Space(building, "room", "WallSteel", "EpoxyGreen", "CeilingStrip");
		Space(building, "corridor", "WallGrey", "FloorConcrete", "CeilingStrip");
		Space(building, "lobby", "WallGrey", "FloorConcrete", "CeilingStrip");
		break;
	}
}
