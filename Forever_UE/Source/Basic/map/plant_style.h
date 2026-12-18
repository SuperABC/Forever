#pragma once

// 自制植物的公共清单(/Game/Asset/Vegetation/Mesh，Tools/Internal/Props/fam_plant.py)：行道树、观赏树、农场作物、牧场草。
// 都走种树接口(AddTreeSingle/Line/Area)，由植被系统合批、随风摆，见plant_style.md。

#include <string>

namespace plant_style {
	inline std::string Mesh(const char* name) {
		return std::string("/Game/Asset/Vegetation/Mesh/") + name + "." + name;
	}

	// 行道树(高8米、冠幅5.5米)，按原尺寸种。
	inline constexpr const char* kStreetTree = "SM_Tree_Street";
	inline constexpr float kStreetTreeScale = 1.f;

	// 观赏树：公园、园区、建筑院子里用。樱花、银杏、棕榈、造型松、圆冠树。
	inline constexpr const char* kOrnamentalTrees[] = { "SM_Tree_Cherry", "SM_Tree_Ginkgo", "SM_Tree_Palm", "SM_Tree_Pine", "SM_Tree_Round" };
	inline constexpr int kOrnamentalTreeCount = sizeof(kOrnamentalTrees) / sizeof(kOrnamentalTrees[0]);

	// 农场作物：一株(一丛)的水平半径(地图单位，1=10米)和种的时候的放大倍数。
	struct Crop { const char* name; float radius; float scale; };
	inline constexpr Crop kCrops[] = {
		{ "SM_Crop_Wheat", 0.045f, 1.8f }, { "SM_Crop_Corn", 0.04f, 1.3f }, { "SM_Crop_Cabbage", 0.04f, 1.6f },
		{ "SM_Crop_Tomato", 0.04f, 1.3f }, { "SM_Crop_Sunflower", 0.035f, 1.4f }, { "SM_Crop_Rice", 0.04f, 2.f },
	};
	inline constexpr int kCropCount = sizeof(kCrops) / sizeof(kCrops[0]);

	// 牧场草：四种混着撒，weight是各自占的比例。
	struct Grass { const char* name; float weight; };
	inline constexpr Grass kGrasses[] = { { "SM_Grass_Short", 0.4f }, { "SM_Grass_Tall", 0.2f }, { "SM_Grass_Clover", 0.25f }, { "SM_Grass_Flower", 0.15f } };
	inline constexpr float kGrassScale = 1.4f;
}
