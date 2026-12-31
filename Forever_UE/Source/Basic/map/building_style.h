#pragma once

// 建筑外观共用库：自制材质的路径、成套配色、室内默认材质。设计见building_style.md。

#include "map/building_mod.h"

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace building_style {
	// Content/Asset/Building/Material 下的材质实例名 -> 软路径。名字清单见 Tools/Internal/Building/materials.py。
	std::string Material(const std::string& name);

	// 一套外墙配色：{结构名, 材质名}，结构名就是模板标签 outside_<结构> 里的那一段。
	using Scheme = std::vector<std::pair<const char*, const char*>>;
	// 从几套配色里随机选一套，整栋楼一次定下来(不每个部位各自随机，免得撞色)。
	void ApplyScheme(BuildingMod& building, std::initializer_list<Scheme> schemes);

	// 室内默认材质(inside_/floor_/ceiling_<空间>)，房间mod可以用RoomMod::SetSurfaceMaterial再改自己那一间。
	enum class Interior { Residence, Office, Commerce, Station, Industry };
	void ApplyInterior(BuildingMod& building, Interior interior);

	// 地面：楼体外的空隙和pavement同一种铺地。
	void SetPavement(BuildingMod& building, const char* material);
	// 同时给几个标签登记同一种材质，标签用空格分开。
	void Set(BuildingMod& building, const char* tags, const char* material);

	// 楼梯、坡道、电梯轿厢网格(Content/Asset/Building/Mesh，Tools/Internal/Props/fam_parts.py 生成)。
	enum class Stair { Residence, Office, Commerce, Villa, Industrial };   // 折返楼梯
	enum class LineStair { None, Residence, Villa, Public };               // 直跑楼梯，None=用折返楼梯
	enum class Ramp { Concrete, Epoxy };
	enum class Cabin { Residence, Office, Glass, Public };
	struct Parts {
		Stair stair = Stair::Residence;       // 地上各层的折返楼梯
		LineStair line = LineStair::None;     // 不是None时地上各层改用直跑楼梯
		Stair basement = Stair::Industrial;   // 地下各层(车库)的楼梯
		Ramp ramp = Ramp::Concrete;
		Cabin cabin = Cabin::Residence;
	};
	// 在Layout最后调用(楼层模板、floorHeights、AssignElevator都设好以后)：填每层的stairMeshPath/rampMeshPath和每台
	// 电梯的cabinMeshPath。楼梯按这一层的层高选级数档：≤4.5m 22级，4.5~6.5m 34级，再高52级(级高都在14~19cm)。
	void ApplyParts(BuildingMod& building, const Parts& parts);
}
