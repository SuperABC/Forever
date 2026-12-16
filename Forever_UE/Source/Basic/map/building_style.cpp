#include "building_style.h"

#include "common/utility.h"

#include <sstream>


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

std::string building_style::Material(const std::string& name) {
	return "/Game/Asset/Building/Material/" + name + "." + name;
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
