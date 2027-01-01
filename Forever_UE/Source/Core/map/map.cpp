#include "map.h"

#include "common/error.h"

#include "common/random.h"
#include "common/utility.h"
#include "map/polygon.h"
#include "story/change.h"
#include "story/script_factory.h"

#include "common/config.h"
#include "common/registry.h"
#include "map/room.h"
#include "player/asset.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "populace/household.h"
#include "populace/experience.h"
#include "society/job.h"
#include "story/script.h"

#include <algorithm>
#include <memory>
#include <cmath>
#include <cfloat>
#include <cstdint>
#include <limits>
#include <map>
#include <queue>
#include <sstream>
#include <unordered_set>
#include "common/json.h"
#include "map/component.h"
#include "map/door.h"
#include "common/save.h"
#include <unordered_map>
#include "common/implement.h"
#include "map/zone.h"
#include "map/building.h"
#include "traffic/route.h"
#include <vector>


using namespace std;

namespace {
	// 高度比较的容差：只防float32/序列化的舍入误差(高度<=约50时ulp<=4e-6，.roadnet保留6位小数)，不是容差。
	// 编辑器(Tools/MapEditor的HEIGHT_EPS)用同一个值。
	constexpr float kHeightEps = 1e-5f;

	// 室外起点接入车道时，车道方向与车头夹角180度折合的额外距离（地图单位，1.5=15m）。
	constexpr float kHeadingPenaltyMapUnits = 1.5f;
	constexpr int kEntryRoadCandidates = 2; // 入线时只比较最近的几条有车道的路（每条两个方向，最多 2x 次寻路）

	// 从道路中轴线到lanes[index]车道中心的偏移距离(lanes按从内到外排列，index0=最内侧)，
	// 和roadnet.cpp里的同名私有helper逻辑一致(两处都是很小的独立算法，没有共享的必要)。
	float LaneCenterOffset(const vector<float>& lanes, int index) {
		float offset = 0.f;
		for (int i = 0; i < index && i < static_cast<int>(lanes.size()); i++) {
			offset += lanes[i];
		}
		if (index < static_cast<int>(lanes.size())) {
			offset += lanes[index] * 0.5f;
		}
		return offset;
	}

	// 和roadnet.cpp里的同名私有helper逻辑一致，这里独立一份。
	float SumWidths(const vector<float>& lanes) {
		float sum = 0.f;
		for (float w : lanes) sum += w;
		return sum;
	}

	void RemoveGraphEdgeOneWay(NavGraph& graph, int fromId, int toId) {
		graph.RemoveEdges(fromId, toId);
	}

		// Assign()通过PlacementEmitFunc回调交回占位请求：函数体编译在Core这一侧，push_back用Core自己的分配器(跨DLL安全)。
	void EmitPlacementRequest(void* context, const LotPlacementRequest& request) {
		static_cast<vector<LotPlacementRequest>*>(context)->push_back(request);
	}
}

Map::Map(int width, int height) :
	width(width),
	height(height),
	elements(static_cast<size_t>(width)* height),
	terrainFactory(Registry::Get().GetTerrainFactory()),
	roadnetFactory(Registry::Get().GetRoadnetFactory()),
	zoneFactory(Registry::Get().GetZoneFactory()),
	greenFactory(Registry::Get().GetGreenFactory()),
	buildingFactory(Registry::Get().GetBuildingFactory()),
	roomFactory(Registry::Get().GetRoomFactory()),
	componentFactory(Registry::Get().GetComponentFactory()),
	scriptFactory(Registry::Get().GetScriptFactory()),
	terrainAppearances() {
}

Map::~Map() {
	unordered_set<Connection*> uniqueEdges;
	for (auto& [id, edges] : vehicleNavGraph) {
		for (auto& [toId, edge] : edges) uniqueEdges.insert(edge);
	}
	for (auto& [id, edges] : pedestrianNavGraph) {
		for (auto& [toId, edge] : edges) uniqueEdges.insert(edge);
	}
	for (Connection* edge : uniqueEdges) delete edge;

	for (Node* n : navAnchorNodes) delete n;
	for (RoadJunction* j : junctions) delete j;
	delete roadnet;

	for (EstateAsset* asset : estateAssets) delete asset;
	for (auto& [name, z] : zones) delete z;
	for (Green* g : greens) delete g;
	for (auto& [name, b] : buildings) delete b;
	for (Lot* lot : orphanLots) delete lot;
}

void Map::InitTerrains() {
	CORE_RANDOM_SCOPE("core.map");
	// 新世界从这里开始生成：节点id计数器是进程级的static，不复位的话同一进程里第二局的节点id会接着上一局往后编，
	// 同一个种子生成的世界就和第一局不一样了(CoreTest的unload套件查这一条)。读档不走这里，计数器由存档恢复。
	Node::SetCount(0);
	// 这两个回调会传进Basic等mod DLL：std::string一律按引用传，由各自模块自己拷贝——按值返回/传参时
	// 一边分配一边释放，mod的CRT堆和Forever模块(UE的FMemory)不是同一个，超过短字符串长度(15字符)的
	// 地形名就会在释放时崩溃。
	auto getTerrain = [this](int x, int y) -> const string& { return this->GetTerrainRef(x, y); };
	auto setTerrain = [this](int x, int y, const string& terrain) -> bool {
		return this->SetTerrain(x, y, terrain);
		};
	auto getHeight = [this](int x, int y) -> float {
		return this->GetHeight(x, y);
		};
	auto setHeight = [this](int x, int y, float height) -> bool {
		return this->SetHeight(x, y, height);
		};
	// 水面per-cell独立设置,不再跟着SetTerrain走一个全局共用值——每个mod自己决定哪些格子
	// 要水、水位多少，同一次DistributeTerrain调用里不同格子可以给不同水位(倾斜水面)。
	auto setWater = [this](int x, int y, bool hasWater, float h) -> bool {
		return this->SetWater(x, y, hasWater, h);
		};
	auto setFineHeights = [this](int x, int y, const float* data) -> bool {
		return this->SetFineHeights(x, y, data);
		};

	auto terrainIds = terrainFactory.GetRegisteredIds();
	// unique_ptr：地形mod抛异常时(SetupTexture/DistributeTerrain)已经建好的Terrain也要析构、把mod实例还给工厂，
	// 否则mod dll里还有存活实例，Registry::UnloadMods卸不掉它(CoreTest fault套件CheckExceptionFromModDll查这一条)。
	vector<unique_ptr<Terrain>> terrains;
	for (auto& id : terrainIds) {
		terrains.push_back(make_unique<Terrain>(&terrainFactory, id));
		terrains.back()->SetupTexture();
	}
	sort(terrains.begin(), terrains.end(), [](const unique_ptr<Terrain>& a, const unique_ptr<Terrain>& b) {
		return a->GetPriority() > b->GetPriority();
		});

	for (size_t i = 0; i < terrains.size(); i++) {
		terrains[i]->DistributeTerrain(width, height, getTerrain, setTerrain, getHeight, setHeight, setWater, setFineHeights);
	}
	terrains.clear();

	// 可建设标记：3x3范围(含自身)内所有element的高度(粗高度，有细化数组的话含细化高度)极差小于kHeightEps，
	// 高度本身可以不为0(抹平出来的半山腰/山顶平台)。不看地形类型(沙滩等也能建)，也不看水(水为了填满岸边会伸到
	// 地面以下，对建筑没有影响)；任一邻居越界(地图边缘)不标记。自然/程序化地形几乎不可能满足，只有抹平笔刷抹出来的区域才会。
	debugf(DebugLevel::Log, "Mark flat elements as construction.\n");
	for (Element& e : elements) e.construction = false;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			float lowest = FLT_MAX, highest = -FLT_MAX;
			bool inside = true;
			for (int dy = -1; dy <= 1 && inside; dy++) {
				for (int dx = -1; dx <= 1 && inside; dx++) {
					int nx = x + dx, ny = y + dy;
					if (nx < 0 || nx >= width || ny < 0 || ny >= height) { inside = false; break; }
					const Element& e = At(nx, ny);
					lowest = min(lowest, e.height); highest = max(highest, e.height);
					if (e.fineHeights) {
						for (float v : *e.fineHeights) { lowest = min(lowest, v); highest = max(highest, v); }
					}
				}
			}
			At(x, y).construction = inside && (highest - lowest) < kHeightEps;
		}
	}
}

void Map::InitRoadnet() {
	CORE_RANDOM_SCOPE("core.map");
	if (roadnet) {
		debugf(DebugLevel::Warning, "roadnet already exists (generated or restored from save), skip InitRoadnet.\n");
		return;
	}
	// 路网是单选concept：用配置里启用的那一个。一个都没启用、或者启用的那个没有dll提供，都没法生成地图，
	// 属于致命配置错误，直接抛异常(和Populace::InitNames同一个处理)。
	const string activeId = Config::GetUniqueConceptMod("Roadnets");
	if (activeId.empty()) {
		THROW_EXCEPTION(DataException, "No roadnet mod enabled.\n");
	}
	if (!roadnetFactory.CheckRegistered(activeId)) {
		THROW_EXCEPTION(DataException, "Roadnet mod '" + activeId + "' is enabled in the config but no loaded dll provides it.\n");
	}

	roadnet = new Roadnet(&roadnetFactory, activeId);

	auto getTerrain = [this](int x, int y) -> const string& { return this->GetTerrainRef(x, y); };
	// isConstruction只说"这一格是平的"(Element::construction，3x3范围内高度一致)，不管它在哪个高度；
	// 高度由getHeight给。只想在某个高度(比如z=0)上建的路网mod自己再判断。
	auto isConstruction = [this](int x, int y) -> bool { return this->IsConstruction(x, y); };
	auto getWater = [this](int x, int y) -> pair<bool, float> { return this->GetWater(x, y); };
	auto getHeight = [this](float x, float y) -> float { return this->SampleHeight(x, y); };
	roadnet->DistributeRoadnet(width, height, getTerrain, isConstruction, getWater, getHeight, Node::GetCount());
	roadnet->AllocateAddress();

	// 把mod通过RoadnetMod::AddHatch产出的地形挖洞标记(隧道口用)转发进Map::AddHatch，
	// 复用Terrain已有的挖洞渲染机制——AddHatch自己会按Quad的旋转AABB分发到重叠的Element。
	for (const TerrainHatch& hatch : roadnet->GetHatches()) {
		AddHatch(hatch);
	}

	// 地形贴合：路面高度已经由mod定好，把路面下和路边的地形高度烤到路面上。
	ApplyTerrainFits(roadnet->GetTerrainFits());

	// 桥墩：地形贴合之后选位(墩要不要放取决于桥面离地形多高)，障碍是路网里其它道路。
	roadnet->PlacePiers(this);

	// 按Intersection收集与之相连的Road，逐个建RoadJunction。
	unordered_map<int, vector<Road*>> roadsByIntersection;
	for (Road* road : roadnet->GetRoads()) {
		Node start = road->GetStart();
		Node end = road->GetEnd();
		roadsByIntersection[start.GetId()].push_back(road);
		if (end.GetId() != start.GetId()) {
			roadsByIntersection[end.GetId()].push_back(road);
		}
	}

	unordered_map<Road*, const RoadJunctionApproach*> startApproach, endApproach;
	for (Intersection* intersection : roadnet->GetIntersections()) {
		auto it = roadsByIntersection.find(intersection->GetId());
		if (it == roadsByIntersection.end()) continue;

		RoadJunction* junction = RoadJunction::Build(intersection, it->second, navAnchorNodes);
		junctions.push_back(junction);

		for (const RoadJunctionApproach& approach : junction->GetApproaches()) {
			if (approach.isStart) startApproach[approach.road] = &approach;
			else endApproach[approach.road] = &approach;
		}
	}

	// extern端点没有RoadJunction(externs不是Intersection，只是地图边缘的路网残端)，
	// 直接复用extern自己的Node当该端锚点——地图边缘不需要精确车道横向偏移几何。
	unordered_map<int, Node*> externById;
	for (Node* e : roadnet->GetExterns()) {
		externById[e->GetId()] = e;
	}

	// 还有一类端点既不是RoadJunction也不是extern：mod把一条路拆成多段独立Road时的中间分段点(比如隧道口前后
	// 坡段和平段的衔接点)。它们不是Intersection(走RoadJunction::Build会摆出强制水平的路口平面)，也不能像extern那样把所有车道
	// 收成一点(两侧车道配置一致，应按真实宽度摆开)，所以现算"直接经过"锚点，详见map.md"InitRoadnet"。
	// passthroughAnchorCache按(端点id,车行/行人,side,laneIndex)缓存，保证前后两段Road在分段点拿到同一个Node*；key用位运算压缩(节点id远小于2^47)。
	unordered_map<int64_t, Node*> passthroughAnchorCache;
	unordered_map<int, pair<Road*, bool>> passthroughFirstRoad; // 分段点id -> 第一个经过它的Road及它是不是在起点端，见resolveAnchor里的朝向处理
	auto makePassthroughKey = [](int nodeId, bool isVehicle, int side, int laneIndex) -> int64_t {
		return (static_cast<int64_t>(nodeId) << 16) | (isVehicle ? (1LL << 15) : 0)
			| (static_cast<int64_t>(side) << 8) | static_cast<int64_t>(laneIndex & 0xFF);
		};
	// 现算一个"直接经过"锚点：位置=端点坐标+沿该端切线的右手垂线方向(和RoadJunction::Build
	// 里makeAnchor同一套约定)按车道宽度偏移，setback=0(这类点没有喇叭口，不需要沿路收缩)。
	auto computePassthroughAnchor = [](Road* road, bool atStart, bool isVehicle, int side, int laneIndex) -> Node* {
		float tdx, tdy, tdz;
		road->GetTangent(atStart ? 0.f : 1.f, tdx, tdy, tdz);
		float tlen = sqrt(tdx * tdx + tdy * tdy);
		if (tlen < 1e-6f) tlen = 1.f;
			// 右手边是(-tdy,tdx)：本项目+Y=南，见ComputeLaneAnchorPosition实现处。
		float perp0X = -tdy / tlen, perp0Y = tdx / tlen;

		float side0Width = road->GetSideWidth(0), side1Width = road->GetSideWidth(1);
		float shift = (side0Width - side1Width) * 0.5f;

		float offsetDist;
		if (isVehicle) {
			const vector<float>& lanes = road->GetVehicleLanes(side);
			if (laneIndex < 0 || laneIndex >= static_cast<int>(lanes.size())) return nullptr;
			offsetDist = LaneCenterOffset(lanes, laneIndex);
		} else {
			if (road->GetPedestrianLanes(side).empty()) return nullptr;
			offsetDist = SumWidths(road->GetVehicleLanes(side)) + SumWidths(road->GetParkingLanes(side))
				+ LaneCenterOffset(road->GetPedestrianLanes(side), 0);
		}
		float sideSign = (side == 0) ? 1.f : -1.f;
		float signedOffset = offsetDist * sideSign - shift;

		Node endpoint = atStart ? road->GetStart() : road->GetEnd();
		float x = endpoint.GetX() + perp0X * signedOffset;
		float y = endpoint.GetY() + perp0Y * signedOffset;
		return new Node("roadnet", x, y, endpoint.GetZ());
		};

	// laneIndex只在isVehicle时有意义(每条车道各自的锚点)；行人固定用该侧唯一的锚点，
	// 忽略laneIndex(见RoadJunctionApproach::pedestrianSide注释，这次没有扩展成逐车道)。
	auto resolveAnchor = [&](Road* road, bool atStart, bool isVehicle, int side, int laneIndex) -> Node* {
		auto& approachMap = atStart ? startApproach : endApproach;
		auto it = approachMap.find(road);
		if (it != approachMap.end()) {
			const RoadJunctionApproach* ap = it->second;
			if (isVehicle) {
				const vector<Node*>& anchors = (side == 0)
					? (atStart ? ap->vehicleOutbound : ap->vehicleInbound)
					: (atStart ? ap->vehicleInbound : ap->vehicleOutbound);
				return (laneIndex >= 0 && laneIndex < static_cast<int>(anchors.size())) ? anchors[laneIndex] : nullptr;
			}
			return ap->pedestrianSide[side];
		}
		Node endpoint = atStart ? road->GetStart() : road->GetEnd();
		auto externIt = externById.find(endpoint.GetId());
		if (externIt != externById.end()) return externIt->second; // 地图边缘：没有真正分叉，
			// 所有车道退化成同一个点，见上面externById注释。

		// 同一个分段点上两段Road的朝向可能相反(隧道口按"地面->隧道"出路，出口侧那段和链方向相反，两段都以该点为终点或都以该点为起点)。
		// 朝向相反时side0/side1在物理上互换(都朝该点驶入的两条车道会共用同一个side的锚点变成汇点，反向车道共用另一个锚点变成源点，整条路单向不通)，
		// 所以后到的、与第一段朝向相反(同为起点或同为终点)的Road按物理车道翻转side取锚点；laneIndex从中线往外数，翻转后不变。
		int keySide = side;
		auto firstIt = passthroughFirstRoad.find(endpoint.GetId());
		if (firstIt == passthroughFirstRoad.end()) {
			passthroughFirstRoad[endpoint.GetId()] = { road, atStart };
		}
		else if (firstIt->second.first != road && firstIt->second.second == atStart) {
			keySide = 1 - side;
		}
		int64_t key = makePassthroughKey(endpoint.GetId(), isVehicle, keySide, isVehicle ? laneIndex : 0);
		auto cacheIt = passthroughAnchorCache.find(key);
		if (cacheIt != passthroughAnchorCache.end()) return cacheIt->second;
		Node* anchor = computePassthroughAnchor(road, atStart, isVehicle, side, laneIndex);
		if (!anchor) return nullptr;
		navAnchorNodes.push_back(anchor);
		passthroughAnchorCache[key] = anchor;
		return anchor;
		};

	// 每条Road的贯通线：车行边单向(按该side通行方向)，行人边双向；每条物理车道各有一条贯通线和各自的锚点
	// (车行逐车道，行人每侧共用一个锚点)，否则多条线共用端点会重叠，见roadnet.md"车道级导航锚点"。
	for (Road* road : roadnet->GetRoads()) {
		for (int cat = 0; cat < 2; cat++) { // 0=vehicle, 1=pedestrian
			bool isVehicle = (cat == 0);
			for (int side = 0; side < 2; side++) {
				const vector<float>& lanes = isVehicle ? road->GetVehicleLanes(side) : road->GetPedestrianLanes(side);
				if (lanes.empty()) continue;

				// side0沿Road Start->End方向通行(from=Start)，side1沿End->Start(from=End)。
				bool fromIsStart = (side == 0);
				int idx = cat * 2 + side;

				for (int laneIndex = 0; laneIndex < static_cast<int>(lanes.size()); laneIndex++) {
					Node* fromAnchor = resolveAnchor(road, fromIsStart, isVehicle, side, laneIndex);
					Node* toAnchor = resolveAnchor(road, !fromIsStart, isVehicle, side, laneIndex);
					if (!fromAnchor || !toAnchor) continue;

					// 沿t递增排的锚点链：低t端锚点 -> (曲线路的内部拆分点) -> 高t端锚点。直线路只有两端，和以前一样一整条。
					Node* ascLo = fromIsStart ? fromAnchor : toAnchor;
					Node* ascHi = fromIsStart ? toAnchor : fromAnchor;
					vector<float> knots = LaneSplitKnots(road, ProjectPointOntoRoad(road, ascLo->GetX(), ascLo->GetY()),
						ProjectPointOntoRoad(road, ascHi->GetX(), ascHi->GetY()));
					vector<Node*> chain{ ascLo };
					for (float kt : knots) {
						auto [kx, ky] = ComputeLaneAnchorPosition(road, kt, isVehicle, side, laneIndex);
						Node* kn = new Node(isVehicle ? "vehicle" : "pedestrian", kx, ky, road->GetPoint(kt).GetZ());
						navAnchorNodes.push_back(kn);
						chain.push_back(kn);
					}
					chain.push_back(ascHi);

					auto& graph = isVehicle ? vehicleNavGraph : pedestrianNavGraph;
					for (size_t i = 0; i + 1 < chain.size(); i++) {
						// side0沿t递增(from=低t端)，side1沿t递减(from=高t端)。贯通线的t范围首段从0、末段到1(锚点本身离路口setback)。
						Node* a = chain[i];
						Node* b = chain[i + 1];
						Node* from = (side == 0) ? a : b;
						Node* to = (side == 0) ? b : a;
						float tA = (i == 0) ? 0.f : knots[i - 1];
						float tB = (i + 2 == chain.size()) ? 1.f : knots[i];
						Connection* edge = MakeLaneConnection(road, isVehicle, side, laneIndex, from, to);
						graph.AddEdge(from->GetId(), to->GetId(), edge);
						if (!isVehicle) {
							graph.AddEdge(to->GetId(), from->GetId(), edge);
						}
						throughLines[road][idx].push_back({ edge, from, to, laneIndex, tA, tB });
					}
				}
			}
		}
	}

	// 每个RoadJunction内部连接：车行全联通(单向，inbound->outbound)；行人人行横道+转角(双向)。
	for (RoadJunction* junction : junctions) {
		vector<Connection*> vehicleConns, pedestrianConns;
		junction->BuildConnectors(vehicleConns, pedestrianConns);

		for (Connection* conn : vehicleConns) {
			Node start = conn->GetStart();
			Node end = conn->GetEnd();
			vehicleNavGraph.AddEdge(start.GetId(), end.GetId(), conn);
		}
		for (Connection* conn : pedestrianConns) {
			Node start = conn->GetStart();
			Node end = conn->GetEnd();
			pedestrianNavGraph.AddEdge(start.GetId(), end.GetId(), conn);
			pedestrianNavGraph.AddEdge(end.GetId(), start.GetId(), conn);
		}
	}
}

namespace {
		// 按剩余空闲面积降序排序的lot列表；每个mod的Assign前都要重新排，因为上一个mod的占位会改变各lot的剩余面积。
	vector<Lot*> SortLotsByFreeAcreage(const vector<Lot*>& lots) {
		vector<Lot*> sorted = lots;
		std::sort(sorted.begin(), sorted.end(), [](Lot* a, Lot* b) {
			return a->GetFreeAcreage() > b->GetFreeAcreage();
			});
		return sorted;
	}

	// ResolvePathEndAnchors()开头那段"小路自己方向 vs host的perp0做点积判断近侧"的纯查询版本
	// (不产生任何副作用)——FlushPendingPathRoadLinks()排序前用它预判一条link的某一端最终会
	// 落在host road哪一侧，不需要真的执行断开。和ResolveAccessLane同一个"拆出纯查询版本给排序
	// 阶段预判"的做法。
	int ResolveNearSide(Road* path, bool isStartEnd, Road* hostRoad, float hostT) {
		Node baseNode = isStartEnd ? path->GetStart() : path->GetEnd();
		Node otherNode = isStartEnd ? path->GetEnd() : path->GetStart();
		float dirX = otherNode.GetX() - baseNode.GetX();
		float dirY = otherNode.GetY() - baseNode.GetY();
		float dirLen = sqrt(dirX * dirX + dirY * dirY);
		if (dirLen < 1e-6f) dirLen = 1.f;
		dirX /= dirLen; dirY /= dirLen;

		float hdx, hdy, hdz;
		hostRoad->GetTangent(hostT, hdx, hdy, hdz);
		float hlen = sqrt(hdx * hdx + hdy * hdy);
		if (hlen < 1e-6f) hlen = 1.f;
		// 右手边修正，见Map::ComputeLaneAnchorPosition实现处的说明：+Y=南，公式是(-hdy,hdx)。
		float hostPerp0X = -hdy / hlen, hostPerp0Y = hdx / hlen;

		float dot = dirX * hostPerp0X + dirY * hostPerp0Y;
		return (dot >= 0.f) ? 0 : 1;
	}
}

void Map::InitZones() {
	CORE_RANDOM_SCOPE("core.map");
	// 一个Zone独占一个mod实例：先用static Assign一次扫完全图lot拿到占位请求(不需要实例)，RequestPlacement成功才CreateZone，
	// 详见map.md"InitZones"。
	PathLaneSpec pathSpec;
	PlacePresets(); // 路网预设先于所有mod的Assign占位，之后Assign看到的是扣掉预设后的空闲区
	for (auto& id : zoneFactory.GetRegisteredIds()) {
		vector<Lot*> sortedLots = SortLotsByFreeAcreage(GetLots());
		vector<const Lot*> lots(sortedLots.begin(), sortedLots.end());
		vector<LotPlacementRequest> requests;
		zoneFactory.Assign(id, lots, &EmitPlacementRequest, &requests);

		for (auto& request : requests) {
			Lot* lot = const_cast<Lot*>(request.lot);
			if (!lot) continue;
			Quad placedQuad;
			unordered_map<int, Road*> boundaryRoads;
			size_t linksBefore = lot->GetPathRoadLinks().size();
			bool success = lot->RequestPlacement(request.direction, request.marginStart,
				request.marginEnd, request.depth, pathSpec, &placedQuad, &boundaryRoads);
			// 不管这次placement最终成功还是失败都要接图——SplitWithPath产出的小路即使整体
			// 请求失败也已经是真实持久化的几何(被某个freeLot的边界引用着)，处理顺序天然
			// =创建顺序(同一顶层Lot内部cascading cut时，后一刀如果连到前一刀新建的小路，
			// 前一刀的link一定排在更靠前的位置，先被处理)。
			const auto& allLinks = lot->GetPathRoadLinks();
			for (size_t i = linksBefore; i < allLinks.size(); i++) {
				pendingPathRoadLinks.push_back(allLinks[i]);
			}
			if (!success) continue;

			CreateZoneAt(id, lot, placedQuad, boundaryRoads, request.direction);
		}
	}
}

void Map::PromoteAdaptiveRemainder(Lot* parent, Lot* usedChild) {
	if (!parent || !usedChild || parent == usedChild) return;

	auto& parentPool = parent->GetFreeLots();
	for (size_t i = 0; i < parentPool.size(); i++) {
		if (parentPool[i] == usedChild) {
			parentPool.erase(parentPool.begin() + i);
			break;
		}
	}

	// usedChild自己已经被RequestPlacement用过一次，这次GetFreeLots()只是读它内部真实的survivor
	// 列表(freeLotsInitialized早已是true，不会再触发lazy-init分配)。
	auto& childPool = usedChild->GetFreeLots();
	for (Lot* survivor : childPool) {
		parentPool.push_back(survivor);
	}
	childPool.clear();

	parent->AdoptPathRoadLinks(usedChild->TakePathRoadLinks());
}

// 路网预设占位：矩形是顶层lot本地坐标(原点WEST-NORTH角、x向东、y向南)，在lot的free pool里找完整包含它的那块自由地，
// 换算成相对该块的(marginStart,marginEnd,depth)后走和Assign一致的RequestPlacement：块就是整个lot时直接对lot占位，
// 否则对子块占位并PromoteAdaptiveRemainder(同FindAdaptivePlacement命中子块的路径)。无论id是否有效都占位，保证后面的预设坐标不错位。
void Map::PlacePresets() {
	pendingBuildingPresets.clear();
	if (!roadnet) return;
	PathLaneSpec pathSpec;
	const float eps = 1e-2f;
	for (const Roadnet::Preset& preset : roadnet->GetPresets()) {
		Lot* lot = preset.lot;
		if (!lot) continue;
		// 预设是园区还是建筑由"哪个Factory认得这个id"决定，不看id长什么样(mod id可以是任意字符串)。
		const bool isZone = zoneFactory.CheckRegistered(preset.modId);

		// 子块在顶层lot本地坐标系里的范围
		const float c = cosf(lot->GetRotation()), sn = sinf(lot->GetRotation());
		auto toLotLocal = [&](const Lot* sub, float& ox, float& oy) {
			float dx = sub->GetPosX() - lot->GetPosX(), dy = sub->GetPosY() - lot->GetPosY();
			ox = dx * c + dy * sn + lot->GetSizeX() / 2.f - sub->GetSizeX() / 2.f;
			oy = -dx * sn + dy * c + lot->GetSizeY() / 2.f - sub->GetSizeY() / 2.f;
		};
		Lot* target = nullptr;
		float sx0 = 0.f, sy0 = 0.f;
		for (Lot* candidate : lot->GetFreeLots()) {
			float ox, oy;
			toLotLocal(candidate, ox, oy);
			if (preset.x0 >= ox - eps && preset.x1 <= ox + candidate->GetSizeX() + eps &&
				preset.y0 >= oy - eps && preset.y1 <= oy + candidate->GetSizeY() + eps) {
				target = candidate; sx0 = ox; sy0 = oy;
				break;
			}
		}
		if (!target) {
			debugf(DebugLevel::Warning, "preset \"%s\" does not fit in a single free sub-lot (crosses a path road or overlaps an earlier placement), skipped.\n", preset.modId.c_str());
			continue;
		}

		const float rx0 = preset.x0 - sx0, rx1 = preset.x1 - sx0, ry0 = preset.y0 - sy0, ry1 = preset.y1 - sy0;
		const float tw = target->GetSizeX(), th = target->GetSizeY();
		float marginStart, marginEnd, depth;
		switch (preset.direction) {
		case FACE_WEST: depth = rx1; marginStart = ry0; marginEnd = th - ry1; break;
		case FACE_EAST: depth = tw - rx0; marginStart = ry0; marginEnd = th - ry1; break;
		case FACE_NORTH: depth = ry1; marginStart = rx0; marginEnd = tw - rx1; break;
		default: depth = th - ry0; marginStart = rx0; marginEnd = tw - rx1; break;
		}
		marginStart = max(0.f, marginStart); marginEnd = max(0.f, marginEnd);

		const bool wholeLot = fabsf(target->GetSizeX() - lot->GetSizeX()) < eps && fabsf(target->GetSizeY() - lot->GetSizeY()) < eps;
		Lot* placer = wholeLot ? lot : target;
		Quad placedQuad;
		unordered_map<int, Road*> boundaryRoads;
		size_t linksBefore = placer->GetPathRoadLinks().size();
		bool success = placer->RequestPlacement(preset.direction, marginStart, marginEnd, depth, pathSpec, &placedQuad, &boundaryRoads);
		const auto& allLinks = placer->GetPathRoadLinks();
		for (size_t i = linksBefore; i < allLinks.size(); i++) {
			pendingPathRoadLinks.push_back(allLinks[i]);
		}
		if (!success) {
			debugf(DebugLevel::Warning, "preset \"%s\" RequestPlacement failed (direction has no road or rectangle too small), skipped.\n", preset.modId.c_str());
			continue;
		}
		Lot* parent = wholeLot ? nullptr : lot;
		if (parent) PromoteAdaptiveRemainder(parent, placer);
		// 园区mod没注册/没启用时CreateZone返回null：空间已经占了，改成按building预设处理(id不是building也一样不会创建成功)，
		// InitBuildings里会退化成按这块地的分区权重随机放一栋建筑，见PickRandomBuildingId。
		if (isZone && CreateZoneAt(preset.modId, placer, placedQuad, boundaryRoads, preset.direction)) continue;
		PlacedPreset placed;
		placed.id = preset.modId; placed.lot = placer; placed.adaptiveParent = parent;
		placed.quad = placedQuad; placed.boundaryRoads = std::move(boundaryRoads); placed.direction = preset.direction;
		placed.outputIndex = preset.outputIndex;
		placed.name = preset.name;
		placed.area = lot->GetArea();   // 子块的分区不一定继承，随机退化按顶层lot的分区算
		pendingBuildingPresets.push_back(std::move(placed));
	}
}

bool Map::CreateZoneAt(const std::string& id, Lot* lot, const Quad& placedQuad, const unordered_map<int, Road*>& boundaryRoads, int direction) {
	ZoneMod* mod = zoneFactory.CreateZone(id); // 到这里才真正创建，唯一一次
	if (!mod) return false;
	auto zone = make_unique<Zone>(&zoneFactory, mod);
	zone->SetPosition(placedQuad.GetPosX(), placedQuad.GetPosY(), placedQuad.GetSizeX(), placedQuad.GetSizeY());
	// Zone::GetRotation()直接转发parentLot->GetRotation()，不需要另外调SetRotation。
	zone->SetParentLot(lot);
	for (auto& [dir, road] : boundaryRoads) {
		zone->SetBoundaryRoad(dir, road);
	}
	zone->Layout(direction); // 必须在SetPosition/SetBoundaryRoad之后
	zone->BuildDoors(*this); // 园区大门——Layout()填好mod->gates之后才能读到数据
	BuildZoneScript(zone.get());

	// 出入口和内部道路共用一份anchorCache(每个zone一份)：坐标+类别重合就复用同一个zone侧锚点。围墙/大门无需搬运(Zone直接转发mod)。
	vector<tuple<float, float, bool, Node*>> anchorCache;
	for (const ZoneAccessPoint& pt : mod->vehicleEntries) {
		ConnectZoneAccessPoint(zone.get(), pt.x, pt.y, pt.width, true, true, anchorCache);
	}
	for (const ZoneAccessPoint& pt : mod->vehicleExits) {
		ConnectZoneAccessPoint(zone.get(), pt.x, pt.y, pt.width, true, false, anchorCache);
	}
	for (const ZoneAccessPoint& pt : mod->pedestrianAccess) {
		// 园区一侧的节点记下来：玩家导航到园区时走到其中一个(同一个点被复用时只记一次)。
		Node* accessNode = ConnectZoneAccessPoint(zone.get(), pt.x, pt.y, pt.width, false, true, anchorCache);
		if (accessNode && find(zone->pedestrianAccessNodes.begin(), zone->pedestrianAccessNodes.end(), accessNode) == zone->pedestrianAccessNodes.end()) {
			zone->pedestrianAccessNodes.push_back(accessNode);
		}
	}

	vector<Road*> builtInternalRoads;
	// 内部道路在SetInternalRoads之前还不归Zone所有；后面任一步抛异常时由这里delete，避免漏掉。
	struct InternalRoadsGuard {
		vector<Road*>& roads;
		bool released = false;
		~InternalRoadsGuard() { if (!released) for (Road* road : roads) delete road; }
	} internalRoadsGuard{ builtInternalRoads };
	for (const ZoneInternalRoadSpec& roadSpec : mod->internalRoads) {
		builtInternalRoads.push_back(ConnectZoneInternalRoad(zone.get(), roadSpec, anchorCache));
	}
	zone->SetInternalRoads(builtInternalRoads);
	internalRoadsGuard.released = true; // Zone现在持有这些Road

	// 内部建筑统一由InitBuildings落地(Layout要用InitBuildings开头才加载的buildingLayoutLibrary)，直接读zone->GetMod()->internalBuildings。

	if (AddZone(zone.get())) zone.release(); // Map接管；重名时守卫析构，~Zone释放mod
	return true;
}

// 按分区权重(BuildingFactory::GetPower)从已启用的building mod里随机挑一个id；占位分区/全是0权重返回空串。
string Map::PickRandomBuildingId(AREA_TYPE area) {
	if (area == AREA_PLACEHOLDER) return "";
	vector<string> ids = buildingFactory.GetRegisteredIds();
	sort(ids.begin(), ids.end()); // 无序表，排序保证同种子下选择稳定
	vector<float> weights;
	float total = 0.f;
	for (const string& id : ids) {
		weights.push_back(ClampModWeight(buildingFactory.GetPower(id, area), "building", id, "area " + to_string(area)));
		total += weights.back();
	}
	if (total <= 0.f) return "";
	float pick = static_cast<float>(GetRandom(10000)) / 10000.f * total;
	size_t chosen = 0;
	float acc = 0.f;
	for (size_t i = 0; i < ids.size(); i++) {
		acc += weights[i];
		if (weights[i] > 0.f) chosen = i;
		if (pick < acc) break;
	}
	return ids[chosen];
}

bool Map::CreateBuildingAt(const std::string& id, Lot* lot, Lot* adaptiveParent, const Quad& placedQuad, const unordered_map<int, Road*>& boundaryRoads, int direction, Building** created) {
	// 嵌套子块不是路网分配过地址的顶层Lot，GetAddresses()为空，building->GetAddress()会退化成空路名(" <楼名>")，
	// Map::LocateBuilding/LocateRoom、npc_teleport这类按地址找房间的都找不到它。子块属于adaptiveParent这块地，直接沿用它的地址
	// (LocateBuilding按地址比较所属地块，见SameBlock)。
	if (adaptiveParent && lot->GetAddresses().empty()) {
		for (const auto& [road, index] : adaptiveParent->GetAddresses()) {
			lot->AddAddress(road, index);
		}
	}
	BuildingMod* mod = buildingFactory.CreateBuilding(id); // 到这里才真正创建，唯一一次
	if (!mod) return false;
	auto building = make_unique<Building>(&buildingFactory, mod);
	// 重名要在布局之前查：Layout/MergeBuildingNavigation/BuildDoors这些会把building的指针登记进导航记录、
	// 开口请求、门和电梯的表里，等到最后AddBuilding才发现重名再delete，那些地方就留下了悬空指针。
	if (buildings.find(building->GetName()) != buildings.end()) {
		debugf(DebugLevel::Warning, "Duplicate building name \"%s\", rejected.\n", building->GetName().data());
		if (created) *created = nullptr;
		return true; // 和以前一样：这个id是能创建的，只是这一栋没放成，调用方不需要换别的id重试
	}
	building->SetPosition(placedQuad.GetPosX(), placedQuad.GetPosY(),
		placedQuad.GetSizeX(), placedQuad.GetSizeY());
	building->SetParentLot(lot);
	for (auto& [dir, road] : boundaryRoads) {
		building->SetBoundaryRoad(dir, road);
	}
	BuildingNavResult navResult;
	building->Layout(direction, buildingLayoutLibrary, roomFactory, componentFactory, navResult);
	// 显式占位传真实direction
	MergeBuildingNavigation(building.get(), navResult);
	ForwardBuildingHatches(building.get());
	building->BuildDoors(*this);
	building->BuildElevators(*this);
	BuildBuildingScripts(building.get());
	BuildRoomAssets(building.get());
	if (!AddBuilding(building.get())) { // 重名已经在上面查过，这里一定成功
		if (created) *created = nullptr;
		return true;
	}
	Building* rawBuilding = building.release(); // Map从此拥有它
	if (created) *created = rawBuilding;
	return true;
}

void Map::InitBuildings() {
	CORE_RANDOM_SCOPE("core.map");
	buildingLayoutLibrary.ReadTemplates(Config::GetLayouts());

	PathLaneSpec pathSpec;

	// 路网预设里的building：InitZones开头已占好位，模板库加载完才能Layout，在这里落地。
	// 没填id、或指定的id(包括落空的zone_id)没注册/没启用时，退化成按这块地的分区权重随机放一栋(占位分区/没有候选就只占位)。
	for (const PlacedPreset& placed : pendingBuildingPresets) {
		Building* created = nullptr;
		bool ok = CreateBuildingAt(placed.id, placed.lot, placed.adaptiveParent, placed.quad, placed.boundaryRoads, placed.direction, &created);
		if (!ok) {
			string fallback = PickRandomBuildingId(placed.area);
			if (!fallback.empty()) {
				if (!placed.id.empty()) debugf(DebugLevel::Warning, "preset mod \"%s\" is not enabled/registered, falling back to random building \"%s\".\n", placed.id.c_str(), fallback.c_str());
				ok = CreateBuildingAt(fallback, placed.lot, placed.adaptiveParent, placed.quad, placed.boundaryRoads, placed.direction, &created);
			}
		}
		if (!ok) debugf(DebugLevel::Warning, "preset \"%s\" created nothing (no random candidate for the lot area, e.g. placeholder area); space is reserved.\n", placed.id.c_str());
		else if (created) {
			if (placed.outputIndex >= 0) presetOfBuilding[created] = placed.outputIndex;
			if (!placed.name.empty()) presetNameOfBuilding[created] = placed.name;
		}
	}
	pendingBuildingPresets.clear();

	// 显式占位：static Assign一次扫完全部lot拿到占位请求，RequestPlacement成功才CreateBuilding(问的过程不需要实例)。
	for (auto& id : buildingFactory.GetRegisteredIds()) {
		const vector<Lot*>& allLots = GetLots();
		vector<const Lot*> lots(allLots.begin(), allLots.end());
		vector<LotPlacementRequest> requests;
		buildingFactory.Assign(id, lots, &EmitPlacementRequest, &requests);

		for (auto& request : requests) {
			Lot* lot = const_cast<Lot*>(request.lot);
			if (!lot) continue;
			Quad placedQuad;
			unordered_map<int, Road*> boundaryRoads;
			size_t linksBefore = lot->GetPathRoadLinks().size();
			bool success = lot->RequestPlacement(request.direction, request.marginStart,
				request.marginEnd, request.depth, pathSpec, &placedQuad, &boundaryRoads);
			const auto& allLinks = lot->GetPathRoadLinks();
			for (size_t i = linksBefore; i < allLinks.size(); i++) {
				pendingPathRoadLinks.push_back(allLinks[i]);
			}
			if (!success) continue;

			Lot* adaptiveParent = const_cast<Lot*>(request.adaptiveParent);
			if (adaptiveParent) PromoteAdaptiveRemainder(adaptiveParent, lot);
			CreateBuildingAt(id, lot, adaptiveParent, placedQuad, boundaryRoads, request.direction);
		}
	}

	// 权重登记：不再需要任何mod实例，直接查BuildingFactory注册的static GetPower(area)，按
	// lot->GetArea()索引，登记进lot->AddCandidate(...)供下面FillRemainder使用。
	for (auto& id : buildingFactory.GetRegisteredIds()) {
		for (Lot* lot : GetLots()) {
			if (lot->GetArea() == AREA_PLACEHOLDER) continue;   // 占位分区不按权重填充
			float weight = ClampModWeight(buildingFactory.GetPower(id, lot->GetArea()), "building", id, "area " + to_string(lot->GetArea()));
			if (weight > 0.f) lot->AddCandidate(id, weight);
		}
	}

	// 园区内部建筑：每个spec单独new一个独占mod实例。
	for (auto& [name, zone] : zones) {
		if (!zone) continue;
		const vector<ZoneInternalBuildingSpec>& specs = zone->GetMod()->internalBuildings;
		const vector<Road*>& zoneInternalRoads = zone->GetInternalRoads();
		for (const ZoneInternalBuildingSpec& spec : specs) {
			BuildingMod* mod = buildingFactory.CreateBuilding(spec.type);
			if (!mod) continue;
			auto building = unique_ptr<Building>(PlaceZoneInternalBuilding(zone, spec, zoneInternalRoads, mod));
			BuildingNavResult navResult;
			building->Layout(spec.direction, buildingLayoutLibrary, roomFactory, componentFactory, navResult);
			// 用spec自己声明的朝向
			MergeBuildingNavigation(building.get(), navResult);
			ForwardBuildingHatches(building.get());
			building->BuildDoors(*this);
			building->BuildElevators(*this);
			BuildBuildingScripts(building.get());
			BuildRoomAssets(building.get());
			if (AddBuilding(building.get())) {
				Building* rawBuilding = building.release(); // Map先接管；随后登记进Zone
				zone->AddInternalBuilding(rawBuilding);
			}
			// AddBuilding拒绝重名时building守卫析构，~Building里释放mod。
		}
	}

	// FillRemainder：randomAcreage/acreageMinMax直接转发BuildingFactory的static查询，不需要
	// scanners。真正产出一个结果才new一个独占mod实例。
	for (Lot* lot : GetLots()) {
		auto randomAcreage = [this](const string& type) -> float {
			return buildingFactory.RandomAcreage(type);
			};
		auto acreageMinMax = [this](const string& type) -> pair<float, float> {
			return { buildingFactory.GetAcreageMin(type), buildingFactory.GetAcreageMax(type) };
			};

		size_t linksBefore = lot->GetPathRoadLinks().size();
		auto results = lot->FillRemainder(pathSpec, randomAcreage, acreageMinMax);
		const auto& allLinks = lot->GetPathRoadLinks();
		for (size_t i = linksBefore; i < allLinks.size(); i++) {
			pendingPathRoadLinks.push_back(allLinks[i]);
		}

		for (auto& result : results) {
			BuildingMod* mod = buildingFactory.CreateBuilding(result.type);
			if (!mod) continue;
			auto building = make_unique<Building>(&buildingFactory, mod);
			building->SetPosition(result.footprint.GetPosX(), result.footprint.GetPosY(),
				result.footprint.GetSizeX(), result.footprint.GetSizeY());
			// Building::GetRotation()直接转发parentLot->GetRotation()，不需要另外调SetRotation。
			building->SetParentLot(lot);
			for (auto& [dir, road] : result.boundaryRoads) {
				building->SetBoundaryRoad(dir, road);
			}
			BuildingNavResult navResult;
			building->Layout(-1, buildingLayoutLibrary, roomFactory, componentFactory, navResult);
			// FillRemainder落地没有direction概念，传-1(mod可能兜底选方向，见building_mod.h)
			MergeBuildingNavigation(building.get(), navResult);
			ForwardBuildingHatches(building.get());
			building->BuildDoors(*this);
			building->BuildElevators(*this);
			BuildBuildingScripts(building.get());
			BuildRoomAssets(building.get());
			if (AddBuilding(building.get())) building.release(); // 否则守卫析构会释放整栋楼
		}

		lot->ClearCandidates();
	}

	// 三段落地循环全部跑完后才统一按物理顺序接入小路(不能循环内就地ConnectPathRoad)；必须先于FlushPendingBuildingRoadAccess，
	// 因为后者的BreakThroughLine会读/改throughLines。见map.md"ConnectPathRoad"。
	FlushPendingPathRoadLinks();

	// 同理，building的outside端点也统一按物理顺序接入，见map.md"Building内部布局"。
	FlushPendingBuildingRoadAccess();
}

void Map::InitGreens() {
	CORE_RANDOM_SCOPE("core.map");
	if (!roadnet || !greens.empty()) return;

	// 启用的绿化mod按id排序，保证同一个种子下选择顺序稳定(GetRegisteredIds来自无序表)。
	vector<string> ids = greenFactory.GetRegisteredIds();
	sort(ids.begin(), ids.end());

	int created = 0, skipped = 0, circleCount = 0;
	for (const Roadnet::GreenSite& site : roadnet->GetGreenSites()) {
		vector<float> xy = site.xy;
		int n = static_cast<int>(xy.size() / 2);
		if (n < 3 || PolygonSelfIntersects(xy)) {
			debugf(DebugLevel::Warning, "Green polygon skipped (points=%d, self-intersecting or <3 points).\n", n);
			skipped++;
			continue;
		}
		vector<Green::Link> links;
		for (const auto& [edge, road] : site.links) {
			if (!road || edge < 0 || edge >= n) continue;
			links.push_back({ edge, road });
		}
		// 每条边相邻的地块(和顶点等长才用)。
		vector<Lot*> edgeLots;
		if (static_cast<int>(site.edgeLots.size()) == n) edgeLots = site.edgeLots;
		// 规整成有符号面积>0；顶点顺序翻转后，原来第i条边(i->i+1)变成第(n-2-i)条边。
		if (EnsurePositiveArea(xy)) {
			for (Green::Link& link : links) link.edge = (n - 2 - link.edge + 2 * n) % n;
			if (!edgeLots.empty()) {
				vector<Lot*> flipped(n, nullptr);
				for (int e = 0; e < n; e++) flipped[(n - 2 - e + 2 * n) % n] = edgeLots[e];
				edgeLots.swap(flipped);
			}
		}
		// 每条边按相邻地块里建筑/园区的占地切成材质段(此时所有园区、建筑都已落地)。
		vector<vector<GreenGapSegment>> edgeGaps;
		string longestGap;
		float longestRotation = 0.f;
		ComputeGreenEdgeGaps(xy, edgeLots, edgeGaps, longestGap, longestRotation);

		// 路网指定了id：用指定的mod，不走随机(也不消耗随机数)；该id没注册/没启用就告警并退化成下面的权重随机。
		GreenMod* mod = nullptr;
		if (!site.modId.empty()) {
			if (find(ids.begin(), ids.end(), site.modId) != ids.end()) mod = greenFactory.CreateGreen(site.modId);
			if (!mod) debugf(DebugLevel::Warning, "Green site specifies mod \"%s\" which is not enabled/registered, falling back to weighted random.\n", site.modId.c_str());
		}
		if (!mod) {
			// 按有没有连路选一套权重，权重0的mod不参与；全0=这块绿化区留空(不报错)。
			bool linked = !links.empty();
			vector<float> weights;
			float total = 0.f;
			for (const string& id : ids) {
				float w = linked ? greenFactory.GetPowerLinked(id) : greenFactory.GetPowerFree(id);
				weights.push_back(ClampModWeight(w, "green", id, linked ? "linked" : "free"));
				total += weights.back();
			}
			if (total <= 0.f) { skipped++; continue; }
			float pick = static_cast<float>(GetRandom(10000)) / 10000.f * total;
			size_t chosen = 0;
			float acc = 0.f;
			for (size_t i = 0; i < ids.size(); i++) {
				acc += weights[i];
				if (weights[i] > 0.f) chosen = i;
				if (pick < acc) break;
			}
			mod = greenFactory.CreateGreen(ids[chosen]);
		}
		if (!mod) { skipped++; continue; }
		Green* green = new Green(&greenFactory, mod);
		// 把这块多边形的粗高度栅格交给绿化mod：按海拔、坡度决定布景密度(不能让mod直接读Map)。
		GreenTerrain terrain;
		float gx0 = 0.f, gy0 = 0.f, gx1 = 0.f, gy1 = 0.f;
		PolygonBounds(xy, gx0, gy0, gx1, gy1);
		const float gSpan = max(gx1 - gx0, gy1 - gy0);
		const float gStep = max(0.25f, gSpan / 256.f); // 0.25地图单位=2.5m；超大绿化区最多257列
		terrain.width = max(2, static_cast<int>(ceilf((gx1 - gx0) / gStep)) + 1);
		terrain.height = max(2, static_cast<int>(ceilf((gy1 - gy0) / gStep)) + 1);
		terrain.minX = gx0;
		terrain.minY = gy0;
		terrain.stepX = (gx1 - gx0) / (terrain.width - 1);
		terrain.stepY = (gy1 - gy0) / (terrain.height - 1);
		terrain.heights.resize(static_cast<size_t>(terrain.width) * terrain.height);
		for (int ty = 0; ty < terrain.height; ty++) {
			for (int tx = 0; tx < terrain.width; tx++) {
				terrain.heights[ty * terrain.width + tx] = SampleHeight(gx0 + tx * terrain.stepX, gy0 + ty * terrain.stepY);
			}
		}
		green->Layout(xy, links, edgeGaps, longestGap, longestRotation, terrain);

		// 行人导航：圆心 -> 边上最近点 -> 路上的访问点(访问点统一在最后按物理顺序接)。
		for (Green::Circle& circle : green->circles) {
			if (circle.edge < 0) continue;
			Road* road = nullptr;
			for (const Green::Link& link : green->links) {
				if (link.edge == circle.edge) { road = link.road; break; }
			}
			if (!road) continue;

			circle.centerNode = MakeIsolatedAnchor(circle.x, circle.y, SampleHeight(circle.x, circle.y), "pedestrian");
			circle.footNode = MakeIsolatedAnchor(circle.footX, circle.footY, SampleHeight(circle.footX, circle.footY), "pedestrian");
			// 圆心和垂足重合(圆心就在边上)时只留一个节点，避免零长度边。
			Connection* inner = new Connection(*circle.centerNode, *circle.footNode);
			pedestrianNavGraph.AddEdge(circle.centerNode->GetId(), circle.footNode->GetId(), inner);
			pedestrianNavGraph.AddEdge(circle.footNode->GetId(), circle.centerNode->GetId(), inner);

			float t = ProjectPointOntoRoad(road, circle.footX, circle.footY);
			Node basePoint = road->GetPoint(t);
			float tdx, tdy, tdz;
			road->GetTangent(t, tdx, tdy, tdz);
			float tlen = sqrtf(tdx * tdx + tdy * tdy);
			if (tlen < 1e-6f) tlen = 1.f;
			// 右手边是(-tdy,tdx)，和MergeBuildingNavigation同一套约定。
			float perp0X = -tdy / tlen, perp0Y = tdx / tlen;
			bool useForwardSide = ((circle.footX - basePoint.GetX()) * perp0X + (circle.footY - basePoint.GetY()) * perp0Y) >= 0.f;
			pendingBuildingRoadAccess.push_back({ road, t, useForwardSide, circle.footNode, false, false, green });
			circleCount++;
		}

		greens.push_back(green);
		created++;
	}

	FlushPendingBuildingRoadAccess();
	debugf(DebugLevel::Log, "Greens created=%d, skipped=%d, circles=%d.\n", created, skipped, circleCount);
}

namespace {
	// 绿化边和建筑/园区quad边贴在一起的容差(地图单位，0.1=1m)：和编辑器判断"绿化区的边挨着地块"(greens.js的ADJ_DIST)同一个值。
	constexpr float kGreenGapTol = 0.1f;

	// 旋转矩形(中心cx,cy、边长sx,sy、朝向rot)的4个角，按顺序首尾相连。
	void RotatedQuadCorners(float cx, float cy, float sx, float sy, float rot, float (&xs)[4], float (&ys)[4]) {
		const float c = cosf(rot), s = sinf(rot), hx = sx * 0.5f, hy = sy * 0.5f;
		const float lx[4] = { -hx, hx, hx, -hx }, ly[4] = { -hy, -hy, hy, hy };
		for (int i = 0; i < 4; i++) { xs[i] = cx + lx[i] * c - ly[i] * s; ys[i] = cy + lx[i] * s + ly[i] * c; }
	}

	// 点是否在旋转矩形(4个角按顺序)里，边界上算在里面。
	bool PointInRotatedQuad(float px, float py, const float (&xs)[4], const float (&ys)[4]) {
		bool anyPositive = false, anyNegative = false;
		for (int i = 0; i < 4; i++) {
			int j = (i + 1) % 4;
			float c = (xs[j] - xs[i]) * (py - ys[i]) - (ys[j] - ys[i]) * (px - xs[i]);
			if (c > 1e-6f) anyPositive = true;
			if (c < -1e-6f) anyNegative = true;
		}
		return !(anyPositive && anyNegative);
	}

	// 绿化边上材质段的候选：一栋楼或一个园区的quad。layer 0=园区/不属于园区的建筑，1=园区内部的建筑(盖过园区那一段)。
	struct GapCandidate {
		float xs[4], ys[4];
		std::string material;
		float rotation = 0.f;
		int layer = 0;
	};
}

void Map::ComputeGreenEdgeGaps(const vector<float>& xy, const vector<Lot*>& edgeLots,
	vector<vector<GreenGapSegment>>& edgeGaps, string& longest, float& longestRotation) const {
	const int n = static_cast<int>(xy.size() / 2);
	edgeGaps.assign(n, vector<GreenGapSegment>{ GreenGapSegment{} });
	longest.clear();
	longestRotation = 0.f;
	if (static_cast<int>(edgeLots.size()) != n) return;

	// 每块相邻地块上的候选(按需建，同一块地被几条边用到时只建一次)。地块没有记录自己上面的建筑/园区，按"中心落在地块里"判断归属。
	unordered_map<const Lot*, vector<GapCandidate>> candidatesOf;
	auto candidates = [&](const Lot* lot) -> const vector<GapCandidate>& {
		auto found = candidatesOf.find(lot);
		if (found != candidatesOf.end()) return found->second;
		vector<GapCandidate>& list = candidatesOf[lot];
		float lotXs[4], lotYs[4];
		for (int i = 0; i < 4; i++) { auto v = lot->GetVertex(i); lotXs[i] = v.first; lotYs[i] = v.second; }
		auto addQuad = [&](float cx, float cy, float sx, float sy, float rot, const string& material, int layer) {
			GapCandidate candidate;
			RotatedQuadCorners(cx, cy, sx, sy, rot, candidate.xs, candidate.ys);
			candidate.material = material;
			candidate.rotation = rot;
			candidate.layer = layer;
			list.push_back(std::move(candidate));
		};
		// 按名字排序遍历，同一张图每次结果一样(并列时"先出现"的材质才稳定)。
		vector<pair<string, Zone*>> zoneList(zones.begin(), zones.end());
		sort(zoneList.begin(), zoneList.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		for (const auto& [name, zone] : zoneList) {
			if (!zone || !PointInRotatedQuad(zone->GetPosX(), zone->GetPosY(), lotXs, lotYs)) continue;
			addQuad(zone->GetPosX(), zone->GetPosY(), zone->GetSizeX(), zone->GetSizeY(), zone->GetRotation(), zone->GetGapMaterialPath(), 0);
			for (Building* member : zone->GetInternalBuildings()) {
				if (member) addQuad(member->GetPosX(), member->GetPosY(), member->GetSizeX(), member->GetSizeY(), member->GetRotation(), member->GetGapMaterialPath(), 1);
			}
		}
		vector<pair<string, Building*>> buildingList(buildings.begin(), buildings.end());
		sort(buildingList.begin(), buildingList.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		for (const auto& [name, building] : buildingList) {
			if (!building || building->GetParentZone() || !PointInRotatedQuad(building->GetPosX(), building->GetPosY(), lotXs, lotYs)) continue;
			addQuad(building->GetPosX(), building->GetPosY(), building->GetSizeX(), building->GetSizeY(), building->GetRotation(), building->GetGapMaterialPath(), 0);
		}
		return list;
	};

	// 材质 -> 总长；(材质, 候选) -> 贡献的长度，取贡献最多的候选的朝向。都按出现顺序记，并列时取先出现的。
	vector<pair<string, float>> totals;
	vector<tuple<string, const GapCandidate*, float>> contributions;

	for (int e = 0; e < n; e++) {
		const Lot* lot = edgeLots[e];
		if (!lot) continue;
		const float ax = xy[2 * e], ay = xy[2 * e + 1], bx = xy[2 * ((e + 1) % n)], by = xy[2 * ((e + 1) % n) + 1];
		const float length = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
		if (length < 1e-6f) continue;
		const float ux = (bx - ax) / length, uy = (by - ay) / length;

		// 每个候选在这条边上盖住的区间[t0,t1]，按层次先后排(后面的盖过前面的)。
		struct Cover { float t0, t1; const GapCandidate* who; };
		vector<Cover> covers;
		for (int layer = 0; layer <= 1; layer++) {
			for (const GapCandidate& candidate : candidates(lot)) {
				if (candidate.layer != layer) continue;
				for (int k = 0; k < 4; k++) {
					int m = (k + 1) % 4;
					float d0 = (candidate.xs[k] - ax) * -uy + (candidate.ys[k] - ay) * ux;
					float d1 = (candidate.xs[m] - ax) * -uy + (candidate.ys[m] - ay) * ux;
					if (fabsf(d0) > kGreenGapTol || fabsf(d1) > kGreenGapTol) continue;
					float t0 = ((candidate.xs[k] - ax) * ux + (candidate.ys[k] - ay) * uy) / length;
					float t1 = ((candidate.xs[m] - ax) * ux + (candidate.ys[m] - ay) * uy) / length;
					if (t0 > t1) swap(t0, t1);
					t0 = max(t0, 0.f);
					t1 = min(t1, 1.f);
					if ((t1 - t0) * length > 1e-4f) covers.push_back({ t0, t1, &candidate });
				}
			}
		}
		if (covers.empty()) continue;

		// 按所有区间端点切成小段，每小段取盖住它的最后一个候选(没人盖=空串)，再把相邻同材质的合并。
		vector<float> cuts = { 0.f, 1.f };
		for (const Cover& cover : covers) { cuts.push_back(cover.t0); cuts.push_back(cover.t1); }
		sort(cuts.begin(), cuts.end());
		cuts.erase(unique(cuts.begin(), cuts.end(), [length](float a, float b) { return (b - a) * length <= 1e-4f; }), cuts.end());
		cuts.back() = 1.f;
		vector<GreenGapSegment> segments;
		for (size_t i = 0; i + 1 < cuts.size(); i++) {
			float t0 = cuts[i], t1 = cuts[i + 1], mid = (t0 + t1) * 0.5f;
			const GapCandidate* owner = nullptr;
			for (const Cover& cover : covers) if (cover.t0 <= mid && mid <= cover.t1) owner = cover.who;
			const string& material = owner ? owner->material : string();
			if (owner && !material.empty()) {
				float piece = (t1 - t0) * length;
				auto total = find_if(totals.begin(), totals.end(), [&](const auto& item) { return item.first == material; });
				if (total == totals.end()) totals.emplace_back(material, piece);
				else total->second += piece;
				auto contribution = find_if(contributions.begin(), contributions.end(), [&](const auto& item) { return get<1>(item) == owner; });
				if (contribution == contributions.end()) contributions.emplace_back(material, owner, piece);
				else get<2>(*contribution) += piece;
			}
			if (!segments.empty() && segments.back().material == material) segments.back().t1 = t1;
			else segments.push_back({ t0, t1, material });
		}
		edgeGaps[e] = std::move(segments);
	}

	float best = 0.f;
	for (const auto& [material, total] : totals) {
		if (total > best) { best = total; longest = material; }
	}
	float most = 0.f;
	for (const auto& [material, who, piece] : contributions) {
		if (material == longest && piece > most) { most = piece; longestRotation = who->rotation; }
	}
}

void Map::BuildGreenGroundWalls(const vector<float>& polygon, const vector<GroundRunInfo>& runs, vector<float>& walls) const {
	const int n = static_cast<int>(polygon.size() / 2);
	auto emit = [&](float x0, float y0, float x1, float y1, float z, float nx, float ny) {
		if ((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) < 1e-10f) return;
		walls.insert(walls.end(), { x0, y0, x1, y1, z, nx, ny });
	};
	// 格子(x,y)上铺了地面吗(可建设、高度=z)。
	auto ground = [&](int x, int y, float z) { return IsConstruction(x, y) && fabsf(GetHeight(x, y) - z) < kHeightEps; };

	// 1) 多边形的边：落在每条矩形里的那一段(Liang-Barsky裁剪)。多边形有符号面积>0，里面在边的左手边，朝外的法线是右手边(dy,-dx)。
	//    边正好压在两行的分界线上时两行都会裁到它：只留"往里挪一点还在这条矩形里"的那一行。
	for (int i = 0; i < n; i++) {
		const float ax = polygon[2 * i], ay = polygon[2 * i + 1], bx = polygon[2 * ((i + 1) % n)], by = polygon[2 * ((i + 1) % n) + 1];
		const float dx = bx - ax, dy = by - ay, length = sqrtf(dx * dx + dy * dy);
		if (length < 1e-6f) continue;
		const float nx = dy / length, ny = -dx / length;
		for (const GroundRunInfo& run : runs) {
			const float rx0 = static_cast<float>(run.x0), rx1 = static_cast<float>(run.x1 + 1), ry0 = static_cast<float>(run.y), ry1 = static_cast<float>(run.y + 1);
			float t0 = 0.f, t1 = 1.f;
			bool inside = true;
			auto clip = [&](float p, float q) { // p*t <= q
				if (fabsf(p) < 1e-12f) { if (q < 0.f) inside = false; return; }
				const float t = q / p;
				if (p < 0.f) t0 = max(t0, t); else t1 = min(t1, t);
			};
			clip(-dx, ax - rx0); clip(dx, rx1 - ax); clip(-dy, ay - ry0); clip(dy, ry1 - ay);
			if (!inside || t1 - t0 <= 1e-6f) continue;
			const float mx = ax + dx * (t0 + t1) * 0.5f - nx * 1e-3f, my = ay + dy * (t0 + t1) * 0.5f - ny * 1e-3f;
			if (mx <= rx0 || mx >= rx1 || my <= ry0 || my >= ry1) continue;
			emit(ax + dx * t0, ay + dy * t0, ax + dx * t1, ay + dy * t1, run.z, nx, ny);
		}
	}

	// 2) 矩形条自己的边里，挨着没铺地面的格子、又落在多边形里面的部分。
	auto insidePart = [&](float x0, float y0, float x1, float y1, float z, float nx, float ny) {
		// 和多边形每条边的交点把这条格子边切开，每一小段中点在多边形里(而且不贴着多边形的边，那部分归第1类)就留下。
		vector<float> cuts = { 0.f, 1.f };
		const float ex = x1 - x0, ey = y1 - y0;
		for (int i = 0; i < n; i++) {
			const float ax = polygon[2 * i], ay = polygon[2 * i + 1], bx = polygon[2 * ((i + 1) % n)], by = polygon[2 * ((i + 1) % n) + 1];
			const float fx = bx - ax, fy = by - ay, denom = ex * fy - ey * fx;
			if (fabsf(denom) < 1e-12f) continue;
			const float t = ((ax - x0) * fy - (ay - y0) * fx) / denom, u = ((ax - x0) * ey - (ay - y0) * ex) / denom;
			if (t > 0.f && t < 1.f && u >= 0.f && u <= 1.f) cuts.push_back(t);
		}
		sort(cuts.begin(), cuts.end());
		float start = -1.f;
		for (size_t k = 0; k + 1 < cuts.size(); k++) {
			const float m = (cuts[k] + cuts[k + 1]) * 0.5f, px = x0 + ex * m, py = y0 + ey * m;
			const bool keep = cuts[k + 1] - cuts[k] > 1e-6f && PointInPolygon(polygon, px, py) && DistanceToPolygonBoundary(polygon, px, py) > 1e-4f;
			if (keep && start < 0.f) start = cuts[k];
			if (!keep && start >= 0.f) { emit(x0 + ex * start, y0 + ey * start, x0 + ex * cuts[k], y0 + ey * cuts[k], z, nx, ny); start = -1.f; }
		}
		if (start >= 0.f) emit(x0 + ex * start, y0 + ey * start, x1, y1, z, nx, ny);
	};
	for (const GroundRunInfo& run : runs) {
		const float y = static_cast<float>(run.y);
		// 左右两头：条是按"连续、等高"取到最长的，两头外面的格子一定没铺(或高度不同)。
		insidePart(static_cast<float>(run.x0), y + 1.f, static_cast<float>(run.x0), y, run.z, -1.f, 0.f);
		insidePart(static_cast<float>(run.x1 + 1), y, static_cast<float>(run.x1 + 1), y + 1.f, run.z, 1.f, 0.f);
		// 上下两条边：逐格看上/下一行的格子，挨着没铺的连成一段。
		for (int side = 0; side < 2; side++) {
			const int ny = side == 0 ? run.y - 1 : run.y + 1;
			const float ey = side == 0 ? y : y + 1.f, normalY = side == 0 ? -1.f : 1.f;
			int start = -1;
			for (int x = run.x0; x <= run.x1 + 1; x++) {
				const bool open = x <= run.x1 && !ground(x, ny, run.z);
				if (open && start < 0) start = x;
				if (!open && start >= 0) {
					insidePart(static_cast<float>(start), ey, static_cast<float>(x), ey, run.z, 0.f, normalY);
					start = -1;
				}
			}
		}
	}
}

void Map::BuildGreenGround(const Green* green, vector<float>& xyz, vector<int>& tris, vector<float>* walls) const {
	xyz.clear();
	tris.clear();
	if (walls) walls->clear();
	if (!green || green->GetGroundMaterialPath().empty()) return;
	const vector<float>& polygon = green->GetPolygon();
	vector<int> triangles;
	if (!TriangulatePolygon(polygon, triangles)) return;

	// 包围盒覆盖的格子里，每一行把连续、等高的可建设格子并成一条矩形(格子(x,y)占[x,x+1]×[y,y+1])。
	// 可建设格子的3x3邻域等高，格子本身是平的；不可建设的格子不铺。
	float minX, minY, maxX, maxY;
	green->GetBounds(minX, minY, maxX, maxY);
	const int gx0 = max(0, static_cast<int>(floorf(minX))), gy0 = max(0, static_cast<int>(floorf(minY)));
	const int gx1 = min(width - 1, static_cast<int>(ceilf(maxX)) - 1), gy1 = min(height - 1, static_cast<int>(ceilf(maxY)) - 1);
	vector<GroundRunInfo> runs;
	for (int y = gy0; y <= gy1; y++) {
		for (int x = gx0; x <= gx1;) {
			if (!IsConstruction(x, y)) { x++; continue; }
			float z = GetHeight(x, y);
			int start = x;
			while (x + 1 <= gx1 && IsConstruction(x + 1, y) && fabsf(GetHeight(x + 1, y) - z) < kHeightEps) x++;
			runs.push_back({ y, start, x, z });
			x++;
		}
	}

	// 每个三角形和每条相交的矩形求交，交出来的凸多边形按扇形拆成三角形。
	vector<float> tri(6), piece;
	for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
		float tx0 = FLT_MAX, ty0 = FLT_MAX, tx1 = -FLT_MAX, ty1 = -FLT_MAX;
		for (int k = 0; k < 3; k++) {
			int v = triangles[i + k];
			tri[2 * k] = polygon[2 * v];
			tri[2 * k + 1] = polygon[2 * v + 1];
			tx0 = min(tx0, tri[2 * k]); tx1 = max(tx1, tri[2 * k]);
			ty0 = min(ty0, tri[2 * k + 1]); ty1 = max(ty1, tri[2 * k + 1]);
		}
		for (const GroundRunInfo& run : runs) {
			if (run.y + 1 <= ty0 || run.y >= ty1 || run.x1 + 1 <= tx0 || run.x0 >= tx1) continue;
			if (!ClipConvexToRect(tri, static_cast<float>(run.x0), static_cast<float>(run.y), static_cast<float>(run.x1 + 1), static_cast<float>(run.y + 1), piece)) continue;
			int base = static_cast<int>(xyz.size() / 3), count = static_cast<int>(piece.size() / 2);
			for (int k = 0; k < count; k++) { xyz.push_back(piece[2 * k]); xyz.push_back(piece[2 * k + 1]); xyz.push_back(run.z); }
			for (int k = 1; k + 1 < count; k++) {
				// 裁剪点离顶点只差十万分之一时会切出面积几乎为0的三角形(float坐标下甚至算成0或负的)，跳过：不到1平方毫米，看不出来。
				const float area2 = (piece[2 * k] - piece[0]) * (piece[2 * (k + 1) + 1] - piece[1]) - (piece[2 * (k + 1)] - piece[0]) * (piece[2 * k + 1] - piece[1]);
				if (area2 <= 2e-8f) continue;
				tris.push_back(base); tris.push_back(base + k); tris.push_back(base + k + 1);
			}
		}
	}
	if (walls) BuildGreenGroundWalls(polygon, runs, *walls);
}

Road* Map::ResolveFrontageRoad(Road* host, float px, float py) const {
	if (!host || !host->GetControls().empty()) return host;
	const Node a = host->GetStart(), b = host->GetEnd();
	const float dx = b.GetX() - a.GetX(), dy = b.GetY() - a.GetY();
	const float length = sqrtf(dx * dx + dy * dy);
	if (length < 1e-6f) return host;
	const float ux = dx / length, uy = dy / length;
	const float along = (px - a.GetX()) * ux + (py - a.GetY()) * uy; // 点沿host方向离起点多远(不夹取)
	constexpr float kEndTolerance = 1e-3f;  // 正好对着端点算在host上
	constexpr float kLineTolerance = 0.1f;  // 共线：另一段的两个端点离host所在直线都不超过这么远
	constexpr float kHeightTolerance = 0.05f;
	if (along >= -kEndTolerance && along <= length + kEndTolerance) return host;

	Road* best = nullptr;
	float bestGap = numeric_limits<float>::max();
	for (Road* candidate : GetRoads()) {
		if (!candidate || candidate == host || !candidate->GetControls().empty()) continue;
		const Node c = candidate->GetStart(), e = candidate->GetEnd();
		auto offLine = [&](const Node& n) { return fabsf((n.GetY() - a.GetY()) * ux - (n.GetX() - a.GetX()) * uy); };
		if (offLine(c) > kLineTolerance || offLine(e) > kLineTolerance) continue;
		if (fabsf(c.GetZ() - a.GetZ()) > kHeightTolerance || fabsf(e.GetZ() - a.GetZ()) > kHeightTolerance) continue;
		const float s0 = (c.GetX() - a.GetX()) * ux + (c.GetY() - a.GetY()) * uy, s1 = (e.GetX() - a.GetX()) * ux + (e.GetY() - a.GetY()) * uy;
		const float lo = min(s0, s1), hi = max(s0, s1);
		if (hi - lo < 1e-6f || along < lo - kEndTolerance || along > hi + kEndTolerance) continue;
		// 同一条直线上可能有好几段都盖得住(不该出现重叠，但防一手)：取离host最近的那一段。
		const float gap = lo >= length ? lo - length : (hi <= 0.f ? -hi : 0.f);
		if (gap < bestGap) { bestGap = gap; best = candidate; }
	}
	return best ? best : host;
}

float Map::ProjectPointOntoRoad(Road* road, float px, float py) {
	if (road->GetControls().empty()) {
		// 直线：Start到End，点到线段投影公式，O(1)精确——规则路网里绝大多数路段都是这种情况。
		Node start = road->GetStart(), end = road->GetEnd();
		float ax = start.GetX(), ay = start.GetY(), bx = end.GetX(), by = end.GetY();
		float dx = bx - ax, dy = by - ay;
		float lenSq = dx * dx + dy * dy;
		if (lenSq <= 0.f) return 0.f;
		float t = ((px - ax) * dx + (py - ay) * dy) / lenSq;
		return max(0.f, min(1.f, t));
	}

	// 曲线(比如隧道引道的S形下坡)：先粗采样定位大致区间，再反复局部细化收窄到最近点。
	constexpr int kCoarseSamples = 32;
	float bestT = 0.f;
	float bestDistSq = numeric_limits<float>::max();
	for (int i = 0; i <= kCoarseSamples; i++) {
		float t = static_cast<float>(i) / kCoarseSamples;
		Node p = road->GetPoint(t);
		float dx = p.GetX() - px, dy = p.GetY() - py;
		float d = dx * dx + dy * dy;
		if (d < bestDistSq) { bestDistSq = d; bestT = t; }
	}
	float span = 1.f / kCoarseSamples;
	constexpr int kFineSamples = 16;
	for (int iter = 0; iter < 4; iter++) {
		float lo = max(0.f, bestT - span), hi = min(1.f, bestT + span);
		for (int i = 0; i <= kFineSamples; i++) {
			float t = lo + (hi - lo) * static_cast<float>(i) / kFineSamples;
			Node p = road->GetPoint(t);
			float dx = p.GetX() - px, dy = p.GetY() - py;
			float d = dx * dx + dy * dy;
			if (d < bestDistSq) { bestDistSq = d; bestT = t; }
		}
		span = (hi - lo) / kFineSamples;
	}
	return bestT;
}

void Map::MergeBuildingNavigation(Building* building, const BuildingNavResult& result) {
	EntityNav& record = entityNav[building];
	for (Node* node : result.nodes) {
		navAnchorNodes.push_back(node);
		record.nodes.push_back(node);
	}
	for (Node* node : result.vehicleNodes) {
		navAnchorNodes.push_back(node);
		record.nodes.push_back(node);
	}

	for (Connection* conn : result.connections) {
		Node start = conn->GetStart(), end = conn->GetEnd();
		pedestrianNavGraph.AddEdge(start.GetId(), end.GetId(), conn);
		pedestrianNavGraph.AddEdge(end.GetId(), start.GetId(), conn);
	}
	// 车行图只按Connection的Start->End单向插入(方向由Building::BuildVehicleNavigation算好，Map不重新判断)。
	for (Connection* conn : result.vehicleConnections) {
		Node start = conn->GetStart(), end = conn->GetEnd();
		vehicleNavGraph.AddEdge(start.GetId(), end.GetId(), conn);
	}

	building->SetOutsideNodes(result.outsideNodes); // 导航线要用：到不了房间的车改去1楼外部连接点

	Road* road = building->GetBoundaryRoad(building->GetDirection());

	// building在Road哪一侧+对应弧长比例t——行人/车辆的outside端点接路网都要用这同一套算法，
	// 拆成一个lambda共用。
	// host=这个点正对着的那段路：building登记的边界路只有一条，那条边跨了几段共线的路时由ResolveFrontageRoad换到真正对着的那段。
	auto computeRoadSide = [&](Road* host, Node* outsideNode, float& outT, bool& outUseForwardSide) {
		outT = ProjectPointOntoRoad(host, outsideNode->GetX(), outsideNode->GetY());
		Node basePoint = host->GetPoint(outT);
		float tdx, tdy, tdz;
		host->GetTangent(outT, tdx, tdy, tdz);
		float tlen = sqrtf(tdx * tdx + tdy * tdy);
		if (tlen < 1e-6f) tlen = 1.f;
			// 右手边是(-tdy,tdx)：本项目+Y=南，见ComputeLaneAnchorPosition实现处。
		float perp0X = -tdy / tlen, perp0Y = tdx / tlen;
		float dx = outsideNode->GetX() - basePoint.GetX(), dy = outsideNode->GetY() - basePoint.GetY();
		// building在Road哪一侧：比较building中心相对Road中心线在t处的法向偏移符号
		// (和RoadJunction::Build/resolveAnchor同一套perp0=右手垂线约定，见roadnet.md
		// "车道居中"一节)——偏移同号(>=0)就是side0(右手边)，useForwardSide=true。
		outUseForwardSide = (dx * perp0X + dy * perp0Y) >= 0.f;
		};

	for (Node* outsideNode : result.outsideNodes) {
		// 不在这里push进navAnchorNodes：outsideNode本来就在result.nodes里，再push会在~Map()时double free。
		if (!road) continue; // 没有边界Road(mod没能选出方向)：只留在result.nodes里，不连路网

		Road* host = ResolveFrontageRoad(road, outsideNode->GetX(), outsideNode->GetY());
		float t; bool useForwardSide;
		computeRoadSide(host, outsideNode, t, useForwardSide);

		// 只记下来，不立即AddRoadAccessNode：同一条路上的断开必须按物理位置(t)排序，见FlushPendingBuildingRoadAccess。
		pendingBuildingRoadAccess.push_back({ host, t, useForwardSide, outsideNode, false, false, building });
	}

	// 显式标记的入口/出口("entrance"/"exit"端点)：方向直接由清单决定，同一个node可以同时
	// 在两个清单里（各产生一个接路网的开口）。
	if (!road) return;
	for (int pass = 0; pass < 2; pass++) {
		bool isExit = pass == 1;
		const vector<Node*>& markedNodes = isExit ? result.vehicleExitNodes : result.vehicleEntranceNodes;
		for (Node* markedNode : markedNodes) {
			Road* host = ResolveFrontageRoad(road, markedNode->GetX(), markedNode->GetY());
			float t; bool useForwardSide;
			computeRoadSide(host, markedNode, t, useForwardSide);
			pendingBuildingRoadAccess.push_back({ host, t, useForwardSide, markedNode, true, isExit, building });
		}
	}
}

void Map::ForwardBuildingHatches(Building* building) {
	if (!building || building->GetBasementCount() <= 0) return;

	const Floor* floor = building->GetFloor(-1);
	if (!floor) return;

	float rotation = building->GetRotation();
	for (const Hatch& hatch : floor->GetHatches()) {
		auto [wx, wy] = building->LocalToWorld(hatch.GetPosX(), hatch.GetPosY());
		Quad q;
		q.SetPosition(wx, wy, hatch.GetSizeX(), hatch.GetSizeY());
		AddHatch(q, rotation);
	}
}

void Map::InitVegetation() {
	CORE_RANDOM_SCOPE("core.map");
	auto canPlace = [this](float x, float y) { return CanPlaceTree(x, y); };

	// 四个宿主(路网/建筑/园区/绿化区)都支持单棵/一排/一片三种请求(TreeRequests，见feature.h)，各自只提供参考系的换算
	// (TreeFrame)，展开逻辑统一在Vegetation::ExpandRequests。
	int roadTrees = 0;
	if (roadnet) {
		roadnet->LayoutTrees();
		// 路网的参考系是整张地图：ratio相对地图宽高，不旋转，局部坐标就是世界坐标。
		TreeFrame frame;
		frame.toLocal = [this](const PointParams& p) {
			return std::make_pair(p[0] * width + p[1], p[2] * height + p[3]);
			};
		frame.localToWorld = [](float x, float y) { return std::make_pair(x, y); };
		// mod的filterRoadPlants=false(路网文件)时路树位置完全由每条路自己的指定决定，只丢掉出图的点，不按水/隧道口挖洞过滤。
		bool filter = !roadnet->GetMod() || roadnet->GetMod()->filterRoadPlants;
		roadTrees = vegetation.ExpandRequests(roadnet->GetTrees(), frame, [this, filter](float x, float y) {
			return filter ? CanPlaceTree(x, y) : CheckXY((int)floorf(x), (int)floorf(y)); });
	}

	int buildingTrees = 0;
	for (auto& [name, building] : buildings) {
		BuildingMod* mod = building ? building->GetMod() : nullptr;
		if (!mod) continue;
		RandomScope scope(RandomRegistry::GetInstanceStream(mod));
		for (const auto& boundary : building->GetBoundaryRoads()) {
			if (boundary.second) boundary.second->WarmArcLengthCache();
		}
		MOD_CALL(mod, mod->LayoutTrees(*building, building->GetBoundaryRoads()));
		Building* host = building;
		TreeFrame frame;
		frame.toLocal = [host](const PointParams& p) { return host->QuadNorthPointToLocal(p); };
		frame.localToWorld = [host](float x, float y) { return host->QuadLocalToWorld(x, y); };
		frame.rotation = building->GetRotation();
		buildingTrees += vegetation.ExpandRequests(mod->trees, frame, canPlace);
	}

	int zoneTrees = 0;
	for (auto& [name, zone] : zones) {
		ZoneMod* mod = zone ? zone->GetMod() : nullptr;
		if (!mod) continue;
		RandomScope scope(RandomRegistry::GetInstanceStream(mod));
		for (const auto& boundary : zone->GetBoundaryRoads()) {
			if (boundary.second) boundary.second->WarmArcLengthCache();
		}
		MOD_CALL(mod, mod->LayoutTrees(zone->GetDirection(), *zone, zone->GetBoundaryRoads()));
		Zone* host = zone;
		TreeFrame frame;
		frame.toLocal = [host](const PointParams& p) { return host->NorthPointToLocal(p); };
		frame.localToWorld = [host](float x, float y) { return host->LocalToWorld(x, y); };
		frame.rotation = zone->GetRotation();
		zoneTrees += vegetation.ExpandRequests(mod->trees, frame, canPlace);
	}

	// 绿化区：参考系是自己的包围盒(不旋转)，ratio相对包围盒宽高；多边形外的点由过滤器丢掉。
	int greenTrees = 0;
	for (Green* green : greens) {
		GreenMod* mod = green ? green->GetMod() : nullptr;
		if (!mod) continue;
		RandomScope scope(RandomRegistry::GetInstanceStream(mod));
		float gMinX, gMinY, gMaxX, gMaxY;
		green->GetBounds(gMinX, gMinY, gMaxX, gMaxY);
		TreeFrame frame;
		frame.toLocal = [gMinX, gMinY, gMaxX, gMaxY](const PointParams& p) {
			return std::make_pair(gMinX + p[0] * (gMaxX - gMinX) + p[1], gMinY + p[2] * (gMaxY - gMinY) + p[3]);
			};
		frame.localToWorld = [](float x, float y) { return std::make_pair(x, y); };
		const vector<float>& polygon = green->GetPolygon();
		auto greenCanPlace = [&canPlace, &polygon](float x, float y) { return PointInPolygon(polygon, x, y) && canPlace(x, y); };
		greenTrees += vegetation.ExpandRequests(mod->trees, frame, greenCanPlace);
	}

	debugf(DebugLevel::Log, "Vegetation road trees=%d, building trees=%d, zone trees=%d, green trees=%d, total=%d, meshes=%d.\n", roadTrees, buildingTrees, zoneTrees, greenTrees,
		(int)vegetation.GetTrees().size(), (int)vegetation.GetTreeAssets().size());
}

const Vegetation& Map::GetVegetation() const {
	return vegetation;
}

void Map::InitLamps() {
	CORE_RANDOM_SCOPE("core.map");
	int roadLamps = 0;
	if (roadnet) {
		roadnet->LayoutLamps();
		// 路网的参考系是整张地图：同InitVegetation，ratio相对地图宽高，不旋转。
		TreeFrame frame;
		frame.toLocal = [this](const PointParams& p) {
			return std::make_pair(p[0] * width + p[1], p[2] * height + p[3]);
			};
		frame.localToWorld = [](float x, float y) { return std::make_pair(x, y); };
		// 同InitVegetation：filterRoadPlants=false时只丢掉出图的点(桥上/隧道口的路灯也是路自己指定的)。
		bool filter = !roadnet->GetMod() || roadnet->GetMod()->filterRoadPlants;
		roadLamps = lamps.ExpandRequests(roadnet->GetLamps(), frame, [this, filter](float x, float y) {
			return filter ? CanPlaceTree(x, y) : CheckXY((int)floorf(x), (int)floorf(y)); });
	}
	// 树和灯都摆完了：行人出入口前面的清掉。
	int cleared = 0;
	for (const RoadsideSpot& spot : pedestrianAccessSpots) cleared += ClearRoadside(spot.road, spot.t, spot.side);
	debugf(DebugLevel::Log, "Lamps road lamps=%d, total=%d, blueprints=%d; cleared %d tree(s)/lamp(s) in front of %d pedestrian entrance(s).\n", roadLamps,
		(int)lamps.GetLamps().size(), (int)lamps.GetBlueprintPaths().size(), cleared, (int)pedestrianAccessSpots.size());
	pedestrianAccessSpots.clear();
}

int Map::ClearPlantsUnderRoads(const vector<const Route*>& routes,
	const function<float(const string&, const string&)>& plantHeight) {
	if (!plantHeight || vegetation.GetTrees().empty()) return 0;
	constexpr float kMinClearance = 0.05f; // 路面比植物根高出50cm以上才算在头顶上：贴地的路、路边的植物都不算
	constexpr float kSampleStep = 0.2f;    // 沿路每2米取一个点，折线近似曲线

	// 每种植物的高度只问一次，不到50cm的植物不可能被路压到，直接不查。
	const vector<TreeAsset>& assets = vegetation.GetTreeAssets();
	vector<float> heights(assets.size(), 0.f);
	bool anyTall = false;
	for (size_t i = 0; i < assets.size(); i++) {
		heights[i] = plantHeight(assets[i].assetPath, assets[i].animPath);
		anyTall = anyTall || heights[i] > kMinClearance;
	}
	if (!anyTall) return 0;

	// 头顶上可能有的东西：路网的每条路(半宽=路总宽/2)，加实例化、不借路网的线路轨道(半宽=轨道占地/2)，范围同桥墩的障碍。
	// 每条按kSampleStep切成带高度的小段，登记进它(按半宽外扩后)盖到的每个格子。
	struct Piece { float x0, y0, z0, x1, y1, z1, halfWidth; };
	vector<Piece> pieces;
	unordered_map<long long, vector<int>> cells;
	auto cellKey = [](int x, int y) { return (static_cast<long long>(x) << 32) ^ static_cast<unsigned int>(y); };
	auto addConnection = [&](const Connection& connection, float halfWidth) {
		int count = max(1, static_cast<int>(ceilf(connection.CalcDistance() / kSampleStep)));
		Node previous = connection.GetPoint(0.f);
		for (int i = 1; i <= count; i++) {
			Node current = connection.GetPoint(static_cast<float>(i) / static_cast<float>(count));
			Piece piece{ previous.GetX(), previous.GetY(), previous.GetZ(), current.GetX(), current.GetY(), current.GetZ(), halfWidth };
			int index = static_cast<int>(pieces.size());
			pieces.push_back(piece);
			int x0 = static_cast<int>(floorf(min(piece.x0, piece.x1) - halfWidth)), x1 = static_cast<int>(floorf(max(piece.x0, piece.x1) + halfWidth));
			int y0 = static_cast<int>(floorf(min(piece.y0, piece.y1) - halfWidth)), y1 = static_cast<int>(floorf(max(piece.y0, piece.y1) + halfWidth));
			for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) cells[cellKey(x, y)].push_back(index);
			previous = current;
		}
	};
	for (const Road* road : GetRoads()) if (road) addConnection(*road, road->GetTotalWidth() * 0.5f);
	for (const Route* route : routes) {
		if (!route || !route->ShouldInstantiate() || route->UsesRoadnet()) continue;
		for (const shared_ptr<TrackPath>& path : route->GetTrackPaths()) {
			if (!path) continue;
			for (const Connection* connection : path->connections) if (connection) addConnection(*connection, route->GetTrackWidth() * 0.5f);
		}
	}

	int removed = vegetation.RemoveIf([&](const TreeInstance& tree) {
		if (tree.assetIndex < 0 || tree.assetIndex >= static_cast<int>(heights.size())) return false;
		float height = heights[tree.assetIndex] * tree.scale;
		if (height <= kMinClearance) return false;
		auto it = cells.find(cellKey(static_cast<int>(floorf(tree.x)), static_cast<int>(floorf(tree.y))));
		if (it == cells.end()) return false;
		float root = SampleHeight(tree.x, tree.y);
		for (int index : it->second) {
			const Piece& piece = pieces[index];
			float dx = piece.x1 - piece.x0, dy = piece.y1 - piece.y0;
			float lengthSq = dx * dx + dy * dy;
			float u = lengthSq > 1e-12f ? ((tree.x - piece.x0) * dx + (tree.y - piece.y0) * dy) / lengthSq : 0.f;
			u = max(0.f, min(1.f, u));
			float ox = tree.x - (piece.x0 + dx * u), oy = tree.y - (piece.y0 + dy * u);
			if (ox * ox + oy * oy > piece.halfWidth * piece.halfWidth) continue;
			float z = piece.z0 + (piece.z1 - piece.z0) * u;
			if (z > root + kMinClearance && z < root + height) return true;
		}
		return false;
		});
	debugf(DebugLevel::Log, "Vegetation: removed %d plant(s) under roads/tracks (%d road pieces).\n", removed, static_cast<int>(pieces.size()));
	return removed;
}

int Map::ClearRoadside(Road* road, float t, int side) {
	constexpr float kHalfLength = 0.5f; // 沿路前后各5米
	if (!road || road->GetPedestrianLanes(side).empty()) return 0;

	Node base = road->GetPoint(t);
	float tx, ty, tz;
	road->GetTangent(t, tx, ty, tz);
	float length = sqrtf(tx * tx + ty * ty);
	if (length < 1e-6f) return 0;
	tx /= length; ty /= length;

	// 人行道的横向范围，从路的分界线往side那一侧量(同ComputeLaneAnchorPosition：side0在(-ty,tx)方向，整体按shift居中)。
	const float shift = (road->GetSideWidth(0) - road->GetSideWidth(1)) * 0.5f;
	const float sideSign = side == 0 ? 1.f : -1.f;
	const float outer = road->GetSideWidth(side);
	const float inner = outer - SumWidths(road->GetPedestrianLanes(side));
	auto hit = [&](float x, float y) {
		const float dx = x - base.GetX(), dy = y - base.GetY();
		if (fabsf(dx * tx + dy * ty) >= kHalfLength) return false;
		const float offset = (-dx * ty + dy * tx + shift) * sideSign;
		return offset >= inner && offset <= outer;
	};
	return vegetation.RemoveIf([&](const TreeInstance& tree) { return hit(tree.x, tree.y); })
		+ lamps.RemoveIf([&](const LampInstance& lamp) { return hit(lamp.x, lamp.y); });
}

void Map::GetSidewalkEdge(Road* road, float x, float y, float dirX, float dirY, float& outX, float& outY, float& outZ, float& outYaw) const {
	const float t = ProjectPointOntoRoad(road, x, y);
	Node base = road->GetPoint(t);
	float tx, ty, tz;
	road->GetTangent(t, tx, ty, tz);
	const float length = max(1e-6f, sqrtf(tx * tx + ty * ty));
	tx /= length; ty /= length;
	const int side = dirX * tx + dirY * ty >= 0.f ? 0 : 1;
	const float sideSign = side == 0 ? 1.f : -1.f;
	const float shift = (road->GetSideWidth(0) - road->GetSideWidth(1)) * 0.5f;
	const float offset = (road->GetSideWidth(side) - SumWidths(road->GetPedestrianLanes(side))) * sideSign - shift;
	outX = base.GetX() - ty * offset;
	outY = base.GetY() + tx * offset;
	outZ = base.GetZ();
	outYaw = atan2f(ty * sideSign, tx * sideSign);
}

const Lamps& Map::GetLamps() const {
	return lamps;
}

bool Map::CanPlaceTree(float x, float y) const {
	int ex = (int)floorf(x), ey = (int)floorf(y);
	if (!CheckXY(ex, ey)) return false;
	const Element& element = At(ex, ey);
	return !element.water.first && element.hatches.empty();
}

void Map::FlushPendingBuildingRoadAccess() {
	struct Entry {
		bool isVehicle;
		int side;
		int laneIndex;
		float t;
		Node* outsideNode;
		bool isExit; // 仅isVehicle==true时有意义
		bool useForwardSide; // 原请求的朝向，原样传给AddRoadAccessNode(单行道回退到对侧时不能由解析后的side反推)
		const void* owner;
	};
	unordered_map<Road*, vector<Entry>> grouped;
	// 按Road第一次出现的顺序处理：直接遍历grouped(键是Road*地址)会让AddRoadAccessNode分配的节点id和导航邻接表顺序每次运行不同。
	vector<Road*> roadOrder;
	for (const PendingRoadAccess& pending : pendingBuildingRoadAccess) {
		int side, laneIndex;
		if (!ResolveAccessLane(pending.road, pending.isVehicle, pending.useForwardSide, side, laneIndex)) continue;
		if (!grouped.count(pending.road)) roadOrder.push_back(pending.road);
		grouped[pending.road].push_back({ pending.isVehicle, side, laneIndex, pending.t, pending.outsideNode, pending.isExit, pending.useForwardSide, pending.owner });
	}
	pendingBuildingRoadAccess.clear();

	constexpr float kAccessOpeningWidth = 1.f; // 门洞大致宽度(地图单位)，供Forever层挖空，固定值不按具体门精细对应
	for (Road* road : roadOrder) {
		vector<Entry>& entries = grouped[road];
		// 同一条车道内按通行方向排序(side0 t升序，side1 t降序)，匹配BreakThroughLine"fromAnchor往通行方向前进"的约定；
		// 前三个键只是让车行/人行、各side、各车道的entry分组。
		sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
			if (a.isVehicle != b.isVehicle) return a.isVehicle < b.isVehicle;
			if (a.side != b.side) return a.side < b.side;
			if (a.laneIndex != b.laneIndex) return a.laneIndex < b.laneIndex;
			return a.side == 0 ? (a.t < b.t) : (a.t > b.t);
			});

		for (Entry& entry : entries) {
			Node* accessNode = AddRoadAccessNode(road, entry.t, entry.isVehicle,
				entry.useForwardSide, kAccessOpeningWidth);
			if (!accessNode) continue; // 这条Road两侧都没有对应类别车道，没法接，outsideNode保持孤立。
			if (entry.isVehicle && entry.owner) entityNav[entry.owner].openings.emplace_back(road, entry.t);

			if (!entry.isVehicle) {
				pedestrianAccessSpots.push_back({ road, entry.t, entry.side });
				Connection* conn = new Connection(*entry.outsideNode, *accessNode);
				pedestrianNavGraph.AddEdge(entry.outsideNode->GetId(), accessNode->GetId(), conn);
				pedestrianNavGraph.AddEdge(accessNode->GetId(), entry.outsideNode->GetId(), conn);
				continue;
			}

			// 车行单向：isExit(入度为0)方向"outsideNode->accessNode"
			// (车辆从building开到路上)；否则(出度为0，入口)方向"accessNode->outsideNode"
			// (车辆从路开进building)。
			Connection* conn = entry.isExit
				? new Connection(*entry.outsideNode, *accessNode)
				: new Connection(*accessNode, *entry.outsideNode);
			vehicleNavGraph.AddEdge(conn->GetStart().GetId(), conn->GetEnd().GetId(), conn);
		}
	}
}

void Map::FlushPendingPathRoadLinks() {
	// 划地时一块Lot的一条边只记了一条宿主Road，但这条边可能跨过好几段共线的Road(路在T字路口被拆成多段)，小路端点落在宿主之外时
	// ProjectT夹到宿主端点，锚点就全挤到宿主一端的路口上。这里按端点实际位置重新找宿主，见map.md"小路接入"。
	{
		vector<Road*> candidates = GetRoads();
		for (Road* pathRoad : GetPathRoads()) candidates.push_back(pathRoad);
		auto roadTolerance = [](const Road* road) { return road->GetTotalWidth() * 0.5f + 1.f; };
		auto distToChord = [](const Road* road, float px, float py) {
			Node a = road->GetStart(), b = road->GetEnd();
			float dx = b.GetX() - a.GetX(), dy = b.GetY() - a.GetY();
			float lenSq = dx * dx + dy * dy;
			float t = lenSq > 1e-12f ? ((px - a.GetX()) * dx + (py - a.GetY()) * dy) / lenSq : 0.f;
			t = max(0.f, min(1.f, t));
			return hypotf(a.GetX() + dx * t - px, a.GetY() + dy * t - py);
		};
		auto distToRoad = [](Road* road, float px, float py, float& outT) {
			outT = ProjectPointOntoRoad(road, px, py);
			Node q = road->GetPoint(outT);
			return hypotf(q.GetX() - px, q.GetY() - py);
		};
		for (PathRoadLink& link : pendingPathRoadLinks) {
			for (int end = 0; end < 2; end++) {
				Road*& host = end == 0 ? link.endRoad1 : link.endRoad2;
				float& hostT = end == 0 ? link.endT1 : link.endT2;
				if (!host || !link.road) continue;
				Node point = end == 0 ? link.road->GetStart() : link.road->GetEnd();
				float currentT;
				if (distToRoad(host, point.GetX(), point.GetY(), currentT) <= roadTolerance(host)) continue;

				Road* best = nullptr;
				float bestDist = 1e9f, bestT = 0.f;
				for (Road* candidate : candidates) {
					if (candidate == link.road || candidate == host) continue;
					if (distToChord(candidate, point.GetX(), point.GetY()) > roadTolerance(candidate) + 0.5f) continue;
					float candidateT;
					float dist = distToRoad(candidate, point.GetX(), point.GetY(), candidateT);
					if (dist <= roadTolerance(candidate) && dist < bestDist) { best = candidate; bestDist = dist; bestT = candidateT; }
				}
				if (!best) continue; // 附近没有别的路能接：保持原宿主(退化成宿主端点)

				// 划地时给原宿主挖的路缘开口跟着搬到新宿主上。
				if (!host->IsPathRoad()) {
					RoadOpening moved;
					bool found = false;
					for (const RoadOpening& opening : host->GetOpenings()) {
						if (opening.isVehicle && fabsf(opening.t - hostT) < 1e-5f) { moved = opening; found = true; break; }
					}
					if (found) {
						host->RemoveOpening(hostT, true);
						if (!best->IsPathRoad()) { moved.t = bestT; best->AddOpening(moved); }
					}
				}
				host = best;
				hostT = bestT;
			}
		}
	}

	struct Touch {
		Road* road;
		int side;
		float t;
		size_t linkIndex;
	};
	vector<Touch> touches;
	for (size_t i = 0; i < pendingPathRoadLinks.size(); i++) {
		const PathRoadLink& link = pendingPathRoadLinks[i];
		if (link.endRoad1) {
			touches.push_back({ link.endRoad1, ResolveNearSide(link.road, true, link.endRoad1, link.endT1), link.endT1, i });
		}
		if (link.endRoad2) {
			touches.push_back({ link.endRoad2, ResolveNearSide(link.road, false, link.endRoad2, link.endT2), link.endT2, i });
		}
	}

	// 按(road,side)分组，组内按这条贯通线自己的通行方向排序：side0沿Start->End(t升序)，
	// side1沿End->Start(t降序)——和FlushPendingBuildingRoadAccess同一个规则。
	map<pair<Road*, int>, vector<Touch>> groups;
	for (const Touch& touch : touches) groups[{touch.road, touch.side}].push_back(touch);
	for (auto& [key, group] : groups) {
		int side = key.second;
		sort(group.begin(), group.end(), [side](const Touch& a, const Touch& b) {
			return side == 0 ? a.t < b.t : a.t > b.t;
			});
	}

	// 一条link占两个touch(可能落在不同host road上)，两端必须在同一次ConnectPathRoad里处理，不能把touch当独立工作项排序，
	// 所以用Kahn拓扑排序：每组内相邻touch形成"前者所属link先处理"的依赖边。出现环(只有很反常的路网几何)时剩余部分按原始顺序追加，不阻塞。
	size_t n = pendingPathRoadLinks.size();
	vector<vector<size_t>> adj(n);
	vector<int> indegree(n, 0);
	for (auto& [key, group] : groups) {
		for (size_t i = 1; i < group.size(); i++) {
			size_t from = group[i - 1].linkIndex;
			size_t to = group[i].linkIndex;
			if (from == to) continue;
			adj[from].push_back(to);
			indegree[to]++;
		}
	}

	// 小路接在另一条小路上时，被接的小路自己的贯通线（throughLines）要先建好，否则BreakThroughLine找不到线段返回nullptr，
	// 这一端退化成孤立锚点、整条小路及其上的建筑从行人图里脱开。所以host小路的link必须先于挂在它上面的link。
	// hardAdj：小路挂小路的硬依赖(宿主link必须先建)；adj里的组内相邻只是软顺序。软顺序在相邻小路互相交叉时很容易成环(实测一个城市上千条link几乎全卡在环里)，
	// 所以环里按"硬依赖已满足、软入度最小"逐个破环，绝不能先于宿主小路处理挂在它上面的link。
	vector<vector<size_t>> hardAdj(n);
	vector<int> hardIn(n, 0);
	unordered_map<Road*, size_t> linkOfRoad;
	for (size_t i = 0; i < n; i++) linkOfRoad[pendingPathRoadLinks[i].road] = i;
	for (size_t i = 0; i < n; i++) {
		const PathRoadLink& link = pendingPathRoadLinks[i];
		for (Road* host : { link.endRoad1, link.endRoad2 }) {
			if (!host || !host->IsPathRoad()) continue;
			auto it = linkOfRoad.find(host);
			if (it == linkOfRoad.end() || it->second == i) continue;
			adj[it->second].push_back(i);
			indegree[i]++;
			hardAdj[it->second].push_back(i);
			hardIn[i]++;
		}
	}

	vector<bool> done(n, false);
	vector<size_t> order;
	order.reserve(n);
	queue<size_t> ready;
	for (size_t i = 0; i < n; i++) if (indegree[i] == 0) ready.push(i);
	size_t processed = 0;
	auto finish = [&](size_t cur) {
		done[cur] = true;
		order.push_back(cur);
		processed++;
		for (size_t next : adj[cur]) {
			if (!done[next] && --indegree[next] == 0) ready.push(next);
		}
		for (size_t next : hardAdj[cur]) hardIn[next]--;
	};
	while (processed < n) {
		while (!ready.empty()) {
			size_t cur = ready.front();
			ready.pop();
			if (done[cur]) continue;
			finish(cur);
		}
		if (processed >= n) break;
		size_t pick = n;
		for (int pass = 0; pass < 2 && pick == n; pass++) {
			for (size_t i = 0; i < n; i++) {
				if (done[i] || (pass == 0 && hardIn[i] > 0)) continue;
				if (pick == n || indegree[i] < indegree[pick]) pick = i;
			}
		}
		finish(pick);
	}

	for (size_t idx : order) {
		ConnectPathRoad(pendingPathRoadLinks[idx]);
	}
	pendingPathRoadLinks.clear();
}

const unordered_map<string, Zone*>& Map::GetZones() const {
	return zones;
}

const unordered_map<string, Building*>& Map::GetBuildings() const {
	return buildings;
}

int Map::ComputeAccommodationTarget() const {
	int capacity = 0;
	int residenceRooms = 0;
	for (auto& [name, building] : buildings) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) {
			if (room && room->IsResidence()) {
				capacity += room->ResidenceCapacity();
				residenceRooms++;
			}
		}
	}
	// 累计容量不到住宅房间数的两倍(房间普遍很小)时，按"每间住宅房间一个人"算，保证每间
	// 房至少有人住；否则维持累计容量的一半。
	if (capacity < residenceRooms * 2) return residenceRooms;
	return capacity / 2;
}

int Map::ComputeWorkCapacity() const {
	int capacity = 0;
	for (auto& [name, building] : buildings) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) {
			if (room && room->IsWorkspace()) capacity += room->WorkspaceCapacity() * 2; // 容量=满编，最多可超编到2倍
		}
	}
	return capacity;
}

void Map::SettleCitizen(Citizen* citizen, Room* room) {
	if (!citizen || !room) return;
	Building* building = room->GetParentBuilding();
	citizen->SetRoom(room);
	citizen->SetCurrentRoom(room);
	citizen->SetBuilding(building);
	if (building) {
		citizen->SetZone(building->GetParentZone());
		citizen->SetLot(building->GetParentLot());
	}
	room->AddResident(citizen);
}

void Map::MoveCitizen(Citizen* citizen, Room* newHome) {
	if (!citizen || !newHome) return;
	if (Room* oldHome = citizen->GetRoom()) oldHome->RemoveResident(citizen);
	citizen->EndWalk();
	citizen->SetCurrentGreen(nullptr, -1);
	citizen->ClearPosition();
	SettleCitizen(citizen, newHome);
	if (Job* job = citizen->GetJob()) job->SetOccupant(citizen); // 只是刷新工作脚本里的home地址
}

Room* Map::PickVacantResidence() const {
	// 和Immigration::Daily收集空房的方式一样(同一张buildings表、同样的"没有任何户"判定)。
	vector<Room*> vacancies;
	for (const auto& [name, building] : buildings) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) {
			if (room && room->IsResidence() && room->GetHouseholds().empty()) vacancies.push_back(room);
		}
	}
	if (vacancies.empty()) return nullptr;
	return vacancies[GetRandom(static_cast<int>(vacancies.size()))];
}

vector<Citizen*> Map::EvictResidents(Room* room, const Citizen* controlled) {
	CORE_RANDOM_SCOPE("core.map");
	vector<Citizen*> moved;
	if (!room) return moved;
	// 搬走会改户表和成员表(户空了就删掉)，遍历拷贝。
	const vector<Household*> households = room->GetHouseholds();
	for (Household* household : households) {
		if (household->HasStoryMember() || (controlled && household->Contains(controlled))) continue;
		// room自己还有这一户，不会被当成空房选中。
		Room* target = PickVacantResidence();
		if (!target) {
			vector<Room*> shared;
			for (const auto& [name, building] : buildings) {
				if (!building) continue;
				for (Room* candidate : building->GetRooms()) {
					if (candidate && candidate != room && candidate->IsResidence() && !candidate->HasStoryResident()) shared.push_back(candidate);
				}
			}
			if (!shared.empty()) target = shared[GetRandom(static_cast<int>(shared.size()))];
		}
		if (!target) {
			debugf(DebugLevel::Warning, "exclusive home %s: no other residence for its current residents, they stay.\n", room->GetAddress().c_str());
			break;
		}
		const vector<Citizen*> members = household->GetMembers();
		for (Citizen* member : members) {
			if (!member) continue;
			MoveCitizen(member, target);
			// 死着等复活的人只改家，不让他出现在新家里。
			if (member->IsActive()) moved.push_back(member);
			else member->SetCurrentRoom(nullptr);
		}
	}
	return moved;
}

void Map::BuildEstateAssets() {
	CORE_RANDOM_SCOPE("core.map");
	// 旧资产先从各自所有者的列表里摘掉再delete(所有者列表不拥有它们)。
	for (EstateAsset* asset : estateAssets) {
		if (asset->GetOwner()) asset->GetOwner()->RemoveAsset(asset);
		delete asset;
	}
	estateAssets.clear();
	statedEstateAssets.clear();

	auto add = [this](EstateAsset* asset) {
		estateAssets.push_back(asset);
		if (asset->GetOwner()) asset->GetOwner()->AddAsset(asset);
		else statedEstateAssets.push_back(asset);
	};
	// owner/stated互斥，两者都没有=没有归属。"同值"=和上一级归属一样(整体下放写进来的)，不再单独建资产。
	auto owned = [](Citizen* owner, bool stated) { return owner != nullptr || stated; };
	auto same = [](Citizen* ownerA, bool statedA, Citizen* ownerB, bool statedB) {
		return ownerA == ownerB && statedA == statedB;
	};

	for (auto& [name, zone] : zones) {
		if (zone && owned(zone->GetOwner(), zone->GetStated())) add(new EstateAsset(zone, zone->GetOwner()));
	}
	for (auto& [name, building] : buildings) {
		if (!building || !owned(building->GetOwner(), building->GetStated())) continue;
		Zone* zone = building->GetParentZone();
		if (zone && same(zone->GetOwner(), zone->GetStated(), building->GetOwner(), building->GetStated())) continue;
		add(new EstateAsset(building, building->GetOwner()));
	}
	for (auto& [name, building] : buildings) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) {
			if (!room || !owned(room->GetOwner(), room->GetStated())) continue;
			if (same(building->GetOwner(), building->GetStated(), room->GetOwner(), room->GetStated())) continue;
			add(new EstateAsset(room, room->GetOwner()));
		}
	}
}

void Map::Checkin(const Populace& populace) {
	CORE_RANDOM_SCOPE("core.map");
	constexpr int kProbabilityScale = 100;
	constexpr int kZoneOwnershipChance = 2; // zone整体归一个随机成年人私有的百分比概率
	constexpr int kBuildingOwnershipChance = 5; // building整体归一个随机成年人私有的百分比概率
	// 公有(政府拥有)的概率写在各自的mod里(ZoneMod/BuildingMod::stateOwnedChance，小数[0,1])，
	// 这里换算成百分数和上面的ownership chance在同一个刻度上比较。
	auto statedPercent = [](float chance) { return static_cast<int>(lround(chance * 100.f)); };

	int currentYear = populace.GetCurrentYear();

	vector<Citizen*> adults;
	for (Citizen* citizen : populace.GetCitizens()) {
		if (citizen && citizen->GetAge(currentYear) >= kAdultAge) {
			adults.push_back(citizen);
		}
	}
	if (adults.empty()) return;

	// 房产归属：Zone->Building->Room逐级下探，每级三选一(整体公有/整体私有/下探各自决定)，详见map.md"房产归属与住处分配"。
	auto resolveBuildingOwnership = [&adults, kProbabilityScale, kBuildingOwnershipChance,
		statedPercent](Building* building) {
		int kBuildingStatedChance = building->GetMod() ? statedPercent(building->GetMod()->stateOwnedChance) : 0;
		int roll = GetRandom(kProbabilityScale);
		if (roll < kBuildingStatedChance) {
			building->SetStated(true);
			for (Room* room : building->GetRooms()) {
				if (room) room->SetStated(true);
			}
		}
		else if (roll < kBuildingStatedChance + kBuildingOwnershipChance) {
			Citizen* buildingOwner = adults[GetRandom(static_cast<int>(adults.size()))];
			building->SetOwner(buildingOwner);
			for (Room* room : building->GetRooms()) {
				if (room) room->SetOwner(buildingOwner);
			}
		}
		else {
			// 整栋building没有统一归属，每个room各自独立随机分配——building/zone的
			// owner/stated保持默认值(nullptr/false)，不需要显式重置，见building.h/
			// zone.h的owner/stated设计说明。
			for (Room* room : building->GetRooms()) {
				if (room) room->SetOwner(adults[GetRandom(static_cast<int>(adults.size()))]);
			}
		}
	};

	for (auto& [zoneName, zone] : zones) {
		if (!zone) continue;
		int kZoneStatedChance = zone->GetMod() ? statedPercent(zone->GetMod()->stateOwnedChance) : 0;
		int roll = GetRandom(kProbabilityScale);
		if (roll < kZoneStatedChance) {
			zone->SetStated(true);
			for (Building* building : zone->GetInternalBuildings()) {
				if (!building) continue;
				building->SetStated(true);
				for (Room* room : building->GetRooms()) {
					if (room) room->SetStated(true);
				}
			}
		}
		else if (roll < kZoneStatedChance + kZoneOwnershipChance) {
			Citizen* zoneOwner = adults[GetRandom(static_cast<int>(adults.size()))];
			zone->SetOwner(zoneOwner);
			for (Building* building : zone->GetInternalBuildings()) {
				if (!building) continue;
				building->SetOwner(zoneOwner);
				for (Room* room : building->GetRooms()) {
					if (room) room->SetOwner(zoneOwner);
				}
			}
		}
		else {
			for (Building* building : zone->GetInternalBuildings()) {
				if (building) resolveBuildingOwnership(building);
			}
		}
	}

	// 不属于任何zone的独立building各走一遍building级归属；zone内的building已在上面处理过，不能再骰一次覆盖zone级归属。
	for (auto& [buildingName, building] : buildings) {
		if (!building || building->GetParentZone()) continue;
		resolveBuildingOwnership(building);
	}

	// 分配住处：和"房产归属"是两个独立的关注点——一个room的owner是谁、和谁实际住在
	// 里面(households/occupants)完全无关(可以理解成"租房")，所以这里单独重新扫一遍所有
	// 住宅room建名额池，不复用上面归属循环的中间状态。
	vector<Room*> pool;
	for (auto& [name, building] : buildings) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) {
			if (room && room->IsResidence()) {
				pool.push_back(room);
			}
		}
	}

	// 人和房间的关系是3个独立概念(见room.h)：这里的"家"(GetRoom()/households)和"当前物理
	// 位置"(GetCurrentRoom()/occupants)对citizen来说初始状态天然重合(刚分配住处，人也
	// 就在那)，但存储上必须分开写，为将来"人在家但当前不在自己房间里"这类场景预留。
	auto moveIn = [this](Citizen* citizen, Room* room) { SettleCitizen(citizen, room); };

	// 只有成年citizen各自随机抽一个room名额(swap-remove)，一个家庭消费一个名额；配偶以90%概率(GetRandom(10)>0)跟着搬进同一间，
	// 未成年子女无条件一起搬。未成年citizen不独立抽房间。
	for (Citizen* citizen : adults) {
		if (citizen->GetRoom()) continue; // 已经被配偶那边带着分到房间了
		if (pool.empty()) break;

		int index = GetRandom(static_cast<int>(pool.size()));
		Room* room = pool[index];
		moveIn(citizen, room);

		Citizen* spouse = citizen->GetSpouse();
		if (spouse && !spouse->GetRoom() && GetRandom(10) > 0) {
			moveIn(spouse, room);
		}

			// 子女搬进同一间不依赖配偶是否同住，否则单亲家庭(或配偶没通过90%判定)的孩子会永远分不到房间。
		for (Citizen* child : citizen->GetChildren()) {
			if (child && !child->GetRoom() && child->GetAge(currentYear) < kAdultAge) {
				moveIn(child, room);
			}
		}

		pool[index] = pool.back();
		pool.pop_back();
	}

	// 没有父母带着住进来的未成年人(父母在人口生成时没物化成市民)：兄弟姐妹(RELATIVE_SIBLING亲属经历)一组，
	// 每组抽一个名额合住一间，自成一户(Household::IsRelatedTo认兄弟姐妹)。没有兄弟姐妹的一个人住一间。2026-12-12。
	vector<Citizen*> homeless;
	for (Citizen* citizen : populace.GetCitizens()) {
		if (citizen && !citizen->GetRoom() && citizen->GetAge(currentYear) < kAdultAge) homeless.push_back(citizen);
	}
	for (Citizen* orphan : homeless) {
		if (orphan->GetRoom()) continue; // 已经跟着兄弟姐妹住进去了
		if (pool.empty()) break;
		int index = GetRandom(static_cast<int>(pool.size()));
		Room* room = pool[index];
		vector<Citizen*> group = { orphan };
		moveIn(orphan, room);
		for (size_t k = 0; k < group.size(); k++) {
			for (const Experience* experience : group[k]->GetExperiences()) {
				if (experience->GetCategory() != RELATIONSHIP_KINSHIP) continue;
				const KinshipExperience* kin = static_cast<const KinshipExperience*>(experience);
				Citizen* sibling = kin->GetOther();
				if (kin->GetRelativeType() != RELATIVE_SIBLING || !sibling || sibling->GetRoom() ||
					sibling->GetAge(currentYear) >= kAdultAge) continue;
				moveIn(sibling, room);
				group.push_back(sibling);
			}
		}
		pool[index] = pool.back();
		pool.pop_back();
	}
}

bool Map::AddZone(Zone* zone) {
	if (!zone) return false;
	if (zones.find(zone->GetName()) != zones.end()) {
		debugf(DebugLevel::Warning, "Duplicate zone name \"%s\", rejected.\n", zone->GetName().data());
		return false;
	}
	zones[zone->GetName()] = zone;
	return true;
}

bool Map::AddBuilding(Building* building) {
	if (!building) return false;
	if (buildings.find(building->GetName()) != buildings.end()) {
		debugf(DebugLevel::Warning, "Duplicate building name \"%s\", rejected.\n", building->GetName().data());
		return false;
	}
	buildings[building->GetName()] = building;
	return true;
}

Zone* Map::GetZone(const string& name) const {
	auto it = zones.find(name);
	return it != zones.end() ? it->second : nullptr;
}

Building* Map::GetBuilding(const string& name) const {
	auto it = buildings.find(name);
	return it != buildings.end() ? it->second : nullptr;
}

Zone* Map::LocateZone(const string& address) const {
	istringstream iss(address);
	string road;
	int index;
	string zoneName;
	if (!(iss >> road >> index >> zoneName)) return nullptr;
	Lot* lot = LocateLot(road, index);
	if (!lot) return nullptr;
	for (auto& [name, zone] : zones) {
		if (zone && zone->GetParentLot() == lot && name == zoneName) return zone;
	}
	return nullptr;
}

namespace {
	// 两个Lot是不是同一块地：指针相同，或者地址相同——自适应占位的子块沿用了顶层Lot的地址
	// (见InitBuildings)，building的parentLot是子块，LocateLot(road,index)返回的是顶层Lot。
	bool SameBlock(const Lot* a, const Lot* b) {
		if (a == b) return true;
		if (!a || !b) return false;
		const auto& x = a->GetAddresses();
		const auto& y = b->GetAddresses();
		return !x.empty() && !y.empty() && x.front() == y.front();
	}
}

Building* Map::LocateBuilding(const string& address) const {
	istringstream iss(address);
	string road;
	int index;
	if (!(iss >> road >> index)) return nullptr;
	vector<string> rest;
	string token;
	while (iss >> token) rest.push_back(token);
	if (rest.empty()) return nullptr;
	Lot* lot = LocateLot(road, index);
	if (!lot) return nullptr;

	if (rest.size() == 1) {
		// "<road> <index> <buildingName>"：直接落在这个lot上、没有parentZone的building
		const string& buildingName = rest[0];
		// buildings按名字做key：直接查，不要遍历全图(每次LocateRoom都扫上万栋建筑会让批量派任务卡很久)。
		auto found = buildings.find(buildingName);
		if (found != buildings.end()) {
			Building* building = found->second;
			if (building && SameBlock(building->GetParentLot(), lot) && !building->GetParentZone()) return building;
		}
		return nullptr;
	}
	// "<road> <index> <zoneName> <buildingName>"：先定位zone，再在这个zone里找building
	Zone* zone = nullptr;
	auto zoneFound = zones.find(rest[0]);
	if (zoneFound != zones.end() && zoneFound->second && zoneFound->second->GetParentLot() == lot) zone = zoneFound->second;
	if (!zone) return nullptr;
	const string& buildingName = rest[1];
	for (Building* building : zone->GetInternalBuildings()) {
		if (building && building->GetName() == buildingName) return building;
	}
	return nullptr;
}

Room* Map::LocateRoom(const string& address) const {
	istringstream iss(address);
	vector<string> tokens;
	string token;
	while (iss >> token) tokens.push_back(token);
	if (tokens.size() < 3) return nullptr; // 最短"<road> <index> <number>"都凑不齐

	const string& number = tokens.back();
	ostringstream buildingAddress;
	for (size_t i = 0; i + 1 < tokens.size(); i++) {
		if (i > 0) buildingAddress << ' ';
		buildingAddress << tokens[i];
	}
	Building* building = LocateBuilding(buildingAddress.str());
	if (!building) return nullptr;

	for (Room* room : building->GetRooms()) {
		if (room && room->GetNumber() == number) return room;
	}
	return nullptr;
}

const vector<Green*>& Map::GetGreens() const {
	return greens;
}

Green* Map::GetGreen(const string& name) const {
	for (Green* green : greens) {
		if (green && green->GetName() == name) return green;
	}
	return nullptr;
}

Green* Map::LocateGreen(const string& address, int& circleIndex) const {
	circleIndex = -1;
	istringstream iss(address);
	vector<string> tokens;
	string token;
	while (iss >> token) tokens.push_back(token);
	// "<路名> -1 <绿化名>" 或 "<路名> -1 <绿化名> <圆序号>"
	if (tokens.size() < 3 || tokens.size() > 4 || tokens[1] != "-1") return nullptr;
	Green* green = GetGreen(tokens[2]);
	if (!green || !green->IsLinked()) return nullptr;
	if (tokens.size() == 4) {
		char* end = nullptr;
		long index = strtol(tokens[3].c_str(), &end, 10);
		if (end == tokens[3].c_str() || *end != '\0') return nullptr;
		if (index < 0 || index >= static_cast<long>(green->GetCircles().size())) return nullptr;
		circleIndex = static_cast<int>(index);
	}
	return green;
}

vector<Road*> Map::GetPathRoads() const {
	vector<Road*> result;
	for (Lot* lot : GetLots()) {
		for (Road* r : lot->GetPathRoads()) {
			result.push_back(r);
		}
	}
	return result;
}

const TransitData& Map::GetTransit() const {
	static const TransitData empty;
	return roadnet ? roadnet->GetTransit() : empty;
}

int Map::GetPresetIndexOfBuilding(const Building* building) const {
	auto it = presetOfBuilding.find(building);
	return it == presetOfBuilding.end() ? -1 : it->second;
}

const string& Map::GetPresetNameOfBuilding(const Building* building) const {
	static const string empty;
	auto it = presetNameOfBuilding.find(building);
	return it == presetNameOfBuilding.end() ? empty : it->second;
}

const string& Map::GetPathRoadMaterial() const {
	static const string empty;
	return roadnet ? roadnet->GetPathRoadMaterial() : empty;
}

bool Map::ResolveAccessLane(Road* road, bool isVehicle, bool useForwardSide, int& outSide, int& outLaneIndex) {
	if (!road) return false;

	int requestedSide = useForwardSide ? 0 : 1;
	const vector<float>& requestedLanes = isVehicle ? road->GetVehicleLanes(requestedSide) : road->GetPedestrianLanes(requestedSide);
	const vector<float>& oppositeLanes = isVehicle ? road->GetVehicleLanes(1 - requestedSide) : road->GetPedestrianLanes(1 - requestedSide);

		// 单行道：请求的side没有对应类别车道但对侧有时，useForwardSide改按"要最靠右(true)/最靠左(false)的车道"重新解释，
		// 实际车道从对侧取，见map.md"导航图与贯通线"。两侧都没有车道返回false。
	int side;
	if (!requestedLanes.empty()) {
		side = requestedSide;
	}
	else if (!oppositeLanes.empty()) {
		side = 1 - requestedSide;
	}
	else {
		return false;
	}
	const vector<float>& lanes = isVehicle ? road->GetVehicleLanes(side) : road->GetPedestrianLanes(side);
	const vector<float>& otherSideLanes = isVehicle ? road->GetVehicleLanes(1 - side) : road->GetPedestrianLanes(1 - side);
	bool oneWay = otherSideLanes.empty();

	float sideSign = (side == 0) ? 1.f : -1.f;
	float shift = (road->GetSideWidth(0) - road->GetSideWidth(1)) * 0.5f;

	// 车道选择：双向路固定最外侧车道(新访问点代表外侧车道)；单行路按useForwardSide选居中后(见roadnet.md"车道居中")
	// 有符号偏移最大(true，最靠右)/最小(false，最靠左)的车道。
	int laneIndex = 0;
	if (lanes.size() >= 2) {
		if (oneWay) {
			float bestOffset = 0.f;
			bool first = true;
			for (int i = 0; i < static_cast<int>(lanes.size()); i++) {
				float candidate = LaneCenterOffset(lanes, i) * sideSign - shift;
				bool better = first || (useForwardSide ? (candidate > bestOffset) : (candidate < bestOffset));
				if (better) {
					bestOffset = candidate;
					laneIndex = i;
					first = false;
				}
			}
		}
		else {
			laneIndex = static_cast<int>(lanes.size()) - 1;
		}
	}

	outSide = side;
	outLaneIndex = laneIndex;
	return true;
}

Node* Map::AddRoadAccessNode(Road* road, float t, bool isVehicle, bool useForwardSide, float openingWidth) {
	if (!road) return nullptr;

	int side, laneIndex;
	if (!ResolveAccessLane(road, isVehicle, useForwardSide, side, laneIndex)) return nullptr;

	// 世界坐标必须用ComputeLaneAnchorPosition算：人行道在同侧车行+停车道外侧，不能直接从中轴线量。
	auto [nx, ny] = ComputeLaneAnchorPosition(road, t, isVehicle, side, laneIndex);
	Node basePoint = road->GetPoint(t);

	Node* newNode = BreakThroughLine(road, isVehicle, side, laneIndex, nx, ny, basePoint.GetZ());
	if (!newNode) return nullptr;

	// 行人出入口不给道路开口(只接导航图)，只有车行出入口才在路缘上挖口。
	if (isVehicle) {
		RoadOpening opening;
		opening.t = t;
		opening.width = openingWidth;
		// 记真正落到的side(不是请求朝向：单行道请求落在空侧会回退到对侧)，渲染据此只在这一侧开口。
		opening.forwardSide = (side == 0);
		opening.isVehicle = isVehicle;
		road->AddOpening(opening);
	}

	return newNode;
}

Node* Map::BreakThroughLine(Road* road, bool isVehicle, int side, int laneIndex, float worldX, float worldY, float worldZ) {
	if (!road || laneIndex < 0) return nullptr;

	// kThroughLineEps是t比较的浮点容差；kThroughLineReuseDistSq：断点离既有端点不到约10cm时直接复用该node，不新建重合的node。
	constexpr float kThroughLineEps = 1e-4f;
	constexpr float kThroughLineReuseDistSq = 0.0001f;

	float breakT = ProjectPointOntoRoad(road, worldX, worldY);
	int idx = (isVehicle ? 0 : 2) + side;
	vector<ThroughLine>& lines = throughLines[road][idx];

	// 找laneIndex匹配且[tLo,tHi]跨过breakT的那一段，只认t范围，与调用顺序无关，见map.md"导航图与贯通线"。
	int foundIdx = -1;
	for (int i = 0; i < static_cast<int>(lines.size()); i++) {
		if (lines[i].laneIndex != laneIndex) continue;
		if (breakT >= lines[i].tLo - kThroughLineEps && breakT <= lines[i].tHi + kThroughLineEps) {
			foundIdx = i;
			break;
		}
	}
	if (foundIdx < 0) return nullptr; // laneIndex存在的话理论上应该总有一段覆盖[0,1]

	ThroughLine seg = lines[foundIdx];
	Node* nodeAtLo = (side == 0) ? seg.fromAnchor : seg.toAnchor;
	Node* nodeAtHi = (side == 0) ? seg.toAnchor : seg.fromAnchor;

	auto closeEnough = [&](Node* n) {
		float dx = n->GetX() - worldX, dy = n->GetY() - worldY;
		return dx * dx + dy * dy < kThroughLineReuseDistSq;
		};
	if (closeEnough(nodeAtLo)) return nodeAtLo;
	if (closeEnough(nodeAtHi)) return nodeAtHi;

	// 真正拆分：删掉这一段的旧edge（连图上的边一起删），从vector里移除这一段。
	lines.erase(lines.begin() + foundIdx);
	auto& graph = isVehicle ? vehicleNavGraph : pedestrianNavGraph;
	if (seg.edge) {
		RemoveGraphEdgeOneWay(graph, seg.fromAnchor->GetId(), seg.toAnchor->GetId());
		if (!isVehicle) {
			RemoveGraphEdgeOneWay(graph, seg.toAnchor->GetId(), seg.fromAnchor->GetId());
		}
		delete seg.edge;
	}

	Node* newNode = new Node(isVehicle ? "vehicle" : "pedestrian", worldX, worldY, worldZ);
	navAnchorNodes.push_back(newNode);
	auto internalOwner = internalRoadOwner.find(road);
	if (internalOwner != internalRoadOwner.end()) entityNav[internalOwner->second].nodes.push_back(newNode);

	// 按tLo->tHi方向建两条新Connection（side==0方向沿t递增，fromAnchor在tLo端；side==1
	// 反过来，fromAnchor在tHi端），同时登记进lines，构成这条车道链上更细的两段。
	auto makeSeg = [&](Node* from, Node* to, float tA, float tB) {
		Connection* c = MakeLaneConnection(road, isVehicle, side, laneIndex, from, to);
		graph.AddEdge(from->GetId(), to->GetId(), c);
		if (!isVehicle) graph.AddEdge(to->GetId(), from->GetId(), c);
		lines.push_back({ c, from, to, laneIndex, tA, tB });
		};
	if (side == 0) {
		makeSeg(nodeAtLo, newNode, seg.tLo, breakT);
		makeSeg(newNode, nodeAtHi, breakT, seg.tHi);
	}
	else {
		makeSeg(nodeAtHi, newNode, breakT, seg.tHi);
		makeSeg(newNode, nodeAtLo, seg.tLo, breakT);
	}

	return newNode;
}

vector<float> Map::LaneSplitKnots(Road* road, float tA, float tB) {
	vector<float> out;
	if (!road || road->GetControls().empty() || tB - tA < 1e-4f) return out;
	float unit = road->GetUnit(), total = road->CalcDistance();
	if (unit <= 0.f || total <= 0.f) return out;

	// 和UE路面/园区围墙/内部道路/轨道共用MapGeometry::FitTileCount；在[tA,tB]上按t等分(t本身是弧长参数)，
	// 网格点就是路面单元的接缝。开口会把路面切成几段各自重新分节，这里不跟(静态没法知道)，只是大致对齐。
	float rangeLen = total * (tB - tA);
	int n = MapGeometry::FitTileCount(rangeLen, unit);
	if (n <= 1) return out;

	auto heading = [&](float t) {
		float dx, dy, dz;
		road->GetTangent(t, dx, dy, dz);
		return atan2f(dy, dx);
	};
	auto gridT = [&](int k) { return tA + (tB - tA) * static_cast<float>(k) / n; };
	constexpr float kMaxTurn = 0.15f;  // 一段内累计转角上限(弧度，约9度)：二次Bezier拟合在这个转角内误差可以忽略
	constexpr int kMaxTiles = 12;      // 一段最多包含的路面单元数(S形坡道的高度变化也靠它限制)

	int startK = 0;
	float startHeading = heading(gridT(0));
	int k = 1;
	while (k < n) {
		float turn = fabsf(heading(gridT(k)) - startHeading);
		if (turn > 3.14159265f) turn = 2.f * 3.14159265f - turn;
		if (turn > kMaxTurn || k - startK > kMaxTiles) {
			int b = (k - 1 > startK) ? k - 1 : k; // 超限的前一个网格点作为拆分点；一个单元本身就超限则只能在这里拆
			out.push_back(gridT(b));
			startK = b;
			startHeading = heading(gridT(b));
			if (b == k) k++;
			continue;
		}
		k++;
	}
	return out;
}

Connection* Map::MakeLaneConnection(Road* road, bool isVehicle, int side, int laneIndex, Node* from, Node* to) const {
	Connection* c = new Connection(*from, *to);
	if (!road || road->GetControls().empty()) return c;
	float ta = ProjectPointOntoRoad(road, from->GetX(), from->GetY());
	float tb = ProjectPointOntoRoad(road, to->GetX(), to->GetY());
	if (fabsf(tb - ta) < 1e-3f) return c;
	// 二次Bezier经过车道中心线在两端中间t处的点M：控制点 = 2M - (P0+P2)/2(u=0.5时曲线正好过M)。z同理，坡道上高度也跟着。
	float tm = (ta + tb) * 0.5f;
	auto [mx, my] = ComputeLaneAnchorPosition(road, tm, isVehicle, side, laneIndex);
	float mz = road->GetPoint(tm).GetZ();
	float cx = 2.f * mx - 0.5f * (from->GetX() + to->GetX());
	float cy = 2.f * my - 0.5f * (from->GetY() + to->GetY());
	float cz = 2.f * mz - 0.5f * (from->GetZ() + to->GetZ());
	c->AddControls({ { Node("lane_ctrl", cx, cy, cz), 1.f } });
	return c;
}

Node* Map::MakeIsolatedAnchor(float worldX, float worldY, float worldZ, const char* category) {
	Node* node = new Node(category, worldX, worldY, worldZ);
	navAnchorNodes.push_back(node);
	return node;
}

pair<float, float> Map::ComputeLaneAnchorPosition(Road* road, float t, bool isVehicle, int side, int laneIndex) const {
	Node basePoint = road->GetPoint(t);
	float tdx, tdy, tdz;
	road->GetTangent(t, tdx, tdy, tdz);
	float tlen = sqrtf(tdx * tdx + tdy * tdy);
	if (tlen < 1e-6f) tlen = 1.f;
	// 本项目世界坐标+Y=南，右手边公式是(-tdy,tdx)，不是+Y=北时的(tdy,-tdx)(朝南(0,1)时右手边是西(-1,0))。
	// map.cpp/roadnet.cpp里所有用到perp0的地方必须保持一致，否则路口/zone出入口/小路旁路和车道锚点会对不上。
	float perp0X = -tdy / tlen, perp0Y = tdx / tlen;

	float shift = (road->GetSideWidth(0) - road->GetSideWidth(1)) * 0.5f;
	float sideSign = (side == 0) ? 1.f : -1.f;

	float offsetDist;
	if (isVehicle) {
		offsetDist = LaneCenterOffset(road->GetVehicleLanes(side), laneIndex);
	}
	else {
		// 人行道在同侧车行+停车道外侧，基准要先加上那两类车道的总宽度，不是直接从中轴线量
		// （和RoadJunction::Build里pedestrianSide锚点的算法一致）。
		offsetDist = SumWidths(road->GetVehicleLanes(side)) + SumWidths(road->GetParkingLanes(side))
			+ LaneCenterOffset(road->GetPedestrianLanes(side), laneIndex);
	}
	float signedOffset = offsetDist * sideSign - shift;

	return { basePoint.GetX() + perp0X * signedOffset, basePoint.GetY() + perp0Y * signedOffset };
}

void Map::ResolvePathEndAnchors(Road* path, bool isStartEnd, Road* hostRoad, float hostT,
	array<Node*, 2>& outVeh, array<Node*, 2>& outPed) {

	Node baseNode = isStartEnd ? path->GetStart() : path->GetEnd();
	Node otherNode = isStartEnd ? path->GetEnd() : path->GetStart();

	float dirX = otherNode.GetX() - baseNode.GetX();
	float dirY = otherNode.GetY() - baseNode.GetY();
	float dirLen = sqrtf(dirX * dirX + dirY * dirY);
	if (dirLen < 1e-6f) dirLen = 1.f;
	dirX /= dirLen;
	dirY /= dirLen;

	// 小路自己的横断面：车行道中心在±vehOffset，人行道中心在±pedOffset(车行道外侧)——两侧
	// 宽度对称(PathLaneSpec保证)，取side0的值就行，side0为空时(理论上不会)退化用side1。
	const vector<float>& pathVeh0 = path->GetVehicleLanes(0);
	const vector<float>& pathVeh1 = path->GetVehicleLanes(1);
	const vector<float>& pathPed0 = path->GetPedestrianLanes(0);
	const vector<float>& pathPed1 = path->GetPedestrianLanes(1);
	float vehWidth = !pathVeh0.empty() ? pathVeh0[0] : (!pathVeh1.empty() ? pathVeh1[0] : 0.f);
	float pedWidth = !pathPed0.empty() ? pathPed0[0] : (!pathPed1.empty() ? pathPed1[0] : 0.f);
	float vehOffset = vehWidth * 0.5f;
	float pedOffset = vehWidth + pedWidth * 0.5f;

	// 小路自身固定的perp0：必须用Road自己Start->End方向，不能用dirX/dirY(它在Start/End端相反，side0/side1会在两端对应物理上相反的
	// 两侧，连线交叉)。side0/side1的物理含义要和SplitWithPath铺的车道数据一致。
	Node pathStart = path->GetStart();
	Node pathEnd = path->GetEnd();
	float gdx = pathEnd.GetX() - pathStart.GetX();
	float gdy = pathEnd.GetY() - pathStart.GetY();
	float glen = sqrtf(gdx * gdx + gdy * gdy);
	if (glen < 1e-6f) glen = 1.f;
	// 右手边修正，见Map::ComputeLaneAnchorPosition实现处的说明：+Y=南，公式是(-gdy,gdx)。
	float pathPerp0X = -gdy / glen, pathPerp0Y = gdx / glen;

	// 小路side0沿Start->End走，side1沿End->Start走：Start端离开(entering)的是side0、
	// 到达(exiting)的是side1；End端相反。
	int enteringSide = isStartEnd ? 0 : 1;
	int exitingSide = isStartEnd ? 1 : 0;

	// host分支里同一断点处断两次得到的Nin/Nout(及PnA/PnB等)若坐标相同，小路自己的side0/side1贯通线会重合成一条线。
	// 所以沿小路自身pathPerp0方向按车道/人行道半宽各偏移一点，让两个断点落在小路两条车道各自的延长线上；
	// enterSign控制entering侧的符号，exiting取反。
	float enterSign = (enteringSide == 0) ? 1.f : -1.f;

	if (!hostRoad) {
		float isolatedZ = baseNode.GetZ();
		outVeh[0] = MakeIsolatedAnchor(baseNode.GetX() + pathPerp0X * vehOffset, baseNode.GetY() + pathPerp0Y * vehOffset, isolatedZ, "vehicle");
		outVeh[1] = MakeIsolatedAnchor(baseNode.GetX() - pathPerp0X * vehOffset, baseNode.GetY() - pathPerp0Y * vehOffset, isolatedZ, "vehicle");
		outPed[0] = MakeIsolatedAnchor(baseNode.GetX() + pathPerp0X * pedOffset, baseNode.GetY() + pathPerp0Y * pedOffset, isolatedZ, "pedestrian");
		outPed[1] = MakeIsolatedAnchor(baseNode.GetX() - pathPerp0X * pedOffset, baseNode.GetY() - pathPerp0Y * pedOffset, isolatedZ, "pedestrian");
		return;
	}

	Node hostPoint = hostRoad->GetPoint(hostT);
	float hostZ = hostPoint.GetZ();
	float hdx, hdy, hdz;
	hostRoad->GetTangent(hostT, hdx, hdy, hdz);
	float hlen = sqrtf(hdx * hdx + hdy * hdy);
	if (hlen < 1e-6f) hlen = 1.f;
	float hostFwdX = hdx / hlen, hostFwdY = hdy / hlen;
	// 右手边修正，见Map::ComputeLaneAnchorPosition实现处的说明：+Y=南，公式是(-hostFwdY,hostFwdX)。
	float hostPerp0X = -hostFwdY, hostPerp0Y = hostFwdX;

	// 近侧判定：小路离开连接点、伸向自己另一端的方向，和host的perp0点积>=0就是host的side0，
	// 否则side1——小路总是往它所属Lot的空闲空间那一侧延伸，这个方向天然指向近侧所在的半边。
	float dot = dirX * hostPerp0X + dirY * hostPerp0Y;
	int nearSide = (dot >= 0.f) ? 0 : 1;
	int farSide = 1 - nearSide;

	auto pickLaneIndex = [](const vector<float>& lanes) -> int {
		return lanes.empty() ? -1 : static_cast<int>(lanes.size()) - 1;
		};
	// 近侧没有车道(单行道只在farSide铺车道)而退化用farSide时，要选紧贴中心线的下标0，不是outermost——此时小路紧贴中心线这一侧；
	// 若仍用outermost，所有退化到同一farSide的小路会挤到同一条车道上。
	auto pickFallbackLaneIndex = [](const vector<float>& lanes) -> int {
		return lanes.empty() ? -1 : 0;
		};

	if (!hostRoad->IsPathRoad()) {
		// 大路：只处理近侧，某一类车道近侧没有就退化用远侧(和AddRoadAccessNode单行道回退
		// 逻辑同样的精神——两侧都没有就彻底放弃、退化成孤立锚点)。
		int vehSide = nearSide;
		int vehLaneIndex = pickLaneIndex(hostRoad->GetVehicleLanes(vehSide));
		if (vehLaneIndex < 0) {
			vehSide = farSide;
			vehLaneIndex = pickFallbackLaneIndex(hostRoad->GetVehicleLanes(vehSide));
		}
		Node* Nin = nullptr;
		Node* Nout = nullptr;
		if (vehLaneIndex >= 0) {
			auto [vx, vy] = ComputeLaneAnchorPosition(hostRoad, hostT, true, vehSide, vehLaneIndex);
			Nin = BreakThroughLine(hostRoad, true, vehSide, vehLaneIndex,
				vx + pathPerp0X * vehOffset * enterSign, vy + pathPerp0Y * vehOffset * enterSign, hostZ);
			Nout = BreakThroughLine(hostRoad, true, vehSide, vehLaneIndex,
				vx - pathPerp0X * vehOffset * enterSign, vy - pathPerp0Y * vehOffset * enterSign, hostZ);
		}
		if (Nin && Nout) {
			outVeh[enteringSide] = Nin;
			outVeh[exitingSide] = Nout;
		}
		else {
			outVeh[0] = MakeIsolatedAnchor(hostPoint.GetX() + pathPerp0X * vehOffset, hostPoint.GetY() + pathPerp0Y * vehOffset, hostZ, "vehicle");
			outVeh[1] = MakeIsolatedAnchor(hostPoint.GetX() - pathPerp0X * vehOffset, hostPoint.GetY() - pathPerp0Y * vehOffset, hostZ, "vehicle");
		}

		int pedSide = nearSide;
		int pedLaneIndex = pickLaneIndex(hostRoad->GetPedestrianLanes(pedSide));
		if (pedLaneIndex < 0) {
			pedSide = farSide;
			pedLaneIndex = pickFallbackLaneIndex(hostRoad->GetPedestrianLanes(pedSide));
		}
		Node* Pa = nullptr;
		Node* Pb = nullptr;
		if (pedLaneIndex >= 0) {
			auto [px, py] = ComputeLaneAnchorPosition(hostRoad, hostT, false, pedSide, pedLaneIndex);
			Pa = BreakThroughLine(hostRoad, false, pedSide, pedLaneIndex,
				px + pathPerp0X * pedOffset, py + pathPerp0Y * pedOffset, hostZ);
			Pb = BreakThroughLine(hostRoad, false, pedSide, pedLaneIndex,
				px - pathPerp0X * pedOffset, py - pathPerp0Y * pedOffset, hostZ);
		}
		if (Pa && Pb) {
			outPed[0] = Pa;
			outPed[1] = Pb;
		}
		else {
			outPed[0] = MakeIsolatedAnchor(hostPoint.GetX() + pathPerp0X * pedOffset, hostPoint.GetY() + pathPerp0Y * pedOffset, hostZ, "pedestrian");
			outPed[1] = MakeIsolatedAnchor(hostPoint.GetX() - pathPerp0X * pedOffset, hostPoint.GetY() - pathPerp0Y * pedOffset, hostZ, "pedestrian");
		}
	}
	else {
		// 小路接小路：近侧+远侧车行道/人行道各断2个node，远侧单向搭桥到近侧对应node，近侧
		// 的node才是实际接新小路的锚点。host本身也是小路，两侧车道/人行道都由PathLaneSpec
		// 保证非空，不需要像大路那样处理"某侧没有车道"的退化分支。
		int nearVehLaneIndex = pickLaneIndex(hostRoad->GetVehicleLanes(nearSide));
		int farVehLaneIndex = pickLaneIndex(hostRoad->GetVehicleLanes(farSide));

		Node* NnIn = nullptr;
		Node* NnOut = nullptr;
		if (nearVehLaneIndex >= 0) {
			auto [nvx, nvy] = ComputeLaneAnchorPosition(hostRoad, hostT, true, nearSide, nearVehLaneIndex);
			NnIn = BreakThroughLine(hostRoad, true, nearSide, nearVehLaneIndex,
				nvx + pathPerp0X * vehOffset * enterSign, nvy + pathPerp0Y * vehOffset * enterSign, hostZ);
			NnOut = BreakThroughLine(hostRoad, true, nearSide, nearVehLaneIndex,
				nvx - pathPerp0X * vehOffset * enterSign, nvy - pathPerp0Y * vehOffset * enterSign, hostZ);
		}
		if (farVehLaneIndex >= 0) {
			auto [fvx, fvy] = ComputeLaneAnchorPosition(hostRoad, hostT, true, farSide, farVehLaneIndex);
			Node* NfIn = BreakThroughLine(hostRoad, true, farSide, farVehLaneIndex,
				fvx + pathPerp0X * vehOffset * enterSign, fvy + pathPerp0Y * vehOffset * enterSign, hostZ);
			Node* NfOut = BreakThroughLine(hostRoad, true, farSide, farVehLaneIndex,
				fvx - pathPerp0X * vehOffset * enterSign, fvy - pathPerp0Y * vehOffset * enterSign, hostZ);
			if (NfIn && NnIn) {
				Connection* bridgeIn = new Connection(*NfIn, *NnIn);
				vehicleNavGraph.AddEdge(NfIn->GetId(), NnIn->GetId(), bridgeIn);
			}
			if (NnOut && NfOut) {
				Connection* bridgeOut = new Connection(*NnOut, *NfOut);
				vehicleNavGraph.AddEdge(NnOut->GetId(), NfOut->GetId(), bridgeOut);
			}
		}
		if (NnIn && NnOut) {
			outVeh[enteringSide] = NnIn;
			outVeh[exitingSide] = NnOut;
		}
		else {
			outVeh[0] = MakeIsolatedAnchor(hostPoint.GetX() + pathPerp0X * vehOffset, hostPoint.GetY() + pathPerp0Y * vehOffset, hostZ, "vehicle");
			outVeh[1] = MakeIsolatedAnchor(hostPoint.GetX() - pathPerp0X * vehOffset, hostPoint.GetY() - pathPerp0Y * vehOffset, hostZ, "vehicle");
		}

		int nearPedLaneIndex = pickLaneIndex(hostRoad->GetPedestrianLanes(nearSide));
		int farPedLaneIndex = pickLaneIndex(hostRoad->GetPedestrianLanes(farSide));

		Node* PnA = nullptr;
		Node* PnB = nullptr;
		if (nearPedLaneIndex >= 0) {
			auto [npx, npy] = ComputeLaneAnchorPosition(hostRoad, hostT, false, nearSide, nearPedLaneIndex);
			PnA = BreakThroughLine(hostRoad, false, nearSide, nearPedLaneIndex,
				npx + pathPerp0X * pedOffset, npy + pathPerp0Y * pedOffset, hostZ);
			PnB = BreakThroughLine(hostRoad, false, nearSide, nearPedLaneIndex,
				npx - pathPerp0X * pedOffset, npy - pathPerp0Y * pedOffset, hostZ);
		}
		if (farPedLaneIndex >= 0 && PnA && PnB) {
			auto [fpx, fpy] = ComputeLaneAnchorPosition(hostRoad, hostT, false, farSide, farPedLaneIndex);
			Node* PfA = BreakThroughLine(hostRoad, false, farSide, farPedLaneIndex,
				fpx + pathPerp0X * pedOffset, fpy + pathPerp0Y * pedOffset, hostZ);
			Node* PfB = BreakThroughLine(hostRoad, false, farSide, farPedLaneIndex,
				fpx - pathPerp0X * pedOffset, fpy - pathPerp0Y * pedOffset, hostZ);
			if (PfA) {
				Connection* c = new Connection(*PfA, *PnA);
				pedestrianNavGraph.AddEdge(PfA->GetId(), PnA->GetId(), c);
				pedestrianNavGraph.AddEdge(PnA->GetId(), PfA->GetId(), c);
			}
			if (PfB) {
				Connection* c = new Connection(*PfB, *PnB);
				pedestrianNavGraph.AddEdge(PfB->GetId(), PnB->GetId(), c);
				pedestrianNavGraph.AddEdge(PnB->GetId(), PfB->GetId(), c);
			}
		}
		if (PnA && PnB) {
			outPed[0] = PnA;
			outPed[1] = PnB;
		}
		else {
			outPed[0] = MakeIsolatedAnchor(hostPoint.GetX() + pathPerp0X * pedOffset, hostPoint.GetY() + pathPerp0Y * pedOffset, hostZ, "pedestrian");
			outPed[1] = MakeIsolatedAnchor(hostPoint.GetX() - pathPerp0X * pedOffset, hostPoint.GetY() - pathPerp0Y * pedOffset, hostZ, "pedestrian");
		}
	}
}

void Map::ConnectPathRoad(const PathRoadLink& link) {
	Road* path = link.road;
	if (!path) return;

	array<Node*, 2> startVeh{ nullptr, nullptr };
	array<Node*, 2> startPed{ nullptr, nullptr };
	ResolvePathEndAnchors(path, true, link.endRoad1, link.endT1, startVeh, startPed);

	array<Node*, 2> endVeh{ nullptr, nullptr };
	array<Node*, 2> endPed{ nullptr, nullptr };
	ResolvePathEndAnchors(path, false, link.endRoad2, link.endT2, endVeh, endPed);

	// 小路自己的4条贯通线：车行side0沿Start->End、side1沿End->Start(和InitRoadnet对
	// 普通Road的建图规则一致)；人行两侧各自双向。同时登记进throughLines[path]，保持和
	// 普通Road一样的基础设施(万一以后小路自己也要被AddRoadAccessNode打开口)。
	Connection* veh0 = new Connection(*startVeh[0], *endVeh[0]);
	vehicleNavGraph.AddEdge(startVeh[0]->GetId(), endVeh[0]->GetId(), veh0);
	throughLines[path][0].push_back({ veh0, startVeh[0], endVeh[0], 0, 0.f, 1.f });

	Connection* veh1 = new Connection(*endVeh[1], *startVeh[1]);
	vehicleNavGraph.AddEdge(endVeh[1]->GetId(), startVeh[1]->GetId(), veh1);
	throughLines[path][1].push_back({ veh1, endVeh[1], startVeh[1], 0, 0.f, 1.f });

	// 死胡同端(没接到任何大路/小路)：两条车道各自留下一个孤立锚点，到达侧车道没有出边、离开侧车道没有入边——
	// 挂在这条小路上的车库入口/出口会变成单向(车进不来或出不去)。在死端把到达侧接到离开侧，车辆可以掉头。
	auto addUTurn = [&](Node* arriving, Node* departing) {
		Connection* turn = new Connection(*arriving, *departing);
		vehicleNavGraph.AddEdge(arriving->GetId(), departing->GetId(), turn);
		};
	if (!link.endRoad1) addUTurn(startVeh[1], startVeh[0]); // side1沿End->Start到达Start端，side0从Start端离开
	if (!link.endRoad2) addUTurn(endVeh[0], endVeh[1]);     // side0到达End端，side1从End端离开

	Connection* ped0 = new Connection(*startPed[0], *endPed[0]);
	pedestrianNavGraph.AddEdge(startPed[0]->GetId(), endPed[0]->GetId(), ped0);
	pedestrianNavGraph.AddEdge(endPed[0]->GetId(), startPed[0]->GetId(), ped0);
	throughLines[path][2].push_back({ ped0, startPed[0], endPed[0], 0, 0.f, 1.f });

	Connection* ped1 = new Connection(*startPed[1], *endPed[1]);
	pedestrianNavGraph.AddEdge(startPed[1]->GetId(), endPed[1]->GetId(), ped1);
	pedestrianNavGraph.AddEdge(endPed[1]->GetId(), startPed[1]->GetId(), ped1);
	throughLines[path][3].push_back({ ped1, startPed[1], endPed[1], 0, 0.f, 1.f });
}

pair<float, float> Map::ZoneLocalToWorld(const Zone* zone, float x, float y) const {
	float rot = zone->GetRotation();
	float cosR = cosf(rot), sinR = sinf(rot);
	return { zone->GetPosX() + x * cosR - y * sinR, zone->GetPosY() + x * sinR + y * cosR };
}

Node* Map::ConnectZoneAccessPoint(Zone* zone, float x, float y, float width, bool isVehicle, bool isEntry,
	vector<tuple<float, float, bool, Node*>>& anchorCache) {

	// 比较到zone四条边(局部坐标下，原点在矩形中心)的距离，找最近的一条，和FACE_DIRECTION
	// 一一对应——和Lot局部坐标系(原点在WEST-NORTH角)的WEST=x最小/EAST=x最大/NORTH=y最小/
	// SOUTH=y最大是同一套轴向约定，只是这里的"最小/最大"是相对矩形中心的±半尺寸。
	float halfX = zone->GetSizeX() * 0.5f;
	float halfY = zone->GetSizeY() * 0.5f;
	struct EdgeCandidate { int direction; float dist; };
	EdgeCandidate candidates[4] = {
		{ FACE_WEST, x + halfX }, { FACE_EAST, halfX - x },
		{ FACE_NORTH, y + halfY }, { FACE_SOUTH, halfY - y }
	};
	int direction = candidates[0].direction;
	float best = candidates[0].dist;
	for (int i = 1; i < 4; i++) {
		if (candidates[i].dist < best) { best = candidates[i].dist; direction = candidates[i].direction; }
	}

	Road* hostRoad = zone->GetBoundaryRoad(direction);
	if (!hostRoad) return nullptr;

	auto [worldX, worldY] = ZoneLocalToWorld(zone, x, y);
	hostRoad = ResolveFrontageRoad(hostRoad, worldX, worldY); // 这条边跨几段共线的路时，换到入口正对着的那一段

	// 投影到hostRoad中心线求弧长比例t(曲线host也准确)，和BreakThroughLine内部同一套算法。
	float t = ProjectPointOntoRoad(hostRoad, worldX, worldY);

	Node hostPoint = hostRoad->GetPoint(t);
	float tdx, tdy, tdz;
	hostRoad->GetTangent(t, tdx, tdy, tdz);
	float tLen = sqrtf(tdx * tdx + tdy * tdy);
	if (tLen < 1e-6f) tLen = 1.f;
	// 右手边修正，见Map::ComputeLaneAnchorPosition实现处的说明：+Y=南，公式是(-tdy,tdx)。
	float hostPerp0X = -tdy / tLen, hostPerp0Y = tdx / tLen;

	// zone中心相对hostPoint在perp0方向的点积>=0就是host的side0，否则side1——和
	// ResolvePathEndAnchors里"小路伸向哪一端"的判断同一个方法，这里换成"zone中心在哪一侧"。
	float dot = (zone->GetPosX() - hostPoint.GetX()) * hostPerp0X + (zone->GetPosY() - hostPoint.GetY()) * hostPerp0Y;
	int side = (dot >= 0.f) ? 0 : 1;

	const vector<float>& lanes = isVehicle ? hostRoad->GetVehicleLanes(side) : hostRoad->GetPedestrianLanes(side);
	if (lanes.empty()) return nullptr;
	int laneIndex = static_cast<int>(lanes.size()) - 1;

	auto [lx, ly] = ComputeLaneAnchorPosition(hostRoad, t, isVehicle, side, laneIndex);
	Node* roadNode = BreakThroughLine(hostRoad, isVehicle, side, laneIndex, lx, ly, hostPoint.GetZ());
	if (!roadNode) return nullptr;

	// 行人出入口不给道路开口(只接导航图)，只有车行出入口才在路缘上挖口。
	if (isVehicle) {
		RoadOpening opening;
		opening.t = t;
		opening.width = width;
		opening.forwardSide = (side == 0);
		opening.isVehicle = isVehicle;
		hostRoad->AddOpening(opening);
		entityNav[zone].openings.emplace_back(hostRoad, t);
	}
	else {
		pedestrianAccessSpots.push_back({ hostRoad, t, side });
	}

	Node* zoneNode = MakeIsolatedAnchor(worldX, worldY, hostPoint.GetZ(), isVehicle ? "vehicle" : "pedestrian");
	anchorCache.emplace_back(worldX, worldY, isVehicle, zoneNode);
	entityNav[zone].nodes.push_back(zoneNode);

	Node* fromNode = isEntry ? roadNode : zoneNode;
	Node* toNode = isEntry ? zoneNode : roadNode;
	Connection* edge = new Connection(*fromNode, *toNode);
	if (isVehicle) {
		vehicleNavGraph.AddEdge(fromNode->GetId(), toNode->GetId(), edge);
	}
	else {
		pedestrianNavGraph.AddEdge(fromNode->GetId(), toNode->GetId(), edge);
		pedestrianNavGraph.AddEdge(toNode->GetId(), fromNode->GetId(), edge);
	}

	return zoneNode;
}

Road* Map::ConnectZoneInternalRoad(Zone* zone, const ZoneInternalRoadSpec& spec,
	vector<tuple<float, float, bool, Node*>>& anchorCache) {

	auto [wx1, wy1] = ZoneLocalToWorld(zone, spec.x1, spec.y1);
	auto [wx2, wy2] = ZoneLocalToWorld(zone, spec.x2, spec.y2);

	float groundZ = zone->GetGroundZ();
	Road* road = new Road("zone_internal", Node("road", wx1, wy1, groundZ), Node("road", wx2, wy2, groundZ), "", 0.f);
	// 只能是"一条车辆单行道"或"一条人行道"二选一(和vehicleEntries/vehicleExits/
	// pedestrianAccess分开指定的模型保持一致，不支持多车道/双向车行道混在一个spec里，见
	// ZoneInternalRoadSpec注释)，固定用side0——这是唯一一条车道，没有"另一侧"需要区分。
	if (spec.isVehicle) {
		road->AddVehicleLane(0, spec.width);
	}
	else {
		road->AddPedestrianLane(0, spec.width);
	}

	// 端点世界坐标+类别在ZONE_ANCHOR_MERGE_RADIUS容差(1地图单位)内重合就复用anchorCache里的node，否则新建并登记。
	// 容差要大于车道偏移量级(0.15~0.4)，才能让出入口锚点(mod声明的原始坐标)与带偏移的车道锚点自动桥接；又远小于zone尺寸，不会误合并。
	constexpr float ZONE_ANCHOR_MERGE_RADIUS_SQ = 1.f;
	auto findOrCreate = [&](float wx, float wy, float wz, bool wantVehicle) -> Node* {
		// 取容差内最近的一个(不是第一个)：车行入口/出口坐标相距很近，取第一个会让出口锚点永远接不上内部车道。
		Node* nearest = nullptr;
		float nearestDistSq = ZONE_ANCHOR_MERGE_RADIUS_SQ;
		for (auto& [cx, cy, cIsVehicle, node] : anchorCache) {
			if (cIsVehicle != wantVehicle) continue;
			float dx = cx - wx, dy = cy - wy;
			float distSq = dx * dx + dy * dy;
			if (distSq < nearestDistSq) { nearestDistSq = distSq; nearest = node; }
		}
		if (nearest) return nearest;
		Node* n = MakeIsolatedAnchor(wx, wy, wz, wantVehicle ? "vehicle" : "pedestrian");
		anchorCache.emplace_back(wx, wy, wantVehicle, n);
		entityNav[zone].nodes.push_back(n);
		return n;
		};
	internalRoadOwner[road] = zone;

	// 锚点位置用ComputeLaneAnchorPosition算(t=0/1，side=0)，与大路/小路同一套写法；单车道时偏移恰为0，等价于中轴线坐标。
	if (spec.isVehicle) {
		auto [fx, fy] = ComputeLaneAnchorPosition(road, 0.f, true, 0, 0);
		auto [tx, ty] = ComputeLaneAnchorPosition(road, 1.f, true, 0, 0);
		Node* fromAnchor = findOrCreate(fx, fy, road->GetPoint(0.f).GetZ(), true);
		Node* toAnchor = findOrCreate(tx, ty, road->GetPoint(1.f).GetZ(), true);
		Connection* edge = new Connection(*fromAnchor, *toAnchor);
		vehicleNavGraph.AddEdge(fromAnchor->GetId(), toAnchor->GetId(), edge);
		throughLines[road][0].push_back({ edge, fromAnchor, toAnchor, 0, 0.f, 1.f });
	}
	else {
		auto [sx, sy] = ComputeLaneAnchorPosition(road, 0.f, false, 0, 0);
		auto [ex, ey] = ComputeLaneAnchorPosition(road, 1.f, false, 0, 0);
		Node* startAnchor = findOrCreate(sx, sy, road->GetPoint(0.f).GetZ(), false);
		Node* endAnchor = findOrCreate(ex, ey, road->GetPoint(1.f).GetZ(), false);
		Connection* edge = new Connection(*startAnchor, *endAnchor);
		pedestrianNavGraph.AddEdge(startAnchor->GetId(), endAnchor->GetId(), edge);
		pedestrianNavGraph.AddEdge(endAnchor->GetId(), startAnchor->GetId(), edge);
		throughLines[road][2].push_back({ edge, startAnchor, endAnchor, 0, 0.f, 1.f });
	}

	return road;
}

Building* Map::PlaceZoneInternalBuilding(Zone* zone, const ZoneInternalBuildingSpec& spec,
	const vector<Road*>& builtInternalRoads, BuildingMod* mod) {

	auto building = make_unique<Building>(&buildingFactory, mod);
	auto [wx, wy] = ZoneLocalToWorld(zone, spec.x, spec.y);
	building->SetPosition(wx, wy, spec.sizeX, spec.sizeY);
	building->SetParentZone(zone);
	building->SetParentLot(zone->GetParentLot(), spec.relativeRotation);

	for (auto& [direction, roadIndex] : spec.roadIndices) {
		if (roadIndex >= 0 && roadIndex < static_cast<int>(builtInternalRoads.size())) {
			building->SetBoundaryRoad(direction, builtInternalRoads[roadIndex]);
		}
	}

	return building.release();
}

const vector<Road*>& Map::GetRoads() const {
	static const vector<Road*> empty;
	return roadnet ? roadnet->GetRoads() : empty;
}

const vector<Intersection*>& Map::GetIntersections() const {
	static const vector<Intersection*> empty;
	return roadnet ? roadnet->GetIntersections() : empty;
}

const vector<Node*>& Map::GetExterns() const {
	static const vector<Node*> empty;
	return roadnet ? roadnet->GetExterns() : empty;
}

const vector<Lot*>& Map::GetLots() const {
	static const vector<Lot*> empty;
	return roadnet ? roadnet->GetLots() : empty;
}

const vector<RoadJunction*>& Map::GetJunctions() const {
	return junctions;
}

bool Map::PickJunctionRespawn(float& outX, float& outY, float& outZ) const {
	// 先收集每个路口的行人锚点(去重：同一个锚点可能被相邻两条进路共用)，只留有锚点的路口，等概率挑路口再挑锚点。
	vector<vector<const Node*>> candidates;
	for (const RoadJunction* junction : junctions) {
		if (!junction) continue;
		vector<const Node*> anchors;
		for (const RoadJunctionApproach& approach : junction->GetApproaches()) {
			for (const Node* anchor : approach.pedestrianSide) {
				if (anchor && find(anchors.begin(), anchors.end(), anchor) == anchors.end()) anchors.push_back(anchor);
			}
		}
		if (!anchors.empty()) candidates.push_back(move(anchors));
	}
	if (candidates.empty()) return false;

	RandomStream* stream = RandomRegistry::GetDomainStream("core.respawn");
	const vector<const Node*>& anchors = candidates[stream->Range(static_cast<int>(candidates.size()))];
	const Node* anchor = anchors[stream->Range(static_cast<int>(anchors.size()))];
	outX = anchor->GetX();
	outY = anchor->GetY();
	outZ = anchor->GetZ();
	return true;
}

Lot* Map::LocateLot(const string& road, int index) const {
	return roadnet ? roadnet->LocateLot(road, index) : nullptr;
}

const NavGraph& Map::GetVehicleNavGraph() const {
	return vehicleNavGraph;
}

const NavGraph& Map::GetPedestrianNavGraph() const {
	return pedestrianNavGraph;
}

const vector<Node*>& Map::GetNavAnchorNodes() const {
	return navAnchorNodes;
}

pair<int, int> Map::GetSize() const {
	return make_pair(width, height);
}

bool Map::CheckXY(int x, int y) const {
	return x >= 0 && y >= 0 && x < width && y < height;
}

Element& Map::At(int x, int y) {
	return elements[static_cast<size_t>(y) * width + x];
}

const Element& Map::At(int x, int y) const {
	return elements[static_cast<size_t>(y) * width + x];
}

const string& Map::GetTerrainRef(int x, int y) const {
	static const string kEmpty;
	if (!CheckXY(x, y)) return kEmpty;
	return At(x, y).terrain;
}

bool Map::IsConstruction(int x, int y) const {
	return CheckXY(x, y) && At(x, y).construction;
}

string Map::GetTerrain(int x, int y) const {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return "";
	}
	return At(x, y).terrain;
}

bool Map::SetTerrain(int x, int y, const string& terrain) {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return false;
	}
	At(x, y).terrain = terrain;
	return true;
}

float Map::GetHeight(int x, int y) const {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return 0.f;
	}
	return At(x, y).height;
}

bool Map::SetHeight(int x, int y, float height) {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return false;
	}
	At(x, y).height = height;
	// 格点(x,y)是这4块细化patch共用的角点，粗高度变了它们的角点就过期了。
	for (int dy = -1; dy <= 0; dy++)
		for (int dx = -1; dx <= 0; dx++)
			if (CheckXY(x + dx, y + dy)) At(x + dx, y + dy).fineHeights.reset();
	return true;
}

const float* Map::GetFineHeights(int x, int y) const {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return nullptr;
	}
	const auto& fine = At(x, y).fineHeights;
	return fine ? fine->data() : nullptr;
}

bool Map::SetFineHeights(int x, int y, const float* data) {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return false;
	}
	auto& fine = At(x, y).fineHeights;
	if (!data) {
		fine.reset();
		return true;
	}
	if (!fine) fine = make_unique<array<float, TERRAIN_FINE_SIZE * TERRAIN_FINE_SIZE>>();
	copy(data, data + TERRAIN_FINE_SIZE * TERRAIN_FINE_SIZE, fine->begin());
	return true;
}

float Map::SampleHeight(float x, float y) const {
	if (width <= 0 || height <= 0) return 0.f;
	int ex0 = max(0, min(width - 1, (int)floorf(x)));
	int ey0 = max(0, min(height - 1, (int)floorf(y)));
	float tx = max(0.f, min(1.f, x - ex0));
	float ty = max(0.f, min(1.f, y - ey0));

	const auto& fine = At(ex0, ey0).fineHeights;
	if (fine) {
		// LOD顶点的坐标是2的幂分数，fx/fy正好是整数，下面的权重退化成0/1，等于直接查表。
		float fx = tx * TERRAIN_FINE_SUBDIV, fy = ty * TERRAIN_FINE_SUBDIV;
		int ix = min(TERRAIN_FINE_SUBDIV - 1, (int)fx);
		int iy = min(TERRAIN_FINE_SUBDIV - 1, (int)fy);
		float sx = fx - ix, sy = fy - iy;
		const float* row0 = fine->data() + iy * TERRAIN_FINE_SIZE;
		const float* row1 = row0 + TERRAIN_FINE_SIZE;
		return row0[ix] * (1 - sx) * (1 - sy) + row0[ix + 1] * sx * (1 - sy) +
			row1[ix] * (1 - sx) * sy + row1[ix + 1] * sx * sy;
	}

	int ex1 = min(ex0 + 1, width - 1);
	int ey1 = min(ey0 + 1, height - 1);
	float h00 = At(ex0, ey0).height, h10 = At(ex1, ey0).height;
	float h01 = At(ex0, ey1).height, h11 = At(ex1, ey1).height;
	// 格子拆成两个三角形线性插值(对角线见UsesAntiDiagonal)：4个格点值不变，4个角相等时仍然是平的，不会过冲。
	if (fabsf(h10 - h01) < fabsf(h00 - h11)) {
		if (tx + ty <= 1.f) return h00 + tx * (h10 - h00) + ty * (h01 - h00);
		return h11 + (1.f - tx) * (h01 - h11) + (1.f - ty) * (h10 - h11);
	}
	if (tx >= ty) return h00 + tx * (h10 - h00) + ty * (h11 - h10);
	return h00 + ty * (h01 - h00) + tx * (h11 - h01);
}

bool Map::UsesAntiDiagonal(int ex, int ey) const {
	if (width <= 0 || height <= 0) return false;
	ex = max(0, min(width - 1, ex));
	ey = max(0, min(height - 1, ey));
	int ex1 = min(ex + 1, width - 1), ey1 = min(ey + 1, height - 1);
	return fabsf(At(ex1, ey).height - At(ex, ey1).height) < fabsf(At(ex, ey).height - At(ex1, ey1).height);
}

pair<bool, float> Map::GetWater(int x, int y) const {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return { false, 0.f };
	}
	return At(x, y).water;
}

bool Map::SetWater(int x, int y, bool hasWater, float height) {
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return false;
	}
	At(x, y).water = { hasWater, height };
	return true;
}

const vector<TerrainHatch>& Map::GetHatches(int x, int y) const {
	static const vector<TerrainHatch> empty;
	if (!CheckXY(x, y)) {
		debugf(DebugLevel::Warning, "Invalid coordinates (%d, %d) for map.\n", x, y);
		return empty;
	}
	return At(x, y).hatches;
}

void Map::ApplyTerrainFits(const vector<TerrainFitRequest>& fits) {
	if (fits.empty()) return;

	const int sub = TERRAIN_FINE_SUBDIV;
	const int size1 = TERRAIN_FINE_SIZE;
	const int maxGx = width * sub, maxGy = height * sub;

	// 每个被碰到的element一份"贴合权重/目标高度"累加器，按它自己的17x17格点存(整数边界上的格点会
	// 同时出现在相邻最多4个element里，每个element各存一份，算出来的值是同一个)。
	struct ElementFit {
		array<float, TERRAIN_FINE_SIZE * TERRAIN_FINE_SIZE> weight;
		array<float, TERRAIN_FINE_SIZE * TERRAIN_FINE_SIZE> z;
		array<float, TERRAIN_FINE_SIZE * TERRAIN_FINE_SIZE> dist; // 命中这个格点的"有效距离"，同权重时用来挑最近的那一段
		ElementFit() { weight.fill(0.f); z.fill(0.f); dist.fill(FLT_MAX); }
	};
	unordered_map<long long, unique_ptr<ElementFit>> accumulators;

	// 1. 收集。形状 = 路面带(中轴两侧各半宽、两端平头，不是圆头) + 外面一圈falloff渐变：
	//    - 投影落在某一段[0,1]内：有效距离d = 到这段的垂直距离；
	//    - 折线中间的拐点外侧(投影同时落在前一段之后、后一段之前的楔形里)：d = 到拐点的距离，补上外侧的缝；
	//    - 折线首/尾端之外：只有渐变——d = 半宽 + 到端头那条平头边(长=路宽，垂直于端点切线)的距离，
	//      所以端点外紧贴端头权重从1开始往外1.5内渐变回原地形，没有"按路面高度再延伸半个路宽"的圆帽。
	//    权重：d<=半宽为1，半宽..半宽+falloff 平滑降到0。同一格点被多段/多请求命中时取权重最大的(权重相同取d小的)，
	//    所以和遍历顺序无关。
	for (const TerrainFitRequest& fit : fits) {
		if (fit.centerline.empty() || fit.width <= 0.f) continue;
		const float halfWidth = fit.width * 0.5f;
		const float falloff = max(fit.falloff, 0.f);
		const float reach = halfWidth + falloff;
		const size_t count = fit.centerline.size();
		const size_t segmentCount = max<size_t>(1, count - 1);

		// 点在第s段上的投影参数(未夹)，段退化时返回0。
		auto rawTOf = [&](size_t s, float px, float py) {
			const TerrainFitSample& a = fit.centerline[s];
			const TerrainFitSample& b = fit.centerline[min(s + 1, count - 1)];
			float abx = b.x - a.x, aby = b.y - a.y, len2 = abx * abx + aby * aby;
			return len2 > 1e-12f ? ((px - a.x) * abx + (py - a.y) * aby) / len2 : 0.f;
		};

		for (size_t s = 0; s < segmentCount; s++) {
			const TerrainFitSample& a = fit.centerline[s];
			const TerrainFitSample& b = fit.centerline[min(s + 1, count - 1)];
			int gx0 = max(0, static_cast<int>(floorf((min(a.x, b.x) - reach) * sub)));
			int gx1 = min(maxGx, static_cast<int>(ceilf((max(a.x, b.x) + reach) * sub)));
			int gy0 = max(0, static_cast<int>(floorf((min(a.y, b.y) - reach) * sub)));
			int gy1 = min(maxGy, static_cast<int>(ceilf((max(a.y, b.y) + reach) * sub)));
			float abx = b.x - a.x, aby = b.y - a.y;
			float len2 = abx * abx + aby * aby;
			float len = sqrtf(len2);

			for (int gy = gy0; gy <= gy1; gy++) {
				for (int gx = gx0; gx <= gx1; gx++) {
					float px = static_cast<float>(gx) / sub, py = static_cast<float>(gy) / sub;
					float d, lineZ;
					if (len2 <= 1e-12f) {
						// 只有一个采样点的退化请求：按点到采样点的距离。
						d = hypotf(px - a.x, py - a.y);
						lineZ = a.z;
					}
					else {
						float rawT = ((px - a.x) * abx + (py - a.y) * aby) / len2;
						float lateral = fabsf((px - a.x) * aby - (py - a.y) * abx) / len;
						if (rawT >= 0.f && rawT <= 1.f) {
							d = lateral;
							lineZ = a.z + (b.z - a.z) * rawT;
						}
						else if (rawT < 0.f && s == 0) {
							// 起点外：到起点平头边的距离 + 半宽
							float along = -rawT * len;
							d = halfWidth + (lateral <= halfWidth ? along : hypotf(along, lateral - halfWidth));
							lineZ = a.z;
						}
						else if (rawT > 1.f && s + 1 >= segmentCount) {
							// 终点外：到终点平头边的距离 + 半宽
							float along = (rawT - 1.f) * len;
							d = halfWidth + (lateral <= halfWidth ? along : hypotf(along, lateral - halfWidth));
							lineZ = b.z;
						}
						else if (rawT < 0.f && rawTOf(s - 1, px, py) > 1.f) {
							// 拐点a外侧的楔形：前一段之后、这一段之前，最近点就是拐点
							d = hypotf(px - a.x, py - a.y);
							lineZ = a.z;
						}
						else continue; // 其余情况由别的段负责(或在端点之外，只算端头渐变)
					}

					float w;
					if (d <= halfWidth) w = 1.f;
					else if (d < reach) {
						float u = (d - halfWidth) / falloff;
						w = 1.f - u * u * (3.f - 2.f * u);
					}
					else continue;

					// 这个格点属于哪些element：落在整数边界上时还属于左/下一个element的末尾行/列。
					int exMain = gx / sub, exSub = gx % sub;
					int eyMain = gy / sub, eySub = gy % sub;
					for (int oy = 0; oy < 2; oy++) {
						int ey = oy == 0 ? eyMain : eyMain - 1;
						int j = oy == 0 ? eySub : sub;
						if (oy == 1 && eySub != 0) continue;
						if (ey < 0 || ey >= height) continue;
						for (int ox = 0; ox < 2; ox++) {
							int ex = ox == 0 ? exMain : exMain - 1;
							int i = ox == 0 ? exSub : sub;
							if (ox == 1 && exSub != 0) continue;
							if (ex < 0 || ex >= width) continue;
							auto& slot = accumulators[static_cast<long long>(ey) * width + ex];
							if (!slot) slot = make_unique<ElementFit>();
							int idx = j * size1 + i;
							// 取权重大的；权重相同(路面宽度以内权重恒为1，几段折线都命中)时取离折线最近的那
							// 一段的路面高度——只比权重会让"最先遍历到的那一段"的高度占住整片路面，地形
							// 就变成一级一级的台阶(下坡时高出路面、上坡时低于路面)。
							if (w > slot->weight[idx] || (w == slot->weight[idx] && d < slot->dist[idx])) {
								slot->weight[idx] = w;
								slot->z[idx] = lineZ;
								slot->dist[idx] = d;
							}
						}
					}
				}
			}
		}
	}
	if (accumulators.empty()) return;

	// 2. 细分：被碰到的element还没有细化数组的，先按当前地形采样建出17x17——必须在写入任何高度之前
	//    全部建完，建数组读的SampleHeight才不会读到别的element写了一半的结果。
	for (const auto& [key, acc] : accumulators) {
		int ex = static_cast<int>(key % width), ey = static_cast<int>(key / width);
		if (At(ex, ey).fineHeights) continue;
		// 先算进局部数组再挂到element上：SampleHeight一看到element有fineHeights就查表，如果先挂一个
		// 还没填完的数组再边填边采样，读到的就是零初始化的0，整个element（路面以外的部分）都会变成0。
		auto fine = make_unique<array<float, TERRAIN_FINE_SIZE * TERRAIN_FINE_SIZE>>();
		for (int j = 0; j < size1; j++) {
			for (int i = 0; i < size1; i++) {
				(*fine)[j * size1 + i] = SampleHeight(static_cast<float>(ex) + static_cast<float>(i) / sub,
					static_cast<float>(ey) + static_cast<float>(j) / sub);
			}
		}
		At(ex, ey).fineHeights = std::move(fine);
	}

	// 3. 写入：权重>0的格点 新高度=lerp(原高度, 路面高度, 权重)；element自己的左下角整数格点同时更新
	//    粗高度(直接写，不经SetHeight)，让粗高度和细化数组角点保持一致。
	for (const auto& [key, acc] : accumulators) {
		int ex = static_cast<int>(key % width), ey = static_cast<int>(key / width);
		auto& fine = *At(ex, ey).fineHeights;
		for (int idx = 0; idx < size1 * size1; idx++) {
			float w = acc->weight[idx];
			if (w <= 0.f) continue;
			fine[idx] += (acc->z[idx] - fine[idx]) * w;
		}
		if (acc->weight[0] > 0.f) At(ex, ey).height = fine[0];
	}
}

void Map::AddHatch(Quad q, float rotation) {
	TerrainHatch hatch;
	hatch.quad = q;
	hatch.rotation = rotation;
	AddHatch(hatch);
}

std::vector<Pier> Map::GetRoadPiers() const {
	if (!roadnet) return {};
	return roadnet->GetPiers();
}

std::vector<TerrainHatch> Map::GetTunnelWallHatches() const {
	vector<TerrainHatch> result;
	if (!roadnet) return result;
	for (const TerrainHatch& hatch : roadnet->GetHatches()) {
		if (hatch.wall) result.push_back(hatch);
	}
	return result;
}

void Map::AddRouteHatch(const TerrainHatch& hatch) {
	AddHatch(hatch);
	if (hatch.wall && roadnet) roadnet->AppendHatch(hatch);
}

void Map::AddHatch(const TerrainHatch& hatch) {
	const Quad& q = hatch.quad;
	float rotation = hatch.rotation;
	float hw = q.GetSizeX() * 0.5f;
	float hh = q.GetSizeY() * 0.5f;
	float absCos = abs(cos(rotation));
	float absSin = abs(sin(rotation));
	float ahw = hw * absCos + hh * absSin;
	float ahh = hw * absSin + hh * absCos;

	float wx = q.GetPosX(), wy = q.GetPosY();
	int x0 = static_cast<int>(wx - ahw);
	int x1 = static_cast<int>(wx + ahw);
	int y0 = static_cast<int>(wy - ahh);
	int y1 = static_cast<int>(wy + ahh);

	for (int cy = y0; cy <= y1; cy++) {
		for (int cx = x0; cx <= x1; cx++) {
			if (!CheckXY(cx, cy)) continue;
			At(cx, cy).hatches.push_back(hatch);
		}
	}
}

void Map::RemoveHatch(const TerrainHatch& hatch) {
	const Quad& q = hatch.quad;
	float rotation = hatch.rotation;
	float hw = q.GetSizeX() * 0.5f;
	float hh = q.GetSizeY() * 0.5f;
	float absCos = abs(cos(rotation));
	float absSin = abs(sin(rotation));
	float ahw = hw * absCos + hh * absSin;
	float ahh = hw * absSin + hh * absCos;

	float wx = q.GetPosX(), wy = q.GetPosY();
	int x0 = static_cast<int>(wx - ahw);
	int x1 = static_cast<int>(wx + ahw);
	int y0 = static_cast<int>(wy - ahh);
	int y1 = static_cast<int>(wy + ahh);

	auto same = [&](const TerrainHatch& other) {
		return other.wall == hatch.wall && fabsf(other.rotation - rotation) < 1e-4f &&
			fabsf(other.quad.GetPosX() - wx) < 1e-4f && fabsf(other.quad.GetPosY() - wy) < 1e-4f &&
			fabsf(other.quad.GetSizeX() - q.GetSizeX()) < 1e-4f && fabsf(other.quad.GetSizeY() - q.GetSizeY()) < 1e-4f;
	};
	for (int cy = y0; cy <= y1; cy++) {
		for (int cx = x0; cx <= x1; cx++) {
			if (!CheckXY(cx, cy)) continue;
			auto& hatches = At(cx, cy).hatches;
			for (size_t i = 0; i < hatches.size(); i++) {
				if (same(hatches[i])) { hatches.erase(hatches.begin() + i); break; }
			}
		}
	}
}

void Map::RemoveBuildingHatches(Building* building) {
	if (!building || building->GetBasementCount() <= 0) return;
	const Floor* floor = building->GetFloor(-1);
	if (!floor) return;

	float rotation = building->GetRotation();
	for (const Hatch& hatch : floor->GetHatches()) {
		auto [wx, wy] = building->LocalToWorld(hatch.GetPosX(), hatch.GetPosY());
		TerrainHatch removal;
		removal.quad.SetPosition(wx, wy, hatch.GetSizeX(), hatch.GetSizeY());
		removal.rotation = rotation;
		RemoveHatch(removal);
	}
}

namespace {
	float PointSegmentDistSq(float px, float py, float ax, float ay, float bx, float by) {
		float dx = bx - ax, dy = by - ay;
		float lenSq = dx * dx + dy * dy;
		float t = lenSq > 1e-12f ? ((px - ax) * dx + (py - ay) * dy) / lenSq : 0.f;
		t = max(0.f, min(1.f, t));
		float cx = ax + dx * t - px, cy = ay + dy * t - py;
		return cx * cx + cy * cy;
	}

	bool SegmentsCross(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
		auto cross = [](float ox, float oy, float px, float py, float qx, float qy) {
			return (px - ox) * (qy - oy) - (py - oy) * (qx - ox);
		};
		float d1 = cross(cx, cy, dx, dy, ax, ay), d2 = cross(cx, cy, dx, dy, bx, by);
		float d3 = cross(ax, ay, bx, by, cx, cy), d4 = cross(ax, ay, bx, by, dx, dy);
		return ((d1 > 0.f) != (d2 > 0.f)) && ((d3 > 0.f) != (d4 > 0.f));
	}

	float SegmentSegmentDistSq(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
		if (SegmentsCross(ax, ay, bx, by, cx, cy, dx, dy)) return 0.f;
		return min(min(PointSegmentDistSq(ax, ay, cx, cy, dx, dy), PointSegmentDistSq(bx, by, cx, cy, dx, dy)),
			min(PointSegmentDistSq(cx, cy, ax, ay, bx, by), PointSegmentDistSq(dx, dy, ax, ay, bx, by)));
	}

	// 凸四边形(顶点顺/逆时针均可)包含点。
	bool PointInConvexQuad(float px, float py, const float (&xs)[4], const float (&ys)[4]) {
		bool anyPositive = false, anyNegative = false;
		for (int i = 0; i < 4; i++) {
			int j = (i + 1) % 4;
			float c = (xs[j] - xs[i]) * (py - ys[i]) - (ys[j] - ys[i]) * (px - xs[i]);
			if (c > 0.f) anyPositive = true;
			if (c < 0.f) anyNegative = true;
		}
		return !(anyPositive && anyNegative);
	}

	// 折线条带(宽width)是否碰到四边形。
	bool StripHitsQuad(const DemolishRequest& strip, const float (&xs)[4], const float (&ys)[4]) {
		float halfWidth = strip.width * 0.5f;
		float minX = min(min(xs[0], xs[1]), min(xs[2], xs[3])) - halfWidth, maxX = max(max(xs[0], xs[1]), max(xs[2], xs[3])) + halfWidth;
		float minY = min(min(ys[0], ys[1]), min(ys[2], ys[3])) - halfWidth, maxY = max(max(ys[0], ys[1]), max(ys[2], ys[3])) + halfWidth;
		const auto& line = strip.centerline;
		for (size_t i = 0; i + 1 < line.size() || (line.size() == 1 && i == 0); i++) {
			float ax = line[i].first, ay = line[i].second;
			float bx = line.size() == 1 ? ax : line[i + 1].first, by = line.size() == 1 ? ay : line[i + 1].second;
			if (max(ax, bx) < minX || min(ax, bx) > maxX || max(ay, by) < minY || min(ay, by) > maxY) continue;
			if (PointInConvexQuad(ax, ay, xs, ys) || PointInConvexQuad(bx, by, xs, ys)) return true;
			for (int k = 0; k < 4; k++) {
				int m = (k + 1) % 4;
				if (SegmentSegmentDistSq(ax, ay, bx, by, xs[k], ys[k], xs[m], ys[m]) <= halfWidth * halfWidth) return true;
			}
		}
		return false;
	}
}

int Map::DemolishAlongStrips(const vector<DemolishRequest>& strips, const function<bool(const Building*)>& keep) {
	if (strips.empty()) return 0;

	// ---- 1. 命中的建筑(用楼体四角的世界多边形)。园区内部建筑命中则整个园区进拆除名单；园区里有keep的建筑则整个园区不拆。 ----
	unordered_set<Building*> hitBuildings;
	for (auto& [name, building] : buildings) {
		if (!building) continue;
		float xs[4], ys[4];
		const pair<float, float> corners[4] = { { 0.f, 0.f }, { building->GetBodySizeX(), 0.f },
			{ building->GetBodySizeX(), building->GetBodySizeY() }, { 0.f, building->GetBodySizeY() } };
		for (int i = 0; i < 4; i++) {
			auto [wx, wy] = building->LocalToWorld(corners[i].first, corners[i].second);
			xs[i] = wx; ys[i] = wy;
		}
		for (const DemolishRequest& strip : strips) {
			if (StripHitsQuad(strip, xs, ys)) { hitBuildings.insert(building); break; }
		}
	}

	unordered_set<Zone*> doomedZones;
	unordered_set<Building*> doomedBuildings;
	for (Building* building : hitBuildings) {
		Zone* zone = building->GetParentZone();
		if (zone) {
			bool zoneKept = false;
			if (keep) {
				for (Building* member : zone->GetInternalBuildings()) {
					if (member && keep(member)) { zoneKept = true; break; }
				}
			}
			if (!zoneKept) doomedZones.insert(zone);
		}
		else if (!keep || !keep(building)) {
			doomedBuildings.insert(building);
		}
	}
	for (Zone* zone : doomedZones) {
		for (Building* member : zone->GetInternalBuildings()) {
			if (member) doomedBuildings.insert(member);
		}
	}
	if (doomedBuildings.empty() && doomedZones.empty()) return 0;

	// ---- 2. 门/电梯反注册(索引不持有所有权，对象马上要被delete)。 ----
	{
		auto doomedDoor = [&](Door* door) {
			if (door->GetBuilding() && doomedBuildings.count(door->GetBuilding())) return true;
			if (door->GetZone() && doomedZones.count(door->GetZone())) return true;
			if (door->GetRoom() && door->GetRoom()->GetParentBuilding() && doomedBuildings.count(door->GetRoom()->GetParentBuilding())) return true;
			return false;
		};
		vector<Door*> kept;
		for (Door* door : allDoors) {
			if (!doomedDoor(door)) { kept.push_back(door); continue; }
			doorsById.erase(door->GetId());
			if (!door->GetInteractName().empty()) doorsByInteractName.erase(door->GetInteractName());
		}
		allDoors.swap(kept);
		for (Building* building : doomedBuildings) {
			for (ElevatorCabin* cabin : building->GetElevatorCabins()) {
				if (cabin) elevatorCabinsByName.erase(cabin->GetInteractName());
			}
			for (ElevatorFront* front : building->GetElevatorFronts()) {
				if (front) elevatorFrontsByName.erase(front->GetInteractName());
			}
		}
	}

	// ---- 3. 导航图：节点相邻的边全删(楼内连线、接路网的连接边、园区出入口/内部小路)，再删节点本身。路网一侧因断开贯通线
	// 产生的访问节点留在路网里(二度点，无害)。 ----
	vector<const void*> entities;
	for (Building* building : doomedBuildings) entities.push_back(building);
	for (Zone* zone : doomedZones) entities.push_back(zone);

	unordered_set<Node*> doomedNodes;
	unordered_set<int> doomedIds;
	for (const void* entity : entities) {
		auto found = entityNav.find(entity);
		if (found == entityNav.end()) continue;
		for (Node* node : found->second.nodes) {
			if (doomedNodes.insert(node).second) doomedIds.insert(node->GetId());
		}
		for (const auto& [road, t] : found->second.openings) road->RemoveOpening(t, true);
	}
	unordered_set<Connection*> doomedEdges;
	for (auto* graph : { &vehicleNavGraph, &pedestrianNavGraph }) {
		for (int id : doomedIds) {
			auto it = graph->find(id);
			if (it != graph->end()) {
				for (const auto& [toId, edge] : it->second) {
					doomedEdges.insert(edge);
					if (!doomedIds.count(toId)) RemoveGraphEdgeOneWay(*graph, toId, id);
				}
				graph->EraseNode(id);
			}
		}
		// 别处有指向被删节点的单向边(车行图)：整图扫一遍清掉。
		graph->RemoveEdgesIf([&](int, const pair<int, Connection*>& e) {
			if (!doomedIds.count(e.first)) return false;
			doomedEdges.insert(e.second);
			return true;
		});
	}
	for (Connection* edge : doomedEdges) delete edge;
	navAnchorNodes.erase(remove_if(navAnchorNodes.begin(), navAnchorNodes.end(),
		[&](Node* node) { return doomedNodes.count(node) > 0; }), navAnchorNodes.end());
	for (Node* node : doomedNodes) delete node;
	for (Zone* zone : doomedZones) {
		for (Road* road : zone->GetInternalRoads()) {
			throughLines.erase(road);
			internalRoadOwner.erase(road);
		}
	}
	{
		lock_guard<mutex> lock(nodeIndexMutex);
		nodeIndex.clear();
		nodeIndexAnchorCount = static_cast<size_t>(-1);
		nodeIndexExternCount = static_cast<size_t>(-1);
	}

	// ---- 4. 基坑洞、树。 ----
	for (Building* building : doomedBuildings) RemoveBuildingHatches(building);
	// 只清楼体/园区本身范围内的树：楼体用body(和命中判定一致，不是整块Building区域——后者一直延伸到路边)，不留余量，
	// 否则会把相邻大路两侧的行道树一并拆掉。
	struct Footprint { float x, y, halfX, halfY, cosR, sinR; };
	vector<Footprint> footprints;
	constexpr float kTreeMargin = 0.1f;
	for (Zone* zone : doomedZones) {
		float rotation = zone->GetRotation();
		footprints.push_back({ zone->GetPosX(), zone->GetPosY(), zone->GetSizeX() * 0.5f + kTreeMargin,
			zone->GetSizeY() * 0.5f + kTreeMargin, cosf(rotation), sinf(rotation) });
	}
	int removedTrees = vegetation.RemoveIf([&](const TreeInstance& tree) {
		for (Building* building : doomedBuildings) {
			auto [lx, ly] = building->WorldToLocal(tree.x, tree.y);
			if (lx >= -kTreeMargin && lx <= building->GetBodySizeX() + kTreeMargin &&
				ly >= -kTreeMargin && ly <= building->GetBodySizeY() + kTreeMargin) return true;
		}
		for (const Footprint& fp : footprints) {
			float dx = tree.x - fp.x, dy = tree.y - fp.y;
			float lx = dx * fp.cosR + dy * fp.sinR, ly = -dx * fp.sinR + dy * fp.cosR;
			if (fabsf(lx) <= fp.halfX && fabsf(ly) <= fp.halfY) return true;
		}
		return false;
	});

	// ---- 5. 从容器摘掉并delete(先建筑后园区：建筑的boundaryRoad指向园区内部小路)。 ----
	int count = static_cast<int>(doomedBuildings.size());
	for (Building* building : doomedBuildings) {
		buildings.erase(building->GetName());
		entityNav.erase(building);
	}
	for (Zone* zone : doomedZones) {
		zones.erase(zone->GetName());
		entityNav.erase(zone);
	}
	for (Building* building : doomedBuildings) delete building;
	for (Zone* zone : doomedZones) delete zone;

	debugf(DebugLevel::Log, "Map::DemolishAlongStrips: 拆除%d座建筑、%d个园区，清理%d棵树。\n", count, static_cast<int>(doomedZones.size()), removedTrees);
	return count;
}

const unordered_map<string, TerrainAppearance>& Map::GetTerrainAppearances() const {
	if (terrainAppearancesBuilt) return terrainAppearances;
	terrainAppearancesBuilt = true;
	// 默认地形"plain"没有mod：不声明材质(material.defined=false)、不指定地图颜色，都由渲染层/界面兜底。
	terrainAppearances["plain"] = TerrainAppearance();
	for (const auto& id : terrainFactory.GetRegisteredIds()) {
		Terrain terrain(&terrainFactory, id);
		terrain.SetupTexture();
		terrainAppearances[terrain.GetType()] = { terrain.GetMapColor(), terrain.GetMaterialSpec() };
	}
	return terrainAppearances;
}

std::shared_ptr<Map::SearchGraph> Map::AcquireSearchGraph(const NavGraph& graph,
	std::shared_ptr<SearchGraph>& slot) const {
	// 图有没有变只看NavGraph::revision(O(1))；原来遍历所有边算校验和，每次寻路约0.5ms。
	std::lock_guard<std::mutex> lock(searchGraphMutex);
	if (slot && slot->revision == graph.Revision()) return slot;

	auto built = std::make_shared<SearchGraph>();
	built->revision = graph.Revision();
	auto indexOf = [&](int id) {
		auto [it, inserted] = built->index.emplace(id, static_cast<int>(built->ids.size()));
		if (inserted) {
			built->ids.push_back(id);
			built->x.push_back(0.f);
			built->y.push_back(0.f);
		}
		return it->second;
	};
	for (const auto& [id, edges] : graph) {
		indexOf(id);
		for (const auto& edge : edges) indexOf(edge.first);
	}
	const size_t count = built->ids.size();
	built->adjacency.resize(count);
	vector<char> hasCoord(count, 0);
	struct EdgeGeom { int from, to; float weight; };
	vector<EdgeGeom> geoms;
	std::unordered_set<const Connection*> segmentSeen;
	for (const auto& [id, edges] : graph) {
		const int from = built->index[id];
		for (const auto& [neighborId, connection] : edges) {
			if (!connection) continue;
			const int to = built->index[neighborId];
			const float weight = connection->CalcDistance();
			built->adjacency[from].push_back({ to, weight });
			geoms.push_back({ from, to, weight });
			// 坐标：Connection的两端点里id匹配的那个(邻接表里的边可能反向存放)。
			const Node startNode = connection->GetStart();
			const Node endNode = connection->GetEnd();
			if (segmentSeen.insert(connection).second) {
				built->segments.push_back({ connection, startNode.GetX(), startNode.GetY(), startNode.GetZ(),
					endNode.GetX(), endNode.GetY(), endNode.GetZ(), !connection->GetControls().empty() });
			}
			auto assign = [&](int nodeIdx, int nodeId) {
				if (hasCoord[nodeIdx]) return;
				if (startNode.GetId() == nodeId) { built->x[nodeIdx] = startNode.GetX(); built->y[nodeIdx] = startNode.GetY(); hasCoord[nodeIdx] = 1; }
				else if (endNode.GetId() == nodeId) { built->x[nodeIdx] = endNode.GetX(); built->y[nodeIdx] = endNode.GetY(); hasCoord[nodeIdx] = 1; }
			};
			assign(from, id);
			assign(to, neighborId);
		}
	}
	bool allCoords = true;
	for (size_t i = 0; i < count; i++) if (!hasCoord[i]) { allCoords = false; break; }
	if (allCoords) {
		// 启发缩放：保证每条边 scale*直线距离 <= 边权(一致性)，坐标/曲线有出入时自动降低而不是算出次优路线。
		float scale = 1.f;
		for (const EdgeGeom& g : geoms) {
			const float dx = built->x[g.from] - built->x[g.to], dy = built->y[g.from] - built->y[g.to];
			const float dist = sqrtf(dx * dx + dy * dy);
			if (dist > 1e-4f && g.weight < dist * scale) scale = g.weight / dist;
		}
		built->heuristicScale = scale;
	}
	slot = built;
	return built;
}

vector<int> Map::FindPath(const NavGraph& graph,
	int fromNodeId, int toNodeId) const {
	if (fromNodeId == toNodeId) return { fromNodeId };

	std::shared_ptr<SearchGraph> search = AcquireSearchGraph(graph, &graph == &vehicleNavGraph ? vehicleSearchGraph : pedestrianSearchGraph);
	auto fromIt = search->index.find(fromNodeId), toIt = search->index.find(toNodeId);
	if (fromIt == search->index.end() || toIt == search->index.end()) return {};
	const int source = fromIt->second, goal = toIt->second;
	const size_t count = search->ids.size();
	// 每线程复用的缓冲区：用代数戳代替每次清零/分配。
	struct Scratch { vector<float> dist; vector<int> prev; vector<uint32_t> seen, closed; uint32_t generation = 0; };
	thread_local Scratch scratch;
	if (scratch.dist.size() < count) {
		scratch.dist.resize(count);
		scratch.prev.resize(count);
		scratch.seen.assign(count, 0);
		scratch.closed.assign(count, 0);
		scratch.generation = 0;
	}
	const uint32_t gen = ++scratch.generation;
	const float hScale = search->heuristicScale;
	const float goalX = search->x[goal], goalY = search->y[goal];
	auto heuristic = [&](int i) -> float {
		if (hScale <= 0.f) return 0.f;
		const float dx = search->x[i] - goalX, dy = search->y[i] - goalY;
		return hScale * sqrtf(dx * dx + dy * dy);
	};

	using QueueEntry = pair<float, int>; // (已走距离+启发值, 下标)，最小堆
	priority_queue<QueueEntry, vector<QueueEntry>, greater<QueueEntry>> queue;
	scratch.seen[source] = gen;
	scratch.dist[source] = 0.f;
	scratch.prev[source] = -1;
	queue.push({ heuristic(source), source });
	bool found = false;
	while (!queue.empty()) {
		const int cur = queue.top().second;
		queue.pop();
		if (scratch.closed[cur] == gen) continue;
		scratch.closed[cur] = gen;
		if (cur == goal) { found = true; break; }
		const float d = scratch.dist[cur];
		for (const SearchGraph::Arc& arc : search->adjacency[cur]) {
			if (scratch.closed[arc.to] == gen) continue;
			const float newDist = d + arc.weight;
			if (scratch.seen[arc.to] != gen || newDist < scratch.dist[arc.to]) {
				scratch.seen[arc.to] = gen;
				scratch.dist[arc.to] = newDist;
				scratch.prev[arc.to] = cur;
				queue.push({ newDist + heuristic(arc.to), arc.to });
			}
		}
	}

	vector<int> idPath;
	if (found) {
		for (int i = goal; i != -1; i = scratch.prev[i]) idPath.push_back(search->ids[i]);
		reverse(idPath.begin(), idPath.end());
	}
	return idPath;
}

void Map::EnsureNodeIndex() const {
	std::lock_guard<std::mutex> lock(nodeIndexMutex);
	const vector<Node*>& externs = GetExterns();
	if (nodeIndexAnchorCount != navAnchorNodes.size() || nodeIndexExternCount != externs.size()) {
		nodeIndex.clear();
		for (const Node* node : navAnchorNodes) nodeIndex[node->GetId()] = node;
		for (const Node* node : externs) nodeIndex[node->GetId()] = node;
		nodeIndexAnchorCount = navAnchorNodes.size();
		nodeIndexExternCount = externs.size();
	}
}

namespace {
	// 单位化(dx,dy)；零向量返回(0,0)。
	void NormalizeFlee(float& dx, float& dy) {
		float length = std::sqrt(dx * dx + dy * dy);
		if (length < 1e-6f) { dx = 0.f; dy = 0.f; return; }
		dx /= length; dy /= length;
	}
}

Map::FleeStep Map::StartPedestrianFlee(float x, float y, float awayFromX, float awayFromY) const {
	FleeStep step;
	EnsureNodeIndex();
	// 最近的行人线：双向边只看一个方向(id < 邻居id)，点到线段的水平距离。
	float bestDistance = FLT_MAX;
	int bestA = -1, bestB = -1;
	for (const auto& [id, neighbors] : pedestrianNavGraph) {
		auto itA = nodeIndex.find(id);
		if (itA == nodeIndex.end()) continue;
		const Node* a = itA->second;
		for (const auto& [neighborId, connection] : neighbors) {
			if (neighborId < id) continue;
			auto itB = nodeIndex.find(neighborId);
			if (itB == nodeIndex.end()) continue;
			const Node* b = itB->second;
			float abx = b->GetX() - a->GetX(), aby = b->GetY() - a->GetY();
			float lengthSq = abx * abx + aby * aby;
			float t = lengthSq > 1e-9f ? ((x - a->GetX()) * abx + (y - a->GetY()) * aby) / lengthSq : 0.f;
			t = max(0.f, min(1.f, t));
			float px = a->GetX() + abx * t - x, py = a->GetY() + aby * t - y;
			float distance = px * px + py * py;
			if (distance < bestDistance) { bestDistance = distance; bestA = id; bestB = neighborId; }
		}
	}
	if (bestA < 0) return step;

	// 两个端点里选更背离目标的：端点方向(相对市民)和"目标→市民"方向的点积大者。
	float awayX = x - awayFromX, awayY = y - awayFromY;
	NormalizeFlee(awayX, awayY);
	const Node* a = nodeIndex.at(bestA);
	const Node* b = nodeIndex.at(bestB);
	auto score = [&](const Node* node) {
		float dx = node->GetX() - x, dy = node->GetY() - y;
		NormalizeFlee(dx, dy);
		return dx * awayX + dy * awayY;
	};
	const bool chooseA = score(a) >= score(b);
	const Node* next = chooseA ? a : b;
	step.ok = true;
	step.nodeId = next->GetId();
	step.prevNodeId = chooseA ? bestB : bestA;
	step.x = next->GetX(); step.y = next->GetY(); step.z = next->GetZ();
	return step;
}

Map::FleeStep Map::NextPedestrianFlee(int nodeId, int prevNodeId, float awayFromX, float awayFromY) const {
	FleeStep step;
	EnsureNodeIndex();
	auto graphIt = pedestrianNavGraph.find(nodeId);
	auto nodeIt = nodeIndex.find(nodeId);
	if (graphIt == pedestrianNavGraph.end() || nodeIt == nodeIndex.end()) return step;
	const Node* here = nodeIt->second;
	float awayX = here->GetX() - awayFromX, awayY = here->GetY() - awayFromY;
	NormalizeFlee(awayX, awayY);

	float bestScore = -FLT_MAX;
	const Node* best = nullptr;
	bool hasPrev = false;
	for (const auto& [neighborId, connection] : graphIt->second) {
		if (neighborId == prevNodeId) { hasPrev = true; continue; } // 不回头，死胡同时再用
		auto it = nodeIndex.find(neighborId);
		if (it == nodeIndex.end()) continue;
		float dx = it->second->GetX() - here->GetX(), dy = it->second->GetY() - here->GetY();
		NormalizeFlee(dx, dy);
		float score = dx * awayX + dy * awayY;
		if (score > bestScore) { bestScore = score; best = it->second; }
	}
	if (!best && hasPrev) {
		auto it = nodeIndex.find(prevNodeId);
		if (it != nodeIndex.end()) best = it->second;
	}
	if (!best) return step;
	step.ok = true;
	step.nodeId = best->GetId();
	step.prevNodeId = nodeId;
	step.x = best->GetX(); step.y = best->GetY(); step.z = best->GetZ();
	return step;
}

vector<const Node*> Map::FindPedestrianPath(int fromNodeId, int toNodeId) const {
	// id -> 拥有生命周期的Node*，供按id序列反查真正的指针（Connection::GetStart()/GetEnd()
	// 返回的是Node副本，不能直接拿它们的地址）。缓存起来，节点数量变了才重建。
	// 只在检查/重建时持锁；之后多个线程并发只读nodeIndex（重建只会发生在地图生成阶段，那时还没有异步寻路）。
	EnsureNodeIndex();

	vector<int> idPath = FindPath(pedestrianNavGraph, fromNodeId, toNodeId);
	if (idPath.empty()) return {};

	vector<const Node*> result;
	for (int id : idPath) {
		auto it = nodeIndex.find(id);
		if (it != nodeIndex.end()) result.push_back(it->second);
	}
	return result;
}

vector<Connection*> Map::FindVehiclePath(int fromNodeId, int toNodeId) const {
	vector<int> idPath = FindPath(vehicleNavGraph, fromNodeId, toNodeId);
	if (idPath.size() < 2) return {}; // 起点终点相同(idPath=={fromNodeId})没有edge可拼，视为无路径

	vector<Connection*> result;
	for (size_t i = 0; i + 1 < idPath.size(); i++) {
		auto it = vehicleNavGraph.find(idPath[i]);
		if (it == vehicleNavGraph.end()) return {}; // 理论不会发生，防御性兜底
		Connection* edge = nullptr;
		for (const auto& [neighborId, connection] : it->second) {
			if (neighborId == idPath[i + 1]) { edge = connection; break; }
		}
		if (!edge) return {};
		result.push_back(edge);
	}
	return result;
}

Connection* Map::FindPedestrianEdge(int fromNodeId, int toNodeId) const {
	auto it = pedestrianNavGraph.find(fromNodeId);
	if (it == pedestrianNavGraph.end()) return nullptr;
	for (const auto& [neighborId, connection] : it->second) {
		if (neighborId == toNodeId) return connection;
	}
	return nullptr;
}

bool Map::GetLaneSegmentAt(Road* road, float x, float y, float dirX, float dirY, LaneSegment& out) const {
	if (!road) return false;

	float t = ProjectPointOntoRoad(road, x, y);

	// 用dir和道路在t处切线的点积判断同向的那一侧(同ConnectPathRoad/ConnectZoneAccessPoint判断近侧的思路)。
	float tdx, tdy, tdz;
	road->GetTangent(t, tdx, tdy, tdz);
	bool useForwardSide = (dirX * tdx + dirY * tdy) >= 0.f;

	int side, laneIndex;
	if (!ResolveAccessLane(road, /*isVehicle=*/true, useForwardSide, side, laneIndex)) return false;

	auto it = throughLines.find(road);
	if (it == throughLines.end()) return false;
	for (const ThroughLine& line : it->second[side]) {
		if (line.laneIndex != laneIndex) continue;
		if (t < line.tLo || t > line.tHi) continue;

		out.edge = line.edge;
		out.fromAnchor = line.fromAnchor;
		out.toAnchor = line.toAnchor;
		out.t = t;
		auto [wx, wy] = ComputeLaneAnchorPosition(road, t, true, side, laneIndex);
		out.worldX = wx;
		out.worldY = wy;
		out.worldZ = road->GetPoint(t).GetZ();
		return true;
	}
	return false; // 理论不会发生：每条车道全长应该被throughLines的若干段完整覆盖
}

namespace {
	// 定义在下面(PlanPedestrianRoute也要用)，默认参数只能写在这里。
	void AppendConnectionPoints(vector<Map::NavPoint>& points, Connection* connection, vector<Map::NavEdge>* edges = nullptr, bool reverse = false);
	// 行人路线缓存用，定义在Map::Tick附近。
	Map::VehicleRoutePlan ReversePedestrianPlan(const Map::VehicleRoutePlan& plan);
	uint64_t RouteKey(int a, int b);
}

Map::VehicleRoutePlan Map::PlanPedestrianRoute(Room* startRoom, float x, float y, Room* destRoom, float z) const {
	return PlanPedestrianRouteFromNode(startRoom ? startRoom->GetNavigationNode() : nullptr, x, y,
		destRoom ? destRoom->GetNavigationNode() : nullptr, z);
}

Map::VehicleRoutePlan Map::PlanPedestrianRouteToGreen(Room* startRoom, float x, float y, const Green* green, int circleIndex,
	float targetX, float targetY, float z) const {
	VehicleRoutePlan plan;
	if (!green || circleIndex < 0 || circleIndex >= static_cast<int>(green->GetCircles().size())) return plan;
	const Node* center = green->GetCircles()[circleIndex].centerNode;
	if (!center) return plan;
	plan = PlanPedestrianRouteFromNode(startRoom ? startRoom->GetNavigationNode() : nullptr, x, y, center, z);
	if (plan.status == VehicleRoutePlan::OK) {
		// 最后一段：圆心 -> 圆内随机点
		plan.points.push_back(NavPoint{ targetX, targetY, center->GetZ() });
		plan.edges.push_back({ nullptr, static_cast<int>(plan.points.size()) - 2, static_cast<int>(plan.points.size()) - 1 });
	}
	return plan;
}

Map::VehicleRoutePlan Map::PlanPedestrianRouteFromGreen(const Green* green, int circleIndex, Room* destRoom) const {
	VehicleRoutePlan plan;
	if (!green || circleIndex < 0 || circleIndex >= static_cast<int>(green->GetCircles().size())) return plan;
	const Node* center = green->GetCircles()[circleIndex].centerNode;
	if (!center) return plan;
	return PlanPedestrianRouteFromNode(center, center->GetX(), center->GetY(), destRoom ? destRoom->GetNavigationNode() : nullptr);
}

Map::VehicleRoutePlan Map::PlanPedestrianRouteFromNode(const Node* startNode, float x, float y, const Node* destNode, float z) const {
	VehicleRoutePlan plan;
	if (!destNode) return plan;

	auto toPoint = [](const Node* node) { return NavPoint{ node->GetX(), node->GetY(), node->GetZ() }; };
	std::shared_ptr<SearchGraph> search = AcquireSearchGraph(pedestrianNavGraph, pedestrianSearchGraph);
	// 从图上一个节点到destNode：带缓存(A->B与B->A同一条，按min->max方向存；命中后按需倒过来；不连通也缓存)。
	auto planFromNode = [&](const Node* candidate) {
		VehicleRoutePlan result;
		if (candidate->GetId() == destNode->GetId()) {
			result.status = VehicleRoutePlan::OK;
			result.points = { toPoint(candidate) };
			return result;
		}
		const int fromId = candidate->GetId(), toId = destNode->GetId();
		const uint64_t routeKey = RouteKey(fromId, toId);
		const bool forward = fromId < toId;
		{
			std::lock_guard<std::mutex> lock(search->cacheMutex);
			auto cached = search->routes.find(routeKey);
			if (cached != search->routes.end()) {
				cached->second.lastHit = routeClock.load();
				routeHits++;
				if (cached->second.plan.status != VehicleRoutePlan::OK) return cached->second.plan;
				return forward ? cached->second.plan : ReversePedestrianPlan(cached->second.plan);
			}
		}
		routeMisses++;
		auto store = [&](const VehicleRoutePlan& stored) {
			std::lock_guard<std::mutex> lock(search->cacheMutex);
			SearchGraph::RouteEntry& entry = search->routes[routeKey];
			entry.plan = forward ? stored : ReversePedestrianPlan(stored);
			entry.lastHit = routeClock.load();
		};
		vector<const Node*> path = FindPedestrianPath(fromId, toId);
		if (path.empty()) {
			result.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
			store(result);
			return result;
		}
		result.status = VehicleRoutePlan::OK;
		// 沿每条边的曲线采样(曲线路上的行人车道边带控制点，只连节点会切弦)；边双向，起点不是Start就倒着走。
		result.points.push_back(toPoint(path.front()));
		for (size_t i = 0; i + 1 < path.size(); i++) {
			Connection* edge = FindPedestrianEdge(path[i]->GetId(), path[i + 1]->GetId());
			if (!edge) {
				result.points.push_back(toPoint(path[i + 1]));
				result.edges.push_back({ nullptr, static_cast<int>(result.points.size()) - 2, static_cast<int>(result.points.size()) - 1 });
				continue;
			}
			AppendConnectionPoints(result.points, edge, &result.edges, edge->GetStart().GetId() != path[i]->GetId());
		}
		store(result);
		return result;
	};

	// 给定起点节点：直接从它出发。
	if (startNode && pedestrianNavGraph.count(startNode->GetId())) {
		VehicleRoutePlan result = planFromNode(startNode);
		if (result.status != VehicleRoutePlan::OK) result.points = { toPoint(startNode) };
		return result;
	}

	// 起点是任意位置(走在半路上重新规划、玩家的导航线)：接到离它最近的行人边上(2026-12-13)，不再接"最近的节点"——
	// 人走在人行道中段时，最近的节点常常是墙后房间的节点(人行道贯通线只在路口和建筑接入点才有节点)，按节点接会直线穿墙进楼、
	// 再从房间绕出来。给了z(脚底高度，地图单位)就按3D距离比，楼里上下层同一位置的走廊不会接错层。
	const bool useZ = !std::isnan(z);
	struct EdgeHit {
		Connection* edge = nullptr;
		float t = 0.f;     // 垂足在边上的参数[0,1]
		NavPoint foot;
		float distSq = FLT_MAX;
	};
	auto distSqTo = [&](float px, float py, float pz) {
		const float dx = px - x, dy = py - y, dz = useZ ? pz - z : 0.f;
		return dx * dx + dy * dy + dz * dz;
	};
	// 点到线段ab(带高度)的垂足：参数u按水平投影算。
	auto footOnSegment = [&](const NavPoint& a, const NavPoint& b, float& u, NavPoint& foot) {
		const float abx = b.x - a.x, aby = b.y - a.y;
		const float lenSq = abx * abx + aby * aby;
		u = lenSq > 1e-8f ? std::clamp(((x - a.x) * abx + (y - a.y) * aby) / lenSq, 0.f, 1.f) : 0.f;
		foot = NavPoint{ a.x + abx * u, a.y + aby * u, a.z + (b.z - a.z) * u };
		return distSqTo(foot.x, foot.y, foot.z);
	};
	// 第一遍：按弦(两端点连线)找最近的kEdgeCandidates条边(扫编译图里的segments，每条Connection一项；只留一个按距离排好的小数组)。
	constexpr size_t kEdgeCandidates = 8;
	vector<EdgeHit> hits;
	hits.reserve(kEdgeCandidates + 1);
	for (const SearchGraph::Segment& segment : search->segments) {
		EdgeHit hit;
		hit.edge = segment.edge;
		hit.distSq = footOnSegment(NavPoint{ segment.ax, segment.ay, segment.az }, NavPoint{ segment.bx, segment.by, segment.bz }, hit.t, hit.foot);
		if (hits.size() == kEdgeCandidates && hit.distSq >= hits.back().distSq) continue;
		auto at = std::upper_bound(hits.begin(), hits.end(), hit.distSq, [](float d, const EdgeHit& h) { return d < h.distSq; });
		hits.insert(at, hit);
		if (hits.size() > kEdgeCandidates) hits.pop_back();
	}
	if (!hits.empty()) {
		// 第二遍：带控制点的曲线边按采样折线重算垂足(弦会偏离曲线)。
		for (EdgeHit& hit : hits) {
			if (hit.edge->GetControls().empty()) continue; // 只有少数曲线边走这里
			const int steps = std::clamp(static_cast<int>(ceilf(hit.edge->CalcDistance() / 0.5f)), 2, 64);
			Node prev = hit.edge->GetPoint(0.f);
			hit.distSq = FLT_MAX;
			for (int i = 1; i <= steps; i++) {
				const Node cur = hit.edge->GetPoint(static_cast<float>(i) / steps);
				float u;
				NavPoint foot;
				const float d = footOnSegment(NavPoint{ prev.GetX(), prev.GetY(), prev.GetZ() }, NavPoint{ cur.GetX(), cur.GetY(), cur.GetZ() }, u, foot);
				if (d < hit.distSq) {
					hit.distSq = d;
					hit.foot = foot;
					hit.t = (static_cast<float>(i - 1) + u) / steps;
				}
				prev = cur;
			}
		}
		std::sort(hits.begin(), hits.end(), [](const EdgeHit& a, const EdgeHit& b) { return a.distSq < b.distSq; });

		auto planLength = [](const vector<NavPoint>& points) {
			float length = 0.f;
			for (size_t i = 1; i < points.size(); i++) {
				const float dx = points[i].x - points[i - 1].x, dy = points[i].y - points[i - 1].y, dz = points[i].z - points[i - 1].z;
				length += sqrtf(dx * dx + dy * dy + dz * dz);
			}
			return length;
		};
		// 从最近的边开始：垂足沿边走到起点端或终点端，再接图上的路线，两头取总长短的；两头都到不了就换下一条边。
		for (const EdgeHit& hit : hits) {
			VehicleRoutePlan best;
			float bestCost = FLT_MAX;
			for (int side = 0; side < 2; side++) {
				const bool toEnd = side == 1;
				const Node endpoint = toEnd ? hit.edge->GetEnd() : hit.edge->GetStart();
				VehicleRoutePlan rest = planFromNode(&endpoint);
				if (rest.status != VehicleRoutePlan::OK || rest.points.empty()) continue;
				VehicleRoutePlan candidate;
				candidate.status = VehicleRoutePlan::OK;
				candidate.points.push_back(hit.foot);
				const float t1 = toEnd ? 1.f : 0.f;
				const int steps = std::clamp(static_cast<int>(ceilf(fabsf(t1 - hit.t) * hit.edge->CalcDistance() / 0.5f)), 1, 64);
				for (int i = 1; i <= steps; i++) {
					const Node p = hit.edge->GetPoint(hit.t + (t1 - hit.t) * static_cast<float>(i) / steps);
					candidate.points.push_back({ p.GetX(), p.GetY(), p.GetZ() });
				}
				const int offset = static_cast<int>(candidate.points.size()) - 1; // 端点在合并后的下标(rest.points[0]就是它)
				candidate.edges.push_back({ hit.edge, 0, offset });
				for (size_t i = 1; i < rest.points.size(); i++) candidate.points.push_back(rest.points[i]);
				for (const NavEdge& edge : rest.edges) candidate.edges.push_back({ edge.edge, edge.firstPoint + offset, edge.lastPoint + offset });
				const float cost = planLength(candidate.points);
				if (cost < bestCost) {
					bestCost = cost;
					best = std::move(candidate);
				}
			}
			if (best.status == VehicleRoutePlan::OK) return best;
		}
		plan.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
		plan.points = { hits.front().foot };
		return plan;
	}

	// 图里一条边都没有：退回按最近的节点接(有出边的才算)。
	vector<pair<float, const Node*>> nearest;
	auto consider = [&](const Node* node) {
		if (!node || !pedestrianNavGraph.count(node->GetId())) return;
		nearest.push_back({ distSqTo(node->GetX(), node->GetY(), node->GetZ()), node });
	};
	for (const Node* node : navAnchorNodes) consider(node);
	for (const Node* node : GetExterns()) consider(node);
	if (nearest.empty()) return plan;
	sort(nearest.begin(), nearest.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	for (size_t i = 0; i < nearest.size() && i < 6; i++) {
		VehicleRoutePlan result = planFromNode(nearest[i].second);
		if (result.status == VehicleRoutePlan::OK) return result;
	}
	plan.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
	plan.points = { toPoint(nearest.front().second) };
	return plan;
}

namespace {
	// 沿Connection采样；和上一段首尾重合的点不重复加。车行边都是单向Start->End；行人边双向，reverse=true时从End走到Start。
	// edges非空时记录这条Connection占用的点下标范围(首点是和上一段共用的端点)。
	void AppendConnectionPoints(vector<Map::NavPoint>& points, Connection* connection, vector<Map::NavEdge>* edges, bool reverse) {
		int steps = std::clamp(static_cast<int>(ceilf(connection->CalcDistance() / 0.5f)), 2, 64);
		int first = points.empty() ? 0 : static_cast<int>(points.size()) - 1;
		for (int i = points.empty() ? 0 : 1; i <= steps; i++) {
			float f = static_cast<float>(i) / steps;
			Node p = connection->GetPoint(reverse ? 1.f - f : f);
			points.push_back({ p.GetX(), p.GetY(), p.GetZ() });
		}
		if (edges) edges->push_back({ connection, first, static_cast<int>(points.size()) - 1 });
	}

	float PathLength(const vector<Connection*>& edges) {
		float total = 0.f;
		for (Connection* edge : edges) total += edge->CalcDistance();
		return total;
	}
}

void Map::RegisterAuxNavNode(const AuxNavNode& aux) {
	if (!aux.node) return;
	auxNavNodes[aux.node->GetId()] = aux;
}

void Map::UnregisterAuxNavNode(int nodeId) {
	auxNavNodes.erase(nodeId);
}

const Map::AuxNavNode* Map::FindAuxNavNode(int nodeId) const {
	auto it = auxNavNodes.find(nodeId);
	return it != auxNavNodes.end() ? &it->second : nullptr;
}

bool Map::AppendLegPoints(int fromId, int toId, vector<NavPoint>& points, vector<NavEdge>* edges) const {
	if (fromId == toId) return true;
	const AuxNavNode* fromAux = FindAuxNavNode(fromId);
	const AuxNavNode* toAux = FindAuxNavNode(toId);

	vector<NavPoint> leg = points;
	vector<NavEdge> legEdges;
	if (edges) legEdges = *edges;
	auto addNode = [&leg](const Node* node) {
		leg.push_back({ node->GetX(), node->GetY(), node->GetZ() });
	};

	// 同一段车道上，起点站在上游：直接走两个stationNode的直线弦。
	if (fromAux && toAux && fromAux->sourceEdge == toAux->sourceEdge && fromAux->t < toAux->t) {
		if (leg.empty()) addNode(fromAux->node);
		int first = static_cast<int>(leg.size()) - 1;
		addNode(toAux->node);
		legEdges.push_back({ fromAux->sourceEdge, first, static_cast<int>(leg.size()) - 1 });
		points = std::move(leg);
		if (edges) *edges = std::move(legEdges);
		return true;
	}

	int graphFrom = fromAux ? fromAux->laneTo->GetId() : fromId;
	int graphTo = toAux ? toAux->laneFrom->GetId() : toId;
	vector<Connection*> middle;
	if (graphFrom != graphTo) {
		middle = FindVehiclePath(graphFrom, graphTo);
		if (middle.empty()) return false;
	}

	if (fromAux) {
		if (leg.empty()) addNode(fromAux->node);
		AppendConnectionPoints(leg, fromAux->outEdge, &legEdges);
	}
	for (Connection* edge : middle) AppendConnectionPoints(leg, edge, &legEdges);
	if (toAux) AppendConnectionPoints(leg, toAux->inEdge, &legEdges);
	points = std::move(leg);
	if (edges) *edges = std::move(legEdges);
	return true;
}

Map::VehicleRoutePlan Map::PlanVehicleLeg(int fromNodeId, int toNodeId) const {
	VehicleRoutePlan plan;
	if (fromNodeId == toNodeId) {
		// 起点==终点：只给一个点（取辅助节点的坐标）。
		if (const AuxNavNode* aux = FindAuxNavNode(fromNodeId)) {
			plan.points.push_back({ aux->node->GetX(), aux->node->GetY(), aux->node->GetZ() });
			plan.status = VehicleRoutePlan::OK;
		}
		else {
			plan.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
		}
		return plan;
	}
	plan.status = AppendLegPoints(fromNodeId, toNodeId, plan.points, &plan.edges)
		? VehicleRoutePlan::OK : VehicleRoutePlan::NO_PATH_TO_DESTINATION;
	if (plan.status != VehicleRoutePlan::OK) { plan.points.clear(); plan.edges.clear(); }
	return plan;
}

Map::VehicleRoutePlan Map::PlanVehicleRoute(Room* startRoom, float x, float y, Room* destRoom) const {
	Node* destNode = destRoom ? destRoom->GetNavigationNode() : nullptr;
	if (!destNode) {
		VehicleRoutePlan plan;
		plan.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
		return plan;
	}
	return PlanVehicleRouteToNode(startRoom, x, y, destNode->GetId());
}

Map::VehicleRoutePlan Map::PlanVehicleRouteToNode(Room* startRoom, float x, float y, int destNodeId,
	bool useHeading, float headingX, float headingY) const {
	VehicleRoutePlan plan;
	const AuxNavNode* destAux = FindAuxNavNode(destNodeId);
	// 终点在车行图上的接入锚点：辅助节点（公交站）接在laneFrom，之后再走inEdge。
	int graphDestId = destAux ? destAux->laneFrom->GetId() : destNodeId;

	// 车在房间里：从房间自己的导航节点出发。
	if (startRoom) {
		Node* startNode = startRoom->GetNavigationNode();
		auto outIt = startNode ? vehicleNavGraph.find(startNode->GetId()) : vehicleNavGraph.end();
		if (outIt == vehicleNavGraph.end() || outIt->second.empty()) return plan; // NO_ROAD_CONNECTION

		if (startNode->GetId() == destNodeId) {
			plan.status = VehicleRoutePlan::OK; // 已经在目的房间
			return plan;
		}
		plan.points.push_back({ startNode->GetX(), startNode->GetY(), startNode->GetZ() });
		if (!AppendLegPoints(startNode->GetId(), destNodeId, plan.points, &plan.edges)) {
			plan.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
			plan.points.resize(1);
			plan.edges.clear();
			AppendConnectionPoints(plan.points, outIt->second.front().second, &plan.edges); // 只画连出去的第一条边
			return plan;
		}
		plan.status = VehicleRoutePlan::OK;
		return plan;
	}

	// 车不在房间里：收集所有能走车的路（大路+小路+Zone内部路），按垂足距离排序。
	vector<Road*> roads = GetRoads();
	for (Road* road : GetPathRoads()) roads.push_back(road);
	for (const auto& [zoneName, zone] : GetZones()) {
		if (!zone) continue;
		for (Road* road : zone->GetInternalRoads()) roads.push_back(road);
	}
	struct RoadCandidate { Road* road; float distSq; };
	vector<RoadCandidate> nearby;
	for (Road* road : roads) {
		if (!road) continue;
		float t = ProjectPointOntoRoad(road, x, y);
		Node foot = road->GetPoint(t);
		float dx = foot.GetX() - x, dy = foot.GetY() - y;
		nearby.push_back({ road, dx * dx + dy * dy });
	}
	sort(nearby.begin(), nearby.end(), [](const RoadCandidate& a, const RoadCandidate& b) { return a.distSq < b.distSq; });

	// 每条候选路按两个行驶方向各试一次，取总长最短的；只试最近的几条（有的路没有车行道/
	// 没接进图，GetLaneSegmentAt会失败）。找不到通路时退而求其次，用第一个拿到车道段的候选
	// 画"接到路上"的短折线。
	struct Pick {
		bool valid = false;
		LaneSegment segment;
		vector<Connection*> edges;
		bool reachable = false;
		bool direct = false; // 终点是同一段车道上、位于下游的公交站：垂足直接开到站
		float cost = FLT_MAX;
	};
	Pick best, fallback;
	int tried = 0;
	for (const RoadCandidate& candidate : nearby) {
		if (tried >= kEntryRoadCandidates) break;
		float t = ProjectPointOntoRoad(candidate.road, x, y);
		float tdx, tdy, tdz;
		candidate.road->GetTangent(t, tdx, tdy, tdz);
		bool anySegment = false;
		for (int direction = 0; direction < 2; direction++) {
			float sign = direction == 0 ? 1.f : -1.f;
			LaneSegment segment;
			if (!GetLaneSegmentAt(candidate.road, x, y, tdx * sign, tdy * sign, segment) || !segment.toAnchor) continue;
			anySegment = true;

				// 车头朝向已知：车道方向和车头的夹角换算成额外距离（180度 = kHeadingPenaltyMapUnits），
				// 窄路上掉不了头，8m外夹角小的车道要优先于2m外夹角大的车道。
				float headingPenalty = 0.f;
				if (useHeading) {
					float laneX = tdx * sign, laneY = tdy * sign;
					float laneLen = sqrtf(laneX * laneX + laneY * laneY), headingLen = sqrtf(headingX * headingX + headingY * headingY);
					if (laneLen > 1e-6f && headingLen > 1e-6f) {
						float cosAngle = std::clamp((laneX * headingX + laneY * headingY) / (laneLen * headingLen), -1.f, 1.f);
						headingPenalty = kHeadingPenaltyMapUnits * acosf(cosAngle) / 3.14159265f;
					}
				}

			float toFootX = segment.worldX - x, toFootY = segment.worldY - y;
			float toAnchorX = segment.toAnchor->GetX() - segment.worldX, toAnchorY = segment.toAnchor->GetY() - segment.worldY;
			float approach = sqrtf(toFootX * toFootX + toFootY * toFootY) + sqrtf(toAnchorX * toAnchorX + toAnchorY * toAnchorY);

			Pick pick;
			pick.valid = true;
			pick.segment = segment;
			if (destAux && segment.edge == destAux->sourceEdge && segment.t <= destAux->t) {
				float toStationX = destAux->node->GetX() - segment.worldX, toStationY = destAux->node->GetY() - segment.worldY;
				pick.direct = true;
				pick.reachable = true;
				pick.cost = sqrtf(toFootX * toFootX + toFootY * toFootY) + sqrtf(toStationX * toStationX + toStationY * toStationY);
			}
			else if (segment.toAnchor->GetId() == graphDestId) {
				pick.reachable = true;
				pick.cost = approach + (destAux ? destAux->inEdge->CalcDistance() : 0.f);
			}
			else {
				pick.edges = FindVehiclePath(segment.toAnchor->GetId(), graphDestId);
				pick.reachable = !pick.edges.empty();
				pick.cost = approach + PathLength(pick.edges) + (destAux ? destAux->inEdge->CalcDistance() : 0.f);
			}
				pick.cost += headingPenalty;
			if (!fallback.valid) fallback = pick;
			if (pick.reachable && pick.cost < best.cost) best = pick;
		}
		if (anySegment) tried++;
	}

	const Pick& chosen = best.valid ? best : fallback;
	if (!chosen.valid) return plan; // NO_ROAD_CONNECTION

	plan.points.push_back({ x, y, chosen.segment.worldZ });
	plan.points.push_back({ chosen.segment.worldX, chosen.segment.worldY, chosen.segment.worldZ });
	if (best.valid && chosen.direct) {
		plan.points.push_back({ destAux->node->GetX(), destAux->node->GetY(), destAux->node->GetZ() });
		plan.edges.push_back({ chosen.segment.edge, 1, 2 });
		plan.status = VehicleRoutePlan::OK;
		return plan;
	}
	plan.points.push_back({ chosen.segment.toAnchor->GetX(), chosen.segment.toAnchor->GetY(), chosen.segment.toAnchor->GetZ() });
	plan.edges.push_back({ chosen.segment.edge, 1, 2 }); // 垂足到下游锚点，只是这条车道边的后半段
	if (!best.valid) {
		plan.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
		return plan;
	}
	for (Connection* edge : chosen.edges) AppendConnectionPoints(plan.points, edge, &plan.edges);
	if (destAux) AppendConnectionPoints(plan.points, destAux->inEdge, &plan.edges);
	plan.status = VehicleRoutePlan::OK;
	return plan;
}

Map::VehicleRoutePlan Map::PlanVehicleRouteFromSlot(const Room* room, const ParkingSlot* slot, int destNodeId,
	float vehicleLength) const {
	VehicleRoutePlan plan;
	Node* startNode = slot ? slot->navigationNode : nullptr;
	if (!startNode) return plan; // NO_ROAD_CONNECTION
	auto outIt = vehicleNavGraph.find(startNode->GetId());
	if (outIt == vehicleNavGraph.end() || outIt->second.empty()) return plan;

	if (startNode->GetId() == destNodeId) {
		plan.status = VehicleRoutePlan::OK;
		return plan;
	}
	plan.points.push_back({ startNode->GetX(), startNode->GetY(), startNode->GetZ() });
	if (!AppendLegPoints(startNode->GetId(), destNodeId, plan.points, &plan.edges)) {
		plan.status = VehicleRoutePlan::NO_PATH_TO_DESTINATION;
		plan.points.resize(1);
		plan.edges.clear();
		AppendConnectionPoints(plan.points, outIt->second.front().second, &plan.edges);
		return plan;
	}
	plan.status = VehicleRoutePlan::OK;

	Building* building = room ? room->GetParentBuilding() : nullptr;
	if (vehicleLength <= 0.f || !building || plan.points.size() < 2) return plan;

	// 倒车方向=车位开口朝向(车头朝里，倒车就是朝开口方向退)，世界yaw=建筑旋转+建筑局部朝向角。
	float yaw = slot->FacingYawDegrees() * 3.14159265f / 180.f + building->GetRotation();
	float dx = cosf(yaw), dy = sinf(yaw);
	const NavPoint start = plan.points[0];
	// 倒车终点：越过与车位相连的connection另一端(第一条边的终点N)再多倒一个车长，即倒车结束时车身中心离N约1个车长。
	size_t connectionEnd = plan.edges.empty() ? 1 : static_cast<size_t>(plan.edges.front().lastPoint);
	if (connectionEnd >= plan.points.size()) connectionEnd = plan.points.size() - 1;
	float reverseDistance = max(0.f, (plan.points[connectionEnd].x - start.x) * dx + (plan.points[connectionEnd].y - start.y) * dy) + vehicleLength;
	NavPoint reverseEnd = { start.x + dx * reverseDistance, start.y + dy * reverseDistance, start.z };

	// 丢掉开头和倒车方向共线的点(车位到路网锚点那段直线)，倒车终点之后直接接第一个不共线的点。
	constexpr float kCollinearEpsilon = 0.01f; // 地图单位(10cm)
	size_t k = 1;
	while (k + 1 < plan.points.size()) {
		float ox = plan.points[k].x - start.x, oy = plan.points[k].y - start.y;
		float along = ox * dx + oy * dy, lateral = fabsf(ox * dy - oy * dx);
		if (along < -kCollinearEpsilon || lateral > kCollinearEpsilon) break;
		k++;
	}
	vector<NavPoint> points = { start, reverseEnd };
	points.insert(points.end(), plan.points.begin() + k, plan.points.end());
	vector<NavEdge> edges;
	for (const NavEdge& edge : plan.edges) {
		if (edge.lastPoint < static_cast<int>(k)) continue;
		int first = edge.firstPoint < static_cast<int>(k) ? 1 : edge.firstPoint - static_cast<int>(k) + 2;
		edges.push_back({ edge.edge, first, edge.lastPoint - static_cast<int>(k) + 2 });
	}
	plan.points = std::move(points);
	plan.edges = std::move(edges);
	plan.reverseFirstSegment = true;
	return plan;
}

Map::VehicleRoutePlan Map::PlanVehicleRouteToPoint(Room* startRoom, float x, float y, float destX, float destY,
	bool useHeading, float headingX, float headingY) const {
	VehicleRoutePlan best;
	float bestCost = FLT_MAX;

	vector<Road*> roads = GetRoads();
	for (Road* road : GetPathRoads()) roads.push_back(road);
	for (const auto& [zoneName, zone] : GetZones()) {
		if (!zone) continue;
		for (Road* road : zone->GetInternalRoads()) roads.push_back(road);
	}
	struct RoadCandidate { Road* road; float distSq; };
	vector<RoadCandidate> nearby;
	for (Road* road : roads) {
		if (!road) continue;
		float t = ProjectPointOntoRoad(road, destX, destY);
		Node foot = road->GetPoint(t);
		float dx = foot.GetX() - destX, dy = foot.GetY() - destY;
		nearby.push_back({ road, dx * dx + dy * dy });
	}
	sort(nearby.begin(), nearby.end(), [](const RoadCandidate& a, const RoadCandidate& b) { return a.distSq < b.distSq; });

	int tried = 0;
	for (const RoadCandidate& candidate : nearby) {
		if (tried >= kEntryRoadCandidates) break;
		float t = ProjectPointOntoRoad(candidate.road, destX, destY);
		float tdx, tdy, tdz;
		candidate.road->GetTangent(t, tdx, tdy, tdz);
		bool anySegment = false;
		for (int direction = 0; direction < 2; direction++) {
			float sign = direction == 0 ? 1.f : -1.f;
			LaneSegment segment;
			if (!GetLaneSegmentAt(candidate.road, destX, destY, tdx * sign, tdy * sign, segment) || !segment.fromAnchor) continue;
			anySegment = true;

			VehicleRoutePlan plan = PlanVehicleRouteToNode(startRoom, x, y, segment.fromAnchor->GetId(), useHeading, headingX, headingY);
			if (plan.status != VehicleRoutePlan::OK || plan.points.empty()) continue;
			float cost = 0.f;
			for (size_t i = 1; i < plan.points.size(); i++) {
				float dx = plan.points[i].x - plan.points[i - 1].x, dy = plan.points[i].y - plan.points[i - 1].y;
				cost += sqrtf(dx * dx + dy * dy);
			}
			float lastX = plan.points.back().x - segment.worldX, lastY = plan.points.back().y - segment.worldY;
			cost += sqrtf(lastX * lastX + lastY * lastY);
			if (cost >= bestCost) continue;

			int lastIndex = static_cast<int>(plan.points.size()) - 1;
			plan.points.push_back({ segment.worldX, segment.worldY, segment.worldZ });
			plan.edges.push_back({ segment.edge, lastIndex, lastIndex + 1 }); // 上游锚点到垂足，只是这条车道边的前半段
			bestCost = cost;
			best = std::move(plan);
		}
		if (anySegment) tried++;
	}
	return best; // 没有可达候选：沿用默认的NO_ROAD_CONNECTION
}

vector<Component*> Map::GetAllComponents() const {
	vector<Component*> result;
	for (const auto& [name, building] : buildings) {
		if (!building) continue;
		for (Component* component : building->GetComponents()) {
			result.push_back(component);
		}
	}
	return result;
}

Door* Map::CreateDoor(DOOR_KIND_TYPE kind, Zone* zone, Building* building, Room* room,
	const string& tag, const DoorSpec& spec,
	float x, float y, float z, float width, float height, float yaw, int level, bool isVehicleGate) {

	string id = "Door" + to_string(doorCount++);

	// 所属对象名：Building/Zone的GetName()本身就全局唯一(mod自己的计数器保证)；Room的
	// GetName()是RoomMod类型标签("residence"这种，不是实例唯一的)，必须用GetAddress()
	// (含parentBuilding地址+房间号，全局唯一)，见door.md"tag是一类门，不是身份"一节。
	string ownerName;
	if (building) ownerName = building->GetName();
	else if (room) ownerName = room->GetAddress();
	else if (zone) ownerName = zone->GetName();

	string interactName;
	if (!spec.name.empty()) {
		string seqKey = ownerName + "\x01" + spec.name;
		int seq = ++doorNameSequence[seqKey];
		interactName = ownerName + " " + spec.name + to_string(seq);
	}

	auto ownedDoor = make_unique<Door>(id, kind, tag, spec, zone, building, room, interactName,
		x, y, z, width, height, yaw, level, isVehicleGate, &scriptFactory);
	Door* door = ownedDoor.get();

	doorsById[id] = door;
	if (!interactName.empty()) doorsByInteractName[interactName] = door;
	allDoors.push_back(door);
	ownedDoor.release();

	return door;
}

ElevatorCabin* Map::CreateElevatorCabin(Building* building, int specIndex, int number, const ElevatorSpec& spec) {
	if (!building) return nullptr;
	string interactName = building->GetName() + " 电梯" + to_string(number) + "轿厢";
	int initialLevel = std::clamp(0, spec.minFloor, spec.maxFloor);
	auto owned = make_unique<ElevatorCabin>(building, specIndex, interactName, spec.shaftIndex, spec.minFloor, spec.maxFloor,
		initialLevel, building->GetFloorWorldZ(initialLevel), spec.cabinCruiseSpeed, spec.cabinEaseSeconds,
		spec.cabinScriptModName, spec.cabinMilestoneNames, &scriptFactory);
	ElevatorCabin* cabin = owned.get();
	elevatorCabinsByName[interactName] = cabin;
	owned.release();
	return cabin;
}

void Map::AdvanceElevators(double deltaSeconds) {
	if (!(deltaSeconds > 0.0)) return;
	for (const auto& [name, building] : buildings) {
		if (!building) continue;
		for (ElevatorCabin* cabin : building->GetElevatorCabins()) {
			if (cabin) cabin->Advance(deltaSeconds);
		}
	}
}

ElevatorFront* Map::CreateElevatorFront(Building* building, int specIndex, int number, const ElevatorSpec& spec) {
	if (!building) return nullptr;
	string interactName = building->GetName() + " 电梯" + to_string(number) + "门口";
	auto owned = make_unique<ElevatorFront>(building, specIndex, interactName, spec.minFloor, spec.maxFloor,
		spec.frontScriptModName, spec.frontMilestoneNames, &scriptFactory);
	ElevatorFront* front = owned.get();
	elevatorFrontsByName[interactName] = front;
	owned.release();
	return front;
}

Asset* Map::FindAssetByName(const string& name) const {
	for (const auto& [buildingName, building] : buildings) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) {
			if (!room) continue;
			const auto& assets = room->GetAssets();
			auto it = assets.find(name);
			if (it != assets.end()) return it->second;
			for (const auto& [key, asset] : assets) {
				if (Asset* found = asset->FindDescendant(name)) return found;
			}
		}
	}
	return nullptr;
}

namespace {
	// 按实体快照的scriptModName/milestoneNames建一个Script，写入name/address变量。milestoneNames为空
	// 返回nullptr(没有脚本)，和Door/Cabin同一个约定。
	Script* MakeEntityScript(ScriptFactory& factory, const string& modName, const vector<string>& milestoneNames,
		const string& name, const string& address) {
		if (milestoneNames.empty()) return nullptr;
		auto owned = make_unique<Script>(&factory, modName); // modName为空=没有ScriptMod
		for (const string& milestoneName : milestoneNames) {
			owned->ReadMilestones(Config::GetScriptPath(milestoneName));
		}
		owned->SetValue("name", ValueType(name));
		owned->SetValue("address", ValueType(address));
		return owned.release();
	}
}

void Map::BuildZoneScript(Zone* zone) {
	if (!zone || zone->script) return;
	zone->script = MakeEntityScript(scriptFactory, zone->scriptModName, zone->scriptMilestones,
		zone->GetName(), zone->GetAddress());
}

void Map::BuildBuildingScripts(Building* building) {
	if (!building) return;
	if (!building->script) {
		building->script = MakeEntityScript(scriptFactory, building->scriptModName, building->scriptMilestones,
			building->GetName(), building->GetAddress());
	}
	for (Room* room : building->GetRooms()) {
		if (!room || room->script) continue;
		room->script = MakeEntityScript(scriptFactory, room->scriptModName, room->scriptMilestones,
			room->GetName(), room->GetAddress());
		if (room->script) room->script->SetValue("building", ValueType(building->GetName()));
	}
}

void Map::BuildRoomAssets(Building* building) {
	if (!building) return;
	AssetFactory& assetFactory = Registry::Get().GetAssetFactory();
	for (Room* room : building->GetRooms()) {
		if (room) room->CreatePlacedAssets(assetFactory, warnedPlacedAssetMods);
	}
}

void Map::BuildAllEntityScripts() {
	for (auto& [name, zone] : zones) BuildZoneScript(zone);
	for (auto& [name, building] : buildings) BuildBuildingScripts(building);
}

ElevatorCabin* Map::FindElevatorCabinByName(const string& interactName) const {
	auto it = elevatorCabinsByName.find(interactName);
	return it != elevatorCabinsByName.end() ? it->second : nullptr;
}

ElevatorFront* Map::FindElevatorFrontByName(const string& interactName) const {
	auto it = elevatorFrontsByName.find(interactName);
	return it != elevatorFrontsByName.end() ? it->second : nullptr;
}

namespace {
	// launch_elevator的command(通常是被点的选项文字，比如"前往3层"/"前往B1层")解析成层号：
	// B/b后面跟数字n -> -n(地下n层)；否则取第一个数字n -> n-1(n楼)。找不到数字返回false。
	bool ParseElevatorCommand(const string& command, int& outLevel) {
		for (size_t i = 0; i < command.size(); i++) {
			unsigned char c = static_cast<unsigned char>(command[i]);
			if ((c == 'B' || c == 'b') && i + 1 < command.size() && isdigit(static_cast<unsigned char>(command[i + 1]))) {
				outLevel = -atoi(command.c_str() + i + 1);
				return true;
			}
			if (isdigit(c)) {
				outLevel = atoi(command.c_str() + i) - 1;
				return true;
			}
		}
		return false;
	}
}

Door* Map::FindDoorByName(const string& interactName) const {
	auto it = doorsByInteractName.find(interactName);
	return it != doorsByInteractName.end() ? it->second : nullptr;
}

Door* Map::FindDoorById(const string& id) const {
	auto it = doorsById.find(id);
	return it != doorsById.end() ? it->second : nullptr;
}

const vector<Door*>& Map::GetAllDoors() const { return allDoors; }

void Map::Tick(const Time& currentTime, bool crossedDay, RequestHandle* request) {
	// 没有每帧逻辑；只推进行人路线缓存的游戏时钟，并每游戏小时清一次超过25小时没命中的条目，见map.md。
	const double now = Time::DaysBetween(Time(1, 1, 1), currentTime) * 86400.0 + currentTime.GetOnlySecond();
	routeClock.store(now);
	if (now - routeLastPurge.load() < 3600.0 && now >= routeLastPurge.load()) return;
	routeLastPurge.store(now);
	std::shared_ptr<SearchGraph> search;
	{
		std::lock_guard<std::mutex> lock(searchGraphMutex);
		search = pedestrianSearchGraph;
	}
	if (!search) return;
	std::lock_guard<std::mutex> lock(search->cacheMutex);
	for (auto it = search->routes.begin(); it != search->routes.end();) {
		if (it->second.lastHit > now) it->second.lastHit = now; // 时钟倒退(读了更早的存档)
		if (now - it->second.lastHit > kPedestrianRouteCacheLifetime) { it = search->routes.erase(it); routePurged++; }
		else ++it;
	}
}

namespace {
	// 行人路线反向：点序倒过来，edges顺序倒过来并把点下标镜像(行人边双向，Connection*不变)。
	Map::VehicleRoutePlan ReversePedestrianPlan(const Map::VehicleRoutePlan& plan) {
		Map::VehicleRoutePlan out;
		out.status = plan.status;
		out.points.assign(plan.points.rbegin(), plan.points.rend());
		const int last = static_cast<int>(plan.points.size()) - 1;
		out.edges.reserve(plan.edges.size());
		for (auto it = plan.edges.rbegin(); it != plan.edges.rend(); ++it) {
			out.edges.push_back({ it->edge, last - it->lastPoint, last - it->firstPoint });
		}
		return out;
	}

	uint64_t RouteKey(int a, int b) {
		const uint32_t lo = static_cast<uint32_t>(a < b ? a : b), hi = static_cast<uint32_t>(a < b ? b : a);
		return (static_cast<uint64_t>(lo) << 32) | hi;
	}
}

Map::RouteCacheStats Map::GetPedestrianRouteCacheStats() const {
	RouteCacheStats stats;
	stats.hits = routeHits.load();
	stats.misses = routeMisses.load();
	stats.purged = routePurged.load();
	std::shared_ptr<SearchGraph> search;
	{
		std::lock_guard<std::mutex> lock(searchGraphMutex);
		search = pedestrianSearchGraph;
	}
	if (!search) return stats;
	std::lock_guard<std::mutex> lock(search->cacheMutex);
	stats.entries = search->routes.size();
	for (const auto& [key, entry] : search->routes) {
		stats.bytes += sizeof(key) + sizeof(entry) + 32 /*哈希表节点开销*/
			+ entry.plan.points.capacity() * sizeof(NavPoint) + entry.plan.edges.capacity() * sizeof(NavEdge);
	}
	return stats;
}

void Map::ClearPedestrianRouteCache() const {
	std::shared_ptr<SearchGraph> search;
	{
		std::lock_guard<std::mutex> lock(searchGraphMutex);
		search = pedestrianSearchGraph;
	}
	if (!search) return;
	std::lock_guard<std::mutex> lock(search->cacheMutex);
	search->routes.clear();
}

bool Map::ApplyChange(const Change* change, const ScriptContext& context) {
	CORE_RANDOM_SCOPE("core.map");
	// 门/电梯/资产的选项与门状态Change，全部按交互名查目标，找不到静默忽略(同Traffic::ApplyChange)。
	switch (change->GetKind()) {
	case ChangeKind::AddOption: {
		auto* addOption = static_cast<const AddOptionChange*>(change);
		// category指定了就只找那一类(资产要遍历全部房间，不指定时每次都白扫一遍)；没指定保持旧行为，三类都试。
		const string& category = addOption->GetCategory();
		if (!category.empty() && category != "door" && category != "elevator" && category != "asset") return false; // citizen/vehicle：别的域处理
		string name = ToString(EvaluateExpression(addOption->GetName(), context));
		string option = ToString(EvaluateExpression(addOption->GetOption(), context));
		if (category.empty() || category == "door") {
			if (Door* door = FindDoorByName(name)) door->AddOption(option);
		}
		if (category.empty() || category == "elevator") {
			if (ElevatorCabin* cabin = FindElevatorCabinByName(name)) cabin->AddOption(option);
			else if (ElevatorFront* front = FindElevatorFrontByName(name)) front->AddOption(option);
		}
		if (category.empty() || category == "asset") {
			if (Asset* asset = FindAssetByName(name)) asset->AddOption(option); // 房间里的资产
		}
		return true;
	}
	case ChangeKind::RemoveOption: {
		auto* removeOption = static_cast<const RemoveOptionChange*>(change);
		// category指定了就只找那一类(资产要遍历全部房间，不指定时每次都白扫一遍)；没指定保持旧行为，三类都试。
		const string& category = removeOption->GetCategory();
		if (!category.empty() && category != "door" && category != "elevator" && category != "asset") return false; // citizen/vehicle：别的域处理
		string name = ToString(EvaluateExpression(removeOption->GetName(), context));
		string option = ToString(EvaluateExpression(removeOption->GetOption(), context));
		if (category.empty() || category == "door") {
			if (Door* door = FindDoorByName(name)) door->RemoveOption(option);
		}
		if (category.empty() || category == "elevator") {
			if (ElevatorCabin* cabin = FindElevatorCabinByName(name)) cabin->RemoveOption(option);
			else if (ElevatorFront* front = FindElevatorFrontByName(name)) front->RemoveOption(option);
		}
		if (category.empty() || category == "asset") {
			if (Asset* asset = FindAssetByName(name)) asset->RemoveOption(option); // 房间里的资产
		}
		return true;
	}
	case ChangeKind::LaunchElevator: {
		auto* launch = static_cast<const LaunchElevatorChange*>(change);
		// elevator是轿厢或门口的交互名(脚本里的$$self.name)，门口按它关联的轿厢发车；building只用于日志。
		// floor非空时直接按它的层号发车，否则command解析成层号，见ParseElevatorCommand。Launch只记目标，
		// 行程由WorldStep::Step→Map::AdvanceElevators在Core里推进。
		string elevator = ToString(EvaluateExpression(launch->GetElevator(), context));
		ElevatorCabin* cabin = FindElevatorCabinByName(elevator);
		if (!cabin) {
			if (ElevatorFront* front = FindElevatorFrontByName(elevator)) cabin = front->GetCabin();
		}
		int level = 0;
		if (!cabin) {
			debugf(DebugLevel::Warning, "launch_elevator: elevator %s not found.\n", elevator.c_str());
		}
		else if (!launch->GetFloor().empty()) {
			cabin->Launch(static_cast<int>(lround(ToDouble(EvaluateExpression(launch->GetFloor(), context)))));
		}
		else if (string command = ToString(EvaluateExpression(launch->GetCommand(), context)); !ParseElevatorCommand(command, level)) {
			debugf(DebugLevel::Warning, "launch_elevator: cannot parse floor from command \"%s\".\n", command.c_str());
		}
		else {
			cabin->Launch(level);
		}
		return true;
	}
	case ChangeKind::SetDoor: {
		auto* setDoor = static_cast<const SetDoorChange*>(change);
		// access是布尔表达式：true=常开，false=常锁。
		Door* target = FindDoorByName(ToString(EvaluateExpression(setDoor->GetName(), context)));
		if (target) target->SetAccess(EvaluateExpressionBool(setDoor->GetAccess(), context) ? DOOR_ACCESS_OPEN : DOOR_ACCESS_LOCKED);
		return true;
	}
	case ChangeKind::RecordObject: {
		auto* record = static_cast<const RecordObjectChange*>(change);
		// 候选地址按object类别收集(逻辑同请求zone list/building list/room list)，policy选一个写进
		// variable；变量名规则同set_value。unordered_map遍历顺序不稳定，first只保证"某一个"，全图唯一的
		// mod取它无碍。
		string object = ToString(EvaluateExpression(record->GetObject(), context));
		string kind = ToString(EvaluateExpression(record->GetKind(), context));
		string policy = ToString(EvaluateExpression(record->GetPolicy(), context));
		vector<string> candidates;
		unordered_map<string, const Room*> candidateRooms; // object为room时：地址 -> 房间，选中后展平它的字段
		unordered_map<string, pair<float, float>> candidatePositions; // 地址 -> 世界平面坐标(地图单位)，policy nearest用
		if (object == "zone") {
			for (const auto& [name, zone] : zones) {
				if (zone && (kind.empty() || zone->GetType() == kind)) {
					candidates.push_back(zone->GetAddress());
					candidatePositions[zone->GetAddress()] = { zone->GetPosX(), zone->GetPosY() };
				}
			}
		}
		else if (object == "building") {
			for (const auto& [name, building] : buildings) {
				if (building && (kind.empty() || building->GetType() == kind)) {
					candidates.push_back(building->GetAddress());
					candidatePositions[building->GetAddress()] = { building->GetPosX(), building->GetPosY() };
				}
			}
		}
		else if (object == "room") {
			for (const auto& [name, building] : buildings) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (room && (kind.empty() || room->GetType() == kind)) {
						candidates.push_back(room->GetAddress());
						candidateRooms[room->GetAddress()] = room;
						candidatePositions[room->GetAddress()] = building->LocalToWorld(room->GetPosX(), room->GetPosY());
					}
				}
			}
		}
		else {
			debugf(DebugLevel::Warning, "record_object: unknown object \"%s\".\n", object.c_str());
		}

		string address;
		if (!candidates.empty()) {
			sort(candidates.begin(), candidates.end());
			address = policy == "random" ? candidates[GetRandom(static_cast<int>(candidates.size()))] : candidates.front();
			if (policy == "nearest") {
				// 离玩家最近(平面直线距离，同距离取排序靠前的)：玩家坐标是UE层每帧同步的system.player.position(UE厘米)，
				// 地图单位1=10米=1000厘米。还没同步过(没有玩家Pawn)就退化成first并打警告。
				const ValueType* px = context.system ? context.system->FindValue("player.position.x") : nullptr;
				const ValueType* py = context.system ? context.system->FindValue("player.position.y") : nullptr;
				if (px && py) {
					const float x = static_cast<float>(ToDouble(*px)) / 1000.f, y = static_cast<float>(ToDouble(*py)) / 1000.f;
					float best = numeric_limits<float>::max();
					for (const string& candidate : candidates) {
						const pair<float, float>& at = candidatePositions[candidate];
						const float d = (at.first - x) * (at.first - x) + (at.second - y) * (at.second - y);
						if (d < best) { best = d; address = candidate; }
					}
				}
				else {
					debugf(DebugLevel::Warning, "record_object: policy \"nearest\" but system.player.position is not set, using the first one.\n");
				}
			}
		}
		else {
			debugf(DebugLevel::Warning, "record_object: no %s of kind \"%s\" found.\n", object.c_str(), kind.c_str());
		}

		string key;
		if (Container* target = FindWritableVariable(record->GetVariable(), context, key, "record_object")) {
			// 结果按展平方式写在variable下(规则同request_get)：variable本身是地址，各kind的附加字段挂在它下面。
			// 先整棵清掉上一次的结果(上次住户3个这次1个，不能留下[1]、[2])。
			target->RemoveValue(key, true);
			target->SetValue(key, ValueType(address));
			auto roomIt = candidateRooms.find(address);
			if (roomIt != candidateRooms.end()) {
				// 房间：floor是显示楼层(1楼=1、2楼=2…，地下B1=-1，和电梯选项"前往N层"的N一致)，number是本层门牌序号
				// (Room::GetSequence)，residents是住在这里的市民(活着、没离城)名字数组，数组名本身的值是人数。
				const Room* room = roomIt->second;
				const int layer = room->GetLayer();
				target->SetValue(key + ".floor", ValueType(layer >= 0 ? layer + 1 : layer));
				target->SetValue(key + ".number", ValueType(room->GetSequence()));
				int residentCount = 0;
				for (const Household* household : room->GetHouseholds()) {
					for (const Citizen* member : household->GetMembers()) {
						if (!member || !member->IsActive()) continue;
						target->SetValue(key + ".residents[" + to_string(residentCount) + "]", ValueType(member->GetName()));
						residentCount++;
					}
				}
				target->SetValue(key + ".residents", ValueType(residentCount));
				target->SetValue(key + ".reserved", ValueType(room->HasStoryResident())); // 已经有剧情角色住，挑住处的脚本应该避开
			}
		}
		return true;
	}
	case ChangeKind::RegisterDoor: {
		auto* registerDoor = static_cast<const RegisterDoorChange*>(change);
		// pass是布尔表达式，留空时EvaluateExpressionBool按true处理(允许通过)。
		Door* target = FindDoorByName(ToString(EvaluateExpression(registerDoor->GetName(), context)));
		if (target) {
			target->Register(ToString(EvaluateExpression(registerDoor->GetCitizen(), context)),
				EvaluateExpressionBool(registerDoor->GetPass(), context));
		}
		return true;
	}
	default:
		break;
	}
	return false;
}


namespace {
	// ---- 小工具：值类型/容器的读写。所有unordered_map都按key排序后写出，保证同一份数据每次
	// 写出的字节完全一致(存档→读档→再存档可以逐字节比对，见map.md"往返一致性")。 ----

	void WriteQuad(const Quad& q, ByteWriter& w) {
		w.F32(q.GetPosX()); w.F32(q.GetPosY()); w.F32(q.GetSizeX()); w.F32(q.GetSizeY()); w.F32(q.GetAcreage());
	}
	void ReadQuad(Quad& q, ByteReader& r) {
		float x = r.F32(), y = r.F32(), sx = r.F32(), sy = r.F32(), acreage = r.F32();
		q.SetPosition(x, y, sx, sy);
		q.SetAcreage(acreage);
	}

	template <size_t N>
	void WriteFloats(const array<float, N>& a, ByteWriter& w) { for (float v : a) w.F32(v); }
	template <size_t N>
	void ReadFloats(array<float, N>& a, ByteReader& r) { for (float& v : a) v = r.F32(); }

	void WriteFloatVector(const vector<float>& v, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(v.size()));
		for (float f : v) w.F32(f);
	}
	vector<float> ReadFloatVector(ByteReader& r) {
		vector<float> v(r.U32());
		for (float& f : v) f = r.F32();
		return v;
	}

	void WriteStrings(const vector<string>& v, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(v.size()));
		for (const string& s : v) w.Str(s);
	}
	vector<string> ReadStrings(ByteReader& r) {
		vector<string> v(r.U32());
		for (string& s : v) s = r.Str();
		return v;
	}

	template <typename K, typename V>
	vector<K> SortedKeys(const unordered_map<K, V>& m) {
		vector<K> keys;
		keys.reserve(m.size());
		for (auto& [k, _] : m) keys.push_back(k);
		sort(keys.begin(), keys.end());
		return keys;
	}

	void WriteWallHole(const WallHole& holes, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(holes.size()));
		for (int dir : SortedKeys(holes)) {
			const vector<RectParams>& rects = holes.at(dir);
			w.I32(dir);
			w.U32(static_cast<uint32_t>(rects.size()));
			for (const RectParams& rect : rects) WriteFloats(rect, w);
		}
	}
	WallHole ReadWallHole(ByteReader& r) {
		WallHole holes;
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			int dir = r.I32();
			vector<RectParams>& rects = holes[dir];
			rects.resize(r.U32());
			for (RectParams& rect : rects) ReadFloats(rect, r);
		}
		return holes;
	}

	void WriteDoorTags(const DoorTags& tags, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(tags.size()));
		for (int dir : SortedKeys(tags)) {
			w.I32(dir);
			WriteStrings(tags.at(dir), w);
		}
	}
	DoorTags ReadDoorTags(ByteReader& r) {
		DoorTags tags;
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			int dir = r.I32();
			tags[dir] = ReadStrings(r);
		}
		return tags;
	}

	// 面的材质：同一段(一层楼/一间房)里每种路径第一次出现时写字符串，之后只写编号。标签只在生成时用，不存。
	class SurfaceWriter {
	public:
		explicit SurfaceWriter(ByteWriter& writer) : w(writer) {}
		void Style(const SurfaceStyle& style) {
			for (uint16_t material : style.materials) {
				if (!material) { w.U8(0); continue; }
				auto [it, fresh] = ids.emplace(material, static_cast<uint32_t>(ids.size() + 1));
				// 1~253直接一个字节；254=后面跟U32编号；255=新路径，后面跟字符串。
				if (fresh) { w.U8(255); w.Str(SurfaceNames::Get(material)); }
				else if (it->second < 254) w.U8(static_cast<uint8_t>(it->second));
				else { w.U8(254); w.U32(it->second); }
			}
		}
		void Walls(const SurfaceStyle* styles) { for (int dir = 0; dir < 4; dir++) Style(styles[dir]); }
	private:
		ByteWriter& w;
		unordered_map<uint16_t, uint32_t> ids;
	};
	class SurfaceReader {
	public:
		explicit SurfaceReader(ByteReader& reader) : r(reader) {}
		void Style(SurfaceStyle& style) {
			for (uint16_t& material : style.materials) {
				uint32_t index = r.U8();
				if (index == 255) { names.push_back(SurfaceNames::Intern(r.Str())); material = names.back(); continue; }
				if (index == 254) index = r.U32();
				material = index > 0 && index <= names.size() ? names[index - 1] : 0;
			}
		}
		void Walls(SurfaceStyle* styles) { for (int dir = 0; dir < 4; dir++) Style(styles[dir]); }
	private:
		ByteReader& r;
		vector<uint16_t> names;
	};

	void WriteDoorSpec(const DoorSpec& s, ByteWriter& w) {
		w.Str(s.blueprintPath); w.Str(s.name); w.Str(s.scriptModName);
		WriteStrings(s.milestoneNames, w);
		w.I32(s.access); w.F32(s.openSeconds);
		w.F32(s.widthScale); w.F32(s.heightScale); w.I32(s.thicknessFollowsHeight ? 1 : 0);
	}
	DoorSpec ReadDoorSpec(ByteReader& r) {
		DoorSpec s;
		s.blueprintPath = r.Str(); s.name = r.Str(); s.scriptModName = r.Str();
		s.milestoneNames = ReadStrings(r);
		s.access = r.I32(); s.openSeconds = r.F32();
		s.widthScale = r.F32(); s.heightScale = r.F32(); s.thicknessFollowsHeight = r.I32() != 0;
		return s;
	}

	void WriteDecorations(const vector<DecorationInstance>& v, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(v.size()));
		for (const DecorationInstance& d : v) {
			w.Str(d.assetPath);
			w.Str(d.animPath);
			w.U8(d.outdoor ? 1 : 0);
			w.F32(d.x); w.F32(d.y); w.F32(d.z);
			w.F32(d.yaw); w.F32(d.pitch); w.F32(d.roll);
			w.F32(d.scaleX); w.F32(d.scaleY); w.F32(d.scaleZ);
		}
	}
	vector<DecorationInstance> ReadDecorations(ByteReader& r) {
		vector<DecorationInstance> v(r.U32());
		for (DecorationInstance& d : v) {
			d.assetPath = r.Str();
			d.animPath = r.Str();
			d.outdoor = r.U8() != 0;
			d.x = r.F32(); d.y = r.F32(); d.z = r.F32();
			d.yaw = r.F32(); d.pitch = r.F32(); d.roll = r.F32();
			d.scaleX = r.F32(); d.scaleY = r.F32(); d.scaleZ = r.F32();
		}
		return v;
	}

	void WriteHatches(const vector<TerrainHatch>& v, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(v.size()));
		for (const TerrainHatch& hatch : v) {
			WriteQuad(hatch.quad, w);
			w.F32(hatch.rotation);
			w.U8(hatch.wall ? 1 : 0);
			w.F32(hatch.floorStart);
			w.F32(hatch.floorEnd);
			w.U8(hatch.startWall ? 1 : 0);
			w.F32(hatch.startWallBottom);
			w.U8(hatch.endWall ? 1 : 0);
			w.F32(hatch.endWallBottom);
		}
	}
	vector<TerrainHatch> ReadHatches(ByteReader& r) {
		vector<TerrainHatch> v(r.U32());
		for (TerrainHatch& hatch : v) {
			ReadQuad(hatch.quad, r);
			hatch.rotation = r.F32();
			hatch.wall = r.U8() != 0;
			hatch.floorStart = r.F32();
			hatch.floorEnd = r.F32();
			hatch.startWall = r.U8() != 0;
			hatch.startWallBottom = r.F32();
			hatch.endWall = r.U8() != 0;
			hatch.endWallBottom = r.F32();
		}
		return v;
	}

	using SaveRefs::WriteModState;
	using SaveRefs::ReadModState;

	using SaveRefs::LiveIds;
	using SaveRefs::LookupId;

	enum RoadOwner : uint8_t {
		ROAD_OWNER_ROADNET = 0,      // Roadnet::roads
		ROAD_OWNER_LOT_BOUNDARY = 1, // 只被顶层Lot的边界引用的独立拷贝(Roadnet析构时去重释放)
		ROAD_OWNER_PATH = 2,         // 小路，由持有那条PathRoadLink的Lot释放
		ROAD_OWNER_ZONE = 3,         // 园区内部道路，由Zone释放
		ROAD_OWNER_NONE = 4,         // 其它引用到的路(不应该出现)，读档后没有持有者
	};

	// 这次读档读回来的最大Node id——读档结束时宿主的Node::count要恢复成存档值，但不能小于它。
	int gMaxLoadedNodeId = -1;

	enum LotOwner : uint8_t {
		LOT_OWNER_ROADNET = 0, // Roadnet::lots顶层Lot
		LOT_OWNER_PARENT = 1,  // 父Lot的freeLots
		LOT_OWNER_ORPHAN = 2,  // 游离子块，读档后由Map::orphanLots持有
	};
}

// ======== 编号表 ========

struct MapSaveCodec::SaveTables {
	vector<const Road*> roads;
	vector<uint8_t> roadOwners;
	unordered_map<const Road*, int> roadIndex;

	vector<const Lot*> lots;
	vector<uint8_t> lotOwners;
	vector<int> lotParents;
	unordered_map<const Lot*, int> lotIndex;

	vector<const Connection*> edges;
	unordered_map<const Connection*, int> edgeIndex;

	unordered_map<int, const Node*> anchorsById;

	vector<const Zone*> zones;
	unordered_map<const Zone*, int> zoneIndex;
	vector<const Building*> buildings;
	unordered_map<const Building*, int> buildingIndex;
	unordered_map<const Room*, pair<int, int>> roomRef; // (building下标, 房间下标)
	unordered_map<const Door*, int> doorIndex;

	mutable int unresolved = 0;

	void AddRoad(const Road* road, uint8_t owner) {
		if (!road || roadIndex.count(road)) return;
		roadIndex[road] = static_cast<int>(roads.size());
		roads.push_back(road);
		roadOwners.push_back(owner);
	}
	int RoadRef(const Road* road) const {
		if (!road) return -1;
		auto it = roadIndex.find(road);
		if (it == roadIndex.end()) { unresolved++; return -1; }
		return it->second;
	}
	int LotRef(const Lot* lot) const {
		if (!lot) return -1;
		auto it = lotIndex.find(lot);
		if (it == lotIndex.end()) { unresolved++; return -1; }
		return it->second;
	}
	int EdgeRef(const Connection* edge) const {
		if (!edge) return -1;
		auto it = edgeIndex.find(edge);
		if (it == edgeIndex.end()) { unresolved++; return -1; }
		return it->second;
	}
	// 导航锚点按Node id引用：id在锚点表里必须对应同一个对象，否则读档会接到别的点上。
	int AnchorRef(const Node* node) const {
		if (!node) return -1;
		auto it = anchorsById.find(node->GetId());
		if (it == anchorsById.end() || it->second != node) { unresolved++; return -1; }
		return node->GetId();
	}
	int ZoneRef(const Zone* zone) const {
		if (!zone) return -1;
		auto it = zoneIndex.find(zone);
		return it != zoneIndex.end() ? it->second : -1;
	}
	int BuildingRef(const Building* building) const {
		if (!building) return -1;
		auto it = buildingIndex.find(building);
		return it != buildingIndex.end() ? it->second : -1;
	}
	int DoorRef(const Door* door) const {
		auto it = doorIndex.find(door);
		if (it == doorIndex.end()) { unresolved++; return -1; }
		return it->second;
	}
};

struct MapSaveCodec::LoadTables {
	vector<Road*> roads;
	vector<Lot*> lots;
	vector<Connection*> edges;
	unordered_map<int, Node*> anchorsById;
	vector<Zone*> zones;
	vector<Building*> buildings;
	vector<Door*> doors;
	int unresolved = 0;

	Road* RoadAt(int index) {
		if (index < 0) return nullptr;
		if (index >= static_cast<int>(roads.size())) { unresolved++; return nullptr; }
		return roads[index];
	}
	Lot* LotAt(int index) {
		if (index < 0) return nullptr;
		if (index >= static_cast<int>(lots.size())) { unresolved++; return nullptr; }
		return lots[index];
	}
	Connection* EdgeAt(int index) {
		if (index < 0) return nullptr;
		if (index >= static_cast<int>(edges.size())) { unresolved++; return nullptr; }
		return edges[index];
	}
	Node* AnchorAt(int id) {
		if (id < 0) return nullptr;
		auto it = anchorsById.find(id);
		if (it == anchorsById.end()) { unresolved++; return nullptr; }
		return it->second;
	}
	Zone* ZoneAt(int index) {
		return (index >= 0 && index < static_cast<int>(zones.size())) ? zones[index] : nullptr;
	}
	Building* BuildingAt(int index) {
		return (index >= 0 && index < static_cast<int>(buildings.size())) ? buildings[index] : nullptr;
	}
	Door* DoorAt(int index) {
		if (index < 0 || index >= static_cast<int>(doors.size())) { unresolved++; return nullptr; }
		return doors[index];
	}
};

// ======== 基础几何 ========

void MapSaveCodec::WriteNode(const Node& node, ByteWriter& w) {
	w.I32(node.id);
	w.Str(node.category);
	w.F32(node.posX); w.F32(node.posY); w.F32(node.posZ);
}

Node MapSaveCodec::ReadNode(ByteReader& r) {
	int id = r.I32();
	string category = r.Str();
	float x = r.F32(), y = r.F32(), z = r.F32();
	Node node(category, x, y, z);
	node.id = id;
	gMaxLoadedNodeId = max(gMaxLoadedNodeId, id);
	return node;
}

void MapSaveCodec::WriteConnection(const Connection& c, ByteWriter& w) {
	WriteNode(*c.beginVertex, w);
	WriteNode(*c.endVertex, w);
	w.F32(c.begin);
	w.F32(c.end);
	w.U32(static_cast<uint32_t>(c.controlVertices.size()));
	for (const auto& [node, weight] : c.controlVertices) {
		WriteNode(*node, w);
		w.F32(weight);
	}
}

namespace {
	vector<pair<Node, float>> ReadControls(ByteReader& r, Node (*readNode)(ByteReader&)) {
		vector<pair<Node, float>> controls;
		uint32_t n = r.U32();
		controls.reserve(n);
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			Node node = readNode(r);
			float weight = r.F32();
			controls.emplace_back(node, weight);
		}
		return controls;
	}
}

Connection* MapSaveCodec::ReadConnection(ByteReader& r) {
	Node begin = ReadNode(r);
	Node end = ReadNode(r);
	float beginT = r.F32(), endT = r.F32();
	vector<pair<Node, float>> controls = ReadControls(r, &MapSaveCodec::ReadNode);
	Connection* c = new Connection(begin, end, beginT, endT);
	if (!controls.empty()) c->AddControls(controls);
	return c;
}

void MapSaveCodec::WriteRoad(const Road& road, ByteWriter& w) {
	w.Str(road.name);
	w.Str(road.mesh);
	w.F32(road.unit);
	w.Str(road.sidewalkFreeMesh[0]);
	w.Str(road.sidewalkFreeMesh[1]);
	WriteConnection(road, w);
	for (int side = 0; side < 2; side++) {
		WriteFloatVector(road.vehicleLanes[side], w);
		WriteFloatVector(road.parkingLanes[side], w);
		WriteFloatVector(road.pedestrianLanes[side], w);
	}
	w.U32(static_cast<uint32_t>(road.openings.size()));
	for (const RoadOpening& o : road.openings) {
		w.F32(o.t); w.F32(o.width); w.U8(o.forwardSide ? 1 : 0); w.U8(o.isVehicle ? 1 : 0);
	}
	w.U8(road.isPathRoad ? 1 : 0);
}

Road* MapSaveCodec::ReadRoad(ByteReader& r) {
	string name = r.Str();
	string mesh = r.Str();
	float unit = r.F32();
	string sidewalkFree0 = r.Str();
	string sidewalkFree1 = r.Str();
	Node begin = ReadNode(r);
	Node end = ReadNode(r);
	float beginT = r.F32(), endT = r.F32();
	vector<pair<Node, float>> controls = ReadControls(r, &MapSaveCodec::ReadNode);
	Road* road = new Road(name, begin, end, mesh, unit, beginT, endT);
	road->sidewalkFreeMesh[0] = sidewalkFree0;
	road->sidewalkFreeMesh[1] = sidewalkFree1;
	if (!controls.empty()) road->AddControls(controls);
	for (int side = 0; side < 2; side++) {
		road->vehicleLanes[side] = ReadFloatVector(r);
		road->parkingLanes[side] = ReadFloatVector(r);
		road->pedestrianLanes[side] = ReadFloatVector(r);
	}
	uint32_t openingCount = r.U32();
	for (uint32_t i = 0; i < openingCount && !r.Failed(); i++) {
		RoadOpening o;
		o.t = r.F32(); o.width = r.F32(); o.forwardSide = r.U8() != 0; o.isVehicle = r.U8() != 0;
		road->openings.push_back(o);
	}
	road->isPathRoad = r.U8() != 0;
	return road;
}

// ======== 地形 ========

void MapSaveCodec::WriteTerrain(const Map& map, ByteWriter& w) {
	w.I32(map.width);
	w.I32(map.height);

	// 地形类型名调色板(按首次出现顺序)，每个格子只存下标。
	unordered_map<string, uint32_t> paletteIndex;
	vector<string> palette;
	for (const Element& e : map.elements) {
		if (paletteIndex.emplace(e.terrain, static_cast<uint32_t>(palette.size())).second) palette.push_back(e.terrain);
	}
	WriteStrings(palette, w);

	for (const Element& e : map.elements) {
		w.U32(paletteIndex[e.terrain]);
		w.U8(e.construction ? 1 : 0);
		w.F32(e.height);
		w.U8(e.water.first ? 1 : 0);
		w.F32(e.water.second);
		WriteHatches(e.hatches, w);
		w.U8(e.fineHeights ? 1 : 0);
		if (e.fineHeights) {
			for (float v : *e.fineHeights) w.F32(v);
		}
	}
}

bool MapSaveCodec::ReadTerrain(Map& map, ByteReader& r, string& error) {
	// 宽高已经在Load里读过、用来构造Map，这里跳过。
	r.I32();
	r.I32();
	vector<string> palette = ReadStrings(r);
	for (Element& e : map.elements) {
		uint32_t index = r.U32();
		if (r.Failed()) break;
		if (index >= palette.size()) {
			error = "terrain palette index out of range";
			return false;
		}
		e.terrain = palette[index];
		e.construction = r.U8() != 0;
		e.height = r.F32();
		e.water.first = r.U8() != 0;
		e.water.second = r.F32();
		e.hatches = ReadHatches(r);
		if (r.U8() != 0) {
			e.fineHeights = make_unique<array<float, TERRAIN_FINE_SIZE * TERRAIN_FINE_SIZE>>();
			for (float& v : *e.fineHeights) v = r.F32();
		}
		else {
			e.fineHeights.reset();
		}
	}

	if (r.Failed()) {
		error = "terrain section is truncated";
		return false;
	}
	return true;
}

// ======== 编号表(存档侧) ========

void MapSaveCodec::BuildSaveTables(const Map& map, SaveTables& t) {
	// Road：先按持有者登记，读档时同一张表按同样的持有关系重建。
	if (map.roadnet) {
		for (const Road* road : map.roadnet->roads) t.AddRoad(road, ROAD_OWNER_ROADNET);
		for (const Lot* lot : map.roadnet->lots) {
			for (int dir : SortedKeys(lot->boundaryRoads)) t.AddRoad(lot->boundaryRoads.at(dir), ROAD_OWNER_LOT_BOUNDARY);
		}
	}

	// Lot：顶层Lot前序遍历freeLots树，子块紧跟在父块后面。
	struct LotWalker {
		SaveTables& t;
		void Add(const Lot* lot, uint8_t owner, int parent) {
			if (!lot || t.lotIndex.count(lot)) return;
			int index = static_cast<int>(t.lots.size());
			t.lotIndex[lot] = index;
			t.lots.push_back(lot);
			t.lotOwners.push_back(owner);
			t.lotParents.push_back(parent);
			for (const PathRoadLink& link : lot->pathRoadLinks) t.AddRoad(link.road, ROAD_OWNER_PATH);
			for (const Lot* child : lot->freeLots) Add(child, LOT_OWNER_PARENT, index);
		}
	};
	LotWalker walker{ t };
	if (map.roadnet) {
		for (const Lot* lot : map.roadnet->lots) walker.Add(lot, LOT_OWNER_ROADNET, -1);
	}

	// Zone/Building按名字排序，保证写出顺序稳定。
	for (const string& name : SortedKeys(map.zones)) {
		const Zone* zone = map.zones.at(name);
		if (!zone) continue;
		t.zoneIndex[zone] = static_cast<int>(t.zones.size());
		t.zones.push_back(zone);
		for (const Road* road : zone->internalRoads) t.AddRoad(road, ROAD_OWNER_ZONE);
	}
	for (const string& name : SortedKeys(map.buildings)) {
		const Building* building = map.buildings.at(name);
		if (!building) continue;
		int index = static_cast<int>(t.buildings.size());
		t.buildingIndex[building] = index;
		t.buildings.push_back(building);
		for (size_t i = 0; i < building->rooms.size(); i++) {
			t.roomRef[building->rooms[i]] = { index, static_cast<int>(i) };
		}
	}

	// 游离Lot：Zone/Building的parentLot不在任何Lot树里(自适应占位用过的嵌套子块)。
	for (const Zone* zone : t.zones) walker.Add(zone->parentLot, LOT_OWNER_ORPHAN, -1);
	for (const Building* building : t.buildings) walker.Add(building->parentLot, LOT_OWNER_ORPHAN, -1);

	// 其余被引用、但没有登记过持有者的路(正常情况下不会有)：也编进表里，保证引用能解析。
	auto addLoose = [&](const Road* road) { t.AddRoad(road, ROAD_OWNER_NONE); };
	for (const Lot* lot : t.lots) {
		for (auto& [dir, road] : lot->boundaryRoads) addLoose(road);
		for (const PathRoadLink& link : lot->pathRoadLinks) { addLoose(link.endRoad1); addLoose(link.endRoad2); }
	}
	for (const Zone* zone : t.zones) for (auto& [dir, road] : zone->boundaryRoads) addLoose(road);
	for (const Building* building : t.buildings) for (auto& [dir, road] : building->boundaryRoads) addLoose(road);
	for (const RoadJunction* junction : map.junctions) {
		for (const RoadJunctionApproach& approach : junction->GetApproaches()) addLoose(approach.road);
	}
	vector<const Road*> throughRoads;
	for (auto& [road, lines] : map.throughLines) throughRoads.push_back(road);
	for (const Road* road : throughRoads) addLoose(road);
	int looseRoads = 0;
	for (uint8_t owner : t.roadOwners) if (owner == ROAD_OWNER_NONE) looseRoads++;
	if (looseRoads > 0) debugf(DebugLevel::Warning, "map save found %d referenced roads without an owner.\n", looseRoads);

	// 导航边：车行图、行人图按key排序遍历，去重编号(行人边双向各引用一次同一个Connection*)。
	auto addEdges = [&](const NavGraph& graph) {
		for (int from : graph.SortedIds()) {
			for (auto& [to, edge] : graph.at(from)) {
				if (edge && !t.edgeIndex.count(edge)) {
					t.edgeIndex[edge] = static_cast<int>(t.edges.size());
					t.edges.push_back(edge);
				}
			}
		}
		};
	addEdges(map.vehicleNavGraph);
	addEdges(map.pedestrianNavGraph);

	// 导航锚点：Map自己持有的锚点 + 路网边缘残端(extern端点直接被当成锚点用)。
	auto addAnchor = [&](const Node* node) {
		if (!node) return;
		auto [it, inserted] = t.anchorsById.emplace(node->GetId(), node);
		if (!inserted && it->second != node) {
			debugf(DebugLevel::Warning, "map save found two navigation anchors sharing node id %d.\n", node->GetId());
		}
		};
	for (const Node* node : map.navAnchorNodes) addAnchor(node);
	if (map.roadnet) for (const Node* node : map.roadnet->externs) addAnchor(node);

	for (size_t i = 0; i < map.allDoors.size(); i++) t.doorIndex[map.allDoors[i]] = static_cast<int>(i);
}

// ======== 路网 + 导航图 ========

void MapSaveCodec::WriteRoadnet(const Map& map, const SaveTables& t, ByteWriter& w) {
	w.I32(Node::GetCount());

	const Roadnet* roadnet = map.roadnet;
	w.U8(roadnet ? 1 : 0);
	if (roadnet) {
		auto roadnetIds = LiveIds<RoadnetFactory, RoadnetMod>(map.roadnetFactory);
		w.Str(LookupId(roadnetIds, static_cast<const RoadnetMod*>(roadnet->mod)));
		w.Str(roadnet->type);
		w.Str(roadnet->name);
		w.Str(roadnet->pathRoadMaterial);
		w.U32(static_cast<uint32_t>(roadnet->externs.size()));
		for (const Node* node : roadnet->externs) WriteNode(*node, w);
		w.U32(static_cast<uint32_t>(roadnet->intersections.size()));
		for (const Intersection* node : roadnet->intersections) { WriteNode(*node, w); w.U8(node->HasSignal() ? 1 : 0); }
		WriteHatches(roadnet->hatches, w);
		// 桥墩：选位结果直接存(读档不重跑PlacePiers)；墩底不存，UE画时贴当时的地形。
		w.U32(static_cast<uint32_t>(roadnet->piers.size()));
		for (const Pier& pier : roadnet->piers) {
			w.F32(pier.x); w.F32(pier.y); w.F32(pier.topZ); w.F32(pier.radius);
			w.Str(pier.mesh);
		}
	}

	w.U32(static_cast<uint32_t>(t.roads.size()));
	for (size_t i = 0; i < t.roads.size(); i++) {
		w.U8(t.roadOwners[i]);
		WriteRoad(*t.roads[i], w);
	}

	w.U32(static_cast<uint32_t>(t.lots.size()));
	for (size_t i = 0; i < t.lots.size(); i++) {
		const Lot* lot = t.lots[i];
		w.U8(t.lotOwners[i]);
		w.I32(t.lotParents[i]);
		WriteQuad(*lot, w);
		w.F32(lot->rotation);
		w.F32(lot->z);
		w.I32(static_cast<int>(lot->area));
		w.U32(static_cast<uint32_t>(lot->addresses.size()));
		for (auto& [road, index] : lot->addresses) { w.Str(road); w.I32(index); }
		w.U32(static_cast<uint32_t>(lot->boundaryRoads.size()));
		for (int dir : SortedKeys(lot->boundaryRoads)) { w.I32(dir); w.I32(t.RoadRef(lot->boundaryRoads.at(dir))); }
		w.U8(lot->freeLotsInitialized ? 1 : 0);
		w.U32(static_cast<uint32_t>(lot->candidates.size()));
		for (auto& [type, weight] : lot->candidates) { w.Str(type); w.F32(weight); }
		w.U32(static_cast<uint32_t>(lot->pathRoadLinks.size()));
		for (const PathRoadLink& link : lot->pathRoadLinks) {
			w.I32(t.RoadRef(link.road));
			w.I32(t.RoadRef(link.endRoad1)); w.F32(link.endT1);
			w.I32(t.RoadRef(link.endRoad2)); w.F32(link.endT2);
		}
	}

	if (roadnet) {
		w.U32(static_cast<uint32_t>(roadnet->addressesByRoad.size()));
		for (const string& road : SortedKeys(roadnet->addressesByRoad)) {
			const vector<Lot*>& lots = roadnet->addressesByRoad.at(road);
			w.Str(road);
			w.U32(static_cast<uint32_t>(lots.size()));
			for (const Lot* lot : lots) w.I32(t.LotRef(lot));
		}
	}

	// 路口：中心点按Intersection下标引用。
	unordered_map<const Intersection*, int> intersectionIndex;
	if (roadnet) {
		for (size_t i = 0; i < roadnet->intersections.size(); i++) intersectionIndex[roadnet->intersections[i]] = static_cast<int>(i);
	}
	w.U32(static_cast<uint32_t>(map.junctions.size()));
	for (const RoadJunction* junction : map.junctions) {
		auto it = intersectionIndex.find(junction->GetNode());
		w.I32(it != intersectionIndex.end() ? it->second : -1);
		const vector<RoadJunctionApproach>& approaches = junction->GetApproaches();
		w.U32(static_cast<uint32_t>(approaches.size()));
		for (const RoadJunctionApproach& a : approaches) {
			w.I32(t.RoadRef(a.road));
			w.U8(a.isStart ? 1 : 0);
			w.F32(a.angle);
			w.U32(static_cast<uint32_t>(a.vehicleInbound.size()));
			for (const Node* node : a.vehicleInbound) w.I32(t.AnchorRef(node));
			w.U32(static_cast<uint32_t>(a.vehicleOutbound.size()));
			for (const Node* node : a.vehicleOutbound) w.I32(t.AnchorRef(node));
			w.I32(t.AnchorRef(a.pedestrianSide[0]));
			w.I32(t.AnchorRef(a.pedestrianSide[1]));
			w.F32(a.curbLeft.first); w.F32(a.curbLeft.second);
			w.F32(a.curbRight.first); w.F32(a.curbRight.second);
			w.F32(a.curbZ);
			w.F32(a.setback);
		}
	}

	w.U32(static_cast<uint32_t>(map.navAnchorNodes.size()));
	for (const Node* node : map.navAnchorNodes) WriteNode(*node, w);

	w.U32(static_cast<uint32_t>(t.edges.size()));
	for (const Connection* edge : t.edges) WriteConnection(*edge, w);

	auto writeGraph = [&](const NavGraph& graph) {
		w.U32(static_cast<uint32_t>(graph.size()));
		for (int from : graph.SortedIds()) {
			const auto& edges = graph.at(from);
			w.I32(from);
			w.U32(static_cast<uint32_t>(edges.size()));
			for (auto& [to, edge] : edges) { w.I32(to); w.I32(t.EdgeRef(edge)); }
		}
		};
	writeGraph(map.vehicleNavGraph);
	writeGraph(map.pedestrianNavGraph);

	// 贯通线：按Road表下标排序。
	vector<pair<int, const Road*>> throughRoads;
	for (auto& [road, lines] : map.throughLines) throughRoads.emplace_back(t.RoadRef(road), road);
	sort(throughRoads.begin(), throughRoads.end());
	w.U32(static_cast<uint32_t>(throughRoads.size()));
	for (auto& [roadIndex, road] : throughRoads) {
		w.I32(roadIndex);
		const auto& lines = map.throughLines.at(const_cast<Road*>(road));
		for (const auto& list : lines) {
			w.U32(static_cast<uint32_t>(list.size()));
			for (const Map::ThroughLine& line : list) {
				w.I32(t.EdgeRef(line.edge));
				w.I32(t.AnchorRef(line.fromAnchor));
				w.I32(t.AnchorRef(line.toAnchor));
				w.I32(line.laneIndex);
				w.F32(line.tLo);
				w.F32(line.tHi);
			}
		}
	}
}

bool MapSaveCodec::ReadRoadnet(Map& map, LoadTables& t, ByteReader& r, string& error) {
	int nodeCount = r.I32();

	bool hasRoadnet = r.U8() != 0;
	vector<Intersection*> intersections;
	if (hasRoadnet) {
		string id = r.Str();
		if (!map.roadnetFactory.CheckRegistered(id)) {
			error = "roadnet mod '" + id + "' is not available";
			return false;
		}
		map.roadnet = new Roadnet(&map.roadnetFactory, id);
		Roadnet* roadnet = map.roadnet;
		roadnet->type = r.Str();
		roadnet->name = r.Str();
		roadnet->pathRoadMaterial = r.Str();
		uint32_t externCount = r.U32();
		for (uint32_t i = 0; i < externCount && !r.Failed(); i++) roadnet->externs.push_back(new Node(ReadNode(r)));
		uint32_t intersectionCount = r.U32();
		for (uint32_t i = 0; i < intersectionCount && !r.Failed(); i++) {
			Intersection* node = new Intersection(ReadNode(r));
			node->SetSignal(r.U8() != 0);   // 红绿灯开关：读档不重跑roadnet mod，必须存
			roadnet->intersections.push_back(node);
		}
		roadnet->hatches = ReadHatches(r);
		uint32_t pierCount = r.U32();
		for (uint32_t i = 0; i < pierCount && !r.Failed(); i++) {
			Pier pier;
			pier.x = r.F32(); pier.y = r.F32(); pier.topZ = r.F32(); pier.radius = r.F32();
			pier.mesh = r.Str();
			roadnet->piers.push_back(std::move(pier));
		}
		intersections = roadnet->intersections;
	}

	uint32_t roadCount = r.U32();
	vector<uint8_t> roadOwners;
	for (uint32_t i = 0; i < roadCount && !r.Failed(); i++) {
		uint8_t owner = r.U8();
		Road* road = ReadRoad(r);
		t.roads.push_back(road);
		roadOwners.push_back(owner);
		if (owner == ROAD_OWNER_ROADNET && map.roadnet) map.roadnet->roads.push_back(road);
	}

	uint32_t lotCount = r.U32();
	vector<vector<tuple<int, int, float, int, float>>> pendingLinks;
	vector<vector<pair<int, int>>> pendingBoundaries;
	for (uint32_t i = 0; i < lotCount && !r.Failed(); i++) {
		uint8_t owner = r.U8();
		int parent = r.I32();
		Lot* lot = new Lot();
		ReadQuad(*lot, r);
		lot->rotation = r.F32();
		lot->z = r.F32();
		lot->area = static_cast<AREA_TYPE>(r.I32());
		uint32_t addressCount = r.U32();
		for (uint32_t j = 0; j < addressCount && !r.Failed(); j++) {
			string road = r.Str();
			int index = r.I32();
			lot->addresses.emplace_back(road, index);
		}
		vector<pair<int, int>> boundaries(r.U32());
		for (auto& [dir, roadIndex] : boundaries) { dir = r.I32(); roadIndex = r.I32(); }
		lot->freeLotsInitialized = r.U8() != 0;
		uint32_t candidateCount = r.U32();
		for (uint32_t j = 0; j < candidateCount && !r.Failed(); j++) {
			string type = r.Str();
			float weight = r.F32();
			lot->candidates.emplace_back(type, weight);
		}
		vector<tuple<int, int, float, int, float>> links(r.U32());
		for (auto& [roadIndex, end1, t1, end2, t2] : links) {
			roadIndex = r.I32(); end1 = r.I32(); t1 = r.F32(); end2 = r.I32(); t2 = r.F32();
		}

		t.lots.push_back(lot);
		pendingBoundaries.push_back(move(boundaries));
		pendingLinks.push_back(move(links));

		if (owner == LOT_OWNER_ROADNET && map.roadnet) map.roadnet->lots.push_back(lot);
		else if (owner == LOT_OWNER_PARENT && parent >= 0 && parent < static_cast<int>(t.lots.size()) - 1) t.lots[parent]->freeLots.push_back(lot);
		else map.orphanLots.push_back(lot);
	}
	// 连Lot里的Road引用(小路的持有权跟着PathRoadLink交给这个Lot)。
	for (size_t i = 0; i < t.lots.size() && i < pendingLinks.size(); i++) {
		Lot* lot = t.lots[i];
		for (auto& [dir, roadIndex] : pendingBoundaries[i]) {
			if (Road* road = t.RoadAt(roadIndex)) lot->boundaryRoads[dir] = road;
		}
		for (auto& [roadIndex, end1, t1, end2, t2] : pendingLinks[i]) {
			PathRoadLink link;
			link.road = t.RoadAt(roadIndex);
			link.endRoad1 = t.RoadAt(end1); link.endT1 = t1;
			link.endRoad2 = t.RoadAt(end2); link.endT2 = t2;
			if (link.road) lot->pathRoadLinks.push_back(link);
		}
	}

	if (map.roadnet) {
		uint32_t addressRoads = r.U32();
		for (uint32_t i = 0; i < addressRoads && !r.Failed(); i++) {
			string road = r.Str();
			vector<Lot*>& lots = map.roadnet->addressesByRoad[road];
			uint32_t n = r.U32();
			for (uint32_t j = 0; j < n && !r.Failed(); j++) lots.push_back(t.LotAt(r.I32()));
		}
	}

	// 锚点要先建好，路口/贯通线才能引用；锚点数据写在路口后面，所以路口先按id暂存。
	struct PendingApproach {
		RoadJunctionApproach approach;
		vector<int> inbound, outbound;
		int ped0 = -1, ped1 = -1;
	};
	vector<pair<int, vector<PendingApproach>>> pendingJunctions(r.U32());
	for (auto& [intersectionIndex, approaches] : pendingJunctions) {
		intersectionIndex = r.I32();
		approaches.resize(r.U32());
		for (PendingApproach& p : approaches) {
			p.approach.road = t.RoadAt(r.I32());
			p.approach.isStart = r.U8() != 0;
			p.approach.angle = r.F32();
			p.inbound.resize(r.U32());
			for (int& id : p.inbound) id = r.I32();
			p.outbound.resize(r.U32());
			for (int& id : p.outbound) id = r.I32();
			p.ped0 = r.I32();
			p.ped1 = r.I32();
			p.approach.curbLeft.first = r.F32(); p.approach.curbLeft.second = r.F32();
			p.approach.curbRight.first = r.F32(); p.approach.curbRight.second = r.F32();
			p.approach.curbZ = r.F32();
			p.approach.setback = r.F32();
			if (r.Failed()) break;
		}
		if (r.Failed()) break;
	}

	uint32_t anchorCount = r.U32();
	for (uint32_t i = 0; i < anchorCount && !r.Failed(); i++) {
		Node* node = new Node(ReadNode(r));
		map.navAnchorNodes.push_back(node);
		t.anchorsById[node->GetId()] = node;
	}
	if (map.roadnet) {
		for (Node* node : map.roadnet->externs) t.anchorsById.emplace(node->GetId(), node);
	}

	for (auto& [intersectionIndex, approaches] : pendingJunctions) {
		vector<RoadJunctionApproach> built;
		for (PendingApproach& p : approaches) {
			for (int id : p.inbound) p.approach.vehicleInbound.push_back(t.AnchorAt(id));
			for (int id : p.outbound) p.approach.vehicleOutbound.push_back(t.AnchorAt(id));
			p.approach.pedestrianSide[0] = t.AnchorAt(p.ped0);
			p.approach.pedestrianSide[1] = t.AnchorAt(p.ped1);
			built.push_back(p.approach);
		}
		Intersection* node = (intersectionIndex >= 0 && intersectionIndex < static_cast<int>(intersections.size()))
			? intersections[intersectionIndex] : nullptr;
		map.junctions.push_back(new RoadJunction(node, move(built)));
	}

	uint32_t edgeCount = r.U32();
	for (uint32_t i = 0; i < edgeCount && !r.Failed(); i++) t.edges.push_back(ReadConnection(r));

	auto readGraph = [&](NavGraph& graph) {
		uint32_t keys = r.U32();
		for (uint32_t i = 0; i < keys && !r.Failed(); i++) {
			int from = r.I32();
			auto& edges = graph.EdgesOf(from);
			uint32_t n = r.U32();
			for (uint32_t j = 0; j < n && !r.Failed(); j++) {
				int to = r.I32();
				Connection* edge = t.EdgeAt(r.I32());
				if (edge) edges.emplace_back(to, edge);
			}
		}
		};
	readGraph(map.vehicleNavGraph);
	readGraph(map.pedestrianNavGraph);

	uint32_t throughCount = r.U32();
	for (uint32_t i = 0; i < throughCount && !r.Failed(); i++) {
		Road* road = t.RoadAt(r.I32());
		array<vector<Map::ThroughLine>, 4> lines;
		for (auto& list : lines) {
			uint32_t n = r.U32();
			for (uint32_t j = 0; j < n && !r.Failed(); j++) {
				Map::ThroughLine line;
				line.edge = t.EdgeAt(r.I32());
				line.fromAnchor = t.AnchorAt(r.I32());
				line.toAnchor = t.AnchorAt(r.I32());
				line.laneIndex = r.I32();
				line.tLo = r.F32();
				line.tHi = r.F32();
				list.push_back(line);
			}
		}
		if (road) map.throughLines[road] = move(lines);
	}

	if (r.Failed()) {
		error = "roadnet section is truncated";
		return false;
	}
	// 宿主这份Node::count恢复成存档时的值(之后新建的Node继续往后编号，不和读回来的id撞)。读档
	// 过程中构造Node会让计数器白涨，这里精确设回存档值，再存一次档时这个字段才能和原存档一致。
	Node::SetCount(max(nodeCount, gMaxLoadedNodeId + 1));
	return true;
}

// ======== 楼层 ========

void MapSaveCodec::WriteFloor(const Floor& floor, ByteWriter& w) {
	SurfaceWriter surfaces(w);
	w.I32(floor.level);
	WriteQuad(floor, w);
	w.I32(floor.number);

	auto writeDirWalls = [&](const auto& list) {
		w.U32(static_cast<uint32_t>(list.size()));
		for (const auto& e : list) {
			WriteFloats(e.params, w);
			WriteQuad(e, w);
			w.I32(e.direction);
			for (bool wall : e.walls) w.U8(wall ? 1 : 0);
			surfaces.Walls(e.wallStyles);
		}
		};
	auto writePlain = [&](const auto& list) {
		w.U32(static_cast<uint32_t>(list.size()));
		for (const auto& e : list) {
			WriteFloats(e.params, w);
			WriteQuad(e, w);
		}
		};
	auto writeOpenings = [&](const auto& list, bool hasWalls) {
		w.U32(static_cast<uint32_t>(list.size()));
		for (const auto& e : list) {
			WriteFloats(e.params, w);
			WriteQuad(e, w);
			WriteWallHole(e.doors, w);
			WriteDoorTags(e.doorTags, w);
			WriteWallHole(e.windows, w);
			surfaces.Walls(e.wallStyles);
			(void)hasWalls;
		}
		};

	writeDirWalls(floor.stairs);
	writeDirWalls(floor.elevators);
	writeDirWalls(floor.ramps);
	// 地板/天花板在普通矩形之外多存六个面的材质。
	auto writeSurfaces = [&](const auto& list) {
		w.U32(static_cast<uint32_t>(list.size()));
		for (const auto& e : list) {
			WriteFloats(e.params, w);
			WriteQuad(e, w);
			surfaces.Style(e.style);
		}
		};
	writeSurfaces(floor.ceilings);
	writeSurfaces(floor.grounds);
	writePlain(floor.hatches);

	writeOpenings(floor.corridors, true);
	for (const Corridor& c : floor.corridors) for (bool wall : c.walls) w.U8(wall ? 1 : 0);
	writeOpenings(floor.singles, false);
	for (const Single& s : floor.singles) w.I32(s.direction);
	writeOpenings(floor.rows, false);
	for (const Row& row : floor.rows) w.I32(row.direction);
	writePlain(floor.parkings);
	for (const Parking& parking : floor.parkings) w.I32(parking.direction);
}

void MapSaveCodec::ReadFloor(Floor& floor, ByteReader& r) {
	SurfaceReader surfaces(r);
	floor.level = r.I32();
	ReadQuad(floor, r);
	floor.number = r.I32();

	auto readDirWalls = [&](auto& list) {
		using T = typename std::decay_t<decltype(list)>::value_type;
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			RectParams params;
			ReadFloats(params, r);
			T e(params);
			ReadQuad(e, r);
			e.direction = r.I32();
			for (bool& wall : e.walls) wall = r.U8() != 0;
			surfaces.Walls(e.wallStyles);
			list.push_back(e);
		}
		};
	auto readPlain = [&](auto& list) {
		using T = typename std::decay_t<decltype(list)>::value_type;
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			RectParams params;
			ReadFloats(params, r);
			T e(params);
			ReadQuad(e, r);
			list.push_back(e);
		}
		};
	auto readOpenings = [&](auto& list) {
		using T = typename std::decay_t<decltype(list)>::value_type;
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			RectParams params;
			ReadFloats(params, r);
			T e(params);
			ReadQuad(e, r);
			e.doors = ReadWallHole(r);
			e.doorTags = ReadDoorTags(r);
			e.windows = ReadWallHole(r);
			surfaces.Walls(e.wallStyles);
			list.push_back(e);
		}
		};

	readDirWalls(floor.stairs);
	readDirWalls(floor.elevators);
	readDirWalls(floor.ramps);
	auto readSurfaces = [&](auto& list) {
		using T = typename std::decay_t<decltype(list)>::value_type;
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			RectParams params;
			ReadFloats(params, r);
			T e(params);
			ReadQuad(e, r);
			surfaces.Style(e.style);
			list.push_back(e);
		}
		};
	readSurfaces(floor.ceilings);
	readSurfaces(floor.grounds);
	readPlain(floor.hatches);

	readOpenings(floor.corridors);
	for (Corridor& c : floor.corridors) for (bool& wall : c.walls) wall = r.U8() != 0;
	readOpenings(floor.singles);
	for (Single& s : floor.singles) s.direction = r.I32();
	readOpenings(floor.rows);
	for (Row& row : floor.rows) row.direction = r.I32();
	readPlain(floor.parkings);
	for (Parking& parking : floor.parkings) parking.direction = r.I32();
}

// ======== Zone / Building / Room / Component / Door ========

namespace {
	void WriteBoundary(const unordered_map<int, Road*>& boundary, ByteWriter& w, const function<int(const Road*)>& ref) {
		w.U32(static_cast<uint32_t>(boundary.size()));
		for (int dir : SortedKeys(boundary)) { w.I32(dir); w.I32(ref(boundary.at(dir))); }
	}
}

void MapSaveCodec::WriteStructures(const Map& map, const SaveTables& t, ByteWriter& w) {
	auto roadRef = [&](const Road* road) { return t.RoadRef(road); };

	w.I32(map.doorCount);
	w.U32(static_cast<uint32_t>(map.doorNameSequence.size()));
	for (const string& key : SortedKeys(map.doorNameSequence)) { w.Str(key); w.I32(map.doorNameSequence.at(key)); }

	auto zoneIds = LiveIds<ZoneFactory, ZoneMod>(map.zoneFactory);
	auto buildingIds = LiveIds<BuildingFactory, BuildingMod>(map.buildingFactory);
	auto roomIds = LiveIds<RoomFactory, RoomMod>(map.roomFactory);
	auto componentIds = LiveIds<ComponentFactory, ComponentMod>(map.componentFactory);

	w.U32(static_cast<uint32_t>(t.zones.size()));
	for (const Zone* zone : t.zones) {
		w.Str(LookupId(zoneIds, static_cast<const ZoneMod*>(zone->mod)));
		WriteModState(zone->mod, w);
		w.Str(zone->type);
		w.Str(zone->name);
		WriteQuad(*zone, w);
		w.I32(t.LotRef(zone->parentLot));
		w.I32(zone->direction);
		w.Str(zone->scriptModName); WriteStrings(zone->scriptMilestones, w);
		WriteDecorations(zone->decorations, w);
		WriteBoundary(zone->boundaryRoads, w, roadRef);
		w.U32(static_cast<uint32_t>(zone->internalRoads.size()));
		for (const Road* road : zone->internalRoads) w.I32(t.RoadRef(road));
		// 行人出入口节点：Map锚点表里的节点，按id引用(没登记的丢掉，同建筑的outsideNodes)。
		{
			vector<int> accessIds;
			for (const Node* node : zone->pedestrianAccessNodes) {
				auto found = node ? t.anchorsById.find(node->GetId()) : t.anchorsById.end();
				if (found != t.anchorsById.end() && found->second == node) accessIds.push_back(node->GetId());
			}
			w.U32(static_cast<uint32_t>(accessIds.size()));
			for (int id : accessIds) w.I32(id);
		}
		w.U32(static_cast<uint32_t>(zone->internalBuildings.size()));
		for (const Building* building : zone->internalBuildings) w.I32(t.BuildingRef(building));
		w.U8(zone->stated ? 1 : 0);
		w.U32(static_cast<uint32_t>(zone->walls.size()));
		for (const ZoneWallSpec& s : zone->walls) {
			w.I32(s.direction); w.F32(s.marginStart); w.F32(s.marginEnd); w.F32(s.depth);
			w.U8(s.depthInward ? 1 : 0); w.Str(s.mesh); w.F32(s.unit);
		}
		w.U32(static_cast<uint32_t>(zone->gates.size()));
		for (const ZoneGateSpec& s : zone->gates) {
			w.I32(s.direction); w.F32(s.marginStart); w.F32(s.marginEnd); w.F32(s.depth);
			w.U8(s.depthInward ? 1 : 0); WriteDoorSpec(s.door, w);
		}
		w.Str(zone->gapMaterialPath);
	}

	w.U32(static_cast<uint32_t>(t.buildings.size()));
	for (const Building* building : t.buildings) {
		w.Str(LookupId(buildingIds, static_cast<const BuildingMod*>(building->mod)));
		WriteModState(building->mod, w);
		w.Str(building->type);
		w.Str(building->name);
		WriteQuad(*building, w);
		w.I32(t.LotRef(building->parentLot));
		w.I32(t.ZoneRef(building->parentZone));
		w.F32(building->relativeRotation);
		WriteBoundary(building->boundaryRoads, w, roadRef);
		w.I32(building->direction);
		w.F32(building->bodyOffsetX); w.F32(building->bodyOffsetY);
		w.F32(building->bodySizeX); w.F32(building->bodySizeY);
		w.I32(building->basements);
		w.I32(building->layers);
		WriteFloatVector(building->floorHeights, w);
		w.Str(building->gapMaterialPath);
		WriteDecorations(building->decorations, w);
		WriteDecorations(building->windowInstances, w);
		for (int room : building->windowRooms) w.I32(room);
		{
			// 碎了的窗：只存下标(绝大多数窗是好的)。
			std::vector<uint32_t> broken;
			for (size_t k = 0; k < building->windowInstances.size(); k++) {
				if (building->IsWindowBroken(k)) broken.push_back(static_cast<uint32_t>(k));
			}
			w.U32(static_cast<uint32_t>(broken.size()));
			for (uint32_t index : broken) w.U32(index);
		}
		w.U32(static_cast<uint32_t>(building->floorSpecs.size()));
		for (int level : SortedKeys(building->floorSpecs)) {
			const FloorLayoutSpec& s = building->floorSpecs.at(level);
			w.I32(level);
			w.Str(s.templateName);
			w.I32(s.face);
			w.Str(s.assets.wallMaterial); w.Str(s.assets.floorMaterial); w.Str(s.assets.ceilingMaterial);
			w.Str(s.assets.stairMeshPath); w.U8(s.assets.buildShell ? 1 : 0); w.Str(s.assets.rampMeshPath);
		}
		w.U32(static_cast<uint32_t>(building->elevators.size()));
		for (const ElevatorSpec& s : building->elevators) {
			w.I32(s.shaftIndex); w.I32(s.minFloor); w.I32(s.maxFloor); w.Str(s.cabinMeshPath);
			w.Str(s.cabinScriptModName); WriteStrings(s.cabinMilestoneNames, w);
			w.Str(s.frontScriptModName); WriteStrings(s.frontMilestoneNames, w);
		}
		w.Str(building->stationMod);
		w.Str(building->scriptModName); WriteStrings(building->scriptMilestones, w);
		// 1楼行人外部连接点：都是Map锚点表里的节点，按id引用（没登记的丢掉）。
		{
			vector<int> outsideIds;
			for (const Node* node : building->outsideNodes) {
				auto found = node ? t.anchorsById.find(node->GetId()) : t.anchorsById.end();
				if (found != t.anchorsById.end() && found->second == node) outsideIds.push_back(node->GetId());
			}
			w.U32(static_cast<uint32_t>(outsideIds.size()));
			for (int id : outsideIds) w.I32(id);
		}

		w.U32(static_cast<uint32_t>(building->floors.size()));
		for (const Floor& floor : building->floors) WriteFloor(floor, w);

		unordered_map<const Component*, int> componentIndex;
		w.U32(static_cast<uint32_t>(building->components.size()));
		for (size_t i = 0; i < building->components.size(); i++) {
			const Component* component = building->components[i];
			componentIndex[component] = static_cast<int>(i);
			w.Str(LookupId(componentIds, static_cast<const ComponentMod*>(component->mod)));
			WriteModState(component->mod, w);
			w.Str(component->type);
			w.Str(component->name);
		}

		unordered_map<const Room*, int> roomIndex;
		for (size_t i = 0; i < building->rooms.size(); i++) roomIndex[building->rooms[i]] = static_cast<int>(i);
		auto localRoom = [&](const Room* room) {
			auto it = roomIndex.find(room);
			return it != roomIndex.end() ? it->second : -1;
			};

		w.U32(static_cast<uint32_t>(building->rooms.size()));
		for (const Room* room : building->rooms) {
			w.Str(LookupId(roomIds, static_cast<const RoomMod*>(room->mod)));
			WriteModState(room->mod, w);
			w.Str(room->type);
			w.Str(room->name);
			WriteQuad(*room, w);
			auto ci = componentIndex.find(room->parentComponent);
			w.I32(ci != componentIndex.end() ? ci->second : -1);
			w.I32(room->layer);
			w.I32(room->direction);
			WriteWallHole(room->doors, w);
			WriteDoorTags(room->doorTags, w);
			WriteWallHole(room->windows, w);
		SurfaceWriter(w).Walls(room->wallStyles);
			WriteDecorations(room->furniture, w);
			w.Str(room->number);
			w.Str(room->tag);
			// 房间导航点通常登记在Map的锚点表里(按id引用)；没登记的按值另存一份。
			const Node* nav = room->navigationNode;
			bool registered = nav && t.anchorsById.count(nav->GetId()) && t.anchorsById.at(nav->GetId()) == nav;
			w.U8(nav ? (registered ? 1 : 2) : 0);
			if (registered) w.I32(nav->GetId());
			else if (nav) WriteNode(*nav, w);
			const Room::Properties& p = room->properties;
			w.U8(p.isResidence ? 1 : 0); w.I32(p.residenceCapacity);
			w.U8(p.isWorkspace ? 1 : 0); w.I32(p.workspaceCapacity);
			w.U8(p.isStorage ? 1 : 0);
			w.Str(p.storageType);
			w.I64(p.rent);
			w.U8(p.isManufacture ? 1 : 0);
			WriteStrings(p.manufactureTypes, w);
			// 车位：几何+种类+offRoad+导航节点(都登记在Map的锚点表里，按id引用)；占用状态不存，由车辆的存档反推。
			w.U32(static_cast<uint32_t>(room->parkingSlots.size()));
			for (const ParkingSlot* slot : room->parkingSlots) {
				w.F32(slot->centerX); w.F32(slot->centerY); w.F32(slot->halfWidth); w.F32(slot->halfDepth);
				w.I32(slot->direction);
				WriteStrings(slot->categories, w);
				w.U8(slot->offRoad ? 1 : 0);
				const Node* slotNode = slot->navigationNode;
				bool slotRegistered = slotNode && t.anchorsById.count(slotNode->GetId()) && t.anchorsById.at(slotNode->GetId()) == slotNode;
				w.I32(slotRegistered ? slotNode->GetId() : -1);
			}
			w.U8(room->stated ? 1 : 0);
		}

		for (const Component* component : building->components) {
			w.U32(static_cast<uint32_t>(component->rooms.size()));
			for (const Room* room : component->rooms) w.I32(localRoom(room));
		}

		w.U32(static_cast<uint32_t>(building->singleRoomBySlot.size()));
		for (int level : SortedKeys(building->singleRoomBySlot)) {
			const auto& slots = building->singleRoomBySlot.at(level);
			w.I32(level);
			w.U32(static_cast<uint32_t>(slots.size()));
			for (int slot : SortedKeys(slots)) { w.I32(slot); w.I32(localRoom(slots.at(slot))); }
		}
		w.U32(static_cast<uint32_t>(building->rowRoomBySlot.size()));
		for (int level : SortedKeys(building->rowRoomBySlot)) {
			const auto& slots = building->rowRoomBySlot.at(level);
			w.I32(level);
			w.U32(static_cast<uint32_t>(slots.size()));
			for (int slot : SortedKeys(slots)) {
				const vector<Room*>& list = slots.at(slot);
				w.I32(slot);
				w.U32(static_cast<uint32_t>(list.size()));
				for (const Room* room : list) w.I32(localRoom(room));
			}
		}
		w.U8(building->stated ? 1 : 0);

		// 电梯：轿厢的当前所在层和交互选项，再跟同一台电梯门口的交互名和选项(两个列表下标一一对应)。
		// 只存档离散所在层，不存高度、目标、速度或是否在动；读档后停在存档时的楼层。
		// Script的状态由script_save存(键elevator_cabin:<交互名>/elevator_front:<交互名>)。
		w.U32(static_cast<uint32_t>(building->elevatorCabins.size()));
		for (size_t k = 0; k < building->elevatorCabins.size(); k++) {
			const ElevatorCabin* cabin = building->elevatorCabins[k];
			const ElevatorFront* front = building->elevatorFronts[k];
			w.I32(cabin->specIndex);
			w.Str(cabin->interactName);
			w.I32(cabin->currentLevel);
			WriteStrings(cabin->options, w);
			w.Str(front->interactName);
			WriteStrings(front->options, w);
		}
	}

	// 门：按Map::allDoors顺序；所属对象按下标引用。
	w.U32(static_cast<uint32_t>(map.allDoors.size()));
	for (const Door* door : map.allDoors) {
		w.Str(door->id);
		w.I32(static_cast<int>(door->kind));
		w.Str(door->tag);
		WriteDoorSpec(door->spec, w);
		w.I32(t.ZoneRef(door->zone));
		w.I32(t.BuildingRef(door->building));
		auto roomIt = door->room ? t.roomRef.find(door->room) : t.roomRef.end();
		w.I32(roomIt != t.roomRef.end() ? roomIt->second.first : -1);
		w.I32(roomIt != t.roomRef.end() ? roomIt->second.second : -1);
		w.Str(door->interactName);
		w.F32(door->x); w.F32(door->y); w.F32(door->z);
		w.F32(door->width); w.F32(door->height); w.F32(door->yaw);
		w.I32(door->level);
		w.U8(door->vehicleGate ? 1 : 0);
		w.I32(static_cast<int>(door->access));
		// 按人登记的门禁例外(名字 + 是否允许)。
		vector<string> registered = SortedKeys(door->registrations);
		w.U32(static_cast<uint32_t>(registered.size()));
		for (const string& citizen : registered) {
			w.Str(citizen);
			w.U8(door->registrations.at(citizen) ? 1 : 0);
		}
		WriteStrings(door->options, w);
	}

	// 门的持有者(谁析构时delete它)：Zone/Building/Room各自的doorEntities。
	for (const Zone* zone : t.zones) {
		w.U32(static_cast<uint32_t>(zone->doorEntities.size()));
		for (const Door* door : zone->doorEntities) w.I32(t.DoorRef(door));
	}
	for (const Building* building : t.buildings) {
		w.U32(static_cast<uint32_t>(building->doorEntities.size()));
		for (const Door* door : building->doorEntities) w.I32(t.DoorRef(door));
		for (const Room* room : building->rooms) {
			w.U32(static_cast<uint32_t>(room->doorEntities.size()));
			for (const Door* door : room->doorEntities) w.I32(t.DoorRef(door));
		}
	}

	// 绿化区(路网指定的多边形)：mod id+状态、名字、多边形、连路的边、保留的活动圆(导航节点按锚点id引用)、装饰物。
	auto greenIds = LiveIds<GreenFactory, GreenMod>(map.greenFactory);
	w.U32(static_cast<uint32_t>(map.greens.size()));
	for (const Green* green : map.greens) {
		w.Str(LookupId(greenIds, static_cast<const GreenMod*>(green->mod)));
		WriteModState(green->mod, w);
		w.Str(green->type);
		w.Str(green->name);
		w.U32(static_cast<uint32_t>(green->polygon.size()));
		for (float value : green->polygon) w.F32(value);
		w.U32(static_cast<uint32_t>(green->links.size()));
		for (const Green::Link& link : green->links) { w.I32(link.edge); w.I32(t.RoadRef(link.road)); }
		w.U32(static_cast<uint32_t>(green->circles.size()));
		for (const Green::Circle& circle : green->circles) {
			w.F32(circle.x); w.F32(circle.y); w.F32(circle.r);
			w.I32(circle.edge); w.F32(circle.footX); w.F32(circle.footY);
			w.I32(t.AnchorRef(circle.centerNode));
			w.I32(t.AnchorRef(circle.footNode));
		}
		WriteDecorations(green->decorations, w);
		// 每条边的材质段、地面材质和朝向(2026-12-21加，没升版本)
		w.U32(static_cast<uint32_t>(green->edgeGaps.size()));
		for (const auto& segments : green->edgeGaps) {
			w.U32(static_cast<uint32_t>(segments.size()));
			for (const GreenGapSegment& segment : segments) { w.F32(segment.t0); w.F32(segment.t1); w.Str(segment.material); }
		}
		w.Str(green->groundMaterial);
		w.F32(green->groundRotation);
	}
}

bool MapSaveCodec::ReadStructures(Map& map, LoadTables& t, ByteReader& r, string& error) {
	map.doorCount = r.I32();
	uint32_t sequenceCount = r.U32();
	for (uint32_t i = 0; i < sequenceCount && !r.Failed(); i++) {
		string key = r.Str();
		map.doorNameSequence[key] = r.I32();
	}

	auto readBoundary = [&](unordered_map<int, Road*>& boundary) {
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) {
			int dir = r.I32();
			if (Road* road = t.RoadAt(r.I32())) boundary[dir] = road;
		}
		};

	vector<vector<int>> zoneInternalBuildings;
	uint32_t zoneCount = r.U32();
	for (uint32_t i = 0; i < zoneCount && !r.Failed(); i++) {
		string id = r.Str();
		ZoneMod* mod = map.zoneFactory.CreateZone(id);
		if (!mod) {
			error = "zone mod '" + id + "' is not available";
			return false;
		}
		Zone* zone = new Zone(&map.zoneFactory, mod);
		t.zones.push_back(zone);
		if (!ReadModState(mod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of zone mod %s.\n", id.c_str());
		zone->type = r.Str();
		zone->name = r.Str();
		ReadQuad(*zone, r);
		zone->parentLot = t.LotAt(r.I32());
		zone->direction = r.I32();
		zone->scriptModName = r.Str(); zone->scriptMilestones = ReadStrings(r);
		zone->decorations = ReadDecorations(r);
		readBoundary(zone->boundaryRoads);
		uint32_t internalRoads = r.U32();
		for (uint32_t j = 0; j < internalRoads && !r.Failed(); j++) {
			if (Road* road = t.RoadAt(r.I32())) zone->internalRoads.push_back(road);
		}
		{
			uint32_t accessCount = r.U32();
			for (uint32_t j = 0; j < accessCount && !r.Failed(); j++) {
				if (Node* node = t.AnchorAt(r.I32())) zone->pedestrianAccessNodes.push_back(node);
			}
		}
		vector<int> internalBuildings(r.U32());
		for (int& index : internalBuildings) index = r.I32();
		zoneInternalBuildings.push_back(move(internalBuildings));
		zone->stated = r.U8() != 0;
		zone->walls.resize(r.U32());
		for (ZoneWallSpec& s : zone->walls) {
			s.direction = r.I32(); s.marginStart = r.F32(); s.marginEnd = r.F32(); s.depth = r.F32();
			s.depthInward = r.U8() != 0; s.mesh = r.Str(); s.unit = r.F32();
		}
		zone->gates.resize(r.U32());
		for (ZoneGateSpec& s : zone->gates) {
			s.direction = r.I32(); s.marginStart = r.F32(); s.marginEnd = r.F32(); s.depth = r.F32();
			s.depthInward = r.U8() != 0; s.door = ReadDoorSpec(r);
		}
		zone->gapMaterialPath = r.Str();
		map.zones[zone->name] = zone;
	}

	uint32_t buildingCount = r.U32();
	for (uint32_t i = 0; i < buildingCount && !r.Failed(); i++) {
		string id = r.Str();
		BuildingMod* mod = map.buildingFactory.CreateBuilding(id);
		if (!mod) {
			error = "building mod '" + id + "' is not available";
			return false;
		}
		Building* building = new Building(&map.buildingFactory, mod);
		t.buildings.push_back(building);
		if (!ReadModState(mod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of building mod %s.\n", id.c_str());
		building->type = r.Str();
		building->name = r.Str();
		ReadQuad(*building, r);
		building->parentLot = t.LotAt(r.I32());
		building->parentZone = t.ZoneAt(r.I32());
		building->relativeRotation = r.F32();
		readBoundary(building->boundaryRoads);
		building->direction = r.I32();
		building->bodyOffsetX = r.F32(); building->bodyOffsetY = r.F32();
		building->bodySizeX = r.F32(); building->bodySizeY = r.F32();
		building->basements = r.I32();
		building->layers = r.I32();
		building->floorHeights = ReadFloatVector(r);
		building->gapMaterialPath = r.Str();
		building->decorations = ReadDecorations(r);
		building->windowInstances = ReadDecorations(r);
		building->windowRooms.resize(building->windowInstances.size());
		for (int& room : building->windowRooms) room = r.I32();
		{
			building->windowBroken.clear();
			const uint32_t brokenCount = r.U32();
			for (uint32_t k = 0; k < brokenCount && !r.Failed(); k++) building->SetWindowBroken(r.U32(), true);
		}
		uint32_t specCount = r.U32();
		for (uint32_t j = 0; j < specCount && !r.Failed(); j++) {
			int level = r.I32();
			FloorLayoutSpec& s = building->floorSpecs[level];
			s.templateName = r.Str();
			s.face = r.I32();
			s.assets.wallMaterial = r.Str(); s.assets.floorMaterial = r.Str(); s.assets.ceilingMaterial = r.Str();
			s.assets.stairMeshPath = r.Str(); s.assets.buildShell = r.U8() != 0; s.assets.rampMeshPath = r.Str();
		}
		building->elevators.resize(r.U32());
		for (ElevatorSpec& s : building->elevators) {
			s.shaftIndex = r.I32(); s.minFloor = r.I32(); s.maxFloor = r.I32(); s.cabinMeshPath = r.Str();
			s.cabinScriptModName = r.Str(); s.cabinMilestoneNames = ReadStrings(r);
			s.frontScriptModName = r.Str(); s.frontMilestoneNames = ReadStrings(r);
		}
		building->stationMod = r.Str();
		building->scriptModName = r.Str(); building->scriptMilestones = ReadStrings(r);
		{
			uint32_t outsideCount = r.U32();
			for (uint32_t i = 0; i < outsideCount; i++) {
				if (Node* node = t.AnchorAt(r.I32())) building->outsideNodes.push_back(node);
			}
		}

		uint32_t floorCount = r.U32();
		for (uint32_t j = 0; j < floorCount && !r.Failed(); j++) {
			Floor floor(0, 0.f, 0.f);
			ReadFloor(floor, r);
			building->floors.push_back(move(floor));
		}

		uint32_t componentCount = r.U32();
		for (uint32_t j = 0; j < componentCount && !r.Failed(); j++) {
			string componentId = r.Str();
			ComponentMod* componentMod = map.componentFactory.CreateComponent(componentId);
			if (!componentMod) {
				error = "component mod '" + componentId + "' is not available";
				return false;
			}
			Component* component = new Component(&map.componentFactory, componentMod, building);
			building->components.push_back(component);
			if (!ReadModState(componentMod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of component mod %s.\n", componentId.c_str());
			component->type = r.Str();
			component->name = r.Str();
		}

		uint32_t roomCount = r.U32();
		for (uint32_t j = 0; j < roomCount && !r.Failed(); j++) {
			string roomId = r.Str();
			RoomMod* roomMod = map.roomFactory.CreateRoom(roomId);
			if (!roomMod) {
				error = "room mod '" + roomId + "' is not available";
				return false;
			}
			int version = r.I32();
			string stateText = r.Str();
			string type = r.Str();
			string name = r.Str();
			Quad quad;
			ReadQuad(quad, r);
			int componentIndex = r.I32();
			Component* component = (componentIndex >= 0 && componentIndex < static_cast<int>(building->components.size()))
				? building->components[componentIndex] : nullptr;
			int layer = r.I32();
			Room* room = new Room(&map.roomFactory, roomMod, building, component, layer);
			building->rooms.push_back(room);
			if (!stateText.empty()) {
				JsonValue root;
				JsonReader reader;
				if (reader.Parse(stateText, root, false)) {
					JsonStateReader stateReader(root, version);
					roomMod->LoadState(stateReader);
				}
				else {
					debugf(DebugLevel::Warning, "failed to parse saved state of room mod %s.\n", roomId.c_str());
				}
			}
			room->type = type;
			room->name = name;
			room->SetPosition(quad.GetPosX(), quad.GetPosY(), quad.GetSizeX(), quad.GetSizeY());
			room->SetAcreage(quad.GetAcreage());
			room->direction = r.I32();
			room->doors = ReadWallHole(r);
			room->doorTags = ReadDoorTags(r);
			room->windows = ReadWallHole(r);
			SurfaceReader(r).Walls(room->wallStyles);
			room->furniture = ReadDecorations(r);
			room->number = r.Str();
			room->tag = r.Str();
			uint8_t navKind = r.U8();
			if (navKind == 1) {
				room->navigationNode = t.AnchorAt(r.I32());
			}
			else if (navKind == 2) {
				Node* nav = new Node(ReadNode(r));
				map.navAnchorNodes.push_back(nav);
				room->navigationNode = nav;
			}
			Room::Properties& p = room->properties;
			p.isResidence = r.U8() != 0; p.residenceCapacity = r.I32();
			p.isWorkspace = r.U8() != 0; p.workspaceCapacity = r.I32();
			p.isStorage = r.U8() != 0;
			p.storageType = r.Str();
			p.rent = r.I64();
			p.isManufacture = r.U8() != 0;
			p.manufactureTypes = ReadStrings(r);
			uint32_t slotCount = r.U32();
			for (uint32_t k = 0; k < slotCount && !r.Failed(); k++) {
				ParkingSlot slot;
				slot.centerX = r.F32(); slot.centerY = r.F32(); slot.halfWidth = r.F32(); slot.halfDepth = r.F32();
				slot.direction = r.I32();
				slot.categories = ReadStrings(r);
				slot.offRoad = r.U8() != 0;
				int nodeId = r.I32();
				if (nodeId >= 0) slot.navigationNode = t.AnchorAt(nodeId);
				room->parkingSlots.push_back(new ParkingSlot(slot));
			}
			room->stated = r.U8() != 0;
		}
		for (Room* room : building->rooms) room->SetOpenAir(building->ComputeOpenAir(*room)); // 露天标记不存档，按读回来的楼层重新算一次

		auto roomAt = [&](int index) -> Room* {
			return (index >= 0 && index < static_cast<int>(building->rooms.size())) ? building->rooms[index] : nullptr;
			};
		for (Component* component : building->components) {
			uint32_t n = r.U32();
			for (uint32_t k = 0; k < n && !r.Failed(); k++) {
				if (Room* room = roomAt(r.I32())) component->rooms.push_back(room);
			}
		}
		uint32_t singleLevels = r.U32();
		for (uint32_t k = 0; k < singleLevels && !r.Failed(); k++) {
			int level = r.I32();
			uint32_t slots = r.U32();
			for (uint32_t s = 0; s < slots && !r.Failed(); s++) {
				int slot = r.I32();
				if (Room* room = roomAt(r.I32())) building->singleRoomBySlot[level][slot] = room;
			}
		}
		uint32_t rowLevels = r.U32();
		for (uint32_t k = 0; k < rowLevels && !r.Failed(); k++) {
			int level = r.I32();
			uint32_t slots = r.U32();
			for (uint32_t s = 0; s < slots && !r.Failed(); s++) {
				int slot = r.I32();
				vector<Room*>& list = building->rowRoomBySlot[level][slot];
				uint32_t n = r.U32();
				for (uint32_t m = 0; m < n && !r.Failed(); m++) {
					if (Room* room = roomAt(r.I32())) list.push_back(room);
				}
			}
		}
		building->stated = r.U8() != 0;

		uint32_t cabinCount = r.U32();
		for (uint32_t k = 0; k < cabinCount && !r.Failed(); k++) {
			int specIndex = r.I32();
			string interactName = r.Str();
			int currentLevel = r.I32();
			vector<string> options = ReadStrings(r);
			string frontName = r.Str();
			vector<string> frontOptions = ReadStrings(r);
			if (specIndex < 0 || specIndex >= static_cast<int>(building->elevators.size())) continue;
			// 构造函数会按spec创建轿厢/门口的Script(和新开局一样，脚本状态由script_save恢复)。
			const ElevatorSpec& spec = building->elevators[specIndex];
			currentLevel = clamp(currentLevel, spec.minFloor, spec.maxFloor);
			const float currentZ = building->GetFloorWorldZ(currentLevel);
			ElevatorCabin* cabin = new ElevatorCabin(building, specIndex, interactName, spec.shaftIndex, spec.minFloor, spec.maxFloor,
				currentLevel, currentZ, spec.cabinCruiseSpeed, spec.cabinEaseSeconds,
				spec.cabinScriptModName, spec.cabinMilestoneNames, &map.scriptFactory);
			ElevatorFront* front = new ElevatorFront(building, specIndex, frontName, spec.minFloor, spec.maxFloor,
				spec.frontScriptModName, spec.frontMilestoneNames, &map.scriptFactory);
			cabin->SetFront(front);
			front->SetCabin(cabin);
			// options同门：读档跳过game_start广播，选项按存档恢复。
			cabin->options = options;
			front->options = frontOptions;
			building->elevatorCabins.push_back(cabin);
			building->elevatorFronts.push_back(front);
			map.elevatorCabinsByName[interactName] = cabin;
			map.elevatorFrontsByName[frontName] = front;
		}
		map.buildings[building->name] = building;
	}

	for (size_t i = 0; i < t.zones.size() && i < zoneInternalBuildings.size(); i++) {
		for (int index : zoneInternalBuildings[i]) {
			if (Building* building = t.BuildingAt(index)) t.zones[i]->internalBuildings.push_back(building);
		}
	}

	uint32_t doorCount = r.U32();
	for (uint32_t i = 0; i < doorCount && !r.Failed(); i++) {
		string id = r.Str();
		DOOR_KIND_TYPE kind = static_cast<DOOR_KIND_TYPE>(r.I32());
		string tag = r.Str();
		DoorSpec spec = ReadDoorSpec(r);
		Zone* zone = t.ZoneAt(r.I32());
		Building* building = t.BuildingAt(r.I32());
		Building* roomBuilding = t.BuildingAt(r.I32());
		int roomIndex = r.I32();
		Room* room = (roomBuilding && roomIndex >= 0 && roomIndex < static_cast<int>(roomBuilding->rooms.size()))
			? roomBuilding->rooms[roomIndex] : nullptr;
		string interactName = r.Str();
		float x = r.F32(), y = r.F32(), z = r.F32();
		float width = r.F32(), height = r.F32(), yaw = r.F32();
		int level = r.I32();
		bool vehicleGate = r.U8() != 0;
		DOOR_ACCESS_TYPE access = static_cast<DOOR_ACCESS_TYPE>(r.I32());
		vector<pair<string, bool>> registrations(r.U32());
		for (auto& [citizen, pass] : registrations) { citizen = r.Str(); pass = r.U8() != 0; }
		vector<string> options = ReadStrings(r);
		if (r.Failed()) break;

		// 构造函数会按spec创建门的Script(和新开局一样，脚本状态由script_save恢复)。
		Door* door = new Door(id, kind, tag, spec, zone, building, room, interactName,
			x, y, z, width, height, yaw, level, vehicleGate, &map.scriptFactory);
		door->access = access;
		for (auto& [citizen, pass] : registrations) door->registrations[citizen] = pass;
		// options(剧情脚本加的交互选项)：读档跳过game_start广播，选项按存档恢复。
		door->options = options;

		t.doors.push_back(door);
		map.allDoors.push_back(door);
		map.doorsById[id] = door;
		if (!interactName.empty()) map.doorsByInteractName[interactName] = door;
	}

	for (Zone* zone : t.zones) {
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) if (Door* door = t.DoorAt(r.I32())) zone->doorEntities.push_back(door);
	}
	for (Building* building : t.buildings) {
		uint32_t n = r.U32();
		for (uint32_t i = 0; i < n && !r.Failed(); i++) if (Door* door = t.DoorAt(r.I32())) building->doorEntities.push_back(door);
		for (Room* room : building->rooms) {
			uint32_t m = r.U32();
			for (uint32_t i = 0; i < m && !r.Failed(); i++) if (Door* door = t.DoorAt(r.I32())) room->doorEntities.push_back(door);
		}
	}

	uint32_t greenCount = r.U32();
	for (uint32_t i = 0; i < greenCount && !r.Failed(); i++) {
		string id = r.Str();
		GreenMod* mod = map.greenFactory.CreateGreen(id);
		if (!mod) {
			error = "green mod '" + id + "' is not available";
			return false;
		}
		Green* green = new Green(&map.greenFactory, mod);
		map.greens.push_back(green);
		if (!ReadModState(mod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of green mod %s.\n", id.c_str());
		green->type = r.Str();
		green->name = r.Str();
		uint32_t polygonSize = r.U32();
		green->polygon.reserve(polygonSize);
		for (uint32_t j = 0; j < polygonSize && !r.Failed(); j++) green->polygon.push_back(r.F32());
		PolygonBounds(green->polygon, green->minX, green->minY, green->maxX, green->maxY);
		uint32_t linkCount = r.U32();
		for (uint32_t j = 0; j < linkCount && !r.Failed(); j++) {
			Green::Link link;
			link.edge = r.I32();
			link.road = t.RoadAt(r.I32());
			green->links.push_back(link);
		}
		uint32_t circleCount = r.U32();
		for (uint32_t j = 0; j < circleCount && !r.Failed(); j++) {
			Green::Circle circle;
			circle.x = r.F32(); circle.y = r.F32(); circle.r = r.F32();
			circle.edge = r.I32(); circle.footX = r.F32(); circle.footY = r.F32();
			circle.centerNode = t.AnchorAt(r.I32());
			circle.footNode = t.AnchorAt(r.I32());
			green->circles.push_back(circle);
		}
		green->decorations = ReadDecorations(r);
		uint32_t edgeCount = r.U32();
		for (uint32_t j = 0; j < edgeCount && !r.Failed(); j++) {
			uint32_t segmentCount = r.U32();
			vector<GreenGapSegment> segments;
			for (uint32_t k = 0; k < segmentCount && !r.Failed(); k++) {
				GreenGapSegment segment;
				segment.t0 = r.F32(); segment.t1 = r.F32(); segment.material = r.Str();
				segments.push_back(std::move(segment));
			}
			green->edgeGaps.push_back(std::move(segments));
		}
		green->groundMaterial = r.Str();
		green->groundRotation = r.F32();
	}

	if (r.Failed()) {
		error = "structures section is truncated";
		return false;
	}
	// 实体脚本(Zone/Building/Room)：快照字段已读回，补建Script，脚本状态由script_save恢复。
	map.BuildAllEntityScripts();
	return true;
}

// ======== 植被 ========

void MapSaveCodec::WriteVegetation(const Map& map, ByteWriter& w) {
	const Vegetation& v = map.vegetation;
	w.U32(static_cast<uint32_t>(v.treeAssets.size()));
	for (const TreeAsset& asset : v.treeAssets) { w.Str(asset.assetPath); w.Str(asset.animPath); }
	w.U32(static_cast<uint32_t>(v.trees.size()));
	for (const TreeInstance& tree : v.trees) {
		w.I32(tree.id); w.F32(tree.x); w.F32(tree.y); w.F32(tree.yaw); w.F32(tree.scale); w.I32(tree.assetIndex);
	}
	w.I32(v.nextId);
}

bool MapSaveCodec::ReadVegetation(Map& map, ByteReader& r, string& error) {
	Vegetation& v = map.vegetation;
	v.treeAssets.resize(r.U32());
	for (TreeAsset& asset : v.treeAssets) { asset.assetPath = r.Str(); asset.animPath = r.Str(); }
	v.RebuildAssetIndices();
	v.trees.resize(r.U32());
	for (TreeInstance& tree : v.trees) {
		tree.id = r.I32(); tree.x = r.F32(); tree.y = r.F32(); tree.yaw = r.F32(); tree.scale = r.F32(); tree.assetIndex = r.I32();
	}
	v.nextId = r.I32();
	if (r.Failed()) {
		error = "vegetation section is truncated";
		return false;
	}
	return true;
}

// ======== 路灯 ========

void MapSaveCodec::WriteLamps(const Map& map, ByteWriter& w) {
	const Lamps& l = map.lamps;
	WriteStrings(l.blueprintPaths, w);
	w.U32(static_cast<uint32_t>(l.lamps.size()));
	for (const LampInstance& lamp : l.lamps) {
		w.I32(lamp.id); w.F32(lamp.x); w.F32(lamp.y); w.F32(lamp.yaw); w.I32(lamp.blueprintIndex);
	}
	w.I32(l.nextId);
}

bool MapSaveCodec::ReadLamps(Map& map, ByteReader& r, string& error) {
	Lamps& l = map.lamps;
	l.blueprintPaths = ReadStrings(r);
	l.blueprintIndices.clear();
	for (size_t i = 0; i < l.blueprintPaths.size(); i++) l.blueprintIndices[l.blueprintPaths[i]] = static_cast<int>(i);
	l.lamps.resize(r.U32());
	for (LampInstance& lamp : l.lamps) {
		lamp.id = r.I32(); lamp.x = r.F32(); lamp.y = r.F32(); lamp.yaw = r.F32(); lamp.blueprintIndex = r.I32();
	}
	l.nextId = r.I32();
	if (r.Failed()) {
		error = "lamps section is truncated";
		return false;
	}
	return true;
}

// ======== 入口 ========

string MapSaveCodec::lastReport;

const string& MapSaveCodec::GetLastReport() {
	return lastReport;
}

namespace {
	string FormatReport(const char* verb, int roads, int lots, int edges, int zones, int buildings, int doors, int trees, int unresolved) {
		char buffer[512];
		snprintf(buffer, sizeof(buffer), "map %s - %d roads, %d lots, %d nav edges, %d zones, %d buildings, %d doors, %d trees, %d unresolved references",
			verb, roads, lots, edges, zones, buildings, doors, trees, unresolved);
		return buffer;
	}
}

void MapSaveCodec::Save(const Map& map, SaveArchive& archive) {
	SaveTables tables;
	BuildSaveTables(map, tables);

	auto versionOf = [](const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
		};

	ByteWriter terrain;
	WriteTerrain(map, terrain);
	archive.SetBinary(SAVE_SECTION_MAP_TERRAIN, versionOf(SAVE_SECTION_MAP_TERRAIN), terrain.Take());

	ByteWriter roadnet;
	WriteRoadnet(map, tables, roadnet);
	archive.SetBinary(SAVE_SECTION_MAP_ROADNET, versionOf(SAVE_SECTION_MAP_ROADNET), roadnet.Take());

	ByteWriter structures;
	WriteStructures(map, tables, structures);
	archive.SetBinary(SAVE_SECTION_MAP_STRUCTURES, versionOf(SAVE_SECTION_MAP_STRUCTURES), structures.Take());

	ByteWriter vegetation;
	WriteVegetation(map, vegetation);
	archive.SetBinary(SAVE_SECTION_MAP_VEGETATION, versionOf(SAVE_SECTION_MAP_VEGETATION), vegetation.Take());

	ByteWriter lamps;
	WriteLamps(map, lamps);
	archive.SetBinary(SAVE_SECTION_MAP_LAMPS, versionOf(SAVE_SECTION_MAP_LAMPS), lamps.Take());

	lastReport = FormatReport("saved", static_cast<int>(tables.roads.size()), static_cast<int>(tables.lots.size()),
		static_cast<int>(tables.edges.size()), static_cast<int>(tables.zones.size()), static_cast<int>(tables.buildings.size()),
		static_cast<int>(map.allDoors.size()), static_cast<int>(map.vegetation.trees.size()), tables.unresolved);
	debugf(DebugLevel::Log, "%s.\n", lastReport.c_str());
}

void MapSaveCodec::DiscardUnowned(Map& map, LoadTables& t) {
	// 园区/建筑读完最后一个字段才登记进map.zones/buildings，中途失败的那一个只在t里。
	unordered_set<Zone*> attachedZones;
	for (auto& [name, zone] : map.zones) attachedZones.insert(zone);
	unordered_set<Building*> attachedBuildings;
	for (auto& [name, building] : map.buildings) attachedBuildings.insert(building);
	vector<Zone*> looseZones;
	for (Zone* zone : t.zones) if (!attachedZones.count(zone)) looseZones.push_back(zone);
	vector<Building*> looseBuildings;
	for (Building* building : t.buildings) if (!attachedBuildings.count(building)) looseBuildings.push_back(building);

	// 下面几类对象的持有者(含即将删掉的游离园区/建筑)：析构时会delete的都算有主。
	unordered_set<Door*> ownedDoors;
	unordered_set<Road*> ownedRoads;
	auto collectZone = [&](Zone* zone) {
		for (Door* door : zone->doorEntities) ownedDoors.insert(door);
		for (Road* road : zone->internalRoads) ownedRoads.insert(road);
		};
	auto collectBuilding = [&](Building* building) {
		for (Door* door : building->doorEntities) ownedDoors.insert(door);
		for (Room* room : building->rooms) {
			for (Door* door : room->doorEntities) ownedDoors.insert(door);
		}
		};
	for (auto& [name, zone] : map.zones) collectZone(zone);
	for (Zone* zone : looseZones) collectZone(zone);
	for (auto& [name, building] : map.buildings) collectBuilding(building);
	for (Building* building : looseBuildings) collectBuilding(building);
	if (map.roadnet) {
		for (Road* road : map.roadnet->roads) ownedRoads.insert(road);
		for (Lot* lot : map.roadnet->lots) {
			for (auto& [dir, road] : lot->boundaryRoads) ownedRoads.insert(road);
		}
	}
	for (Lot* lot : t.lots) {
		for (const PathRoadLink& link : lot->pathRoadLinks) ownedRoads.insert(link.road);
	}
	unordered_set<Connection*> ownedEdges;
	for (const NavGraph* graph : { &map.vehicleNavGraph, &map.pedestrianNavGraph }) {
		for (auto& [id, edges] : *graph) {
			for (auto& [toId, edge] : edges) ownedEdges.insert(edge);
		}
	}

	int discarded = static_cast<int>(looseZones.size() + looseBuildings.size());
	for (Door* door : t.doors) if (!ownedDoors.count(door)) { delete door; discarded++; }
	for (Road* road : t.roads) if (!ownedRoads.count(road)) { delete road; discarded++; }
	for (Connection* edge : t.edges) if (!ownedEdges.count(edge)) { delete edge; discarded++; }
	for (Zone* zone : looseZones) delete zone;
	for (Building* building : looseBuildings) delete building;
	// 门在创建时就进了这几张索引表，删掉的门不能留在里面(随后~Map不读它们，这里只是不留悬空指针)。
	map.allDoors.clear();
	map.doorsById.clear();
	map.doorsByInteractName.clear();
	map.elevatorCabinsByName.clear();
	map.elevatorFrontsByName.clear();
	if (discarded > 0) debugf(DebugLevel::Log, "MapSaveCodec: discarded %d unattached object(s) of the failed load.\n", discarded);
}

Map* MapSaveCodec::Load(const SaveArchive& archive, string& error) {
	const SaveSection* terrain = archive.Find(SAVE_SECTION_MAP_TERRAIN);
	const SaveSection* roadnet = archive.Find(SAVE_SECTION_MAP_ROADNET);
	const SaveSection* structures = archive.Find(SAVE_SECTION_MAP_STRUCTURES);
	const SaveSection* vegetation = archive.Find(SAVE_SECTION_MAP_VEGETATION);
	const SaveSection* lamps = archive.Find(SAVE_SECTION_MAP_LAMPS);
	if (!terrain || !roadnet || !structures || !vegetation || !lamps) {
		error = "the save has no map data";
		return nullptr;
	}

	gMaxLoadedNodeId = -1;
	try {
		ByteReader terrainReader(terrain->data);
		int width = terrainReader.I32();
		int height = terrainReader.I32();
		if (terrainReader.Failed() || width <= 0 || height <= 0 || static_cast<int64_t>(width) * height > (1LL << 28)) {
			error = "invalid map size";
			return nullptr;
		}
		// 失败路径(返回false或抛异常)由guard先补删没挂上的对象、再析构整张Map；成功才release。
		LoadTables tables;
		struct PartialMapGuard {
			unique_ptr<Map> map;
			LoadTables& tables;
			~PartialMapGuard() { if (map) MapSaveCodec::DiscardUnowned(*map, tables); }
		} guard{ unique_ptr<Map>(new Map(width, height)), tables };
		Map* map = guard.map.get();
		ByteReader terrainBody(terrain->data);
		if (!ReadTerrain(*map, terrainBody, error)) return nullptr;

		ByteReader roadnetReader(roadnet->data);
		if (!ReadRoadnet(*map, tables, roadnetReader, error)) return nullptr;
		ByteReader structuresReader(structures->data);
		if (!ReadStructures(*map, tables, structuresReader, error)) return nullptr;
		ByteReader vegetationReader(vegetation->data);
		if (!ReadVegetation(*map, vegetationReader, error)) return nullptr;
		ByteReader lampsReader(lamps->data);
		if (!ReadLamps(*map, lampsReader, error)) return nullptr;

		lastReport = FormatReport("loaded", static_cast<int>(tables.roads.size()), static_cast<int>(tables.lots.size()),
			static_cast<int>(tables.edges.size()), static_cast<int>(tables.zones.size()), static_cast<int>(tables.buildings.size()),
			static_cast<int>(tables.doors.size()), static_cast<int>(map->vegetation.trees.size()), tables.unresolved);
		debugf(DebugLevel::Log, "%s.\n", lastReport.c_str());
		return guard.map.release();
	}
	catch (...) {
		error = "map load failed: " + DescribeCurrentException().ToLine();
		return nullptr;
	}
}


// 地图类请求，见implement.md。





namespace {
	// GET zone list {type} -> {addresses}：这个mod类型的全部园区地址(可能为空，顺序不保证)。
	RequestStatus GetZoneList(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		JsonValue addresses(DATA_ARRAY);
		for (const auto& [name, zone] : context.map->GetZones()) {
			if (zone && zone->GetType() == type) addresses.append(JsonValue(zone->GetAddress()));
		}
		response["addresses"] = addresses;
		return RequestStatus::Ok;
	}

	// GET building list {type} -> {addresses}
	RequestStatus GetBuildingList(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		JsonValue addresses(DATA_ARRAY);
		for (const auto& [name, building] : context.map->GetBuildings()) {
			if (building && building->GetType() == type) addresses.append(JsonValue(building->GetAddress()));
		}
		response["addresses"] = addresses;
		return RequestStatus::Ok;
	}

	// GET room list {type} -> {addresses}
	RequestStatus GetRoomList(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		JsonValue addresses(DATA_ARRAY);
		for (const auto& [name, building] : context.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (room && room->GetType() == type) addresses.append(JsonValue(room->GetAddress()));
			}
		}
		response["addresses"] = addresses;
		return RequestStatus::Ok;
	}

	// GET random room {type} -> {address}：从这个类型的房间里随机挑一间。先按地址排序再用当前随机流抽(底层容器无序，
	// 不排序同种子结果就不可复现)。党派mod选会议室用，见polit/polit.md。
	RequestStatus GetRandomRoom(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		vector<string> addresses;
		for (const auto& [name, building] : context.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (room && room->GetType() == type) addresses.push_back(room->GetAddress());
			}
		}
		if (addresses.empty()) return Fail(response, RequestStatus::NotFound, "no room of type: " + type);
		sort(addresses.begin(), addresses.end());
		response["address"] = addresses[static_cast<size_t>(GetRandom(static_cast<int>(addresses.size())))];
		return RequestStatus::Ok;
	}

	// 去重排序后写进response["types"]。
	void WriteTypes(vector<string> types, JsonValue& response) {
		sort(types.begin(), types.end());
		types.erase(unique(types.begin(), types.end()), types.end());
		JsonValue array(DATA_ARRAY);
		for (const string& type : types) array.append(JsonValue(type));
		response["types"] = array;
	}

	// GET zone types -> {types}：地图上现有园区的类型(mod id)，去重排序。手机导航app的类型下拉用。
	RequestStatus GetZoneTypes(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		vector<string> types;
		for (const auto& [name, zone] : context.map->GetZones()) if (zone) types.push_back(zone->GetType());
		WriteTypes(move(types), response);
		return RequestStatus::Ok;
	}

	// GET building types -> {types}
	RequestStatus GetBuildingTypes(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		vector<string> types;
		for (const auto& [name, building] : context.map->GetBuildings()) if (building) types.push_back(building->GetType());
		WriteTypes(move(types), response);
		return RequestStatus::Ok;
	}

	// GET room types -> {types}
	RequestStatus GetRoomTypes(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		vector<string> types;
		for (const auto& [name, building] : context.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) if (room) types.push_back(room->GetType());
		}
		WriteTypes(move(types), response);
		return RequestStatus::Ok;
	}
}

void RegisterMapRequests(RequestRoutes& routes) {
	routes.Get("zone types", &GetZoneTypes);
	routes.Get("building types", &GetBuildingTypes);
	routes.Get("room types", &GetRoomTypes);
	routes.Get("zone list", &GetZoneList);
	routes.Get("building list", &GetBuildingList);
	routes.Get("room list", &GetRoomList);
	routes.Get("random room", &GetRandomRoom);
}
