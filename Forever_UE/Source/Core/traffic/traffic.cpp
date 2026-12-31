#include "traffic.h"

#include "common/random.h"
#include "common/utility.h"
#include "map/geometry.h"
#include "story/change.h"

#include "common/registry.h"
#include "map/map.h"
#include "map/building.h"
#include "map/room.h"
#include "story/script.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "society/society.h"
#include "society/organization.h"
#include "society/job.h"
#include "map/component.h"
#include "player/asset.h"

#include <algorithm>
#include <memory>
#include <cmath>
#include <map>
#include <set>
#include <unordered_map>
#include "common/error.h"
#include "common/save.h"

using namespace std;

namespace {
	constexpr int kAdultAge = 18;

	// 在这些房间里挑一个空闲且接受category的车位(随机)，没有返回false。
	bool PickFreeSlot(const vector<Room*>& rooms, const string& category, Room*& outRoom, int& outIndex) {
		// BeginCommute/任务分配由UE层在运行时直接调用，没有外层作用域，这里自己包上(嵌套同一个域的流是安全的)。
		CORE_RANDOM_SCOPE("core.traffic");
		vector<pair<Room*, int>> candidates;
		for (Room* room : rooms) {
			if (!room) continue;
			const vector<ParkingSlot*>& slots = room->GetParkingSlots();
			for (size_t i = 0; i < slots.size(); i++) {
				if (slots[i]->IsFree() && slots[i]->navigationNode && slots[i]->Accepts(category)) candidates.emplace_back(room, static_cast<int>(i));
			}
		}
		if (candidates.empty()) return false;
		const auto& picked = candidates[GetRandom(static_cast<int>(candidates.size()))];
		outRoom = picked.first;
		outIndex = picked.second;
		return true;
	}

	struct RoadStationCollector {
		vector<RoadStationRequest> requests;
	};

	void CollectRoadStationRequest(void* context, const RoadStationRequest& request) {
		static_cast<RoadStationCollector*>(context)->requests.push_back(request);
	}
}

Traffic::Traffic() :
	vehicleFactory(Registry::Get().GetVehicleFactory()),
	stationFactory(Registry::Get().GetStationFactory()),
	routeFactory(Registry::Get().GetRouteFactory()),
	scriptFactory(Registry::Get().GetScriptFactory()) {
}

Traffic::CommuteTrip* Traffic::BeginCommute(Citizen* citizen, Room* finalDest) {
	if (!citizen || !finalDest || !citizen->IsActive() || trips.count(citizen)) return nullptr;
	Room* current = citizen->GetCurrentRoom();
	if (!current) return nullptr;
	Building* currentBuilding = current->GetParentBuilding();
	Building* destBuilding = finalDest->GetParentBuilding();
	if (!currentBuilding || !destBuilding) return nullptr;
	if (currentBuilding == destBuilding) { commuteStats.walkSameBuilding++; return nullptr; } // 同楼直接走

	bool hasCar = false, carHere = false;
	for (Asset* asset : citizen->GetAssets()) {
		VehicleAsset* vehicleAsset = dynamic_cast<VehicleAsset*>(asset);
		if (!vehicleAsset) continue;
		Vehicle* vehicle = vehicleAsset->GetVehicle();
		if (!vehicle) continue;
		hasCar = true;
		if (vehicle->GetParkState() != Vehicle::ParkState::Parked || vehicle->IsDriving()) continue;
		if (vehicle->GetRoute() || vehicle->GetReservedRoom()) continue;
		Room* parkOrigin = vehicle->GetRoom();
		if (!parkOrigin || parkOrigin->GetParentBuilding() != currentBuilding || !parkOrigin->GetNavigationNode()) continue;
		carHere = true;

		Room* parkDest = nullptr;
		int destSlot = -1;
		if (!PickFreeSlot(destBuilding->GetRooms(), vehicle->GetCategory(), parkDest, destSlot)) continue;
		if (!vehicle->ReserveSlot(parkDest, destSlot)) continue;

		CommuteTrip& trip = trips[citizen];
		trip.citizen = citizen;
		trip.vehicle = vehicle;
		trip.finalDest = finalDest;
		trip.parkOrigin = parkOrigin;
		trip.parkDest = parkDest;
		trip.destSlot = destSlot;
		trip.phase = CommutePhase::WalkToCar;
		commuteStats.started++;
		return &trip;
	}
	if (!hasCar) commuteStats.walkNoCar++;
	else if (!carHere) commuteStats.walkCarElsewhere++;
	else commuteStats.walkNoSlot++;
	return nullptr;
}

vector<string> Traffic::CommuteReport(const Populace& populace) const {
	int currentYear = populace.GetCurrentYear();
	auto hasCar = [](const Citizen* citizen) {
		for (Asset* asset : citizen->GetAssets()) {
			if (dynamic_cast<VehicleAsset*>(asset)) return true;
		}
		return false;
	};
	int adults = 0, adultsWithCar = 0;
	map<string, pair<int, int>> byJob; // 职位类型->{人数, 有车人数}，空串=无业
	for (Citizen* citizen : populace.GetCitizens()) {
		if (!citizen || !citizen->IsActive() || citizen->GetAge(currentYear) < kAdultAge) continue;
		bool car = hasCar(citizen);
		adults++;
		if (car) adultsWithCar++;
		string jobType = citizen->GetJob() ? citizen->GetJob()->GetType() : string();
		byJob[jobType].first++;
		if (car) byJob[jobType].second++;
	}
	vector<string> lines;
	lines.push_back("Commute census: adults=" + to_string(adults) + ", withCar=" + to_string(adultsWithCar));
	for (const auto& [type, counts] : byJob) {
		lines.push_back("Commute census: job " + (type.empty() ? string("(none)") : type) + ": people=" + to_string(counts.first) + ", withCar=" + to_string(counts.second));
	}
	lines.push_back("Commute census: drive pathfinding total=" + to_string(commuteStats.started) + ", arrived=" + to_string(commuteStats.arrived) + ", failed=" + to_string(commuteStats.failed) +
		", inProgress=" + to_string((int)trips.size()) + " | walked: sameBuilding=" + to_string(commuteStats.walkSameBuilding) + " noCar=" + to_string(commuteStats.walkNoCar) +
		" carElsewhere=" + to_string(commuteStats.walkCarElsewhere) + " noSlot=" + to_string(commuteStats.walkNoSlot));
	return lines;
}

Traffic::CommuteTrip* Traffic::FindTrip(const Citizen* citizen) {
	auto it = trips.find(citizen);
	return it != trips.end() ? &it->second : nullptr;
}

Traffic::CommuteTrip* Traffic::FindTripByVehicle(const Vehicle* vehicle) {
	for (auto& [citizen, trip] : trips) {
		if (trip.vehicle == vehicle) return &trip;
	}
	return nullptr;
}

void Traffic::EndTrip(const Citizen* citizen) { trips.erase(citizen); }

void Traffic::CancelTrip(const Citizen* citizen) {
	auto it = trips.find(citizen);
	if (it == trips.end()) return;
	// 车还没出发(WalkToCar)才需要释放预订；Driving阶段的预订随车的导航结果处理。
	if (it->second.phase == CommutePhase::WalkToCar && it->second.vehicle) it->second.vehicle->ClearReservation();
	trips.erase(it);
}

namespace {
	void WriteTaskVariable(Citizen* worker, const string& task) {
		if (!worker || !worker->GetJob() || !worker->GetJob()->GetScript()) return;
		worker->GetJob()->GetScript()->SetValue("task", ValueType(task));
	}
}

