#include "station_train.h"

#include "station_common.h"

#include "map/geometry.h"

#include <algorithm>

using namespace std;

int TrainStation::count = 0;

TrainStation::TrainStation() : id(count++) {
}

const char* TrainStation::GetName() {
	name = "TrainStation" + to_string(id);
	return name.data();
}

void TrainStation::SetProperty() {
	stationType = "train";
}

void TrainStation::Layout(int direction, float sizeX, float sizeY) {
	// 两条轨道t=0/1(航向相反)，每条轨道一个进站口、一个出站口、一个停靠位(靠近出站口)，下标都等于t，被TrainRoute::LayoutRoute按下标依赖；
	// 同一条轨道的三个端口朝向必须相同。kPortZ的含义见station_train.md。
	// 3楼有存车线时四排轨道(2026-12-21，见station_train.h的TrainStationHasDepot)：外侧两排是线路轨道(紧贴两侧站台)，
	// 中间两排是存车线(停靠位2/3，和轨道0/1同向)，四排都是直线，每排都有自己的进出站口(在楼体两端)。
	// 没有存车线时还是原来的两排(深度0.45/0.55)。
	const bool depot = TrainStationHasDepot(direction, sizeX, sizeY);
	const float kTrackDepth1 = depot ? 0.35f : 0.45f;   // 距离门口(贴路一侧)的深度比例
	const float kTrackDepth2 = depot ? 0.65f : 0.55f;
	constexpr float kDepotDepth1 = 0.45f;   // 存车线，紧挨同向的线路轨道
	constexpr float kDepotDepth2 = 0.55f;
	constexpr float kPortZ = 1.5f;
	// 停靠位是车头那一节原点(车厢中点)停的地方：让车头前端和站台靠出站口的一端对齐，后面几节才都在站台边(见station_train.md"停靠位")。
	constexpr float kPlatformEnd = 0.9f;    // 3楼候车厅(preset_station_train_fu-)沿路占0.1~0.9
	constexpr float kHeadHalfLength = 1.05f; // 火车一节长约21米(vehicle_train的sizeX)，原点到车头前端
	const float along = (direction == FACE_WEST || direction == FACE_EAST) ? sizeY : sizeX;
	const float stopRatio = along > 0.f ? max(0.5f, kPlatformEnd - kHeadHalfLength / along) : 0.5f; // 从进站口量

	// 靠右行驶：沿航向走时另一条轨道必须在左手边，这样顺时针环(靠内侧)/逆时针环(靠外侧)在每个站才一致。
	// 局部坐标+X东+Y南，NORTH/EAST朝向的"沿路增大方向"轨道1在远离道路一侧时会落在航向左侧，所以这两个方向交换两条轨道的深度。
	bool swapDepths = (direction == FACE_NORTH || direction == FACE_EAST);
	float depths[2] = { swapDepths ? kTrackDepth2 : kTrackDepth1, swapDepths ? kTrackDepth1 : kTrackDepth2 };
	float depotDepths[2] = { swapDepths ? kDepotDepth2 : kDepotDepth1, swapDepths ? kDepotDepth1 : kDepotDepth2 };
	float headings[2] = { AlongAxisHeadingDegrees(direction, true), AlongAxisHeadingDegrees(direction, false) };
	// 轨道0沿路增大方向，进站口在0、出站口在1；轨道1反向，进站口在1、出站口在0。
	float inAlong[2] = { 0.f, 1.f }, outAlong[2] = { 1.f, 0.f };

	inlets.clear(); outlets.clear(); stops.clear(); connections.clear();
	// 每条轨道(线路轨道0/1、存车线2/3)各一个进站口、一个出站口、一个停靠位，都在楼体两端/楼里，同一条轨道三个端口同向，两条直线连线。
	// 存车线2+t和线路轨道t同向；线路mod(route_train)把同向的存车线口和线路口一起连到站外的同一个点上(扁S)，玩家在那里选岔道。
	// 过站不停直接经过停靠位(Core只让同下标的进站口/停靠位/出站口串起来，而且只经过线路平时停靠的那几条)，没有直通连线。
	auto addTrack = [&](int index, float inA, float outA, float depth, float heading) {
		StationPortSpec in, out, stop;
		in.position = NearRoadPoint(direction, inA, depth);
		out.position = NearRoadPoint(direction, outA, depth);
		stop.position = NearRoadPoint(direction, inA + (outA - inA) * stopRatio, depth);
		in.headingDegrees = out.headingDegrees = stop.headingDegrees = heading;
		in.z = out.z = stop.z = kPortZ;
		inlets.push_back(in); outlets.push_back(out); stops.push_back(stop);
		connections.push_back(StraightConnection(PortKind::Inlet, index, in.position, PortKind::Stop, index, stop.position,
			kPortZ, kTrainTrackMesh, kTrainTrackUnit));
		connections.push_back(StraightConnection(PortKind::Stop, index, stop.position, PortKind::Outlet, index, out.position,
			kPortZ, kTrainTrackMesh, kTrainTrackUnit));
	};
	for (int t = 0; t < 2; t++) addTrack(t, inAlong[t], outAlong[t], depths[t], headings[t]);
	// 存车线：线路只停0/1，存车位(building_train_station在3楼声明的车位)压在这条线上，开局停的车吸附到这里，玩家从这里开出去。
	for (int t = 0; depot && t < 2; t++) addTrack(2 + t, inAlong[t], outAlong[t], depotDepths[t], headings[t]);
}
