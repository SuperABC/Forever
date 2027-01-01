#include "suites.h"

#include "test_framework.h"

#include "common/daylight.h"
#include "common/registry.h"
#include "industry/industry.h"
#include "industry/storage.h"
#include "map/map.h"
#include "map/building.h"
#include "map/room.h"
#include "map/room_light.h"
#include "map/vegetation.h"
#include "map/zone.h"
#include "map/roadnet.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "populace/household.h"
#include "society/society.h"
#include "society/organization.h"
#include "society/job.h"
#include "society/ledger.h"
#include "traffic/traffic.h"
#include "traffic/vehicle.h"
#include "player/asset.h"
#include "traffic/route.h"
#include "traffic/station.h"
#include "traffic/junction.h"
#include "player/player.h"
#include "story/event.h"
#include "story/change.h"
#include "story/script.h"
#include "story/story.h"
#include "story/runtime.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <vector>


using namespace std;

namespace {
	using Graph = NavGraph;

	unordered_set<int> Bfs(const Graph& graph, const unordered_map<int, vector<int>>& reverse, int start, bool forward) {
		unordered_set<int> seen = { start };
		vector<int> stack = { start };
		while (!stack.empty()) {
			const int current = stack.back();
			stack.pop_back();
			if (forward) {
				auto it = graph.find(current);
				if (it == graph.end()) continue;
				for (const auto& [to, conn] : it->second) if (seen.insert(to).second) stack.push_back(to);
			}
			else {
				auto it = reverse.find(current);
				if (it == reverse.end()) continue;
				for (int from : it->second) if (seen.insert(from).second) stack.push_back(from);
			}
		}
		return seen;
	}