Traffic::TaskTrip* Traffic::BeginTask(Organization* organization, const string& task, Room* destRoom, const vector<string>& categories,
	const string& workerName, const function<bool(const Citizen*)>& workerAvailable, string* failReason) {
	auto fail = [&](const char* reason) -> TaskTrip* {
		if (failReason) *failReason = reason;
		return nullptr;
	};
	if (!organization || !destRoom) return fail("no_worker");
	Building* destBuilding = destRoom->GetParentBuilding();
	if (!destBuilding) return fail("no_worker");

	// 失败原因取"走得最远"的那个：找到了员工但没有车/没有车位，比没有员工更具体。
	enum Reason { NoWorker = 0, AlreadyThere, NoVehicle, NoSlot };
	Reason reason = NoWorker;
	auto note = [&](Reason r) { if (r > reason) reason = r; };

	for (Job* job : organization->GetJobs()) {
		if (!job || !job->IsOpen() || !job->GetPosition()) continue;
		Citizen* worker = job->GetOccupant();
		if (!worker || !worker->IsActive()) continue;
		if (!workerName.empty() && worker->GetName() != workerName) continue;
		// 指定了员工就不要求他在工位(返程任务时他在目的地)；自动挑员工只挑工位上闲着的。
		Room* originRoom = worker->GetCurrentRoom();
		if (!originRoom || worker->IsWalking() || trips.count(worker) || FindTaskByWorker(worker)) continue;
		if (workerName.empty() && originRoom != job->GetPosition()) continue;
		if (workerAvailable && !workerAvailable(worker)) continue;
		Building* originBuilding = originRoom->GetParentBuilding();

		// 把交通方式按顺序试一遍，第一个可行的就用。
		for (const string& category : categories) {
			if (category.empty()) {
				// 走路：目的房间就是员工现在的房间就没必要走。
				if (destRoom == originRoom) { note(AlreadyThere); continue; }
				taskTrips.emplace_back();
				TaskTrip& trip = taskTrips.back();
				trip.task = task;
				trip.worker = worker;
				trip.destRoom = destRoom;
				trip.originRoom = originRoom;
				trip.phase = TaskPhase::WalkOut;
				WriteTaskVariable(worker, task);
				return &trip;
			}

			// 开车：同一栋建筑里不开车；员工所在建筑的停车位里要有组织名下停着的这类车。
			if (!originBuilding || originBuilding == destBuilding) { note(AlreadyThere); continue; }
			bool foundVehicle = false, foundSlot = true;
			for (Asset* asset : organization->GetAssets()) {
				VehicleAsset* vehicleAsset = dynamic_cast<VehicleAsset*>(asset);
				Vehicle* vehicle = vehicleAsset ? vehicleAsset->GetVehicle() : nullptr;
				if (!vehicle || vehicle->GetCategory() != category) continue;
				if (vehicle->GetParkState() != Vehicle::ParkState::Parked || vehicle->IsDriving()) continue;
				if (vehicle->GetRoute() || vehicle->GetReservedRoom() || FindTaskByVehicle(vehicle)) continue;
				Room* parkOrigin = vehicle->GetRoom();
				if (!parkOrigin || parkOrigin->GetParentBuilding() != originBuilding || !parkOrigin->GetNavigationNode()) continue;
				foundVehicle = true;

				Room* parkDest = nullptr;
				int destSlot = -1;
				if (!PickFreeSlot(destBuilding->GetRooms(), category, parkDest, destSlot)) { foundSlot = false; break; } // 目的地没车位：别的车也一样
				if (!vehicle->ReserveSlot(parkDest, destSlot)) continue;

				taskTrips.emplace_back();
				TaskTrip& trip = taskTrips.back();
				trip.task = task;
				trip.worker = worker;
				trip.vehicle = vehicle;
				trip.parkOrigin = parkOrigin;
				trip.parkDest = parkDest;
				trip.destSlot = destSlot;
				trip.destRoom = destRoom;
				trip.originRoom = originRoom;
				trip.phase = TaskPhase::WalkToVehicle;
				WriteTaskVariable(worker, task);
				return &trip;
			}
			note(foundVehicle ? (foundSlot ? NoVehicle : NoSlot) : NoVehicle);
		}
	}
	static const char* const kReasons[] = { "no_worker", "already_there", "no_vehicle", "no_slot" };
	return fail(kReasons[reason]);
}

Traffic::TaskTrip* Traffic::FindTaskByVehicle(const Vehicle* vehicle) {
	if (!vehicle) return nullptr;
	for (TaskTrip& trip : taskTrips) {
		if (trip.vehicle == vehicle) return &trip;
	}
	return nullptr;
}

Traffic::TaskTrip* Traffic::FindTaskByWorker(const Citizen* worker) {
	if (!worker) return nullptr;
	for (TaskTrip& trip : taskTrips) {
		if (trip.worker == worker) return &trip;
	}
	return nullptr;
}

void Traffic::EndTask(TaskTrip* trip) {
	if (!trip) return;
	WriteTaskVariable(trip->worker, string());
	for (auto it = taskTrips.begin(); it != taskTrips.end(); ++it) {
		if (&*it == trip) { taskTrips.erase(it); return; }
	}
}

void Traffic::CancelTask(TaskTrip* trip) {
	if (!trip) return;
	if (trip->phase != TaskPhase::WalkOut && trip->vehicle) trip->vehicle->ClearReservation();
	EndTask(trip);
}

void Traffic::ResolveVehicleAssets(const Populace& populace, const Society& society) {
	const vector<Citizen*>& citizens = populace.GetCitizens();
	const vector<Organization*>& organizations = society.GetOrganizations();
	for (const PendingVehicleAsset& pending : pendingVehicleAssets) {
		auto it = vehicles.find(pending.vehicleName);
		if (it == vehicles.end()) continue;
		Citizen* ownerCitizen = nullptr;
		Organization* ownerOrganization = nullptr;
		if (pending.ownerKind == 0 && pending.ownerIndex >= 0 && pending.ownerIndex < static_cast<int>(citizens.size())) {
			ownerCitizen = citizens[pending.ownerIndex];
		} else if (pending.ownerKind == 1 && pending.ownerIndex >= 0 && pending.ownerIndex < static_cast<int>(organizations.size())) {
			ownerOrganization = organizations[pending.ownerIndex];
		}
		if (!ownerCitizen && !ownerOrganization) continue;
		VehicleAsset* asset = new VehicleAsset(it->second, ownerCitizen, ownerOrganization);
		vehicleAssets.push_back(asset);
		if (ownerCitizen) ownerCitizen->AddAsset(asset);
		if (ownerOrganization) ownerOrganization->AddAsset(asset);
	}
	pendingVehicleAssets.clear();

	// 通勤行程：市民下标到这里才能解析。找不到市民/车的行程丢弃(并释放车上的预订)。
	for (const PendingTrip& pending : pendingTrips) {
		auto vehicleIt = vehicles.find(pending.vehicleName);
		Citizen* citizen = (pending.citizenIndex >= 0 && pending.citizenIndex < static_cast<int>(citizens.size())) ? citizens[pending.citizenIndex] : nullptr;
		if (!citizen || vehicleIt == vehicles.end()) {
			if (vehicleIt != vehicles.end()) vehicleIt->second->ClearReservation();
			continue;
		}
		CommuteTrip& trip = trips[citizen];
		trip.citizen = citizen;
		trip.vehicle = vehicleIt->second;
		trip.finalDest = pending.finalDest;
		trip.parkOrigin = pending.parkOrigin;
		trip.parkDest = pending.parkDest;
		trip.destSlot = pending.destSlot;
		trip.phase = pending.phase == 1 ? CommutePhase::Driving : CommutePhase::WalkToCar;
	}
	pendingTrips.clear();

	// 组织任务行程：车必须在，员工可以没了(车仍要开到站)；走路任务没员工就丢弃。
	for (const PendingTask& pending : pendingTasks) {
		auto vehicleIt = pending.vehicleName.empty() ? vehicles.end() : vehicles.find(pending.vehicleName);
		Citizen* worker = (pending.workerIndex >= 0 && pending.workerIndex < static_cast<int>(citizens.size())) ? citizens[pending.workerIndex] : nullptr;
		if (pending.vehicleName.empty() ? !worker : vehicleIt == vehicles.end()) {
			if (vehicleIt != vehicles.end()) vehicleIt->second->ClearReservation();
			continue;
		}
		taskTrips.emplace_back();
		TaskTrip& trip = taskTrips.back();
		trip.task = pending.task;
		trip.worker = worker;
		trip.vehicle = vehicleIt != vehicles.end() ? vehicleIt->second : nullptr;
		trip.parkOrigin = pending.parkOrigin;
		trip.parkDest = pending.parkDest;
		trip.destSlot = pending.destSlot;
		trip.destRoom = pending.destRoom;
		trip.originRoom = pending.originRoom;
		trip.phase = static_cast<TaskPhase>(pending.phase);
	}
	pendingTasks.clear();
}

Traffic::~Traffic() {
	for (VehicleAsset* asset : vehicleAssets) delete asset;
	for (auto& [name, route] : routes) delete route;
	for (auto& [name, station] : stations) delete station;
	for (auto& [name, vehicle] : vehicles) delete vehicle;
}

void Traffic::Init(Map* map) {
	if (!map) return;
	pendingVehicleRemovalNames.clear();

	InitStations(map);
	InitRoadsideStations(map);
	InitRoutes(map);
	InitStockedVehicles(map);
	AttachRailVehicles();
	InitTransitVehicles();
}

