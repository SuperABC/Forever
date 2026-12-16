#pragma once

// 室外布置共用库：在地块里没盖东西的地方摆花坛、长椅、树池、喷泉等。设计见building_yard.md。

#include "map/building_mod.h"
#include "map/zone_mod.h"

#include <string>
#include <vector>

namespace yard {
	// 布置风格：住宅花园 / 商业广场 / 办公庭院 / 工业杂物。
	enum class Style { Garden, Plaza, Office, Industry };

	// 在Layout()末尾(footprint和direction都定下来之后)调用。groundTemplate=一楼用的.layout模板名，
	// 空地、行人路线和车道都从它来(building_yard_paths.h)；楼体四周的空隙也算。density=1是正常疏密，0.5大约一半。
	// reach=只摆在离楼体这么远以内的空地(地图单位)，农田用。已经用AddDecoration摆好的东西会避开。
	void Decorate(BuildingMod& building, const Quad& quad, int direction, const std::string& groundTemplate, Style style,
		float density = 1.f, float reach = 1000.f);

	// 园区：keep=不能摆的矩形(建筑、路、围墙和树)，朝北坐标(大门在北边)、园区西北角为原点的地图单位。
	struct KeepOut { float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f; };
	void Decorate(ZoneMod& zone, float width, float depth, const std::vector<KeepOut>& keep, Style style, float density = 1.f);
}
