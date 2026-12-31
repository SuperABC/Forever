#pragma once

#include "class.h"

#include <cstdint>
#include <string>


// 一个盒子(一面墙/一块地板/一块天花板)的面：前四个=FACE_DIRECTION(0西 1东 2北 3南)，再加上下。
enum SURFACE_SIDE : int {
	SURFACE_WEST = 0,
	SURFACE_EAST = 1,
	SURFACE_NORTH = 2,
	SURFACE_SOUTH = 3,
	SURFACE_UP = 4,
	SURFACE_DOWN = 5,
	SURFACE_SIDE_COUNT = 6,
};

// 正对面的水平朝向(0西<->1东，2北<->3南)。
inline int OppositeFace(int face) { return face ^ 1; }

// 标签和材质路径的共享编号：一座城有几十万个面、只有几百种字符串，每个面只存编号。0=空串。
// 编号只在本进程内有效，存档里写字符串(map.cpp的SurfaceWriter/SurfaceReader)。表只增不减，线程安全。
namespace SurfaceNames {
	uint16_t Intern(const std::string& value);
	const std::string& Get(uint16_t id);
}

// 六个面各自的layout标签和材质实例软路径，墙、地板、天花板共用，设计见surface.md。
struct SurfaceStyle {
	uint16_t tags[SURFACE_SIDE_COUNT] = {};
	uint16_t materials[SURFACE_SIDE_COUNT] = {};

	const std::string& GetTag(int side) const { return SurfaceNames::Get(tags[side]); }
	const std::string& GetMaterial(int side) const { return SurfaceNames::Get(materials[side]); }
	void SetAllTags(const std::string& tag);
	bool HasMaterial() const;
	// 和ref面同一个标签的面(含ref自己)都换成material：房间mod给自己的内墙指定材质时，门窗洞侧壁、墙头跟着内侧面走。
	void OverrideLike(int ref, const std::string& material);
};