void Traffic::AttachRailVehicles() {
	int attached = 0;
	// 按名字排序，结果和unordered_map的遍历顺序无关。
	vector<Vehicle*> parked;
	for (auto& [name, vehicle] : vehicles) {
		if (vehicle && !vehicle->GetRoute() && vehicle->GetParkState() == Vehicle::ParkState::Parked) parked.push_back(vehicle);
	}
	sort(parked.begin(), parked.end(), [](const Vehicle* a, const Vehicle* b) { return a->GetName() < b->GetName(); });
	for (Vehicle* vehicle : parked) {
		for (auto& [name, route] : routes) {
			if (route->TryAttachRailVehicle(vehicle)) { attached++; break; }
		}
	}
	debugf(DebugLevel::Log, "Traffic::AttachRailVehicles: %d rail vehicle(s).\n", attached);
}

void Traffic::InitStations(Map* map) {
	int createdCount = 0;
	for (auto& [buildingName, building] : map->GetBuildings()) {
		if (!building) continue;
		const string& stationModId = building->GetStationMod();
		if (stationModId.empty()) continue;

		string name = "Station" + to_string(stationCounter++);
		Station* station = new Station(&stationFactory, stationModId, name, building);
		if (!station->IsValid()) {
			delete station;
			continue;
		}
		station->SetDisplayName(map->GetPresetNameOfBuilding(building)); // 编辑器里给这个车站(预设)起的名字，没起就是空

		stations.insert_or_assign(name, station);
		createdCount++;
	}

	debugf(DebugLevel::Log, "Traffic::InitStations: created %d station(s).\n", createdCount);
}

void Traffic::InitRoadsideStations(Map* map) {
	vector<string> ids = stationFactory.GetRegisteredIds();
	int createdCount = 0;

	// 编辑器"路网路线"画的手动公交站：站数据里的station字段指定由哪个station mod摆放。
	// 某个mod只要在数据里有自己的站，并且登记了手动摆放函数，就改走手动(跳过它的自动AssignRoads)；
	// 数据里指向未知/没登记手动函数的mod的站直接忽略并告警，该mod仍走自动。
	const TransitData& transit = map->GetTransit();
	set<string> manualModIds;
	for (const TransitData::RoadLine& line : transit.roadLines) {
		for (const TransitData::RoadStop& stop : line.stops) {
			if (stationFactory.HasManualAssign(stop.station)) manualModIds.insert(stop.station);
			else debugf(DebugLevel::Warning, "Traffic::InitRoadsideStations: bus stop references station '%s' that supports no manual placement, ignored.\n", stop.station.c_str());
		}
	}

	// 马上要把这些Core持有的Road交给station mod的赋值函数；先由Core把弧长缓存建好，
	// 避免mod第一次取点时在mod自己的堆上分配到之后由Core释放的缓存。
	for (Road* road : map->GetRoads()) if (road) road->WarmArcLengthCache();

	for (const string& modId : ids) {
		// 先探测这个mod类型想贴哪些路——AssignRoads()是static方法(见station_mod.h
		// StationMod::AssignRoads的说明)，不需要创建/销毁任何StationMod实例，直接转发
		// 到注册时提供的函数指针，和BuildingFactory::Assign同一个模式。
		RoadStationCollector collector;
		if (manualModIds.count(modId)) {
			stationFactory.AssignManualRoads(modId, map->GetRoads(), transit, &CollectRoadStationRequest, &collector);
		}
		else {
			stationFactory.AssignRoads(modId, map->GetRoads(), &CollectRoadStationRequest, &collector);
		}

		for (const RoadStationRequest& request : collector.requests) {
			if (!request.road) continue;

			Node centerPoint = request.road->GetPoint(request.t);
			float dx, dy, dz;
			request.road->GetTangent(request.t, dx, dy, dz);
			float len = sqrtf(dx * dx + dy * dy);
			if (len < 1e-6f) len = 1.f;
			dx /= len; dy /= len;

			// rightSide对应side0；+Y=南，右手边是(-tdy,tdx)，和直觉相反(见Map::ComputeLaneAnchorPosition)。
			// 站点坐标必须取GetLaneSegmentAt的真实车道坐标，见station.md；查不到车道(单行道只有一侧)放弃该请求。
			float travelDirX = request.rightSide ? dx : -dx;
			float travelDirY = request.rightSide ? dy : -dy;

			Map::LaneSegment segment;
			if (!map->GetLaneSegmentAt(request.road, centerPoint.GetX(), centerPoint.GetY(), travelDirX, travelDirY, segment)) {
				continue;
			}

			float headingDegrees = atan2f(travelDirY, travelDirX) * (180.f / 3.14159265358979323846f);

			string name = request.name.empty() ? "Station" + to_string(stationCounter++) : request.name;
			if (stations.count(name)) {
				// insert_or_assign会静默覆盖并泄漏旧Station；重名一律丢弃新站(后到的不算)。
				debugf(DebugLevel::Warning, "Traffic::InitRoadsideStations: duplicate station name '%s', discarded.\n", name.c_str());
				continue;
			}
			Station* station = new Station(&stationFactory, modId, name,
				segment.worldX, segment.worldY, segment.worldZ, headingDegrees, request.road);
			if (!station->IsValid()) {
				delete station;
				continue;
			}
			station->SetDisplayName(request.display);

			stations.insert_or_assign(name, station);
			createdCount++;
			// 站牌立在行驶方向右侧的人行道上：那里已经种好的树、放好的灯清掉。
			map->ClearRoadside(request.road, request.t, request.rightSide ? 0 : 1);
		}
	}

	debugf(DebugLevel::Log, "Traffic::InitRoadsideStations: created %d roadside station(s).\n", createdCount);
}

void Traffic::InitRoutes(Map* map) {
	vector<Station*> allStations;
	for (auto& [name, station] : stations) allStations.push_back(station);

	vector<string> routeIds = routeFactory.GetRegisteredIds();

	// 编辑器手工线路(独立线路/线路环/路网路线)的route id指向没注册/没启用的route mod时没人消费这些数据：
	// 线路没有"随机"可退化(站点是编辑器手摆的)，只能丢弃，这里统一告警一次，方便发现id写错。
	{
		const TransitData& transit = map->GetTransit();
		set<string> missing;
		auto check = [&](const string& route) {
			if (!route.empty() && find(routeIds.begin(), routeIds.end(), route) == routeIds.end()) missing.insert(route);
		};
		for (const auto& conn : transit.conns) check(conn.route);
		for (const auto& loop : transit.loops) check(loop.route);
		for (const auto& line : transit.roadLines) check(line.route);
		for (const string& route : missing)
			debugf(DebugLevel::Warning, "Traffic::InitRoutes: editor transit data references route '%s' which is not enabled/registered, those lines are ignored.\n", route.c_str());
	}

	for (const string& modId : routeIds) {
		string name = "Route_" + modId;
		Route* route = new Route(&routeFactory, modId, name);
		if (!route->IsValid()) {
			delete route;
			continue;
		}

		route->Build(map, allStations);
		// 什么都没排出来的线路(没有线、也没有轨道)不留：留着只是一个空壳，各处遍历线路表时还得绕开它。
		// 不看是哪个mod——占位mod、找不到站点的mod、排线失败的mod都一样。
		if (route->GetLines().empty() && route->GetTrackPaths().empty()) {
			debugf(DebugLevel::Log, "Traffic::InitRoutes: route mod %s laid out nothing, no route is created for it.\n", modId.c_str());
			delete route;
			continue;
		}
		// 桥墩要避开路网和先建好的route轨道，所以Build之后、按已建好的route表选位。
		vector<const Route*> built;
		for (auto& [builtName, builtRoute] : routes) built.push_back(builtRoute);
		route->PlacePiers(map, built);

		debugf(DebugLevel::Log, "Traffic::InitRoutes: route %s built %d line(s).\n", name.c_str(), static_cast<int>(route->GetLines().size()));

		routes.insert_or_assign(name, route);
	}
}

void Traffic::InitStockedVehicles(Map* map) {
	CORE_RANDOM_SCOPE("core.traffic");
	// 没有"主人"、开局就该停在车位上的载具：建筑mod把车位声明成stocked(ParkingSlotSpec::stocked)，开局每个这样的车位停一辆(不挂资产)。
	// 种类和车型都由车位自己的categories+VehicleFactory决定，这里不认识具体种类；普通停车位的车由脚本的grant_vehicle按人分配(GrantVehicle)。
	int parkedCount = 0;
	for (auto& [buildingName, building] : map->GetBuildings()) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) {
			if (!room) continue;
			const vector<ParkingSlot*>& slots = room->GetParkingSlots();
			for (size_t slotIndex = 0; slotIndex < slots.size(); slotIndex++) {
				const ParkingSlot* slot = slots[slotIndex];
				if (!slot->stocked || !slot->IsFree() || slot->categories.empty()) continue;
				// 先随机一个种类，再在该种类已启用的车型里随机；该种类没有已启用车型就空着。
				const string& category = slot->categories[GetRandom(static_cast<int>(slot->categories.size()))];
				const vector<string> ids = vehicleFactory.GetIdsByCategory(category);
				if (ids.empty()) continue;
				string modId = ids[GetRandom(static_cast<int>(ids.size()))];
				string name = "Vehicle" + to_string(vehicleCounter++);
				Vehicle* vehicle = CreateVehicle(modId, name);
				if (!vehicle) continue;
				vehicle->BindSlot(room, static_cast<int>(slotIndex));
				parkedCount++;
			}
		}
	}
	debugf(DebugLevel::Log, "Traffic::InitStockedVehicles: %d vehicle(s).\n", parkedCount);
}