	// 所有stocked车位(机场飞机/港口船，ParkingSlotSpec::stocked)开局都停了车(Traffic::InitStockedVehicles)。
	// 由人/组织拥有的车走脚本的grant_vehicle，所以这里只验stocked那一侧。机位/船位各有几个是mod的常量(building_airport/building_port)，不在这里复测。
	void CheckStockedSlots(TestWorld& world) {
		TestRun& run = TestRun::Get();
		int airports = 0, ports = 0, stockedSlots = 0, stockedUnparked = 0;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			const string type = building->GetType();
			if (type == "building_airport") airports++;
			if (type == "building_port") ports++;
			for (Room* room : building->GetRooms()) {
				for (ParkingSlot* slot : room->GetParkingSlots()) {
					if (!slot->stocked) continue;
					stockedSlots++;
					if (!slot->parkedVehicle) stockedUnparked++;
				}
			}
		}
		run.Metric("airports", airports, "");
		run.Metric("ports", ports, "");
		run.Metric("stocked slots", stockedSlots, "");
		run.Check(stockedUnparked == 0, "every stocked parking slot has a parked vehicle", to_string(stockedUnparked) + " empty");
	}

	// 车行导航图：每个停车位的导航节点必须和参照点双向连通(隧道出口方向、停车位单向的历史坑)。
	void CheckVehicleConnectivity(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const Graph& graph = world.map->GetVehicleNavGraph();
		unordered_map<int, vector<int>> reverse;
		for (const auto& [from, edges] : graph) for (const auto& [to, conn] : edges) reverse[to].push_back(from);

		int reference = -1;
		int slotCount = 0, withoutNode = 0;
		vector<int> slotNodes;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			for (Room* room : building->GetRooms()) {
				for (ParkingSlot* slot : room->GetParkingSlots()) {
					slotCount++;
					if (!slot->navigationNode) { withoutNode++; continue; }
					if (!slot->Accepts("car")) continue; // 机场的飞机位不接路网
					slotNodes.push_back(slot->navigationNode->GetId());
					if (reference < 0) reference = slot->navigationNode->GetId();
				}
			}
		}
		run.Metric("parking slots", slotCount, "");
		run.Check(withoutNode == 0, "every parking slot has a navigation node", to_string(withoutNode) + " of " + to_string(slotCount) + " without");
		if (reference < 0) {
			run.Check(slotCount == 0, "world has parking slots to test connectivity", "no slot with a navigation node");
			return;
		}
		const auto forward = Bfs(graph, reverse, reference, true);
		const auto backward = Bfs(graph, reverse, reference, false);
		int unreachable = 0, oneWay = 0;
		for (int node : slotNodes) {
			const bool f = forward.count(node) > 0, b = backward.count(node) > 0;
			if (!f || !b) unreachable++;
			if (f != b) oneWay++;
		}
		// 诊断：列出前若干个不连通车位的建筑类型/地址/出入边数，方便定位是哪类建筑的接路出了问题。
		int listed = 0;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			for (Room* room : building->GetRooms()) {
				for (ParkingSlot* slot : room->GetParkingSlots()) {
					if (!slot->navigationNode || !slot->Accepts("car") || listed >= 10) continue;
					const int node = slot->navigationNode->GetId();
					const bool f = forward.count(node) > 0, b = backward.count(node) > 0;
					if (f && b) continue;
					listed++;
					const auto out = graph.find(node);
					const auto in = reverse.find(node);
					run.Note("disconnected slot: " + string(building->GetType()) + " " + name + " @ " + room->GetAddress() + " node " + to_string(node)
						+ " out=" + to_string(out == graph.end() ? 0 : out->second.size()) + " in=" + to_string(in == reverse.end() ? 0 : in->second.size())
						+ (f ? " reachable-from-ref" : " not-reachable-from-ref") + (b ? " can-reach-ref" : " cannot-reach-ref"));
				}
			}
		}
		run.Metric("vehicle nav nodes", static_cast<double>(graph.size()), "");
		run.Metric("parking slots not bidirectionally connected", unreachable, "");
		run.Check(unreachable == 0, "every parking slot is reachable from and back to the reference slot",
			to_string(unreachable) + " of " + to_string(slotNodes.size()) + " slots (" + to_string(oneWay) + " one-way)");
	}


	// 曲线路上的车道导航线要跟着路的弯走(不是两个锚点之间的弦)：沿每条有控制点的路取若干t，
	// 车道中心线上的点(GetLaneSegmentAt给出)到所属车道边的最近距离要很小。
	void CheckCurvedLaneEdges(TestWorld& world) {
		TestRun& run = TestRun::Get();
		int roads = 0, samples = 0, bad = 0, curvedEdges = 0;
		float worst = 0.f;
		unordered_set<int> externIds;
		for (const Node* e : world.map->GetExterns()) externIds.insert(e->GetId());
		for (Road* road : world.map->GetRoads()) {
			if (road->GetControls().empty() || road->GetVehicleLanes(0).empty()) continue;
			// 接在城外连接点上的路：端点处所有车道收成同一个点，那一头的车道边不在车道中心线上。
			if (externIds.count(road->GetStart().GetId()) || externIds.count(road->GetEnd().GetId())) continue;
			const float len = road->CalcDistance();
			if (len < 3.f) continue; // 极短的路两端锚点几乎贴在一起，没有"弯"可言
			roads++;
			const float tMin = road->GetSetback(true) / len + 0.02f, tMax = 1.f - road->GetSetback(false) / len - 0.02f; // 路口收缩区里没有车道边(路口连线接管)
			for (int i = 1; i < 20; i++) {
				const float t = i / 20.f;
				// 只看路中间：个别路口端的锚点不在路端点上(沿路方向错开)，端部附近的偏差来自锚点位置，不是曲线拟合。
				if (t < tMin || t > tMax || t < 0.15f || t > 0.75f) continue;
				Node p = road->GetPoint(t);
				float dx, dy, dz;
				road->GetTangent(t, dx, dy, dz);
				Map::LaneSegment seg;
				if (!world.map->GetLaneSegmentAt(road, p.GetX(), p.GetY(), dx, dy, seg) || !seg.edge) continue;
				samples++;
				float best = 1e9f;
				for (int k = 0; k <= 64; k++) {
					Node q = seg.edge->GetPoint(k / 64.f);
					best = std::min(best, std::hypot(q.GetX() - seg.worldX, q.GetY() - seg.worldY));
				}
				worst = std::max(worst, best);
				if (best > 0.15f) { bad++; if (bad <= 8) run.Note("off-lane sample road " + road->GetName() + " len=" + to_string(road->CalcDistance()) + " t=" + to_string(t) + " dev=" + to_string(best)); }
				if (!seg.edge->GetControls().empty()) curvedEdges++;
			}
		}
		run.Metric("curved roads", roads, "");
		run.Metric("curved lane edge worst deviation", worst, "");
		run.Check(bad == 0, "vehicle lane edges follow curved roads", to_string(bad) + " of " + to_string(samples) + " samples off the lane centerline (worst " + to_string(worst) + ")");
		if (roads > 0) run.Check(curvedEdges > 0, "curved roads have curved lane edges");
		// 行人车道边同样带控制点(行人规划PlanPedestrianRoute沿边采样，不再只连节点)。
		int pedCurved = 0;
		for (const auto& [from, outs] : world.map->GetPedestrianNavGraph()) for (const auto& [to, conn] : outs) if (conn && !conn->GetControls().empty()) pedCurved++;
		run.Metric("pedestrian nav edges with controls", pedCurved, "");
		if (roads > 0) run.Check(pedCurved > 0, "curved roads have curved pedestrian lane edges");
	}

	// 车行导航图每条边的采样点必须是有限数且落在地图范围内附近：Bezier权重和接近0时GetPoint会除出天文数字，
	// 公交沿这种边铺路径时 BuildPath 会细分上亿段而卡死/内存暴涨(见 Controller/VehicleCommandController.cpp 的诊断日志)。
	void CheckVehicleEdgeGeometry(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const Graph& graph = world.map->GetVehicleNavGraph();
		const float limit = 1.0e6f; // 地图单位；1024元素图的边长远小于这个
		int edges = 0, bad = 0, listed = 0;
		for (const auto& [from, outs] : graph) {
			for (const auto& [to, conn] : outs) {
				if (!conn) continue;
				edges++;
				bool ok = true;
				float worst = 0.f;
				const int steps = 16;
				for (int i = 0; i <= steps; i++) {
					Node p = conn->GetPoint(static_cast<float>(i) / steps);
					const float x = p.GetX(), y = p.GetY(), z = p.GetZ();
					if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || std::fabs(x) > limit || std::fabs(y) > limit || std::fabs(z) > limit) {
						ok = false;
						worst = std::max(worst, std::max(std::fabs(x), std::fabs(y)));
					}
				}
				if (!ok) {
					bad++;
					if (listed++ < 10) {
						const Node s = conn->GetStart(), e = conn->GetEnd();
						run.Note("bad vehicle edge " + to_string(from) + "->" + to_string(to) + " start(" + to_string(s.GetX()) + "," + to_string(s.GetY()) + ") end(" + to_string(e.GetX()) + "," + to_string(e.GetY())
							+ ") controls=" + to_string(conn->GetControls().size()) + " worst=" + to_string(worst));
					}
				}
			}
		}
		run.Metric("vehicle nav edges", edges, "");
		run.Check(bad == 0, "every vehicle nav edge samples to finite, in-range points", to_string(bad) + " of " + to_string(edges) + " edges");
	}


	// 公交/线路站间的规划路径(含站点辅助边)每个点都要有限且在地图范围内、相邻点不能离谱地远：
	// 控制器沿坏点细分会卡死，见 CheckVehicleEdgeGeometry 的说明。
	void CheckRouteLegGeometry(TestWorld& world) {
		TestRun& run = TestRun::Get();
		int legs = 0, bad = 0, failedPlans = 0, listed = 0;
		for (const auto& [routeName, route] : world.traffic->GetRoutes()) {
			if (!route) continue;
			for (size_t line = 0; line < route->GetLines().size(); line++) {
				const vector<int> ids = route->GetLineStopNodeIds(line);
				if (ids.size() < 2) continue;
				for (size_t i = 0; i < ids.size(); i++) {
					const int from = ids[i], to = ids[(i + 1) % ids.size()];
					if (from == to) continue;
					legs++;
					const Map::VehicleRoutePlan plan = world.map->PlanVehicleLeg(from, to);
					if (plan.status != Map::VehicleRoutePlan::OK) { failedPlans++; continue; }
					bool ok = true;
					float worst = 0.f;
					for (size_t k = 0; k < plan.points.size(); k++) {
						const auto& p = plan.points[k];
						if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || std::fabs(p.x) > 1.0e6f || std::fabs(p.y) > 1.0e6f) { ok = false; worst = std::max(worst, std::max(std::fabs(p.x), std::fabs(p.y))); }
						if (k > 0) {
							const auto& q = plan.points[k - 1];
							const float d = std::hypot(p.x - q.x, p.y - q.y);
							if (!(d < 5000.f)) { ok = false; worst = std::max(worst, d); }
						}
					}
					if (!ok) {
						bad++;
						if (listed++ < 10) run.Note("bad route leg " + routeName + " line " + to_string(line) + " " + to_string(from) + "->" + to_string(to) + " points=" + to_string(plan.points.size()) + " worst=" + to_string(worst));
					}
				}
			}
		}
		run.Metric("route legs", legs, "");
		run.Metric("route legs without a plan", failedPlans, "");
		run.Check(bad == 0, "every route leg plans to finite, contiguous points", to_string(bad) + " of " + to_string(legs) + " legs");
	}

	// 步行导航图：以最大连通块为准，孤立节点比例要低。
	void CheckPedestrianConnectivity(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const Graph& graph = world.map->GetPedestrianNavGraph();
		unordered_map<int, vector<int>> undirected;
		for (const auto& [from, edges] : graph) {
			undirected[from];
			for (const auto& [to, conn] : edges) { undirected[from].push_back(to); undirected[to].push_back(from); }
		}
		unordered_set<int> visited;
		size_t largest = 0;
		int components = 0;
		for (const auto& [node, neighbours] : undirected) {
			if (visited.count(node)) continue;
			components++;
			size_t size = 0;
			vector<int> stack = { node };
			visited.insert(node);
			while (!stack.empty()) {
				const int current = stack.back();
				stack.pop_back();
				size++;
				for (int next : undirected[current]) if (visited.insert(next).second) stack.push_back(next);
			}
			largest = max(largest, size);
		}
		run.Metric("pedestrian nav nodes", static_cast<double>(undirected.size()), "");
		run.Metric("pedestrian nav components", components, "");
		const double share = undirected.empty() ? 1.0 : static_cast<double>(largest) / static_cast<double>(undirected.size());
		run.Metric("pedestrian largest component share", share, "");
		run.Check(share >= 0.9, "pedestrian navigation is one connected network", "largest component " + to_string(share * 100.0) + "%");
	}

	// 粗高度采样：格点上等于GetHeight，格子里不过冲(落在4个角的最小/最大之间)，跨格子边连续，4角相等时是平的。
	// 对角线自适应(UsesAntiDiagonal)改过采样方式，这里守住这些不变量。
	void CheckTerrainSampling(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const auto size = world.map->GetSize();
		int checked = 0, badLattice = 0, badRange = 0, badEdge = 0, badFlat = 0;
		for (int y = 0; y + 1 < size.second; y++) {
			for (int x = 0; x + 1 < size.first; x++) {
				if (world.map->GetFineHeights(x, y)) continue; // 有细化数组的格子走另一条路径(1/16网格双线性)
				const float h00 = world.map->GetHeight(x, y), h10 = world.map->GetHeight(x + 1, y);
				const float h01 = world.map->GetHeight(x, y + 1), h11 = world.map->GetHeight(x + 1, y + 1);
				const float lo = min(min(h00, h10), min(h01, h11)), hi = max(max(h00, h10), max(h01, h11));
				checked++;
				if (world.map->SampleHeight(static_cast<float>(x), static_cast<float>(y)) != h00) badLattice++;
				bool flat = h00 == h10 && h00 == h01 && h00 == h11;
				for (int i = 0; i <= 4; i++) for (int j = 0; j <= 4; j++) {
					const float v = world.map->SampleHeight(x + i / 4.f, y + j / 4.f);
					if (v < lo - 1e-4f || v > hi + 1e-4f) badRange++;
					if (flat && v != h00) badFlat++;
				}
				// 右边：从本格内侧和邻格外侧各取一点，差只能是很小的坡度量(两格各自的最大落差*2e-3级)。
				if (x + 2 < size.first && !world.map->GetFineHeights(x + 1, y)) {
					const float n10 = world.map->GetHeight(x + 2, y), n11 = world.map->GetHeight(x + 2, y + 1);
					const float span = max(hi - lo, max(fabsf(n10 - h10), fabsf(n11 - h11)));
					const float a = world.map->SampleHeight(x + 1 - 1e-3f, y + 0.37f), b = world.map->SampleHeight(x + 1 + 1e-3f, y + 0.37f);
					if (fabsf(a - b) > span * 0.01f + 1e-3f) badEdge++;
				}
			}
		}
		run.Metric("terrain cells sampled", checked, "");
		run.Check(badLattice == 0, "SampleHeight on a lattice point equals GetHeight", to_string(badLattice) + " cells");
		run.Check(badRange == 0, "SampleHeight stays inside the corner heights (no overshoot)", to_string(badRange) + " samples");
		run.Check(badFlat == 0, "SampleHeight is flat where all four corners are equal", to_string(badFlat) + " samples");
		run.Check(badEdge == 0, "SampleHeight is continuous across element edges", to_string(badEdge) + " cells");
	}

	// 桥墩(公路+火车)：墩底PierPlacer::BaseZ埋在墩一圈和中心的最低地形下面(斜坡上不悬空)，墩顶高于墩底。
	void CheckPiers(TestWorld& world) {
		TestRun& run = TestRun::Get();
		vector<Pier> piers = world.map->GetRoadPiers();
		for (const auto& [routeName, route] : world.traffic->GetRoutes()) {
			if (route) piers.insert(piers.end(), route->GetPiers().begin(), route->GetPiers().end());
		}
		int floating = 0, inverted = 0;
		for (const Pier& pier : piers) {
			const float base = PierPlacer::BaseZ(world.map, pier);
			float ground = world.map->SampleHeight(pier.x, pier.y);
			for (int k = 0; k < 8; k++) {
				const float angle = 6.2831853f * k / 8;
				ground = min(ground, world.map->SampleHeight(pier.x + pier.radius * cosf(angle), pier.y + pier.radius * sinf(angle)));
			}
			if (base > ground - 0.05f) floating++;
			if (pier.topZ <= base) inverted++;
		}
		run.Metric("piers", static_cast<double>(piers.size()), "");
		run.Check(floating == 0, "every pier bottom is buried below the lowest ground around it", to_string(floating) + " of " + to_string(piers.size()));
		run.Check(inverted == 0, "every pier top is above its bottom", to_string(inverted) + " of " + to_string(piers.size()));
	}

	// 日出日落：低纬度昼夜接近各半，高纬度夏天极昼、冬天极夜；亮灯时段比日落早20分钟、比日出晚20分钟。
	void CheckDaylight() {
		TestRun& run = TestRun::Get();
		run.Check(Time::DaysBetween(Time(2026, 1, 1), Time(2026, 6, 21)) == 171 && Time::DaysBetween(Time(2024, 2, 28), Time(2025, 3, 1)) == 367, "DaysBetween counts months and leap days");
		const Daylight::Sun equator = Daylight::Compute(Time(2026, 3, 21, 12), 0.0);
		run.Check(fabs(equator.sunrise - 6.f) < 0.1f && fabs(equator.sunset - 18.f) < 0.1f, "the equator has sunrise at 6 and sunset at 18", to_string(equator.sunrise) + " / " + to_string(equator.sunset));
		const Daylight::Sun winter = Daylight::Compute(Time(2026, 12, 21, 12), 30.0), summer = Daylight::Compute(Time(2026, 6, 21, 12), 30.0);
		run.Check(winter.sunset < 17.5f && summer.sunset > 18.5f, "at 30N the sun sets earlier in winter than in summer", to_string(winter.sunset) + " / " + to_string(summer.sunset));
		run.Check(Daylight::Compute(Time(2026, 6, 21, 12), 80.0).polarDay && !Daylight::Compute(Time(2026, 6, 21, 12), 80.0).IsNight(0.f), "80N has polar day in June, lamps stay off");
		run.Check(Daylight::Compute(Time(2026, 12, 21, 12), 80.0).polarNight && Daylight::Compute(Time(2026, 12, 21, 12), 80.0).IsNight(12.f), "80N has polar night in December, lamps stay on");
		const float margin = Daylight::kLampMarginMinutes / 60.f;
		run.Check(winter.IsNight(winter.sunset - margin + 0.02f) && !winter.IsNight(winter.sunset - margin - 0.02f)
			&& winter.IsNight(winter.sunrise + margin - 0.02f) && !winter.IsNight(winter.sunrise + margin + 0.02f), "lamps switch at sunset minus and sunrise plus the margin");
	}

	// 房间灯：每个房间的亮度在0~1；玩家所在的房间马上按它的mod给的亮度走；窗户记的房间和窗在同一层。
	void CheckRoomLights(TestWorld& world) {
		TestRun& run = TestRun::Get();
		RoomLights lights;
		vector<Room*> changed, rooms;
		const double latitude = 30.0;
		const Time night(2026, 1, 1, 21);
		lights.Update(*world.map, night, latitude, false, nullptr, nullptr, changed);
		int outOfRange = 0, lit = 0, windows = 0, wrongFloor = 0, wrongPlayerRoom = 0;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			for (Room* room : building->GetRooms()) {
				rooms.push_back(room);
				const float brightness = room->GetLightBrightness();
				if (!(brightness >= 0.f && brightness <= 1.f)) outOfRange++;
				if (brightness > 0.f) lit++;
			}
			const vector<DecorationInstance>& instances = building->GetWindowInstances();
			for (size_t i = 0; i < instances.size(); i++) {
				const Room* room = building->GetWindowRoom(i);
				if (!room) continue;
				windows++;
				const float bottom = building->GetFloorWorldZ(room->GetLayer()), height = building->GetFloorHeights()[building->GetBasementCount() + room->GetLayer()];
				if (instances[i].z < bottom - 1e-3f || instances[i].z > bottom + height + 1e-3f) wrongFloor++;
			}
		}
		run.Metric("rooms lit at 21:00", lit, "");
		run.Metric("windows that belong to a room", windows, "");
		run.Check(static_cast<int>(changed.size()) == lit, "the first update reports every room whose light went on", to_string(changed.size()) + " reported, " + to_string(lit) + " lit");
		run.Check(outOfRange == 0, "room light brightness stays in [0,1]", to_string(outOfRange) + " rooms");
		run.Check(wrongFloor == 0, "every window belongs to a room on its own floor", to_string(wrongFloor) + " of " + to_string(windows));
		const size_t step = max<size_t>(1, rooms.size() / 200);
		for (size_t i = 0; i < rooms.size(); i += step) {
			Room* room = rooms[i];
			lights.Update(*world.map, night, latitude, false, nullptr, room, changed);
			RoomLightInfo info;
			info.hour = Daylight::HourOf(night); info.night = true; info.player = true;
			info.citizens = static_cast<int>(room->GetOccupants().size());
			if (room->GetLightBrightness() != min(1.f, max(0.f, room->GetMod()->GetLightBrightness(info)))) wrongPlayerRoom++;
		}
		run.Check(wrongPlayerRoom == 0, "the player's room follows its mod at once", to_string(wrongPlayerRoom) + " rooms");
		// 白天但天很暗(云很厚、下大雨大雪)：和夜里一样把"天黑了"告诉房间mod；不暗的中午不告诉。
		const Time noon(2026, 6, 1, 12);
		int wrongDark = 0, wrongBright = 0;
		for (size_t i = 0; i < rooms.size(); i += step) {
			Room* room = rooms[i];
			RoomLightInfo info;
			info.hour = Daylight::HourOf(noon); info.player = true;
			info.citizens = static_cast<int>(room->GetOccupants().size());
			lights.Update(*world.map, noon, latitude, true, nullptr, room, changed);
			info.night = true;
			if (room->GetLightBrightness() != min(1.f, max(0.f, room->GetMod()->GetLightBrightness(info)))) wrongDark++;
			lights.Update(*world.map, noon, latitude, false, nullptr, room, changed);
			info.night = false;
			if (room->GetLightBrightness() != min(1.f, max(0.f, room->GetMod()->GetLightBrightness(info)))) wrongBright++;
		}
		run.Check(wrongDark == 0 && wrongBright == 0, "dark weather at noon tells the room's mod it is dark, clear weather does not",
			to_string(wrongDark) + " / " + to_string(wrongBright) + " rooms");
	}

	void CheckBuildings(TestWorld& world) {
		TestRun& run = TestRun::Get();
		int badHeights = 0, roomsWithoutBuilding = 0, buildings = 0;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			buildings++;
			if (static_cast<int>(building->GetFloorHeights().size()) != building->GetBasementCount() + building->GetLayerCount()) badHeights++;
			for (Room* room : building->GetRooms()) if (room->GetParentBuilding() != building) roomsWithoutBuilding++;
		}
		run.Metric("buildings", buildings, "");
		run.Check(buildings > 0, "world has buildings");
		run.Check(badHeights == 0, "floorHeights.size() == basements + layers for every building", to_string(badHeights) + " buildings");
		run.Check(roomsWithoutBuilding == 0, "every room points back at its building", to_string(roomsWithoutBuilding) + " rooms");
		run.Check(!world.map->GetRoads().empty(), "world has roads");
		run.Check(!world.map->GetLots().empty(), "world has lots");
	}

	void CheckPopulaceAndSociety(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const vector<Citizen*>& citizens = world.populace->GetCitizens();
		run.Metric("citizens", static_cast<double>(citizens.size()), "");
		run.Check(!citizens.empty(), "world has citizens");

		// 有房间就有户：demography套件的CheckResidency查得更严(同一个生成)，这里不再查。
		int jobMismatch = 0, employed = 0;
		for (Citizen* citizen : citizens) {
			if (citizen->GetJob()) {
				employed++;
				if (citizen->GetJob()->GetOccupant() != citizen) jobMismatch++;
			}
		}
		run.Metric("employed citizens", employed, "");
		run.Check(jobMismatch == 0, "citizen->job->occupant points back at the citizen", to_string(jobMismatch) + " citizens");

		int badShares = 0, filledJobs = 0;
		for (Organization* organization : world.society->GetOrganizations()) {
			int64_t shares = 0;
			for (const auto& holder : organization->GetShareholders()) shares += holder.shares;
			if (!organization->GetShareholders().empty() && shares != organization->GetTotalShares()) badShares++;
			for (Job* job : organization->GetJobs()) if (job->GetOccupant()) filledJobs++;
		}
		run.Check(badShares == 0, "shareholder shares add up to the total shares", to_string(badShares) + " organizations");
		run.Check(filledJobs == employed, "filled jobs equal employed citizens", to_string(filledJobs) + " vs " + to_string(employed));
		run.Check(world.society->GetLedger().Total() == 0, "ledger total is zero", to_string(static_cast<long long>(world.society->GetLedger().Total())));
	}
	// 游戏时钟按整毫秒走，但不足1毫秒的零头要累加：每帧只有0.4毫秒时时钟也得前进，总量不随帧数变。
	// 会把时钟往前拨1秒，放在world套件靠后跑。
	void CheckClockRemainder(TestWorld& world) {
		TestRun& run = TestRun::Get();
		if (!world.player || !world.player->GetTime()) return;
		const auto millisOfDay = [](const Time& t) {
			return ((static_cast<long long>(t.GetHour()) * 60 + t.GetMinute()) * 60 + t.GetSecond()) * 1000 + t.GetMillisecond();
		};
		const double ratio = world.player->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0);
		world.player->GetSettings().Set(GlobalSettings::kTimeFlowRatio, ValueType(1.0));
		const long long before = millisOfDay(*world.player->GetTime());
		// 倍率1时1现实秒=60000游戏毫秒；每帧1/144000秒=0.4167毫秒，2400帧合计正好1000毫秒。
		for (int i = 0; i < 2400; i++) world.player->Tick(1.0f / 144000.0f);
		const long long day = 24LL * 60 * 60 * 1000;
		const long long elapsed = ((millisOfDay(*world.player->GetTime()) - before) % day + day) % day;
		world.player->GetSettings().Set(GlobalSettings::kTimeFlowRatio, ValueType(ratio));
		run.Check(elapsed >= 999 && elapsed <= 1001, "clock keeps sub-millisecond remainders across ticks (2400 ticks of 0.4167ms = 1000ms)", to_string(elapsed) + " ms");
	}

	// 销毁车辆：它占着的车位、预订的车位、通勤行程、资产都要一起解开，不能留指向它的指针。
	// 会改动世界(少一辆车)，所以放在world套件最后跑。
	void CheckDestroyVehicle(TestWorld& world) {
		TestRun& run = TestRun::Get();
		if (!world.traffic) return;
		// 先尽量造一条真实的通勤行程(车停在车主所在的楼里、别的楼有空车位)，这样一次销毁能同时覆盖车位、预订和行程。
		vector<VehicleAsset*> assets = world.traffic->GetVehicleAssets();
		sort(assets.begin(), assets.end(), [](const VehicleAsset* a, const VehicleAsset* b) { return a->GetVehicle()->GetName() < b->GetVehicle()->GetName(); });
		vector<string> buildingNames;
		for (const auto& [name, building] : world.map->GetBuildings()) if (building && !building->GetRooms().empty()) buildingNames.push_back(name);
		sort(buildingNames.begin(), buildingNames.end());
		Vehicle* victim = nullptr;
		Citizen* driver = nullptr;
		int tried = 0;
		for (VehicleAsset* asset : assets) {
			if (victim || tried >= 40) break;
			Citizen* owner = asset->GetOwnerCitizen();
			if (!owner || !asset->GetVehicle() || !asset->GetVehicle()->GetParkingSlot()) continue;
			tried++;
			for (const string& name : buildingNames) {
				Traffic::CommuteTrip* trip = world.traffic->BeginCommute(owner, world.map->GetBuildings().at(name)->GetRooms()[0]);
				if (!trip) continue;
				victim = trip->vehicle;
				driver = owner;
				break;
			}
		}
		// 造不出行程(这个种子里没有合适的车)就退一步：随便找一辆停着的车，手动给它预订一个空车位。
		if (!victim) {
			run.Note("destroy-vehicle check: no commute trip could be started, trip cleanup not exercised in this seed");
			vector<string> names;
			for (const auto& [name, vehicle] : world.traffic->GetVehicles()) if (vehicle->GetParkingSlot() && !vehicle->GetReservedRoom() && !vehicle->GetRoute()) names.push_back(name);
			sort(names.begin(), names.end());
			if (!names.empty()) victim = world.traffic->FindVehicleByName(names[0]);
			if (victim) {
				bool reserved = false;
				for (const string& name : buildingNames) {
					for (Room* room : world.map->GetBuildings().at(name)->GetRooms()) {
						const vector<ParkingSlot*>& slots = room->GetParkingSlots();
						for (size_t i = 0; i < slots.size() && !reserved; i++) {
							if (slots[i]->IsFree()) reserved = victim->ReserveSlot(room, static_cast<int>(i));
						}
						if (reserved) break;
					}
					if (reserved) break;
				}
			}
		}
		run.Check(victim != nullptr, "world has a parked vehicle to destroy");
		if (!victim) return;
		const string victimName = victim->GetName();
		ParkingSlot* parkedSlot = victim->GetParkingSlot();
		ParkingSlot* reservedSlot = victim->GetReservedSlot();
		run.Check(parkedSlot && parkedSlot->parkedVehicle == victim, "vehicle to destroy is parked in a slot");
		run.Check(reservedSlot && reservedSlot->reservedBy == victim, "vehicle to destroy holds a reservation on another slot");
		const size_t vehiclesBefore = world.traffic->GetVehicles().size();

		world.traffic->DestroyVehicle(victimName);

		// victim之后只当作一个地址来比较，不再解引用。
		run.Check(world.traffic->FindVehicleByName(victimName) == nullptr && world.traffic->GetVehicles().size() + 1 == vehiclesBefore, "destroyed vehicle is gone from the vehicle table");
		if (parkedSlot) run.Check(parkedSlot->parkedVehicle == nullptr && parkedSlot->IsFree(), "destroying a vehicle frees the slot it was parked in");
		if (reservedSlot) run.Check(reservedSlot->reservedBy == nullptr && reservedSlot->IsFree(), "destroying a vehicle releases the slot it had reserved");
		if (driver) run.Check(world.traffic->FindTrip(driver) == nullptr, "destroying a vehicle cancels its commute trip");
		bool tripLeft = false, taskLeft = false, assetLeft = false;
		for (const auto& [citizen, trip] : world.traffic->GetTrips()) if (trip.vehicle == victim) tripLeft = true;
		for (const Traffic::TaskTrip& task : world.traffic->GetTasks()) if (task.vehicle == victim) taskLeft = true;
		for (const VehicleAsset* asset : world.traffic->GetVehicleAssets()) if (asset->GetVehicle() == victim) assetLeft = true;
		run.Check(!tripLeft && !taskLeft, "no commute or task trip still points at the destroyed vehicle");
		run.Check(!assetLeft, "no vehicle asset still points at the destroyed vehicle");
	}
	// 房间里已经有同名物品时，第二件放不进去(不覆盖、不泄漏)，第一件原样留着。
	void CheckRoomAssetDuplicate(TestWorld& world) {
		TestRun& run = TestRun::Get();
		Room* room = nullptr;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			if (building && !building->GetRooms().empty()) { room = building->GetRooms()[0]; break; }
		}
		if (!room) return;
		const string name = "coretest duplicate asset";
		// 用mod创建的物品名字一定不同，造不出重名；借"内置物品"的构造函数(给名字就行，protected)造两件同名的。
		struct NamedAsset : Asset {
			explicit NamedAsset(const string& assetName) : Asset(AssetMobility::Object, assetName, "coretest") {}
		};
		Asset* first = new NamedAsset(name);
		Asset* second = new NamedAsset(name);
		const bool firstAdded = room->AddAsset(first);
		const bool secondAdded = room->AddAsset(second);
		auto held = room->GetAssets().find(name);
		run.Check(firstAdded && !secondAdded && held != room->GetAssets().end() && held->second == first,
			"a room rejects a second asset with the same name and keeps the first");
		delete second;                      // 没放进去，还是我们的
		delete room->RemoveAsset(name);     // 第一件拿回来销毁，不留在世界里
	}

	// 房间mod在自己房间里放的物品(RoomMod::PlaceAsset)：新开局时Core按清单建好、放进Room::assets、带地面摆位。
	//   - 床已经迁成AssetMod的Fixture：有脚本、名字全局唯一、落下后restOnBottom=false。
	//   - 仓库里的汉堡：每个仓库10个各自独立的(物品mod启用时)。
	//   - 床改成固定物品之后不再出现在家具列表里(不会画两遍)。
	void CheckPlacedAssets(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const bool burgerEnabled = Registry::Get().GetAssetFactory().CheckRegistered("asset_burger");
		size_t fixtures = 0, beds = 0, placed = 0, warehouses = 0;
		size_t badFixtures = 0, badNames = 0, badWarehouses = 0, bedsAsFurniture = 0, withoutGround = 0;
		unordered_set<string> names;
		Asset* sampleFixture = nullptr;
		string firstBad;
		for (const auto& [buildingName, building] : world.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (!room) continue;
				size_t burgersHere = 0;
				bool bedHere = false;
				for (const auto& [assetName, asset] : room->GetAssets()) {
					if (!names.insert(assetName).second) { badNames++; if (firstBad.empty()) firstBad = "duplicate name " + assetName; }
					const AssetGround& ground = asset->GetGround();
					if (ground.x == 0.f && ground.y == 0.f) withoutGround++;
					if (asset->IsFixture()) {
						fixtures++;
						if (asset->GetType().rfind("asset_bed_", 0) == 0) { beds++; bedHere = true; }
						if (!sampleFixture) sampleFixture = asset;
						const bool ok = asset->IsValid() && asset->GetMobility() == AssetMobility::Fixture && asset->IsTwoHanded() &&
							!asset->GetAssetPath().empty() && asset->GetScript() != nullptr && !ground.restOnBottom &&
							assetName == asset->GetName();
						if (!ok) { badFixtures++; if (firstBad.empty()) firstBad = "fixture " + assetName; }
					}
					else {
						placed++;
						if (asset->GetType() == "asset_burger" && asset->GetCount() == 1 && ground.restOnBottom) burgersHere++;
					}
				}
				if (bedHere) {
					for (const DecorationInstance& item : room->GetFurniture()) {
						if (item.assetPath.find("/Bed_") != string::npos) bedsAsFurniture++;
					}
				}
				if (room->GetType() == "room_warehouse") {
					warehouses++;
					if (burgersHere != (burgerEnabled ? 10u : 0u)) { badWarehouses++; if (firstBad.empty()) firstBad = "warehouse " + room->GetAddress() + " has " + to_string(burgersHere) + " burgers"; }
				}
			}
		}
		run.Metric("room fixtures", static_cast<double>(fixtures), "");
		run.Metric("room fixtures of type bed", static_cast<double>(beds), "");
		run.Metric("room placed assets", static_cast<double>(placed), "");
		run.Metric("warehouse rooms", static_cast<double>(warehouses), "");
		run.Check(badNames == 0, "every asset placed in a room has a globally unique name", firstBad);
		run.Check(badFixtures == 0, "room fixtures are valid AssetMod fixtures with a mesh and the bed script", firstBad);
		run.Check(withoutGround == 0, "every asset placed in a room has a ground placement", to_string(withoutGround));
		run.Check(badWarehouses == 0, burgerEnabled ? "every warehouse room holds 10 separate burgers" : "warehouses hold no burgers when the burger mod is disabled", firstBad);
		run.Check(bedsAsFurniture == 0, "a bed placed as a fixture is not also listed as furniture", to_string(bedsAsFurniture));
		if (beds == 0) run.Note("no bed fixture in this seed's world (small map without residences?), fixture rules only partly exercised");
		if (!sampleFixture) return;

		// Fixture是普通AssetMod类别：可以进容器；每件单独存，不靠旧的无mod描述。
		run.Check(sampleFixture->IsFixture() && sampleFixture->GetCount() == 1, "a scene fixture is a normal single AssetMod instance");
		run.Metric("scene fixture two-handed", sampleFixture->IsTwoHanded() ? 1.0 : 0.0, "");
	}

	// 双手物品在leftHand/rightHand里是同一个指针：取走要一起清，计数/路径不能算两份。
	void CheckTwoHandedAssetRules() {
		TestRun& run = TestRun::Get();
		AssetFactory& factory = Registry::Get().GetAssetFactory();
		if (!factory.CheckRegistered("asset_bed_single_a") || !factory.CheckRegistered("asset_book")) {
			run.Note("bed fixture or book asset mod is disabled; two-handed hand rules not exercised");
			return;
		}
		Player handPlayer;
		handPlayer.Init();
		Asset* bed = handPlayer.CreateAsset("asset_bed_single_a");
		Asset* book = handPlayer.CreateAsset("asset_book");
		if (!bed || !book) {
			run.Check(false, "two-handed test assets could be created", "");
			if (bed) handPlayer.DestroyAsset(bed);
			if (book) handPlayer.DestroyAsset(book);
			return;
		}
		run.Check(bed->IsFixture() && bed->IsTwoHanded(), "bed fixture is a two-handed AssetMod item", "");
		run.Check(!bed->IsHangable(), "the bed fixture is not wall-hangable by default", "");
		const string bedName = bed->GetName();
		const string bedDisplay = bed->GetDisplayName();
		run.Check(!bedDisplay.empty() && bedDisplay == "单人床" && bed->GetDisplayName() == bedDisplay && bed->GetName() == bedName,
			"asking a bed fixture for its display name repeatedly does not advance its instance counter", "");
		run.Check(handPlayer.AddByPath("right", book) && handPlayer.GetRightHand() == book && !handPlayer.GetLeftHand(),
			"a single-handed item occupies only the requested right hand", "");
		run.Check(handPlayer.GetFreeHandCount() == 1 && !handPlayer.CanStoreInHand(bed) && !handPlayer.AddByPath("left", bed),
			"a two-handed item requires both hands empty", "");
		run.Check(handPlayer.RemoveByPath("right") == book && !handPlayer.GetRightHand(), "removing a single-handed item clears one slot", "");
		run.Check(handPlayer.AddByPath("right", bed) && handPlayer.GetLeftHand() == bed && handPlayer.GetRightHand() == bed,
			"putting a two-handed item in hand writes the same Asset pointer to both hand slots", "");
		run.Check(handPlayer.GetByPath("left") == bed && handPlayer.GetByPath("right") == bed,
			"both hand paths resolve a two-handed item", "");
		run.Check(handPlayer.CountOwned(bed->GetType()) == bed->GetCount() && handPlayer.GetFreeHandCount() == 0,
			"a two-handed item counts once and leaves no free hand", "");
		run.Check(handPlayer.RemoveByPath("left") == bed && !handPlayer.GetLeftHand() && !handPlayer.GetRightHand(),
			"removing a two-handed item by the left path clears both slots", "");
		run.Check(handPlayer.AddByPath("left", bed) && handPlayer.GetLeftHand() == bed && handPlayer.GetRightHand() == bed,
			"a two-handed item can be put into the left hand path and occupies both", "");
		run.Check(handPlayer.RemoveByPath("right") == bed && !handPlayer.GetLeftHand() && !handPlayer.GetRightHand(),
			"removing a two-handed item by the right path clears both slots", "");
		handPlayer.DestroyAsset(book);
		handPlayer.DestroyAsset(bed);
	}

	// 加载界面预热用的Asset::CollectRegisteredMeshes：每个启用的物品mod都列出来，汉堡带网格。
	void CheckRegisteredMeshes() {
		TestRun& run = TestRun::Get();
		AssetFactory& factory = Registry::Get().GetAssetFactory();
		size_t enabled = 0;
		for (const string& id : factory.GetRegisteredIds()) if (factory.CheckRegistered(id)) enabled++;
		const vector<Asset::RegisteredMesh> meshes = Asset::CollectRegisteredMeshes(factory);
		bool burgerHasMesh = false;
		for (const Asset::RegisteredMesh& mesh : meshes) if (mesh.id == "asset_burger") burgerHasMesh = !mesh.assetPath.empty();
		run.Metric("registered asset meshes", static_cast<double>(meshes.size()), "");
		run.Check(meshes.size() == enabled, "CollectRegisteredMeshes lists every enabled asset mod", to_string(meshes.size()) + " of " + to_string(enabled));
		if (factory.CheckRegistered("asset_burger")) run.Check(burgerHasMesh, "the burger asset mod reports its mesh path", "");
	}

	// 死亡复活点(Map::PickJunctionRespawn)：有路口时总能挑到，且挑到的一定是某个路口的行人锚点坐标。
	// 顺带验player_decease/player_revive事件：name留空=不限，填了只匹配同名，local字段读得到。
	void CheckJunctionRespawn(TestWorld& world) {
		TestRun& run = TestRun::Get();
		vector<const Node*> anchors;
		for (const RoadJunction* junction : world.map->GetJunctions()) {
			if (!junction) continue;
			for (const RoadJunctionApproach& approach : junction->GetApproaches()) {
				for (const Node* anchor : approach.pedestrianSide) if (anchor) anchors.push_back(anchor);
			}
		}
		float x = 0.f, y = 0.f, z = 0.f;
		const bool picked = world.map->PickJunctionRespawn(x, y, z);
		run.Check(picked == !anchors.empty(), "PickJunctionRespawn succeeds exactly when some junction has a pedestrian anchor",
			to_string(anchors.size()) + " anchors");
		if (picked) {
			size_t misses = 0;
			for (int i = 0; i < 20; i++) {
				if (!world.map->PickJunctionRespawn(x, y, z)) { misses++; continue; }
				bool onAnchor = false;
				for (const Node* anchor : anchors) {
					if (anchor->GetX() == x && anchor->GetY() == y && anchor->GetZ() == z) { onAnchor = true; break; }
				}
				if (!onAnchor) misses++;
			}
			run.Check(misses == 0, "every respawn point is a junction pedestrian anchor", to_string(misses) + " of 20 off-anchor");
		}

		ScriptContext context;
		PlayerDeceaseEvent decease("someone", "killer", "pistol", "head", "here");
		PlayerDeceaseEvent anyDecease;
		PlayerDeceaseEvent namedDecease("\"someone\"");
		PlayerDeceaseEvent otherDecease("\"nobody\"");
		run.Check(anyDecease.Match(&decease, context) && namedDecease.Match(&decease, context) && !otherDecease.Match(&decease, context),
			"player_decease matches any name when empty and only the same name otherwise", "");
		string killer;
		decease.GetLocalValue("killer", [&](const ValueType& value) { killer = ToString(value); });
		run.Check(killer == "killer", "player_decease exposes $$local.killer", killer);
		PlayerReviveEvent revive("someone", "street");
		PlayerReviveEvent anyRevive;
		string location;
		revive.GetLocalValue("location", [&](const ValueType& value) { location = ToString(value); });
		run.Check(anyRevive.Match(&revive, context) && location == "street", "player_revive matches and exposes $$local.location", location);
	}

	// 红绿灯分组(JunctionTraffic::BuildFromMap)：多于两条路的路口都有信号表、其余没有；每条有驶入车道的路恰好在一组里，
	// 只出不进的路不分组；每组1~2条、单独一组的最多一个且只在路数为奇数时出现；全路口最接近180°的那两条一定配成一对(贪心第一步)。
	// 激活前当作没有灯，激活后正好有一组是绿灯；横道只在横穿的那条路不是绿灯时放行人。
	void CheckSignalGroups(TestWorld& world) {
		TestRun& run = TestRun::Get();
		JunctionTraffic traffic;
		traffic.BuildFromMap(*world.map);
		const float pi = 3.14159265f;
		auto deviation = [pi](float a, float b) {
			float d = std::fabs(std::remainder(a - b, 2.f * pi));
			return pi - d;
		};
		size_t signalJunctions = 0, crosswalkChecks = 0, crosswalkCollisions = 0, bad = 0;
		string firstBad, firstCollision;
		auto fail = [&](const string& why) { bad++; if (firstBad.empty()) firstBad = why; };
		for (const RoadJunction* junction : world.map->GetJunctions()) {
			if (!junction || !junction->GetNode()) continue;
			const int id = junction->GetNode()->GetId();
			const auto& approaches = junction->GetApproaches();
			const string where = "junction " + to_string(id);
			if (approaches.size() <= 2 || !junction->GetNode()->HasSignal()) {
				if (traffic.HasSignal(id)) fail(where + (approaches.size() <= 2 ? " has a signal with only " + to_string(approaches.size()) + " roads" : " has a signal although the roadnet switched it off"));
				continue;
			}
			const vector<int>* groups = traffic.GetSignalGroups(id);
			if (!groups || groups->size() != approaches.size()) { fail(where + " has no signal table"); continue; }
			signalJunctions++;
			vector<int> inbound;
			map<int, vector<int>> members;
			for (size_t i = 0; i < approaches.size(); i++) {
				const bool hasInbound = !approaches[i].vehicleInbound.empty();
				const int g = (*groups)[i];
				if (hasInbound != (g >= 0)) fail(where + " approach " + to_string(i) + (hasInbound ? " has no group" : " is outbound-only but grouped"));
				if (hasInbound) inbound.push_back(static_cast<int>(i));
				if (g >= 0) members[g].push_back(static_cast<int>(i));
			}
			size_t singles = 0;
			for (const auto& [g, list] : members) {
				if (list.empty() || list.size() > 2) fail(where + " group " + to_string(g) + " has " + to_string(list.size()) + " roads");
				if (list.size() == 1) singles++;
			}
			if (singles != inbound.size() % 2) fail(where + " has " + to_string(singles) + " single-road groups for " + to_string(inbound.size()) + " inbound roads");
			if (inbound.size() >= 2) {
				float best = 1e9f;
				int bestA = -1, bestB = -1;
				for (size_t a = 0; a < inbound.size(); a++) for (size_t b = a + 1; b < inbound.size(); b++) {
					float dev = deviation(approaches[inbound[a]].angle, approaches[inbound[b]].angle);
					if (dev < best - 1e-5f) { best = dev; bestA = inbound[a]; bestB = inbound[b]; }
				}
				if ((*groups)[bestA] != (*groups)[bestB]) {
					// 并列最直的情况允许任选其一：只要bestA的搭档同样直就行
					bool tie = false;
					for (int other : members[(*groups)[bestA]]) {
						if (other != bestA && deviation(approaches[bestA].angle, approaches[other].angle) <= best + 1e-4f) tie = true;
					}
					for (int other : members[(*groups)[bestB]]) {
						if (other != bestB && deviation(approaches[bestB].angle, approaches[other].angle) <= best + 1e-4f) tie = true;
					}
					if (!tie) fail(where + " does not pair its straightest two roads " + to_string(bestA) + "," + to_string(bestB));
				}
			}
			if (!inbound.empty()) {
				if (traffic.GetSignal(id, inbound[0], 1.0) != JunctionTraffic::Signal::None) fail(where + " shows a light before activation");
				traffic.SetSignalActive(id, true, 0.0);
				size_t green = 0;
				for (int i : inbound) if (traffic.GetSignal(id, i, 1.0) == JunctionTraffic::Signal::Green) green++;
				const size_t firstGroupSize = members.empty() ? 0 : members.begin()->second.size();
				if (green == 0 || green != firstGroupSize) fail(where + " has " + to_string(green) + " green roads right after activation");
				// 行人横道跟着横穿的那条路的灯：那条路绿灯时不放，红灯(或那条路不分组)时放。
				for (size_t i = 0; i < approaches.size(); i++) {
					const Node* p0 = approaches[i].pedestrianSide[0];
					const Node* p1 = approaches[i].pedestrianSide[1];
					if (!p0 || !p1) continue;
					const Connection* crosswalk = traffic.FindCrosswalk(p0->GetX(), p0->GetY(), p1->GetX(), p1->GetY());
					if (!crosswalk) continue;
					// FindCrosswalk按位置找：别的路口如果有一条两端恰好在同一位置的横道，会先找到那条。只检查本路口这条。
					const bool same = (crosswalk->GetStart().GetId() == p0->GetId() && crosswalk->GetEnd().GetId() == p1->GetId())
						|| (crosswalk->GetStart().GetId() == p1->GetId() && crosswalk->GetEnd().GetId() == p0->GetId());
					if (!same) {
						crosswalkCollisions++;
						string owner = "?";
						for (const RoadJunction* other : world.map->GetJunctions()) {
							if (!other || !other->GetNode()) continue;
							for (const RoadJunctionApproach& a : other->GetApproaches()) {
								if (a.pedestrianSide[0] && a.pedestrianSide[0]->GetId() == crosswalk->GetStart().GetId()) owner = to_string(other->GetNode()->GetId())
									+ "@(" + to_string(other->GetNode()->GetX()) + "," + to_string(other->GetNode()->GetY()) + ")";
								if (a.pedestrianSide[1] && a.pedestrianSide[1]->GetId() == crosswalk->GetStart().GetId()) owner = to_string(other->GetNode()->GetId())
									+ "@(" + to_string(other->GetNode()->GetX()) + "," + to_string(other->GetNode()->GetY()) + ")";
							}
						}
						if (firstCollision.empty()) firstCollision = where + "@(" + to_string(junction->GetNode()->GetX()) + "," + to_string(junction->GetNode()->GetY())
							+ ") road " + to_string(i) + " crosswalk position also matches junction " + owner;
						continue;
					}
					crosswalkChecks++;
					const JunctionTraffic::Signal signal = traffic.GetSignal(id, static_cast<int>(i), 1.0);
					const bool expected = signal != JunctionTraffic::Signal::Green && signal != JunctionTraffic::Signal::Yellow;
					const int64_t ped = JunctionTraffic::MakeEntity(JunctionTraffic::EntityKind::Pedestrian, static_cast<int>(crosswalkChecks));
					const bool granted = traffic.Request(crosswalk, ped, 1.0, 0.f, 1e9f);
					if (granted != expected) {
						fail(where + " crosswalk over road " + to_string(i) + (expected ? " refused on red" : " granted on green"));
					}
					// 查询接口(UE路口性能场景数过马路的人用)：横道属于这个路口；放行后持有者里有这个行人，Leave后没有。
					auto holdsPed = [&](const JunctionTraffic& t) {
						for (const auto& item : t.GetCrosswalkHolders(id, 1.0)) {
							if (item.connection == crosswalk && find(item.pedestrians.begin(), item.pedestrians.end(), ped) != item.pedestrians.end()) return true;
						}
						return false;
					};
					if (traffic.GetJunctionId(crosswalk) != id) fail(where + " crosswalk reports junction " + to_string(traffic.GetJunctionId(crosswalk)));
					if (granted && !holdsPed(traffic)) fail(where + " granted pedestrian missing from GetCrosswalkHolders");
					traffic.Leave(crosswalk, ped);
					if (holdsPed(traffic)) fail(where + " pedestrian still listed by GetCrosswalkHolders after Leave");
				}
				traffic.SetSignalActive(id, false, 2.0);
			}
		}
		run.Metric("signal junctions", static_cast<double>(signalJunctions), "");
		run.Metric("signal crosswalks", static_cast<double>(crosswalkChecks), "");
		run.Metric("crosswalk position collisions", static_cast<double>(crosswalkCollisions), "");
		if (!firstCollision.empty()) run.Note(firstCollision);
		if (signalJunctions > 0 && crosswalkChecks == 0) fail("no crosswalk found at any signal junction");
		run.Check(bad == 0, "junctions with more than two roads get signal groups that pair the straightest roads and cover every inbound road", firstBad);
		// 路网可以关掉个别路口的红绿灯(Intersection::SetSignal(false)，编辑器里的"红绿灯"复选框)：关掉的路口没有信号表、激活也没有灯，其它路口不受影响。
		for (const RoadJunction* junction : world.map->GetJunctions()) {
			if (!junction || !junction->GetNode() || junction->GetApproaches().size() <= 2 || !junction->GetNode()->HasSignal()) continue;
			Intersection* node = junction->GetNode();
			const int id = node->GetId();
			node->SetSignal(false);
			JunctionTraffic off;
			off.BuildFromMap(*world.map);
			off.SetSignalActive(id, true, 0.0);
			bool lit = false;
			for (size_t i = 0; i < junction->GetApproaches().size(); i++) if (off.GetSignal(id, static_cast<int>(i), 1.0) != JunctionTraffic::Signal::None) lit = true;
			size_t others = 0;
			for (const RoadJunction* other : world.map->GetJunctions()) if (other && other->GetNode() && other != junction && off.HasSignal(other->GetNode()->GetId())) others++;
			node->SetSignal(true);
			run.Check(!off.HasSignal(id) && !lit && others + 1 == signalJunctions, "a junction whose signal is switched off by the roadnet has no signal table; the others keep theirs",
				"junction " + to_string(id) + " hasSignal=" + to_string(off.HasSignal(id)) + " lit=" + to_string(lit) + " others=" + to_string(others) + "/" + to_string(signalJunctions));
			break;
		}
		if (signalJunctions == 0) run.Note("no junction with more than two roads in this seed's world, signal grouping not exercised");
	}

	// 销毁线路上的车(公交/火车/飞机)：线路不再认识它，之后交通照常能走一步(线路里不留它的指针)。必须在最后跑。
	void CheckDestroyLineVehicle(TestWorld& world) {
		TestRun& run = TestRun::Get();
		if (!world.traffic || !world.player) return;
		vector<string> names;
		for (const auto& [name, vehicle] : world.traffic->GetVehicles()) if (vehicle->GetRoute()) names.push_back(name);
		sort(names.begin(), names.end());
		run.Metric("line vehicles", static_cast<double>(names.size()), "");
		if (names.empty()) {
			run.Note("destroy-line-vehicle check: this world has no vehicle on a route, not exercised");
			return;
		}
		Vehicle* victim = world.traffic->FindVehicleByName(names[0]);
		Route* route = victim->GetRoute();
		run.Check(route->QueryVehicleState(victim, 60.0).valid, "the line vehicle is known to its route before it is destroyed");
		world.traffic->DestroyVehicle(names[0]);
		// victim之后只当作一个地址来比较，不再解引用。
		run.Check(!route->QueryVehicleState(victim, 60.0).valid, "a destroyed line vehicle is no longer on its route");
		Time next = *world.player->GetTime();
		next.AddSeconds(60);
		world.traffic->Tick(next);
		run.Check(world.traffic->FindVehicleByName(names[0]) == nullptr, "traffic keeps ticking after a line vehicle was destroyed");
	}
}

