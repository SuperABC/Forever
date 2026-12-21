#include "suites.h"

#include <cmath>
#include <filesystem>
#include <fstream>

#include "test_framework.h"
#include "world_build.h"

#include "common/json.h"
#include "map/building.h"
#include "map/geometry.h"
#include "map/map.h"
#include "map/zone.h"

using namespace std;

// frontage套件：地块的一条边跨两段共线的路(Tools/MapEditor/samples/frontage.roadnet，由tests/make_frontage.js生成)。
//   方框路的北边在中点被一条出城的岔路拆成东西两段，地块北边只登记在西段名下；沿北边两个不指定id的预设(随机建筑)，一个正对西段、一个正对东段。
//   建筑/园区只知道登记的那一段(GetBoundaryRoad)。检查：接进路网的点落在正对着的那段路上，而不是被夹到登记那段的端点——
//     - 不在园区里的建筑：每个室外接路点在行人导航图里连到的路上节点，沿路方向和它对齐；
//     - 园区：从园区边上的出入口连到园区外的行人边，沿路方向两端对齐(夹具里不保证有园区，有就查)；
//     - 夹具里至少有一个接路点正对的不是登记的那段(否则这份夹具没测到东西)。
//   夹具里还有一块地的沿路边只占一条长路(出城的岔路，长1000m)中间的一段，角点落在路的中间、不在节点上：
//     - 它上面的建筑照样要正对着接进路网(和上面是同一条检查)；
//     - 夹具里至少有一个接路点在一条长路的中段(离路的两头都超过kMidRoadMargin)，否则这种地块没被测到。
// 夹具缺失=失败。

namespace {
	constexpr float kAlignTolerance = 0.05f;
	constexpr float kMidRoadMargin = 25.f; // 接路点离登记路的两头都超过这么远，才算"在一条长路的中段"(夹具里方框路最长40，只有岔路够长)

	// 点(x,y)沿直路road方向离起点多远(不夹取)；road是曲线或太短返回false。
	bool AlongRoad(const Road* road, float x, float y, float& along, float& length) {
		if (!road || !road->GetControls().empty()) return false;
		const Node a = road->GetStart(), b = road->GetEnd();
		const float dx = b.GetX() - a.GetX(), dy = b.GetY() - a.GetY();
		length = sqrtf(dx * dx + dy * dy);
		if (length < 1e-6f) return false;
		along = ((x - a.GetX()) * dx + (y - a.GetY()) * dy) / length;
		return true;
	}
}