VehicleAsset* Traffic::CreateOwnedVehicle(const string& category, Room* room, int slotIndex,
	Citizen* ownerCitizen, Organization* ownerOrganization) {
	CORE_RANDOM_SCOPE("core.traffic");
	const vector<string> ids = vehicleFactory.GetIdsByCategory(category);
	if (ids.empty()) return nullptr; // 这个种类没有任何已启用车型
	string modId = ids[GetRandom(static_cast<int>(ids.size()))];
	string name = "Vehicle" + to_string(vehicleCounter++);
	Vehicle* vehicle = CreateVehicle(modId, name);
	if (!vehicle) return nullptr;
	vehicle->BindSlot(room, slotIndex);

	VehicleAsset* asset = new VehicleAsset(vehicle, ownerCitizen, ownerOrganization);
	vehicleAssets.push_back(asset);
	if (ownerCitizen) ownerCitizen->AddAsset(asset);
	if (ownerOrganization) ownerOrganization->AddAsset(asset);
	return asset;
}

VehicleAsset* Traffic::GrantVehicle(const string& category, Citizen* citizen, Organization* organization) {
	if (category.empty() || (!citizen && !organization)) return nullptr;
	// 候选建筑：市民=家所在的建筑；组织=它所有组合的房间所在的建筑(按遇到的顺序去重)。建筑里任何带车位的房间都算，不看房间类型。
	vector<Building*> buildings;
	if (citizen) {
		if (citizen->IsActive() && citizen->GetBuilding()) buildings.push_back(citizen->GetBuilding());
	}
	else {
		for (Component* component : organization->GetComponents()) {
			if (!component) continue;
			for (Room* room : component->GetRooms()) {
				Building* building = room ? room->GetParentBuilding() : nullptr;
				if (building && find(buildings.begin(), buildings.end(), building) == buildings.end()) buildings.push_back(building);
			}
		}
	}
	vector<Room*> rooms;
	for (Building* building : buildings) {
		for (Room* room : building->GetRooms()) {
			if (room && !room->GetParkingSlots().empty()) rooms.push_back(room);
		}
	}
	Room* room = nullptr;
	int slotIndex = -1;
	if (!PickFreeSlot(rooms, category, room, slotIndex)) return nullptr;
	return CreateOwnedVehicle(category, room, slotIndex, citizen, organization);
}

VehicleAsset* Traffic::ApplyGrantVehicle(const GrantVehicleChange& change, const ScriptContext& context) {
	// 主人就是发出这条Change的脚本的主人：市民的Scheduler脚本或组织脚本，别的脚本发的不认。
	const Script* script = dynamic_cast<const Script*>(context.self);
	Citizen* citizen = nullptr;
	Organization* organization = nullptr;
	if (script && script->GetOwner()) {
		if (script->GetOwnerKind() == ScriptOwnerKind::Citizen) citizen = static_cast<Citizen*>(script->GetOwner());
		else if (script->GetOwnerKind() == ScriptOwnerKind::Organization) organization = static_cast<Organization*>(script->GetOwner());
	}
	if (!citizen && !organization) {
		THROW_EXCEPTION(DataException, "grant_vehicle can only be issued by a citizen (scheduler) or organization script.\n");
	}
	return GrantVehicle(ToString(EvaluateExpression(change.GetCategory(), context)), citizen, organization);
}

void Traffic::InitTransitVehicles() {
	// routes是unordered_map，先按线路名排序再遍历，车辆编号(Transit<N>)才与哈希顺序无关。
	vector<string> routeNames;
	routeNames.reserve(routes.size());
	for (const auto& [routeName, route] : routes) routeNames.push_back(routeName);
	sort(routeNames.begin(), routeNames.end());
	for (const string& routeName : routeNames) {
		Route* route = routes.at(routeName);
		const vector<Route::RouteLine>& lines = route->GetLines();
		for (size_t lineIdx = 0; lineIdx < lines.size(); lineIdx++) {
			for (int k = 0; k < route->GetLineVehicleCount(lineIdx); k++) {
				string name = "Transit" + to_string(vehicleCounter++);
				Vehicle* vehicle = CreateVehicle(route->GetVehicleType(), name);
				if (!vehicle) continue;

				vehicle->SetRouteBinding(route, static_cast<int>(lineIdx));
				route->AddVehicleToLine(lineIdx, vehicle);
			}
		}
	}
}

Vehicle* Traffic::CreateVehicle(const string& modId, const string& name) {
	auto it = vehicles.find(name);
	if (it != vehicles.end()) {
		DetachVehicle(it->second);
		delete it->second;
		vehicles.erase(it);
	}

	Vehicle* vehicle = new Vehicle(&vehicleFactory, &scriptFactory, modId, name);
	if (!vehicle->IsValid()) {
		if (warnedUnavailableVehicleMods.insert(modId).second) {
			debugf(DebugLevel::Warning, "Vehicle mod %s is not available (no loaded dll provides it or it is not enabled in the config): vehicle %s and every other vehicle of this mod are not created.\n", modId.c_str(), name.c_str());
		}
		delete vehicle;
		return nullptr;
	}

	vehicles.insert_or_assign(name, vehicle);
	return vehicle;
}

void Traffic::DestroyVehicle(const string& name) {
	auto it = vehicles.find(name);
	if (it == vehicles.end()) return;
	DetachVehicle(it->second);
	delete it->second;
	vehicles.erase(it);
}

void Traffic::QueueVehicleRemovalForOwner(const Citizen* owner) {
	if (!owner) return;
	for (VehicleAsset* asset : vehicleAssets) {
		if (!asset || asset->GetOwnerCitizen() != owner) continue;
		Vehicle* vehicle = asset->GetVehicle();
		if (!vehicle) continue;
		const string& name = vehicle->GetName();
		if (find(pendingVehicleRemovalNames.begin(), pendingVehicleRemovalNames.end(), name) == pendingVehicleRemovalNames.end()) {
			pendingVehicleRemovalNames.push_back(name);
		}
	}
}

void Traffic::FlushPendingVehicleRemovals() {
	// DetachVehicle会同步删除VehicleAsset并从车主资产列表摘掉，所以遍历的是名字副本，不能边遍历边改。
	vector<string> names;
	names.swap(pendingVehicleRemovalNames);
	for (const string& name : names) DestroyVehicle(name);
}

void Traffic::DetachVehicle(Vehicle* vehicle) {
	// 行程里存着Vehicle*：先取消(CancelTask/CancelTrip会顺带清掉还没出发的车的预订)。
	while (TaskTrip* task = FindTaskByVehicle(vehicle)) CancelTask(task);
	for (auto it = trips.begin(); it != trips.end();) {
		if (it->second.vehicle == vehicle) it = trips.erase(it);
		else ++it;
	}
	// 挂在线路上的车(公交/火车/飞机)：线路的车辆列表和按车记的状态里也有它。
	if (Route* route = vehicle->GetRoute()) route->RemoveVehicle(vehicle);
	if (Route* railRoute = vehicle->GetRailRoute()) railRoute->RemoveRailVehicle(vehicle);
	// 车位的parkedVehicle/reservedBy指向这辆车：不让出来的话车位永远不空闲，还留着悬空指针。
	vehicle->ReleaseSlot();
	vehicle->ClearReservation();
	RemoveVehicleAsset(vehicle);
}

void Traffic::RemoveVehicleAsset(const Vehicle* vehicle) {
	for (auto it = vehicleAssets.begin(); it != vehicleAssets.end(); ++it) {
		if ((*it)->GetVehicle() != vehicle) continue;
		if ((*it)->GetOwnerCitizen()) (*it)->GetOwnerCitizen()->RemoveAsset(*it);
		if ((*it)->GetOwnerOrganization()) (*it)->GetOwnerOrganization()->RemoveAsset(*it);
		delete *it;
		vehicleAssets.erase(it);
		return;
	}
}

Vehicle* Traffic::FindVehicleByName(const string& name) const {
	auto it = vehicles.find(name);
	return it != vehicles.end() ? it->second : nullptr;
}

const unordered_map<string, Vehicle*>& Traffic::GetVehicles() const { return vehicles; }