namespace {
	// 姓名全局唯一(name.md)：开局生成的全部市民(含死亡/离城的记录)没有重名。
	void CheckUniqueNames(TestWorld& world) {
		unordered_set<string> seen;
		size_t duplicates = 0;
		string example;
		for (const Citizen* citizen : world.populace->GetCitizens()) {
			if (!citizen) continue;
			if (!seen.insert(citizen->GetName()).second) {
				duplicates++;
				if (example.empty()) example = citizen->GetName();
			}
		}
		TestRun::Get().Check(duplicates == 0, "every citizen has a unique name", to_string(duplicates) + " duplicates, e.g. " + example);
	}
}

namespace {
	// 电梯(cabin.md/front.md)：每台电梯的轿厢和门口成对、互相关联、两个名字索引都能查回；Building::GetLevelAtZ是
	// GetFloorWorldZ的反查(两端夹住)；launch_elevator带floor时直接按层号发车、填门口名也认，不带floor时仍解析command文字。
	void CheckElevators(TestWorld& world) {
		TestRun& run = TestRun::Get();
		size_t elevators = 0, badPairs = 0, badLevels = 0;
		ElevatorCabin* sample = nullptr;
		ElevatorCabin* motionSample = nullptr;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			const vector<ElevatorCabin*>& cabins = building->GetElevatorCabins();
			const vector<ElevatorFront*>& fronts = building->GetElevatorFronts();
			if (cabins.size() != fronts.size()) { badPairs++; continue; }
			for (size_t k = 0; k < cabins.size(); k++) {
				elevators++;
				ElevatorCabin* cabin = cabins[k];
				ElevatorFront* front = fronts[k];
				if (!cabin || !front || cabin->GetFront() != front || front->GetCabin() != cabin ||
					cabin->GetInteractName() == front->GetInteractName() ||
					world.map->FindElevatorCabinByName(cabin->GetInteractName()) != cabin ||
					world.map->FindElevatorFrontByName(front->GetInteractName()) != front ||
					world.map->FindElevatorCabinByName(front->GetInteractName()) != nullptr ||
					front->GetMinLevel() != cabin->GetMinLevel() || front->GetMaxLevel() != cabin->GetMaxLevel()) {
					badPairs++;
				}
				if (!sample && cabin && cabin->GetMaxLevel() > cabin->GetMinLevel()) sample = cabin;
				if (!motionSample && cabin && cabin->GetMaxLevel() - cabin->GetMinLevel() >= 2) motionSample = cabin;
			}
			if (!cabins.empty()) {
				const int lowest = -building->GetBasementCount();
				const int highest = static_cast<int>(building->GetFloorHeights().size()) - building->GetBasementCount() - 1;
				for (int level = lowest; level <= highest; level++) {
					if (building->GetLevelAtZ(building->GetFloorWorldZ(level) + 0.01f) != level) badLevels++;
				}
				if (building->GetLevelAtZ(building->GetFloorWorldZ(lowest) - 100.f) != lowest) badLevels++;
				if (building->GetLevelAtZ(building->GetFloorWorldZ(highest) + 100.f) != highest) badLevels++;
			}
		}
		run.Metric("elevators", static_cast<double>(elevators), "");
		run.Check(badPairs == 0, "every elevator has a paired cabin and front, linked and indexed by their own names", to_string(badPairs) + " bad");
		run.Check(badLevels == 0, "Building::GetLevelAtZ inverts GetFloorWorldZ and clamps at both ends", to_string(badLevels) + " bad");
		if (!sample) { run.Note("no multi-floor elevator in this seed's world, launch_elevator not exercised"); return; }

