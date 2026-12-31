#pragma once

#include "map/geometry.h"
#include "traffic/station_mod.h"

#include <string>


// alongRatio沿道路方向定位，depthRatio沿进深方向(0=贴路边，1=远离)，换算成quad局部PointParams。
PointParams NearRoadPoint(int direction, float alongRatio, float depthRatio);

// 沿frontage轴(alongRatio增大方向)的朝向角度；towardIncreasing=false时转180度。
float AlongAxisHeadingDegrees(int direction, bool towardIncreasing);

// 机场两条跑道的共用尺寸：沿路方向从0.3到0.7，进深分别在0.7、0.9（都相对整块Building quad，不是楼体footprint）。
// 机场楼体的跑道边线也按这组数画，别在 building_airport 里另抄一份。
inline constexpr float kAirRunwayDepth[2] = { 0.7f, 0.9f };
inline constexpr float kAirRunwayAlong[2] = { 0.3f, 0.7f };

// 占地矩形局部坐标里的一条直线连线(一段贝塞尔，控制点取三等分点)，两端高度都是z。mesh空=不铺轨。
StationCurveSpec StraightCurve(const PointParams& from, const PointParams& to, float z,
	const std::string& mesh = std::string(), float meshUnit = 0.f);

// 一条站内单向连线(单段直线)。
StationConnectionSpec StraightConnection(PortKind fromKind, int fromIndex, const PointParams& from,
	PortKind toKind, int toIndex, const PointParams& to, float z, const std::string& mesh = std::string(), float meshUnit = 0.f);