Station* Traffic::FindStationByName(const string& name) const {
	auto it = stations.find(name);
	return it != stations.end() ? it->second : nullptr;
}

const unordered_map<string, Station*>& Traffic::GetStations() const { return stations; }

const unordered_map<string, Route*>& Traffic::GetRoutes() const { return routes; }

void Traffic::Tick(const Time& currentTime) {
	if (hasLastTickTime) {
		double delta = lastTickTime.DifferenceInSeconds(currentTime);
		if (delta > 0.0) elapsedSeconds += delta;
	}
	lastTickTime = currentTime;
	hasLastTickTime = true;

	for (auto& [name, route] : routes) {
		route->Update(elapsedSeconds);
	}
}

vector<Route::RailDispatch> Traffic::ConsumeRailDispatches() {
	vector<Route::RailDispatch> result;
	for (auto& [name, route] : routes) {
		vector<Route::RailDispatch> dispatches = route->ConsumeRailDispatches();
		result.insert(result.end(), dispatches.begin(), dispatches.end());
	}
	return result;
}

vector<Route::StopEvent> Traffic::ConsumeStopEvents() {
	vector<Route::StopEvent> result;
	for (auto& [name, route] : routes) {
		vector<Route::StopEvent> events = route->ConsumeStopEvents();
		result.insert(result.end(), events.begin(), events.end());
	}
	return result;
}

void Traffic::SilenceInitialStopEvents() {
	for (auto& [name, route] : routes) route->SilenceInitialStopEvents();
}

bool Traffic::ApplyChange(const Change* change, const ScriptContext& context) {
	switch (change->GetKind()) {
	case ChangeKind::AddOption: {
		auto* addOption = static_cast<const AddOptionChange*>(change);
		if (!addOption->GetCategory().empty() && addOption->GetCategory() != "vehicle") return false; // 指定了别的类别：不是这个域的
		Vehicle* target = FindVehicleByName(ToString(EvaluateExpression(addOption->GetName(), context)));
		if (target) target->AddOption(ToString(EvaluateExpression(addOption->GetOption(), context)));
		return true;
	}
	case ChangeKind::RemoveOption: {
		auto* removeOption = static_cast<const RemoveOptionChange*>(change);
		if (!removeOption->GetCategory().empty() && removeOption->GetCategory() != "vehicle") return false; // 指定了别的类别：不是这个域的
		Vehicle* target = FindVehicleByName(ToString(EvaluateExpression(removeOption->GetName(), context)));
		if (target) target->RemoveOption(ToString(EvaluateExpression(removeOption->GetOption(), context)));
		return true;
	}
	case ChangeKind::GrantVehicle: {
		ApplyGrantVehicle(*static_cast<const GrantVehicleChange*>(change), context);
		return true;
	}
	default:
		break;
	}
	return false;
}


using namespace std;

namespace {
	enum StationKind : uint8_t {
		STATION_BUILDING = 0, // 建在建筑里(Traffic::InitStations)
		STATION_ROADSIDE = 1, // 贴路站点(Traffic::InitRoadsideStations)
	};

	int VersionOf(const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
	}

	template <typename K, typename V>
	vector<K> SortedKeys(const unordered_map<K, V>& m) {
		vector<K> keys;
		keys.reserve(m.size());
		for (auto& [k, _] : m) keys.push_back(k);
		sort(keys.begin(), keys.end());
		return keys;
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

	void WriteSegments(const vector<TrackSegment>& segments, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(segments.size()));
		for (const TrackSegment& seg : segments) {
			w.F32(seg.x1); w.F32(seg.y1); w.F32(seg.z1);
			w.F32(seg.c1x); w.F32(seg.c1y); w.F32(seg.c1z);
			w.F32(seg.c2x); w.F32(seg.c2y); w.F32(seg.c2z);
			w.F32(seg.x2); w.F32(seg.y2); w.F32(seg.z2);
			w.Str(seg.mesh); w.F32(seg.meshUnit); w.F32(seg.meshOffset);
		}
	}
	vector<TrackSegment> ReadSegments(ByteReader& r) {
		vector<TrackSegment> segments(r.U32());
		for (TrackSegment& seg : segments) {
			seg.x1 = r.F32(); seg.y1 = r.F32(); seg.z1 = r.F32();
			seg.c1x = r.F32(); seg.c1y = r.F32(); seg.c1z = r.F32();
			seg.c2x = r.F32(); seg.c2y = r.F32(); seg.c2z = r.F32();
			seg.x2 = r.F32(); seg.y2 = r.F32(); seg.z2 = r.F32();
			seg.mesh = r.Str(); seg.meshUnit = r.F32(); seg.meshOffset = r.F32();
		}
		return segments;
	}
	void WritePorts(const vector<StationPort>& ports, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(ports.size()));
		for (const StationPort& p : ports) { w.F32(p.x); w.F32(p.y); w.F32(p.z); w.F32(p.dirX); w.F32(p.dirY); }
	}
	vector<StationPort> ReadPorts(ByteReader& r) {
		vector<StationPort> ports(r.U32());
		for (StationPort& p : ports) { p.x = r.F32(); p.y = r.F32(); p.z = r.F32(); p.dirX = r.F32(); p.dirY = r.F32(); }
		return ports;
	}
	void WriteEndpoint(const RouteEndpoint& e, ByteWriter& w) {
		w.U8(static_cast<uint8_t>(e.kind)); w.I32(e.station); w.I32(e.portIndex); w.Str(e.externName);
	}
	RouteEndpoint ReadEndpoint(ByteReader& r) {
		RouteEndpoint e;
		e.kind = static_cast<RouteEndpoint::Kind>(r.U8()); e.station = r.I32(); e.portIndex = r.I32(); e.externName = r.Str();
		return e;
	}

	// 贴路站点挂在哪条路上：按map->GetRoads()的下标(InitRoadsideStations只在这些路上建站)。
	int RoadIndex(const Map& map, const Road* road) {
		return road ? SaveRefs::IndexOf(map.GetRoads(), road) : -1;
	}
}