		// 发车只改Core的行程状态(推进由UE做)，检查完用Arrive还原到原来那层。
		const int originalLevel = sample->GetCurrentLevel();
		const float originalZ = sample->GetCurrentZ();
		const int target = originalLevel == sample->GetMaxLevel() ? sample->GetMinLevel() : sample->GetMaxLevel();
		ScriptContext context;
		const string frontName = "\"" + sample->GetFront()->GetInteractName() + "\"";
		LaunchElevatorChange byFloor("", frontName, "", to_string(target));
		run.Check(world.map->ApplyChange(&byFloor, context) && sample->IsMoving() && sample->GetTargetLevel() == target,
			"launch_elevator with floor and a front name sends the paired cabin to that level");
		// Arrive把currentLevel设成targetLevel：先把目标拨回原层再到站，状态和开始前一致。
		auto restore = [&]() {
			sample->Launch(originalLevel);
			sample->Arrive(originalZ);
		};
		restore();
		// 没在动时Launch到当前层什么都不做，targetLevel仍是当前层，所以两种情况都能用targetLevel判断。
		LaunchElevatorChange byCommand("", "\"" + sample->GetInteractName() + "\"", "\"前往B1层\"", "");
		world.map->ApplyChange(&byCommand, context);
		run.Check(sample->GetTargetLevel() == clamp(-1, sample->GetMinLevel(), sample->GetMaxLevel()),
			"launch_elevator without floor still parses the command text (B1 = level -1, clamped)");
		restore();

