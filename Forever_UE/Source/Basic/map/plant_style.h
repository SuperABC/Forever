#pragma once

// 自制植物的公共清单(大部分在/Game/Asset/Basic/Vegetation/Mesh)：树(Tools/Internal/Props/fam_tree.py)、农场作物和牧场草(fam_plant.py)。
// 都走种树接口(AddTreeSingle/Line/Area)，由植被系统合批、随风摆，见plant_style.md。

#include <string>

namespace plant_style {
	inline std::string Mesh(const char* name) {
		// 主程序/其它mod也用到的树在Core，其余植物在Basic。
		const std::string n = name;
		const bool core = n == "SM_Tree_Pine_L" || n == "SM_Tree_Pine_S" || n == "SM_Tree_Plane_L"
			|| n == "SM_Tree_Plane_S" || n == "SM_Tree_Poplar_L" || n == "SM_Tree_Sophora_L" || n == "SM_Tree_Sophora_S";
		return std::string(core ? "/Game/Asset/Core/Vegetation/Mesh/" : "/Game/Asset/Basic/Vegetation/Mesh/") + name + "." + name;
	}

	// 树(Tools/Internal/Props/fam_tree.py，2026-12-19重做)：杨树、樱树、松树、梧桐(悬铃木)、槐树，各有4米左右的小树(_S)和10米左右的大树(_L)。
	// 行道树：杨树大树(高10.5米、冠幅4米)，按原尺寸种。
	inline constexpr const char* kStreetTree = "SM_Tree_Poplar_L";
	inline constexpr float kStreetTreeScale = 1.f;

	// 小树：建筑院子的树池里用(离楼近，大树的树冠会插进楼里)。
	inline constexpr const char* kSmallTrees[] = { "SM_Tree_Poplar_S", "SM_Tree_Cherry_S", "SM_Tree_Pine_S", "SM_Tree_Plane_S", "SM_Tree_Sophora_S" };
	inline constexpr int kSmallTreeCount = sizeof(kSmallTrees) / sizeof(kSmallTrees[0]);

	// 大树：园区围墙内侧一圈用(每个园区随机一种)。杨树大树留给行道树，不在这里。
	inline constexpr const char* kLargeTrees[] = { "SM_Tree_Cherry_L", "SM_Tree_Pine_L", "SM_Tree_Plane_L", "SM_Tree_Sophora_L" };
	inline constexpr int kLargeTreeCount = sizeof(kLargeTrees) / sizeof(kLargeTrees[0]);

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