void TrafficSaveCodec::Save(const Traffic& traffic, const Map& map, const Populace* populace, const Society* society, SaveArchive& archive) {
	ByteWriter w;

	w.I32(traffic.vehicleCounter);
	w.I32(traffic.stationCounter);
	w.F64(traffic.elapsedSeconds);

	auto stationIds = SaveRefs::LiveIds<StationFactory, StationMod>(traffic.stationFactory);
	auto routeIds = SaveRefs::LiveIds<RouteFactory, RouteMod>(traffic.routeFactory);
	auto vehicleIds = SaveRefs::LiveIds<VehicleFactory, VehicleMod>(traffic.vehicleFactory);

	// 站点按名字排序。
	vector<string> stationNames = SortedKeys(traffic.stations);
	w.U32(static_cast<uint32_t>(stationNames.size()));
	for (const string& name : stationNames) {
		const Station* s = traffic.stations.at(name);
		uint8_t kind = s->building ? STATION_BUILDING : STATION_ROADSIDE;
		w.Str(name);
		w.U8(kind);
		w.Str(s->display);
		w.Str(SaveRefs::LookupId(stationIds, static_cast<const StationMod*>(s->mod)));
		SaveRefs::WriteModState(s->mod, w);
		w.Str(s->building ? s->building->GetName() : string());
		w.I32(RoadIndex(map, s->attachedRoad));
		WritePorts(s->inlets, w);
		WritePorts(s->outlets, w);
		WritePorts(s->stops, w);
		w.U32(static_cast<uint32_t>(s->connections.size()));
		for (const StationConnection& connection : s->connections) {
			w.U8(static_cast<uint8_t>(connection.fromKind)); w.I32(connection.fromIndex);
			w.U8(static_cast<uint8_t>(connection.toKind)); w.I32(connection.toIndex);
			WriteSegments(connection.segments, w);
		}
	}

	// 线路：mod状态 + 站点表 + extern点/站间连线(最终几何值)/停靠顺序 + 每条线路上的车；寻路图和运动学读档后重建。
	vector<string> routeNames = SortedKeys(traffic.routes);
	w.U32(static_cast<uint32_t>(routeNames.size()));
	for (const string& name : routeNames) {
		const Route* route = traffic.routes.at(name);
		w.Str(name);
		w.Str(SaveRefs::LookupId(routeIds, static_cast<const RouteMod*>(route->mod)));
		SaveRefs::WriteModState(route->mod, w);

		w.U32(static_cast<uint32_t>(route->stopStations.size()));
		for (const Station* station : route->stopStations) w.Str(station ? station->GetName() : string());

		w.U32(static_cast<uint32_t>(route->mod->externs.size()));
		for (const RouteExternNode& node : route->mod->externs) {
			w.Str(node.name);
			w.F32(node.x); w.F32(node.y); w.F32(node.z); w.F32(node.dirX); w.F32(node.dirY);
		}
		w.U32(static_cast<uint32_t>(route->mod->links.size()));
		for (const RouteLinkSpec& link : route->mod->links) {
			WriteEndpoint(link.from, w);
			WriteEndpoint(link.to, w);
			w.U8(link.withinStation ? 1 : 0);
			// instantiate线路的分段几何：地形已经按它抬升/挖洞，读档不能重新规划，直接存值。
			WriteSegments(link.segments, w);
		}
		w.U32(static_cast<uint32_t>(route->mod->lines.size()));
		for (size_t lineIndex = 0; lineIndex < route->mod->lines.size(); lineIndex++) {
			const vector<RouteLineEntry>& entries = route->mod->lines[lineIndex];
			w.U32(static_cast<uint32_t>(entries.size()));
			for (const RouteLineEntry& entry : entries) { w.Str(entry.name); w.I32(entry.stopIndex); }
			w.Str(lineIndex < route->lineDisplays.size() ? route->lineDisplays[lineIndex] : string()); // 线路显示名
		}

		// 桥墩：选位结果直接存(读档不重跑Build/PlacePiers)；墩底不存，UE画时贴当时的地形。
		w.U32(static_cast<uint32_t>(route->piers.size()));
		for (const Route::Pier& pier : route->piers) {
			w.F32(pier.x); w.F32(pier.y); w.F32(pier.topZ); w.F32(pier.radius);
			w.Str(pier.mesh);
		}

		w.U32(static_cast<uint32_t>(route->lineVehicles.size()));
		for (const vector<Vehicle*>& vehicles : route->lineVehicles) {
			w.U32(static_cast<uint32_t>(vehicles.size()));
			for (const Vehicle* vehicle : vehicles) w.Str(vehicle ? vehicle->GetName() : string());
		}
	}

	vector<string> vehicleNames = SortedKeys(traffic.vehicles);
	w.U32(static_cast<uint32_t>(vehicleNames.size()));
	for (const string& name : vehicleNames) {
		const Vehicle* v = traffic.vehicles.at(name);
		w.Str(name);
		w.Str(SaveRefs::LookupId(vehicleIds, static_cast<const VehicleMod*>(v->mod)));
		SaveRefs::WriteModState(v->mod, w);
		WriteStrings(v->options, w);
		SaveRefs::WriteRoom(v->room, w);
		w.F32(v->parkingLocalX); w.F32(v->parkingLocalY); w.F32(v->parkingRotationDegrees);
		w.Str(v->route ? v->route->GetName() : string());
		w.I32(v->routeLine);
		w.F32(v->x); w.F32(v->y); w.F32(v->z); w.F32(v->yaw);
		// 车位占用：只存Parked/Vanished；在途预定读档后没有行驶路径，不存，见vehicle.md"车位"。
		w.U8(static_cast<uint8_t>(v->parkState));
		w.I32(v->parkState == Vehicle::ParkState::Parked ? v->parkingSlotIndex : -1);
		// 行程状态：存档时是否有Actor、已预订的目的车位、正在行驶的话剩余路径/目的房间/速度。
		// 行驶快照由UE层存档前写进Vehicle(SyncDrivesToCore)，没有快照就是没在行驶。
		w.U8(v->wasSpawned ? 1 : 0);
		SaveRefs::WriteRoom(v->reservedRoom, w);
		w.I32(v->reservedRoom ? v->reservedSlotIndex : -1);
		w.U8(v->hasDriveSnapshot ? 1 : 0);
		if (v->hasDriveSnapshot) {
			SaveRefs::WriteRoom(v->driveSnapshot.destination, w);
			w.F32(v->driveSnapshot.speed);
			w.U32(static_cast<uint32_t>(v->driveSnapshot.path.size()));
			for (const Vehicle::DrivePoint& point : v->driveSnapshot.path) {
				w.F32(point.x); w.F32(point.y); w.F32(point.z);
				w.U8(point.reverse ? 1 : 0);
			}
		}
	}

	// 载具资产(分配给市民/组织的车)：车名+所有者种类(0市民/1组织)+所有者下标，追加在车辆之后。
	// 所有者的段(人口/社会)读档时比交通晚恢复，所以Load只记下来，之后由Traffic::ResolveVehicleAssets挂回去。
	unordered_map<const Citizen*, int> citizenIndex;
	if (populace) {
		const vector<Citizen*>& citizens = populace->GetCitizens();
		for (size_t i = 0; i < citizens.size(); i++) citizenIndex[citizens[i]] = static_cast<int>(i);
	}
	unordered_map<const Organization*, int> organizationIndex;
	if (society) {
		const vector<Organization*>& organizations = society->GetOrganizations();
		for (size_t i = 0; i < organizations.size(); i++) organizationIndex[organizations[i]] = static_cast<int>(i);
	}
	struct AssetRecord { string vehicleName; uint8_t kind; int index; };
	vector<AssetRecord> assetRecords;
	for (const VehicleAsset* asset : traffic.vehicleAssets) {
		if (!asset->GetVehicle()) continue;
		if (asset->GetOwnerCitizen()) {
			auto it = citizenIndex.find(asset->GetOwnerCitizen());
			if (it != citizenIndex.end()) assetRecords.push_back({ asset->GetVehicle()->GetName(), 0, it->second });
		} else if (asset->GetOwnerOrganization()) {
			auto it = organizationIndex.find(asset->GetOwnerOrganization());
			if (it != organizationIndex.end()) assetRecords.push_back({ asset->GetVehicle()->GetName(), 1, it->second });
		}
	}
	sort(assetRecords.begin(), assetRecords.end(), [](const AssetRecord& a, const AssetRecord& b) { return a.vehicleName < b.vehicleName; });
	w.U32(static_cast<uint32_t>(assetRecords.size()));
	for (const AssetRecord& record : assetRecords) {
		w.Str(record.vehicleName);
		w.U8(record.kind);
		w.I32(record.index);
	}

	// 通勤行程(市民下标要等人口恢复，同载具资产)：按市民下标排序。
	struct TripRecord { int citizenIndex; const Traffic::CommuteTrip* trip; };
	vector<TripRecord> tripRecords;
	for (const auto& [citizen, trip] : traffic.trips) {
		auto it = citizenIndex.find(citizen);
		if (it == citizenIndex.end() || !trip.vehicle) continue;
		tripRecords.push_back({ it->second, &trip });
	}
	sort(tripRecords.begin(), tripRecords.end(), [](const TripRecord& a, const TripRecord& b) { return a.citizenIndex < b.citizenIndex; });
	w.U32(static_cast<uint32_t>(tripRecords.size()));
	for (const TripRecord& record : tripRecords) {
		w.I32(record.citizenIndex);
		w.Str(record.trip->vehicle->GetName());
		SaveRefs::WriteRoom(record.trip->finalDest, w);
		SaveRefs::WriteRoom(record.trip->parkOrigin, w);
		SaveRefs::WriteRoom(record.trip->parkDest, w);
		w.I32(record.trip->destSlot);
		w.U8(static_cast<uint8_t>(record.trip->phase));
	}

	// 组织任务行程(追加在通勤行程之后)：任务标签、员工下标(-1=已不在)、车名(走路任务为空)、
	// 车停的停车房/目的停车房/目的车位/目的房间/出发房间、阶段。
	w.U32(static_cast<uint32_t>(traffic.taskTrips.size()));
	for (const Traffic::TaskTrip& trip : traffic.taskTrips) {
		auto workerIt = trip.worker ? citizenIndex.find(trip.worker) : citizenIndex.end();
		w.Str(trip.task);
		w.I32(workerIt != citizenIndex.end() ? workerIt->second : -1);
		w.Str(trip.vehicle ? trip.vehicle->GetName() : string());
		SaveRefs::WriteRoom(trip.parkOrigin, w);
		SaveRefs::WriteRoom(trip.parkDest, w);
		w.I32(trip.destSlot);
		SaveRefs::WriteRoom(trip.destRoom, w);
		SaveRefs::WriteRoom(trip.originRoom, w);
		w.U8(static_cast<uint8_t>(trip.phase));
	}

	// 有轨(2026-12-21，追加在任务行程之后，见rail.md)：每条线路上线路车的相位修正量(排队晚点)，和每辆有轨载具的状态。
	auto writeChain = [&w](const vector<RailLink>& chain) {
		w.U32(static_cast<uint32_t>(chain.size()));
		for (const RailLink& link : chain) { w.I32(link.path); w.U8(link.headForward ? 1 : 0); }
	};
	for (const string& name : routeNames) {
		const Route* route = traffic.routes.at(name);
		vector<pair<string, float>> adjusts;
		for (const auto& [vehicle, adjust] : route->phaseAdjust) {
			if (vehicle && adjust != 0.f) adjusts.emplace_back(vehicle->GetName(), adjust);
		}
		sort(adjusts.begin(), adjusts.end());
		w.U32(static_cast<uint32_t>(adjusts.size()));
		for (const auto& [vehicleName, adjust] : adjusts) { w.Str(vehicleName); w.F32(adjust); }
		// 线路车上一帧的实际速度(包括0)：读档后保持原来的速度/停稳状态，不能都当成"新开局"重新起步。
		vector<pair<string, float>> speeds;
		for (const auto& [vehicle, speed] : route->lineSpeed) {
			if (vehicle) speeds.emplace_back(vehicle->GetName(), speed);
		}
		sort(speeds.begin(), speeds.end());
		w.U32(static_cast<uint32_t>(speeds.size()));
		for (const auto& [vehicleName, speed] : speeds) { w.Str(vehicleName); w.F32(speed); }
	}
	vector<const Vehicle*> railVehicles;
	for (const string& name : vehicleNames) {
		const Vehicle* v = traffic.vehicles.at(name);
		if (v->IsRailBound() && v->GetRailRoute()) railVehicles.push_back(v);
	}
	w.U32(static_cast<uint32_t>(railVehicles.size()));
	for (const Vehicle* v : railVehicles) {
		const RailState* state = v->GetRailState();
		w.Str(v->GetName());
		w.Str(v->GetRailRoute()->GetName());
		writeChain(state->chain);
		w.F32(state->headArc);
		w.F32(state->speed);
		w.I32(state->preference);
		w.F32(state->blockingSeconds);
		SaveRefs::WriteRoom(state->homeRoom, w);
		w.I32(state->homeSlot);
		writeChain(state->homeChain);
		w.F32(state->homeHeadArc);
		w.Str(state->homeStation ? state->homeStation->GetName() : string());
	}

	archive.SetBinary(SAVE_SECTION_TRAFFIC, VersionOf(SAVE_SECTION_TRAFFIC), w.Take());
}