		if (motionSample) {
			Building* building = motionSample->GetBuilding();
			const int low = motionSample->GetMinLevel(), high = motionSample->GetMaxLevel();
			const int savedLevel = motionSample->GetCurrentLevel();
			const float savedZ = motionSample->GetCurrentZ();
			motionSample->Launch(low);
			for (int i = 0; i < 100000 && motionSample->IsMoving(); i++) motionSample->Advance(1.0 / 60.0);
			run.Check(!motionSample->IsMoving() && motionSample->GetCurrentLevel() == low,
				"Core elevator advances and arrives without a UE Actor");
			motionSample->Launch(high);
			bool passedIntermediate = false, levelMatchesZ = false;
			for (int i = 0; i < 100000 && motionSample->IsMoving(); i++) {
				motionSample->Advance(1.0 / 60.0);
				const int level = motionSample->GetCurrentLevel();
				if (motionSample->IsMoving() && level > low && level < high) {
					passedIntermediate = true;
					levelMatchesZ = clamp(building->GetLevelAtZ(motionSample->GetCurrentZ()), low, high) == level;
					break;
				}
			}
			run.Check(passedIntermediate && levelMatchesZ,
				"Core elevator updates its current floor as soon as the car passes an intermediate floor");
			motionSample->Advance(3600.0);
			run.Check(!motionSample->IsMoving() && motionSample->GetCurrentLevel() == high &&
				fabsf(motionSample->GetCurrentZ() - building->GetFloorWorldZ(high)) < 1e-4f && motionSample->GetVelocity() == 0.f,
				"a long Core time step settles the elevator at its target instead of looping per 1/60 second");
			motionSample->Launch(low);
			motionSample->Advance(1.0 / 60.0);
			run.Check(motionSample->IsMoving() && motionSample->GetCurrentLevel() < high &&
				motionSample->GetCurrentLevel() == clamp(building->GetLevelAtZ(motionSample->GetCurrentZ()), low, high),
				"descending elevator also tracks the floor it is in");
			motionSample->Advance(3600.0);
			run.Check(!motionSample->IsMoving() && motionSample->GetCurrentLevel() == low,
				"descending Core elevator arrives at its target");
			motionSample->Launch(savedLevel);
			motionSample->Advance(3600.0);
			motionSample->Arrive(savedZ);
		}
		else {
			run.Note("no elevator spanning three or more floors, Core motion checks not exercised");
		}
	}
}

