#include "suites.h"

#include <cmath>
#include <filesystem>
#include <memory>

#include "test_framework.h"
#include "world_build.h"

#include "common/save.h"
#include "traffic/rail.h"
#include "traffic/route.h"
#include "traffic/station.h"
#include "traffic/traffic.h"
#include "traffic/vehicle.h"
#include "map/building.h"
#include "map/map.h"
#include "map/room.h"

#include <algorithm>

using namespace std;

// rail套件：有轨载具(Core/traffic/rail.md)的通用行为。
//   一、不建世界，用手搭的小轨道图测：岔道按偏好选最左/最右、直角转弯能走、往回折的不选；车身链前进/倒车(车尾选岔道)、
//       车厢间距不变、走到头停住；占用表：交叉处冲突、平行轨道(相距0.5)不冲突。
//   二、默认测试世界(火车站按地块放)：每座站的存车位都吸附出一辆有轨载具；把一辆开到线路轨道上停下、没人管，
//       线路车排在它后面(车身不重叠、晚点)，满2游戏小时送回车位并发调度通知，之后晚点随停站慢慢追回。

namespace {
	shared_ptr<TrackPath> Straight(float x1, float y1, float x2, float y2) {
		TrackSegment segment;
		segment.x1 = x1; segment.y1 = y1;
		segment.x2 = x2; segment.y2 = y2;
		segment.c1x = x1 + (x2 - x1) / 3.f; segment.c1y = y1 + (y2 - y1) / 3.f;
		segment.c2x = x1 + (x2 - x1) * 2.f / 3.f; segment.c2y = y1 + (y2 - y1) * 2.f / 3.f;
		return TrackPath::FromSegments({ segment });
	}

	// 手搭的网络：paths[i]的两端节点是ends[i]。
	struct TestNet {
		vector<shared_ptr<TrackPath>> paths;
		vector<pair<int, int>> ends;
		RailNetwork net;
		int Add(float x1, float y1, float x2, float y2, int from, int to) {
			paths.push_back(Straight(x1, y1, x2, y2));
			ends.emplace_back(from, to);
			return static_cast<int>(paths.size()) - 1;
		}
		void Build(int nodeCount) {
			net.Reset(nodeCount);
			net.SetPaths(&paths);
			for (size_t i = 0; i < paths.size(); i++) net.AddPath(static_cast<int>(i), ends[i].first, ends[i].second);
		}
	};

	bool Near(float a, float b, float tolerance = 0.02f) { return fabsf(a - b) <= tolerance; }

	void CheckSwitches() {
		TestRun& run = TestRun::Get();
		// 节点1在(10,0)：来路P0向东；P1直行、P2偏左(向北=-Y)、P3偏右、P4直角向北、P5是从(0,2)斜着并进来的另一条(逆着走就往回折)。
		TestNet t;
		const int p0 = t.Add(0, 0, 10, 0, 0, 1);
		const int p1 = t.Add(10, 0, 20, 0, 1, 2);
		const int p2 = t.Add(10, 0, 20, -3, 1, 3);
		const int p3 = t.Add(10, 0, 20, 3, 1, 4);
		const int p4 = t.Add(10, 0, 10, -10, 1, 5);
		const int p5 = t.Add(0, 2, 10, 0, 6, 1);
		t.Build(7);
		RailLink next;
		const bool left = t.net.ChooseNext(p0, true, 1.f, 0.f, -1, next);
		run.Check(left && next.path == p4 && next.headForward, "rail: preferring left takes the leftmost branch, a right angle is allowed", to_string(next.path));
		const bool right = t.net.ChooseNext(p0, true, 1.f, 0.f, 1, next);
		run.Check(right && next.path == p3, "rail: preferring right takes the rightmost branch", to_string(next.path));
		run.Check(next.path != p5, "rail: a branch that folds back (more than 90 degrees) is never taken");
		(void)p1; (void)p2;

		TestNet u; // 没有直角那条：靠左走偏左的曲线
		const int q0 = u.Add(0, 0, 10, 0, 0, 1);
		u.Add(10, 0, 20, 0, 1, 2);
		const int q2 = u.Add(10, 0, 20, -3, 1, 3);
		u.Build(4);
		run.Check(u.net.ChooseNext(q0, true, 1.f, 0.f, -1, next) && next.path == q2, "rail: preferring left takes the left curve", to_string(next.path));
		run.Check(!u.net.ChooseNext(q0, false, -1.f, 0.f, 1, next), "rail: nothing to take at a dead end");
	}