Traffic* TrafficSaveCodec::Load(const SaveArchive& archive, Map& map, string& error) {
	const SaveSection* section = archive.Find(SAVE_SECTION_TRAFFIC);
	if (!section) {
		error = "the save has no section '" SAVE_SECTION_TRAFFIC "'";
		return nullptr;
	}

	try {
		ByteReader r(section->data);
		// 失败路径由guard析构Traffic(站点/线路/车辆)，成功才release。车辆读档时会占/预定地图上的
		// 车位(ParkingSlot记着Vehicle*)，~Vehicle不放车位，所以析构前先由slotUndo放掉，不然退回重新
		// 生成交通时这些车位还被悬空指针占着。slotUndo声明在guard之后，析构在它之前。
		unique_ptr<Traffic> guard(new Traffic());
		Traffic* traffic = guard.get();
		struct SlotUndo {
			Traffic* traffic;
			bool released = false;
			~SlotUndo() {
				if (released) return;
				for (auto& [name, vehicle] : traffic->vehicles) {
					vehicle->ReleaseSlot();
					vehicle->ClearReservation();
				}
			}
		} slotUndo{ traffic };
		traffic->vehicleCounter = r.I32();
		traffic->stationCounter = r.I32();
		traffic->elapsedSeconds = r.F64();
		// 公交位置由elapsedSeconds推算；上一帧的游戏时间不恢复，下一次Tick重新定锚(读档后游戏
		// 时钟可能和存档时不一致，用旧的lastTickTime会算出负的时间差，公交停住不动)。
		traffic->hasLastTickTime = false;

		uint32_t stationCount = r.U32();
		for (uint32_t i = 0; i < stationCount && !r.Failed(); i++) {
			string name = r.Str();
			uint8_t kind = r.U8();
			string display = r.Str();
			string modId = r.Str();
			int stateVersion = r.I32();
			string stateText = r.Str();
			string buildingName = r.Str();
			int roadIndex = r.I32();
				vector<StationPort> inlets = ReadPorts(r), outlets = ReadPorts(r), stops = ReadPorts(r);
				vector<StationConnection> connections(r.U32());
			for (StationConnection& connection : connections) {
				connection.fromKind = static_cast<PortKind>(r.U8()); connection.fromIndex = r.I32();
				connection.toKind = static_cast<PortKind>(r.U8()); connection.toIndex = r.I32();
				connection.segments = ReadSegments(r);
			}
			if (r.Failed()) break;

			// 用原来的构造函数建(mod创建和SetProperty同新开局)，接口直接用存档里的值覆盖。
			Station* station = nullptr;
			if (kind == STATION_BUILDING) {
				station = new Station(&traffic->stationFactory, modId, name, map.GetBuilding(buildingName));
			}
			else {
				Road* road = (roadIndex >= 0 && roadIndex < static_cast<int>(map.GetRoads().size())) ? map.GetRoads()[roadIndex] : nullptr;
				station = new Station(&traffic->stationFactory, modId, name, 0.f, 0.f, 0.f, 0.f, road);
			}
			station->display = display;
			station->inlets = inlets; station->outlets = outlets; station->stops = stops;
			station->connections = connections;
			if (station->mod && !stateText.empty()) {
				JsonValue root;
				JsonReader reader;
				if (reader.Parse(stateText, root, false)) {
					JsonStateReader stateReader(root, stateVersion);
					MOD_CALL(station->mod, station->mod->LoadState(stateReader));
				}
			}
			traffic->stations[name] = station;
		}
		auto stationByName = [&](const string& name) -> Station* {
			auto it = traffic->stations.find(name);
			return it != traffic->stations.end() ? it->second : nullptr;
			};

		// 线路：车辆还没建，先记下每条线路上车辆的名字，建完车辆再挂上去。
		vector<pair<Route*, vector<vector<string>>>> pendingLineVehicles;
		uint32_t routeCount = r.U32();
		for (uint32_t i = 0; i < routeCount && !r.Failed(); i++) {
			string name = r.Str();
			string modId = r.Str();
			Route* route = new Route(&traffic->routeFactory, modId, name);
			traffic->routes[name] = route;
			route->SilenceInitialStopEvents(); // 读档后第一次Update只记录停靠状态，不补发enter_stop
			if (!SaveRefs::ReadModState(route->mod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of route mod %s.\n", modId.c_str());

			uint32_t stopCount = r.U32();
			for (uint32_t k = 0; k < stopCount && !r.Failed(); k++) route->stopStations.push_back(stationByName(r.Str()));

			uint32_t externCount = r.U32();
			for (uint32_t k = 0; k < externCount && !r.Failed(); k++) {
				RouteExternNode node;
				node.name = r.Str();
				node.x = r.F32(); node.y = r.F32(); node.z = r.F32(); node.dirX = r.F32(); node.dirY = r.F32();
				route->mod->AddExtern(node); // 由mod自己拷进它的vector(跨DLL堆，见route_mod.h)
			}
			uint32_t linkCount = r.U32();
			for (uint32_t k = 0; k < linkCount && !r.Failed(); k++) {
				RouteLinkSpec link;
				link.from = ReadEndpoint(r);
				link.to = ReadEndpoint(r);
				link.withinStation = r.U8() != 0;
				link.segments = ReadSegments(r);
				route->mod->AddLink(link);
			}
			uint32_t lineCount = r.U32();
			for (uint32_t k = 0; k < lineCount && !r.Failed(); k++) {
				vector<RouteLineEntry> entries(r.U32());
				for (RouteLineEntry& entry : entries) { entry.name = r.Str(); entry.stopIndex = r.I32(); }
				route->mod->AddLine(entries);
				route->lineDisplays.push_back(r.Str());
			}
			if (r.Failed()) break;
			route->Assemble(&map); // 同新开局：建寻路图+规划每条线路，几何都来自存档

			uint32_t pierCount = r.U32();
			for (uint32_t k = 0; k < pierCount && !r.Failed(); k++) {
				Route::Pier pier;
				pier.x = r.F32(); pier.y = r.F32(); pier.topZ = r.F32(); pier.radius = r.F32();
				pier.mesh = r.Str();
				route->piers.push_back(std::move(pier));
			}

			vector<vector<string>> lineVehicles(r.U32());
			for (vector<string>& names : lineVehicles) names = ReadStrings(r);
			pendingLineVehicles.emplace_back(route, move(lineVehicles));
		}

		uint32_t vehicleCount = r.U32();
		for (uint32_t i = 0; i < vehicleCount && !r.Failed(); i++) {
			string name = r.Str();
			string modId = r.Str();
			int stateVersion = r.I32();
			string stateText = r.Str();
			vector<string> options = ReadStrings(r);
			Room* room = SaveRefs::ReadRoom(map, r);
			float localX = r.F32(), localY = r.F32(), rotation = r.F32();
			string routeName = r.Str();
			int routeLine = r.I32();
			float x = r.F32(), y = r.F32(), z = r.F32(), yaw = r.F32();
			int parkState = r.U8();
			int parkingSlotIndex = r.I32();
			bool wasSpawned = r.U8() != 0;
			Room* reservedRoom = SaveRefs::ReadRoom(map, r);
			int reservedSlot = r.I32();
			Vehicle::DriveSnapshot snapshot;
			bool hasSnapshot = r.U8() != 0;
			if (hasSnapshot) {
				snapshot.destination = SaveRefs::ReadRoom(map, r);
				snapshot.speed = r.F32();
				uint32_t pointCount = r.U32();
				for (uint32_t p = 0; p < pointCount && !r.Failed(); p++) {
					Vehicle::DrivePoint point;
					point.x = r.F32(); point.y = r.F32(); point.z = r.F32();
					point.reverse = r.U8() != 0;
					snapshot.path.push_back(point);
				}
			}
			if (r.Failed()) break;

			Vehicle* vehicle = new Vehicle(&traffic->vehicleFactory, &traffic->scriptFactory, modId, name);
			if (!vehicle->IsValid()) {
				debugf(DebugLevel::Warning, "vehicle mod %s is not available, vehicle %s dropped.\n", modId.c_str(), name.c_str());
				delete vehicle;
				continue;
			}
			traffic->vehicles[name] = vehicle;
			if (vehicle->mod && !stateText.empty()) {
				JsonValue root;
				JsonReader reader;
				if (reader.Parse(stateText, root, false)) {
					JsonStateReader stateReader(root, stateVersion);
					MOD_CALL(vehicle->mod, vehicle->mod->LoadState(stateReader));
				}
			}
			vehicle->options = options;
			vehicle->room = room;
			vehicle->parkingLocalX = localX;
			vehicle->parkingLocalY = localY;
			vehicle->parkingRotationDegrees = rotation;
			auto routeIt = traffic->routes.find(routeName);
			vehicle->route = routeIt != traffic->routes.end() ? routeIt->second : nullptr;
			vehicle->routeLine = routeLine;
			if (vehicle->script && vehicle->route) vehicle->script->SetValue("on_route", ValueType(1));
			vehicle->x = x; vehicle->y = y; vehicle->z = z; vehicle->yaw = yaw;
			if (parkState == static_cast<int>(Vehicle::ParkState::Parked) && room) {
				vehicle->BindSlot(room, parkingSlotIndex);
				// BindSlot会刷新parking*字段，位姿以存档的x/y/z/yaw为准。
			} else if (parkState == static_cast<int>(Vehicle::ParkState::Vanished) && room) {
				vehicle->SetVanished(room);
			}
			vehicle->wasSpawned = wasSpawned;
			if (reservedRoom && reservedSlot >= 0) vehicle->ReserveSlot(reservedRoom, reservedSlot);
			if (hasSnapshot) vehicle->SetDriveSnapshot(snapshot); // UE层GenerateVehicles里用BeginDrive恢复，再清掉
		}

		for (auto& [route, lineVehicles] : pendingLineVehicles) {
			for (size_t lineIndex = 0; lineIndex < lineVehicles.size(); lineIndex++) {
				for (const string& vehicleName : lineVehicles[lineIndex]) {
					auto it = traffic->vehicles.find(vehicleName);
					if (it != traffic->vehicles.end()) route->AddVehicleToLine(lineIndex, it->second);
				}
			}
			if (route->lineVehicles.size() < lineVehicles.size()) route->lineVehicles.resize(lineVehicles.size());
		}

		// 载具资产的所有者记录：人口/社会这时还没恢复，先记着，之后由Traffic::ResolveVehicleAssets挂回去。
		if (!r.Failed() && !r.AtEnd()) {
			uint32_t assetCount = r.U32();
			for (uint32_t i = 0; i < assetCount && !r.Failed(); i++) {
				Traffic::PendingVehicleAsset pending;
				pending.vehicleName = r.Str();
				pending.ownerKind = r.U8();
				pending.ownerIndex = r.I32();
				if (!r.Failed()) traffic->pendingVehicleAssets.push_back(std::move(pending));
			}
		}
		if (!r.Failed() && !r.AtEnd()) {
			uint32_t tripCount = r.U32();
			for (uint32_t i = 0; i < tripCount && !r.Failed(); i++) {
				Traffic::PendingTrip pending;
				pending.citizenIndex = r.I32();
				pending.vehicleName = r.Str();
				pending.finalDest = SaveRefs::ReadRoom(map, r);
				pending.parkOrigin = SaveRefs::ReadRoom(map, r);
				pending.parkDest = SaveRefs::ReadRoom(map, r);
				pending.destSlot = r.I32();
				pending.phase = r.U8();
				if (!r.Failed()) traffic->pendingTrips.push_back(pending);
			}
		}
		if (!r.Failed() && !r.AtEnd()) {
			uint32_t taskCount = r.U32();
			for (uint32_t i = 0; i < taskCount && !r.Failed(); i++) {
				Traffic::PendingTask pending;
				pending.task = r.Str();
				pending.workerIndex = r.I32();
				pending.vehicleName = r.Str();
				pending.parkOrigin = SaveRefs::ReadRoom(map, r);
				pending.parkDest = SaveRefs::ReadRoom(map, r);
				pending.destSlot = r.I32();
				pending.destRoom = SaveRefs::ReadRoom(map, r);
				pending.originRoom = SaveRefs::ReadRoom(map, r);
				pending.phase = r.U8();
				if (!r.Failed()) traffic->pendingTasks.push_back(pending);
			}
		}
		// 有轨：线路车的相位修正量 + 有轨载具状态(见Save)。
		if (!r.Failed() && !r.AtEnd()) {
			auto readChain = [&r](vector<RailLink>& chain) {
				const uint32_t count = r.U32();
				for (uint32_t i = 0; i < count && !r.Failed(); i++) {
					RailLink link;
					link.path = r.I32();
					link.headForward = r.U8() != 0;
					chain.push_back(link);
				}
			};
			vector<string> routeNames = SortedKeys(traffic->routes);
			for (const string& name : routeNames) {
				Route* route = traffic->routes.at(name);
				const uint32_t count = r.U32();
				for (uint32_t i = 0; i < count && !r.Failed(); i++) {
					const string vehicleName = r.Str();
					const float adjust = r.F32();
					if (Vehicle* vehicle = traffic->FindVehicleByName(vehicleName)) route->phaseAdjust[vehicle] = adjust;
				}
				const uint32_t speedCount = r.U32();
				for (uint32_t i = 0; i < speedCount && !r.Failed(); i++) {
					const string vehicleName = r.Str();
					const float speed = r.F32();
					if (Vehicle* vehicle = traffic->FindVehicleByName(vehicleName)) route->lineSpeed[vehicle] = speed;
				}
			}
			const uint32_t railCount = r.U32();
			for (uint32_t i = 0; i < railCount && !r.Failed(); i++) {
				const string vehicleName = r.Str();
				const string routeName = r.Str();
				auto state = make_unique<RailState>();
				readChain(state->chain);
				state->headArc = r.F32();
				state->speed = r.F32();
				state->preference = r.I32();
				state->blockingSeconds = r.F32();
				state->homeRoom = SaveRefs::ReadRoom(map, r);
				state->homeSlot = r.I32();
				readChain(state->homeChain);
				state->homeHeadArc = r.F32();
				const string stationName = r.Str();
				if (r.Failed()) break;
				Vehicle* vehicle = traffic->FindVehicleByName(vehicleName);
				auto routeIt = traffic->routes.find(routeName);
				if (!vehicle || routeIt == traffic->routes.end()) continue;
				Route* route = routeIt->second;
				// 路径下标要在这条线路的轨道里(几何来自存档、Assemble重建的顺序不变)。
				const int pathCount = route->GetRailNetwork().PathCount();
				bool valid = !state->chain.empty();
				for (const RailLink& link : state->chain) valid = valid && link.path >= 0 && link.path < pathCount;
				for (const RailLink& link : state->homeChain) valid = valid && link.path >= 0 && link.path < pathCount;
				if (!valid) continue;
				state->homeStation = traffic->FindStationByName(stationName);
				vehicle->SetRail(route, std::move(state));
				route->AddRailVehicle(vehicle);
			}
		}

		if (r.Failed()) {
			error = "traffic section is truncated";
			return nullptr;
		}
		traffic->restoredFromSave = true;
		slotUndo.released = true;
		return guard.release();
	}
	catch (...) {
		error = "traffic load failed: " + DescribeCurrentException().ToLine();
		return nullptr;
	}
}