// 人行道让位：贴路站点和建筑的行人出入口前后各5米，那一侧人行道上没有树和路灯；站牌原点在停靠车道右侧、人行道的内侧边缘上。
void CheckRoadsides(TestWorld& world) {
	TestRun& run = TestRun::Get();
	constexpr float kHalfLength = 0.5f, kTolerance = 0.02f;
	// 从人行道内侧边缘(x,y)、朝向yaw(右手边是人行道)量，沿路+-5米、人行道宽度以内还剩几棵树/几盏灯。
	auto remaining = [&](float x, float y, float yaw, float width) {
		const float c = cosf(yaw), s = sinf(yaw);
		auto inside = [&](float px, float py) {
			const float dx = px - x, dy = py - y;
			const float along = dx * c + dy * s, right = -dx * s + dy * c;
			return fabsf(along) < kHalfLength - kTolerance && right > kTolerance && right < width - kTolerance;
		};
		int count = 0;
		for (const TreeInstance& tree : world.map->GetVegetation().GetTrees()) count += inside(tree.x, tree.y);
		for (const LampInstance& lamp : world.map->GetLamps().GetLamps()) count += inside(lamp.x, lamp.y);
		return count;
	};
	auto widthOf = [](const vector<float>& lanes) { float sum = 0.f; for (float w : lanes) sum += w; return sum; };

	int stations = 0, blockedStations = 0, misplaced = 0;
	for (const auto& [name, station] : world.traffic->GetStations()) {
		Road* road = station ? station->GetAttachedRoad() : nullptr;
		if (!road || station->GetStops().empty()) continue;
		const StationPort& stop = station->GetStops()[0];
		float x, y, z, yaw;
		world.map->GetSidewalkEdge(road, stop.x, stop.y, stop.dirX, stop.dirY, x, y, z, yaw);
		stations++;
		// 从车道中心往右到边缘：至少半条车道(中间有停车道时更多)，沿行驶方向没有偏移。
		const float right = -(x - stop.x) * stop.dirY + (y - stop.y) * stop.dirX;
		const float along = (x - stop.x) * stop.dirX + (y - stop.y) * stop.dirY;
		if (right < 0.1f || fabsf(along) > 0.1f || cosf(yaw) * stop.dirX + sinf(yaw) * stop.dirY < 0.99f) misplaced++;
		const float width = max(widthOf(road->GetPedestrianLanes(0)), widthOf(road->GetPedestrianLanes(1)));
		if (remaining(x, y, yaw, width) > 0) blockedStations++;
	}
	run.Metric("roadside.stations", stations, "");
	run.Check(misplaced == 0, "a roadside station's sign spot is right of its lane, at the inner edge of the sidewalk", to_string(misplaced) + " of " + to_string(stations));
	run.Check(blockedStations == 0, "no tree or lamp on the sidewalk within 5m of a roadside station", to_string(blockedStations) + " of " + to_string(stations));

	int entrances = 0, blockedEntrances = 0;
	auto checkEntrance = [&](Road* road, const Node* node) {
		if (!road || !node || road->IsPathRoad() || road->GetPedestrianLanes(0).empty() || road->GetPedestrianLanes(1).empty()) return;
		// 两侧人行道里离出入口近的那一侧。
		float x[2], y[2], z, yaw[2];
		world.map->GetSidewalkEdge(road, node->GetX(), node->GetY(), 1.f, 0.f, x[0], y[0], z, yaw[0]);
		world.map->GetSidewalkEdge(road, node->GetX(), node->GetY(), -cosf(yaw[0]), -sinf(yaw[0]), x[1], y[1], z, yaw[1]);
		const int side = hypotf(x[0] - node->GetX(), y[0] - node->GetY()) <= hypotf(x[1] - node->GetX(), y[1] - node->GetY()) ? 0 : 1;
		entrances++;
		if (remaining(x[side], y[side], yaw[side], widthOf(road->GetPedestrianLanes(0))) > 0) blockedEntrances++;
	};
	for (const auto& [name, building] : world.map->GetBuildings()) {
		if (!building) continue;
		for (const Node* node : building->GetOutsideNodes()) checkEntrance(building->GetBoundaryRoad(building->GetDirection()), node);
	}
	// 园区大门：接的是离门最近的那条边界路。
	int gates = 0;
	for (const auto& [name, zone] : world.map->GetZones()) {
		if (!zone) continue;
		for (const Node* node : zone->GetPedestrianAccessNodes()) {
			Road* nearest = nullptr;
			float best = 1e9f;
			for (int direction = 0; direction < 4; direction++) {
				Road* road = zone->GetBoundaryRoad(direction);
				if (!road) continue;
				float x, y, z, yaw;
				world.map->GetSidewalkEdge(road, node->GetX(), node->GetY(), 1.f, 0.f, x, y, z, yaw);
				const float distance = hypotf(x - node->GetX(), y - node->GetY());
				if (distance < best) { best = distance; nearest = road; }
			}
			if (nearest) gates++;
			checkEntrance(nearest, node);
		}
	}
	run.Metric("roadside.gates", gates, "");
	run.Metric("roadside.entrances", entrances, "");
	run.Check(blockedEntrances == 0, "no tree or lamp on the sidewalk within 5m of a pedestrian entrance (buildings and zone gates)", to_string(blockedEntrances) + " of " + to_string(entrances));
}