	void CheckBody() {
		TestRun& run = TestRun::Get();
		// 一条直线P0(0,0)->(10,0)->P1(10,0)->(20,0)；节点0另有两条进来的路：Q1从西边直着来、Q2从西北斜着来。
		TestNet t;
		const int p0 = t.Add(0, 0, 10, 0, 0, 1);
		const int p1 = t.Add(10, 0, 20, 0, 1, 2);
		const int q1 = t.Add(-10, 0, 0, 0, 3, 0);
		const int q2 = t.Add(-10, -3, 0, 0, 4, 0);
		t.Build(5);
		RailState state;
		state.chain.push_back({ p0, true });
		state.headArc = 5.f;
		const float length = 3.f; // 3节，每节1
		RailBody::EnsureLength(t.net, state, length, 1);
		float x, y, z;
		const float moved = RailBody::Move(t.net, state, 8.f, 1, length);
		RailBody::PointAt(t.net, state, 0.f, x, y, z);
		run.Check(Near(moved, 8.f) && Near(x, 13.f) && Near(y, 0.f) && state.chain.front().path == p1, "rail: moving forward crosses onto the next path",
			to_string(x) + "," + to_string(y));
		RailBody::PointAt(t.net, state, length, x, y, z);
		run.Check(Near(x, 10.f), "rail: the tail follows the track behind the head", to_string(x));

		// 倒车越过节点0：车尾在节点0按偏好选路，靠右(朝西走时右手边是北=-Y)走Q2。
		RailBody::Move(t.net, state, -12.f, 1, length);
		RailBody::PointAt(t.net, state, 0.f, x, y, z);
		run.Check(Near(x, 1.f) && Near(y, 0.f), "rail: reversing moves the head back along the track", to_string(x) + "," + to_string(y));
		run.Check(state.chain.back().path == q2, "rail: when reversing the tail end chooses the branch (right -> the north-west one)",
			to_string(state.chain.back().path));
		// 车厢间距：相邻两节端点沿轨道相距1，弦长不超过1。
		bool spacing = true;
		for (int k = 0; k < 3; k++) {
			float ax, ay, az, bx, by, bz;
			RailBody::PointAt(t.net, state, static_cast<float>(k), ax, ay, az);
			RailBody::PointAt(t.net, state, static_cast<float>(k + 1), bx, by, bz);
			const float chord = sqrtf((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
			if (chord > 1.001f || chord < 0.9f) spacing = false;
		}
		run.Check(spacing, "rail: every car keeps its length between its two ends on the track");
		(void)q1;

		// 倒车走到尽头：Q2起点(-10,-3)没有别的路，车尾停在那里。
		const float back = RailBody::Move(t.net, state, -50.f, 1, length);
		RailBody::PointAt(t.net, state, length, x, y, z);
		run.Check(back > -50.f && Near(x, -10.f, 0.05f) && Near(y, -3.f, 0.05f), "rail: the train stops at the end of the track",
			to_string(back) + " -> " + to_string(x) + "," + to_string(y));
	}

	void CheckOccupancy() {
		TestRun& run = TestRun::Get();
		// A东西向，B南北向在(10,0)和A交叉；C和A平行、相距0.5。
		TestNet t;
		const int a = t.Add(0, 0, 20, 0, 0, 1);
		const int b = t.Add(10, -10, 10, 10, 2, 3);
		const int c = t.Add(0, 0.5f, 20, 0.5f, 4, 5);
		t.Build(6);
		RailOccupancy occupancy;
		occupancy.Build(t.net);
		int owner1 = 0, owner2 = 0, owner3 = 0;
		occupancy.Claim(&owner1, { { a, 9.f, 11.f } });
		const void* blocker = nullptr;
		const float free = occupancy.Reserve(&owner2, { { b, 0.f, 20.f } }, &blocker);
		run.Check(blocker == &owner1 && free > 8.5f && free < 10.f, "rail: a crossing train blocks the other track at the crossing", to_string(free));
		const float parallel = occupancy.Reserve(&owner3, { { c, 0.f, 20.f } }, &blocker);
		run.Check(blocker == nullptr && Near(parallel, 20.f), "rail: a parallel track 0.5 away is not blocked", to_string(parallel));
	}

	// 两辆车的车厢(中心+朝向，地图单位)有没有叠在一起：沿车身方向近于半节多、横向近于车宽。
	struct CarBox { float x, y, yaw; };
	void CollectCars(const Vehicle* vehicle, vector<CarBox>& out) {
		out.clear();
		float x, y, z, yaw;
		vehicle->GetTransform(x, y, z, yaw);
		out.push_back({ x, y, yaw });
		for (const Vehicle::CarPose& pose : vehicle->GetCarPoses()) out.push_back({ pose.x, pose.y, pose.yaw });
	}
	bool Overlap(const vector<CarBox>& a, const vector<CarBox>& b, float carLength) {
		for (const CarBox& p : a) for (const CarBox& q : b) {
			const float dx = q.x - p.x, dy = q.y - p.y;
			const float rad = p.yaw * 3.14159265f / 180.f;
			const float along = fabsf(dx * cosf(rad) + dy * sinf(rad));
			const float side = fabsf(-dx * sinf(rad) + dy * cosf(rad));
			if (along < carLength * 0.9f && side < 0.3f) return true;
		}
		return false;
	}

	// 线路车速度随交通存档回环：读档后按同一速度继续，而不是被当成新开局从0重新起步。
	void CheckRailSpeedSaveRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		SaveWorld save;
		save.map = world.map;
		save.populace = world.populace;
		save.society = world.society;
		save.industry = world.industry;
		save.traffic = world.traffic;
		save.story = world.story;
		save.player = world.player;
		save.polit = world.polit;
		const SaveArchive full = SaveGame::BuildArchive(save);
		string error;
		Map* map = MapSaveCodec::Load(full, error);
		run.Check(map != nullptr, "rail world: the map loads for the traffic save round trip", error);
		if (!map) return;
		Traffic* restored = TrafficSaveCodec::Load(full, *map, error);
		run.Check(restored != nullptr, "rail world: traffic loads back for the line speed check", error);
		if (!restored) { delete map; return; }

		bool sameSpeeds = true;
		int compared = 0;
		for (const auto& [routeName, route] : world.traffic->GetRoutes()) {
			const auto restoredIt = restored->GetRoutes().find(routeName);
			Route* restoredRoute = restoredIt != restored->GetRoutes().end() ? restoredIt->second : nullptr;
			if (!route || !restoredRoute) continue;
			for (const auto& [vehicleName, vehicle] : world.traffic->GetVehicles()) {
				if (!vehicle || vehicle->GetRoute() != route) continue;
				Vehicle* restoredVehicle = restored->FindVehicleByName(vehicleName);
				compared++;
				if (!restoredVehicle || route->GetLineSpeed(vehicle) != restoredRoute->GetLineSpeed(restoredVehicle)) sameSpeeds = false;
			}
		}
		run.Check(compared > 0 && sameSpeeds, "rail world: line speeds are restored by the traffic save", to_string(compared) + " vehicles");

		// 车辆资产所有者另外依赖人口/社会段，这里两边都不写所有者，只比较交通段自身的回环。
		SaveArchive originalTraffic, restoredTraffic;
		TrafficSaveCodec::Save(*world.traffic, *world.map, nullptr, nullptr, originalTraffic);
		TrafficSaveCodec::Save(*restored, *map, nullptr, nullptr, restoredTraffic);
		const SaveSection* originalData = originalTraffic.Find(SAVE_SECTION_TRAFFIC);
		const SaveSection* restoredData = restoredTraffic.Find(SAVE_SECTION_TRAFFIC);
		run.Check(originalData && restoredData && originalData->data == restoredData->data,
			"rail world: the traffic section round trips byte-identically including line speeds");

		delete restored;
		delete map;
	}
}

void RailWorldSuiteBody(TestWorld& world, const TestOptions& options) {
	(void)options;
	TestRun& run = TestRun::Get();
	Route* train = nullptr;
	for (const auto& [name, route] : world.traffic->GetRoutes()) {
		if (route && route->IsValid() && route->GetStationType() == "train") train = route;
	}
	run.Check(train != nullptr, "rail world: a valid train route exists");
	if (!train) return;

	// 火车站里每个停着车的train车位(存车线)，车都吸附成了有轨载具。
	int depotSlots = 0, attached = 0;
	for (const auto& [name, station] : world.traffic->GetStations()) {
		if (!station || station->GetStationType() != "train" || !station->GetBuilding()) continue;
		for (Room* room : station->GetBuilding()->GetRooms()) {
			if (!room) continue;
			for (const ParkingSlot* slot : room->GetParkingSlots()) {
				if (!slot->parkedVehicle || find(slot->categories.begin(), slot->categories.end(), "train") == slot->categories.end()) continue;
				depotSlots++;
				if (slot->parkedVehicle->IsRailBound()) attached++;
			}
		}
	}
	const vector<Vehicle*> railVehicles = train->GetRailVehicles();
	run.Check(depotSlots > 0 && attached == depotSlots && static_cast<int>(railVehicles.size()) == depotSlots,
		"rail world: every train parked on a station depot track became a drivable train on the track",
		to_string(attached) + "/" + to_string(depotSlots) + " slots, " + to_string(railVehicles.size()) + " rail vehicles");
	vector<Vehicle*> lineVehicles;
	for (const auto& [name, vehicle] : world.traffic->GetVehicles()) if (vehicle && vehicle->GetRoute() == train) lineVehicles.push_back(vehicle);
	run.Check(!lineVehicles.empty(), "rail world: the line has vehicles", to_string(lineVehicles.size()));
	if (railVehicles.empty() || lineVehicles.empty()) return;

	Vehicle* driven = railVehicles.front();
	RailState* state = driven->GetRailState();
	const float carLength = driven->GetTransitCarSpacing() > 0.f ? driven->GetTransitCarSpacing() : 2.f;
	const vector<RailLink> home = state->chain;

	// 一步2游戏秒(时间倍率120时一帧多一点)。
	double elapsed = 1.0e6;
	auto step = [&](int frames) {
		for (int i = 0; i < frames; i++) {
			elapsed += 2.0;
			train->Update(elapsed);
		}
	};
	step(5);
	float initialLineSpeed = 0.f;
	for (Vehicle* line : lineVehicles) initialLineSpeed = max(initialLineSpeed, train->GetLineSpeed(line));
	run.Metric("rail world: largest starting line speed", initialLineSpeed, "map units/game second");
	run.Check(initialLineSpeed > 0.01f, "rail world: line vehicles start at their timetable speed instead of zero", to_string(initialLineSpeed));
	CheckRailSpeedSaveRoundTrip(world);
	// 存车线上停着车(没人开)时线路车照常跑，不被它们挡住：跑6游戏小时后都不晚点。
	step(6 * 3600 / 2);
	float parkedDelay = 0.f;
	for (Vehicle* line : lineVehicles) parkedDelay = max(parkedDelay, train->GetDelaySeconds(line));
	run.Check(parkedDelay < 300.f, "rail world: trains parked on the depot tracks never hold up the line trains", to_string(parkedDelay) + " game s");

	// 开出存车线：油门开到线路轨道上，再刹停、下车(没人开)。
	state->driven = true;
	state->throttle = 1.f;
	state->brake = 0.f;
	// 站台轨道上有车停站时存车线的变道段被占着，开不出去：一直踩油门等到开出去为止(最多1游戏小时)，再开一会儿。
	for (int i = 0; i < 1800 && state->chain == home; i++) step(1);
	step(150);
	state->throttle = 0.f;
	state->brake = 1.f;
	for (int i = 0; i < 400 && state->speed > 0.f; i++) step(1); // 刹停(停稳后再按S就倒车了，所以停住就松开)
	state->driven = false;
	state->brake = 0.f;
	const bool leftDepot = state->chain != home;
	run.Check(leftDepot, "rail world: the drivable train left its depot track");

	// 等线路车开过来排在它后面，正常帧排队到接近满2小时；全程车身不重叠。
	bool overlap = false;
	float worstDelay = 0.f;
	bool dispatched = false;
	vector<CarBox> parked, other;
	int frames = 0;
	for (; frames < 20 * 3600 / 2 && !dispatched && state->blockingSeconds < kRailUnattendedLimit - 200.f; frames++) {
		step(1);
		CollectCars(driven, parked);
		for (Vehicle* line : lineVehicles) {
			CollectCars(line, other);
			if (Overlap(parked, other, carLength)) overlap = true;
		}
		for (size_t i = 0; i < lineVehicles.size(); i++) for (size_t j = i + 1; j < lineVehicles.size(); j++) {
			vector<CarBox> a, b;
			CollectCars(lineVehicles[i], a);
			CollectCars(lineVehicles[j], b);
			if (Overlap(a, b, carLength)) overlap = true;
		}
		for (const Route::RailDispatch& dispatch : train->ConsumeRailDispatches()) if (dispatch.vehicle == driven) dispatched = true;
	}
	run.Check(!overlap, "rail world: trains never overlap while a line train waits behind the parked one in normal frames");
	run.Check(!dispatched && state->blockingSeconds >= kRailUnattendedLimit - 200.f,
		"rail world: the parked train accumulated nearly two blocking hours before the skip", to_string(state->blockingSeconds));
	// 跳时间不排队，线路车可以穿过停着的车；但挡住线路车的无人火车按跳过的游戏时间累计，满两小时仍送回车位。
	elapsed += 3600.0;
	train->Update(elapsed);
	frames++;
	for (const Route::RailDispatch& dispatch : train->ConsumeRailDispatches()) if (dispatch.vehicle == driven) dispatched = true;
	run.Metric("rail world: frames until dispatched", frames);
	run.Check(dispatched && state->chain == home,
		"rail world: the unattended train blocking the line is sent back to its depot slot after two accumulated game hours including a time skip");

	// 晚点：被挡过的线路车phaseAdjust<0；之后靠缩短停站追回。
	worstDelay = train->GetDelaySeconds(lineVehicles.front());
	for (Vehicle* line : lineVehicles) worstDelay = max(worstDelay, train->GetDelaySeconds(line));
	run.Metric("rail world: worst delay after the block", worstDelay, "game s");
	run.Check(worstDelay > 600.f, "rail world: the line train behind the parked one became late", to_string(worstDelay));
	step(24 * 3600 / 2);
	float laterDelay = 0.f;
	for (Vehicle* line : lineVehicles) laterDelay = max(laterDelay, train->GetDelaySeconds(line));
	run.Metric("rail world: worst delay a day later", laterDelay, "game s");
	run.Check(laterDelay < worstDelay * 0.5f, "rail world: late trains catch up by shortening their dwell",
		to_string(worstDelay) + " -> " + to_string(laterDelay));
}

void RunRailSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("rail", 0, options.selfCommand + " --suite rail");
	CheckSwitches();
	CheckBody();
	CheckOccupancy();
	// 默认测试世界：火车站由building_train_station按地块放(沿路至少150米)，存车线停得下整列车。
	TestOptions copy = options;
	copy.seeds = { options.EffectiveSeeds().front() };
	RunSuiteInChildren(copy, "rail_world", options.EffectiveMapSize());
}
