#pragma once

// 窗的公共登记：自制的窗网格(/Game/Asset/Basic/Window/Mesh，Tools/Internal/Props/fam_window.py)。
// 窗洞标签由 Tools/Internal/Building/tag_layouts.py 按建筑类别和房间打，见 window_style.md。

#include "map/feature.h"

#include <string>
#include <unordered_map>

namespace window_style {
	// width/height：网格的标称洞口(米)，Core按实际洞口缩放；tile=沿墙按标称宽度拼接(每块均分洞宽)。
	inline WindowSpec Make(const char* mesh, float width, float height, bool tile = false) {
		WindowSpec spec;
		spec.mesh = std::string("/Game/Asset/Basic/Window/Mesh/") + mesh + "." + mesh;
		spec.width = width * 0.1f;   // 地图单位(1=10米)
		spec.height = height * 0.1f;
		spec.tile = tile;
		return spec;
	}

	// 标签 -> 窗。所有建筑mod用同一份。
	inline void Register(std::unordered_map<std::string, WindowSpec>& specs) {
		specs["small"] = Make("SM_Window_Apartment", 2.f, 2.f);          // 公寓小窗：一固定一平开、上亮子
		specs["sliding"] = Make("SM_Window_Sliding", 3.f, 2.f);          // 三扇推拉窗
		specs["balcony"] = Make("SM_Window_Sliding", 3.f, 2.f, true);    // 阳台的大窗：推拉窗连排
		specs["french"] = Make("SM_Window_Balcony", 3.f, 2.9f, true);    // 落地推拉门(住宅里落地的洞)
		specs["office"] = Make("SM_Window_Office", 4.f, 2.f, true);      // 办公楼带形窗(深色框、茶色玻璃)
		specs["shop"] = Make("SM_Window_Shop", 3.f, 3.f, true);          // 商店橱窗(石材勒脚、灯箱带)
		specs["factory"] = Make("SM_Window_Factory", 3.f, 1.5f, true);   // 厂房小格钢窗
		specs["station"] = Make("SM_Window_Station", 3.f, 4.f, true);    // 车站大玻璃幕墙
		specs["corridor"] = Make("SM_Window_Corridor", 3.f, 2.9f, true); // 走廊、门厅的固定玻璃
	}
}