void CheckSharedGeometry() {
	TestRun& run = TestRun::Get();
	run.Check(MapGeometry::FitTileCount(0.75f, 1.f) == 1 &&
		MapGeometry::FitTileCount(1.f, 1.f) == 1 &&
		MapGeometry::FitTileCount(1.5f, 1.f) == 2 &&
		MapGeometry::FitTileCount(3.f, 1.f) == 3 &&
		MapGeometry::FitTileCount(0.749f, 1.f) == 0 &&
		MapGeometry::FitTileCount(0.f, 1.f) == 0 && MapGeometry::FitTileCount(3.f, 0.f) == 0,
		"shared geometry: tile count uses the [0.75,1.5] rule and returns 0 for short/invalid ranges");
	const auto faces = MapGeometry::MakeWallFaces(10.f, 20.f, 4.f, 6.f);
	run.Check(faces[FACE_WEST].alongY && faces[FACE_WEST].horizSpan == 6.f &&
		faces[FACE_SOUTH].normalYaw == MapGeometry::FaceNormalYaw(FACE_SOUTH) &&
		MapGeometry::FaceYawDegrees(FACE_WEST) == 270.f &&
		MapGeometry::FaceYawDegrees(FACE_NORTH) == 0.f,
		"shared geometry: wall frames and directional yaw tables agree");
	const MapGeometry::WallOpening opening = MapGeometry::DecodeWallOpening({ 0.f, -0.5f, 0.f, 0.25f, 0.f, 0.5f, 0.f, 0.75f },
		faces[FACE_WEST], 2.f);
	run.Check(opening.x1 == -0.5f && opening.x2 == 0.5f && opening.y1 == 0.25f && opening.y2 == 0.75f,
		"shared geometry: opening ratios decode on the shared wall frame");
}