void FrontageSuiteBody(TestWorld& world, const TestOptions& options) {
	(void)options;
	TestRun& run = TestRun::Get();
	const NavGraph& graph = world.map->GetPedestrianNavGraph();
	int accessCount = 0, spanning = 0, midRoad = 0, misaligned = 0;
	string firstBad;

	// 一条接路的边(inside=建筑室外点/园区出入口，outside=路上的节点)：沿登记的那条路的方向，两端要对齐。
	auto checkAccess = [&](const Road* registered, const Node& inside, const Node& outside, const string& label) {
		float alongIn, alongOut, length;
		if (!AlongRoad(registered, inside.GetX(), inside.GetY(), alongIn, length)) return;
		AlongRoad(registered, outside.GetX(), outside.GetY(), alongOut, length);
		accessCount++;
		if (alongIn < -1e-3f || alongIn > length + 1e-3f) spanning++;
		if (alongIn > kMidRoadMargin && alongIn < length - kMidRoadMargin) midRoad++;
		if (fabsf(alongIn - alongOut) > kAlignTolerance) {
			misaligned++;
			if (firstBad.empty()) firstBad = label + " point at " + to_string(alongIn) + " along its registered road (length " + to_string(length) + "), joined the road network at " + to_string(alongOut);
		}
	};

	for (const auto& [name, building] : world.map->GetBuildings()) {
		if (!building || building->GetParentZone()) continue; // 园区里的建筑接的是园区内部路
		const Road* road = building->GetBoundaryRoad(building->GetDirection());
		if (!road) continue;
		for (const Node* outside : building->GetOutsideNodes()) {
			if (!outside) continue;
			auto it = graph.find(outside->GetId());
			if (it == graph.end()) continue;
			for (const auto& [toId, connection] : it->second) {
				if (!connection) continue;
				const Node other = connection->GetStart().GetId() == outside->GetId() ? connection->GetEnd() : connection->GetStart();
				if (other.GetCategory() == "building") continue; // 楼里的节点
				checkAccess(road, *outside, other, "building " + name);
			}
		}
	}
	const int buildingAccess = accessCount;

	for (const auto& [name, zone] : world.map->GetZones()) {
		if (!zone) continue;
		const float halfX = zone->GetSizeX() * 0.5f, halfY = zone->GetSizeY() * 0.5f;
		const float cosR = cosf(zone->GetRotation()), sinR = sinf(zone->GetRotation());
		// 到园区矩形边界的有符号距离(>0在外面)，顺便给出离哪条边最近。
		auto outsideBy = [&](const Node& node, int& direction) {
			const float wx = node.GetX() - zone->GetPosX(), wy = node.GetY() - zone->GetPosY();
			const float lx = wx * cosR + wy * sinR, ly = -wx * sinR + wy * cosR;
			const float distances[4] = { lx + halfX, halfX - lx, ly + halfY, halfY - ly };
			const int directions[4] = { FACE_WEST, FACE_EAST, FACE_NORTH, FACE_SOUTH };
			float nearest = distances[0];
			direction = directions[0];
			for (int i = 1; i < 4; i++) if (distances[i] < nearest) { nearest = distances[i]; direction = directions[i]; }
			return -nearest;
		};
		for (const auto& [fromId, edges] : graph) {
			for (const auto& [toId, connection] : edges) {
				if (!connection || fromId > toId || !connection->GetControls().empty()) continue;
				const Node s = connection->GetStart(), e = connection->GetEnd();
				if (s.GetCategory() == "building" || e.GetCategory() == "building") continue;
				int ds, de;
				const float os = outsideBy(s, ds), oe = outsideBy(e, de);
				const bool sOnEdge = fabsf(os) < 0.02f, eOnEdge = fabsf(oe) < 0.02f;
				if (sOnEdge == eOnEdge) continue;
				const Node& gate = sOnEdge ? s : e;
				const Node& far = sOnEdge ? e : s;
				if ((sOnEdge ? oe : os) < 0.05f) continue; // 另一头在园区里面：内部路
				const Road* road = zone->GetBoundaryRoad(sOnEdge ? ds : de);
				if (road) checkAccess(road, gate, far, "zone " + name);
			}
		}
	}

	run.Metric("frontage building access points", static_cast<double>(buildingAccess), "");
	run.Metric("frontage zone access points", static_cast<double>(accessCount - buildingAccess), "");
	run.Metric("frontage access points facing another segment", static_cast<double>(spanning), "");
	run.Metric("frontage access points in the middle of a long road", static_cast<double>(midRoad), "");
	run.Check(buildingAccess > 0, "the fixture has buildings that join the road network", to_string(buildingAccess));
	run.Check(spanning > 0, "the fixture has an access point facing a segment other than the registered boundary road", to_string(spanning) + "/" + to_string(accessCount));
	run.Check(midRoad > 0, "the fixture has an access point in the middle of a long boundary road (a lot edge covering only part of its road)", to_string(midRoad) + "/" + to_string(accessCount));
	run.Check(misaligned == 0, "every access point joins the road segment it actually faces (not clamped to the registered road's end)",
		to_string(misaligned) + "/" + to_string(accessCount) + " off" + (firstBad.empty() ? string() : "; first: " + firstBad));
}

void RunFrontageSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("frontage", 0, options.selfCommand + " --suite frontage");
	const filesystem::path samples = filesystem::path(options.sourceRoot).parent_path() / "Tools" / "MapEditor" / "samples";
	const filesystem::path roadnet = samples / "frontage.roadnet", terrain = samples / "frontage.terrain";
	if (!filesystem::exists(roadnet) || !filesystem::exists(terrain)) {
		run.Check(false, "frontage map files exist", roadnet.string() + " / " + terrain.string());
		return;
	}
	JsonValue root;
	{
		ifstream in(options.configPath);
		JsonReader reader;
		if (!in || !reader.Parse(in, root)) {
			run.Check(false, "read base config", options.configPath);
			return;
		}
	}
	JsonValue roadnets(DATA_ARRAY), terrains(DATA_ARRAY);
	roadnets.append(JsonValue("roadnet_file --path=" + roadnet.generic_string()));
	terrains.append(JsonValue("terrain_file --path=" + terrain.generic_string()));
	root["roadnet_mods"] = roadnets;
	root["terrain_mods"] = terrains;
	error_code ec;
	const filesystem::path dir = filesystem::path(options.outDir) / "child";
	filesystem::create_directories(dir, ec);
	const filesystem::path derived = dir / "config_frontage.json";
	{
		ofstream out(derived, ios::binary);
		StyledWriter writer;
		out << writer.Write(root);
	}
	TestOptions copy = options;
	copy.configPath = derived.string();
	copy.seeds = { options.EffectiveSeeds().front() }; // 路网/地形来自固定夹具，一个种子就够
	RunSuiteInChildren(copy, "frontage", 256);
}