void WorldSuiteBody(TestWorld& world, const TestOptions& options) {
	(void)options;
	CheckSharedGeometry();
	const ValueType* adultAgeValue = world.story && world.story->GetSystemScript()
		? world.story->GetSystemScript()->FindValue("adult_age") : nullptr;
	TestRun::Get().Check(adultAgeValue && ToInt(*adultAgeValue) == kAdultAge,
		"the fixed Core adult age is exposed to scripts as system.adult_age");
	CheckUniqueNames(world);
	RecordMemory("world: before checks");
	CheckBuildings(world);
	CheckDaylight();
	CheckRoomLights(world);
	CheckElevators(world);
	CheckTerrainSampling(world);
	CheckPiers(world);
	CheckVehicleConnectivity(world);
	CheckStockedSlots(world);
	CheckVehicleEdgeGeometry(world);
	RecordMemory("world: after connectivity checks"); // 寻路校验会填满寻路缓存和线程局部缓冲，这里能看到它们的内存
	// 行道树/路灯总数(信息性，看roadnet mod有没有放；不同路网差异很大，不做通过条件)。
	TestRun::Get().Metric("trees", static_cast<double>(world.map->GetVegetation().GetTrees().size()), "");
	TestRun::Get().Metric("lamps", static_cast<double>(world.map->GetLamps().GetLamps().size()), "");
	CheckRoadsides(world);
	CheckCurvedLaneEdges(world);
	CheckRouteLegGeometry(world);
	CheckPedestrianConnectivity(world);
	CheckPopulaceAndSociety(world);
	CheckRoomAssetDuplicate(world);
	CheckPlacedAssets(world);
	CheckTwoHandedAssetRules();
	CheckRegisteredMeshes();
	CheckSignalGroups(world);
	CheckJunctionRespawn(world);
	CheckClockRemainder(world);
	// Core的脚本执行器/稳定键索引也由世界测试覆盖：所有持有者设的键都能直接查回同一个Script，
	// 计时器到期走Core运行时后确实从Story里取走。
	struct QuietScriptHost final : ScriptHost {
		void ShowDialog(const Dialog*, const ScriptContext&, bool) override {}
		void ApplyEffectChange(const Change*, const ScriptContext&) override {}
	};
	{
		WorldDomains domains;
		domains.map = world.map; domains.populace = world.populace; domains.society = world.society;
		domains.industry = world.industry; domains.traffic = world.traffic; domains.story = world.story;
		domains.player = world.player; domains.polit = world.polit;
		QuietScriptHost host;
		ScriptRuntime runtime(domains, host);
		const auto scripts = ScriptSaveCodec::CollectScripts(world.map, world.populace, world.society,
			world.traffic, world.story, world.player);
		int missingKeys = 0;
		for (const auto& [key, script] : scripts) if (Script::FindByStableKey(key) != script) missingKeys++;
		TestRun::Get().Check(missingKeys == 0, "script stable-key index finds every saved script", to_string(missingKeys));
		world.story->CreateRealTimer("coretest_runtime_timer", 0.0, "test:missing-owner");
		runtime.FireExpiredTimers(0.0);
		bool stillThere = false;
		for (const StoryTimer& timer : world.story->GetTimers()) if (timer.name == "coretest_runtime_timer") stillThere = true;
		TestRun::Get().Check(!stillThere, "script runtime fires and removes an expired real timer even without an owner",
			stillThere ? "still present" : "removed");
		// for_range的局部变量走独立的LocalScope链：嵌套循环能看到外层变量，没命中时回落到真实事件字段。
		{
			Script loopScript(&Registry::Get().GetScriptFactory(), "");
			loopScript.SetValue("user.range_sum", ValueType(0));
			vector<const Change*> inner{
				new SetValueChange("self.user.range_sum", "$$self.user.range_sum + $$local.i * 10 + $$local.j"),
				new SetValueChange("self.user.range_event", "$$local.name"),
			};
			vector<const Change*> outer{ new ForRangeChange("j", "1", "2", "1", move(inner)) };
			ForRangeChange ranges("i", "1", "2", "1", move(outer));
			ScriptContext loopContext;
			loopContext.self = &loopScript;
			loopContext.global = world.story->GetGlobalScript();
			TimeUpEvent outerEvent("outer-local");
			loopContext.local = &outerEvent;
			runtime.ApplyChange(&ranges, loopContext);
			const ValueType* sum = loopScript.FindValue("user.range_sum");
			const ValueType* eventName = loopScript.FindValue("user.range_event");
			TestRun::Get().Check(sum && ToInt(*sum) == 66 && eventName && ToString(*eventName) == "outer-local" &&
				loopContext.localScope == nullptr,
				"for_range local scopes nest and fall back to runtime event fields",
				string("sum=") + (sum ? to_string(ToInt(*sum)) : "<missing>") + ", event=" + (eventName ? ToString(*eventName) : "<missing>"));
		}
		// Core默认同步npc_navigate：不需要UE寻路线程/Actor，直接算路写BeginWalk；推进时间后到点回到目的地房间。
		Citizen* walker = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (!citizen || !citizen->IsActive() || citizen->IsWalking() || !citizen->GetCurrentRoom()) continue;
			if (!citizen->GetCurrentRoom()->GetNavigationNode()) continue;
			walker = citizen;
			break;
		}
		Room* destination = nullptr;
		if (walker) {
			for (const auto& [buildingName, building] : world.map->GetBuildings()) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (room && room != walker->GetCurrentRoom() && room->GetNavigationNode()) { destination = room; break; }
				}
				if (destination) break;
			}
		}
		if (walker && destination) {
			NPCNavigateChange navigate(walker->GetName(), destination->GetAddress());
			ScriptContext navigateContext;
			runtime.ApplyChange(&navigate, navigateContext);
			TestRun::Get().Check(walker->IsWalking(), "Core default npc_navigate starts a synchronous walk without UE");
			if (walker->IsWalking()) {
				runtime.AdvanceWalks(1e9);
				TestRun::Get().Check(!walker->IsWalking() && walker->GetCurrentRoom() == destination,
					"Core AdvanceWalks completes the walk and updates the citizen room");
			}
		}
	}
	CheckDestroyVehicle(world); // 会销毁一辆车，必须最后跑
	CheckDestroyLineVehicle(world);
}

void RunWorldSuite(const TestOptions& options) {
	TestRun::Get().Begin("world", 0, options.selfCommand + " --suite world");
	RunSuiteInChildren(options, "world", options.EffectiveMapSize());
}
