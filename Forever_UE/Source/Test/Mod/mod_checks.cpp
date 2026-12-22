#include "mod_checks.h"
#include "common/error.h"

#include "test_framework.h"

#include "common/mod.h"
#include "common/random.h"
#include "map/terrain_factory.h"
#include "map/roadnet_factory.h"
#include "map/zone_factory.h"
#include "map/green_factory.h"
#include "map/building_factory.h"
#include "map/component_factory.h"
#include "map/room_factory.h"
#include "populace/name_factory.h"
#include "populace/scheduler_factory.h"
#include "society/job_factory.h"
#include "society/organization_factory.h"
#include "polit/party_factory.h"
#include "society/service_factory.h"
#include "story/script_factory.h"
#include "industry/product_factory.h"
#include "industry/storage_factory.h"
#include "industry/manufacture_factory.h"
#include "traffic/route_factory.h"
#include "traffic/station_factory.h"
#include "traffic/vehicle_factory.h"
#include "player/asset_factory.h"
#include "player/app_factory.h"
#include "player/puzzle_factory.h"
#include "player/weapon_factory.h"
#include "../../Basic/map/room_furniture_catalog.h"

#include <set>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <tuple>


using namespace std;

namespace {
	// 24个Factory，和游戏里Registry持有的是同一批类，这里是ModTest自己的实例。检查一个mod时会用到别的concept的
	// Factory(比如组织要问"加载进来的房间类型有哪些")，所以整包传给检查函数。
	struct AllFactories {
		TerrainFactory terrain;
		RoadnetFactory roadnet;
		ZoneFactory zone;
		GreenFactory green;
		BuildingFactory building;
		ComponentFactory component;
		RoomFactory room;
		NameFactory name;
		SchedulerFactory scheduler;
		JobFactory job;
		OrganizationFactory organization;
		ScriptFactory script;
		ProductFactory product;
		StorageFactory storage;
		ManufactureFactory manufacture;
		VehicleFactory vehicle;
		StationFactory station;
		RouteFactory route;
		AssetFactory asset;
		PuzzleFactory puzzle;
		AppFactory app;
		WeaponFactory weapon;
		PartyFactory party;
		ServiceFactory service;
	};

	// ---- 引用收集 ----
	// mod在字段里写了别的mod的id就是"引用"，被引用的id必须由加载进来的某个dll提供(写错id、忘了带dll都在这里暴露)。
	// 下面的检查函数把看到的引用记进outcome.references，RunMod最后统一核对(CheckReferences)。
	// 只核对"存在"，不核对依赖声明：引用方向不等于依赖方向(楼用stationMod点名站点，但语义上是站点依赖楼)，
	// 谁依赖谁由作者按语义写在GetModDependencies里。
	// 只有"字段里写出来的id"看得到：写在mod代码判断条件里的id(if (roomType == "room_shop"))看不到。
	void Refer(ModOutcome& outcome, const string& what, const string& id) {
		if (!id.empty()) outcome.references.push_back({ what, id });
	}

	// 脚本的引用。created=Core会不会给这个实体建Script(各concept条件不同，调用方算好)；会建而scriptModName为空=
	// 这个脚本没有ScriptMod，不引用任何mod。不建Script时scriptModName的值没人读，也不算引用。
	void ReferScript(ModOutcome& outcome, const string& what, const string& scriptModName, bool created) {
		if (!created || scriptModName.empty()) return;
		Refer(outcome, what, scriptModName);
	}

	// Job/Scheduler/Organization/Asset/Weapon/Vehicle走Core的MakeScript：scriptModName和milestoneNames都空才没有脚本。
	template <typename Mod> void ReferMakeScript(ModOutcome& outcome, const string& what, const Mod* mod) {
		ReferScript(outcome, what, mod->scriptModName, !mod->scriptModName.empty() || !mod->milestoneNames.empty());
	}

	// 门：name非空才建Script；scriptModName留空=这扇门的脚本没有ScriptMod，不引用任何mod。
	void ReferDoor(ModOutcome& outcome, const string& what, const DoorSpec& door) {
		ReferScript(outcome, what + " scriptModName", door.scriptModName, !door.name.empty());
	}

	// Zone/Building的引用在Layout里才填(内部建筑、房间、组件、电梯和门的脚本)，而且带随机：拿几块样例地块各Layout一次，
	// 把出现过的引用并起来。抽样查不全(某个分支没抽到就看不到)，但抽到的一定是真引用。
	constexpr int kLayoutRounds = 8;

	// ---- 各concept的字段合法性检查：默认空实现，下面按基类重载。mod在SetProperty等方法里填字段，这里统一校验。 ----
	template <typename Mod> void ValidateConcept(AllFactories&, Mod*, const ModCheckContext&, ModOutcome&) {}

	void ValidateConcept(AllFactories& all, VehicleMod* mod, const ModCheckContext& context, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		mod->SetProperty();
		// 种类是注册时通过static GetCategory()交给工厂的，实例上没有，所以问工厂。
		if (all.vehicle.GetCategory(context.modId).empty()) problems.push_back("vehicle declares no category (static GetCategory() missing or empty)");
		if (mod->sizeX <= 0 || mod->sizeY <= 0 || mod->sizeZ <= 0) problems.push_back("vehicle size must be positive");
		if (mod->capacity < 0) problems.push_back("vehicle capacity is negative");
		if (mod->boardable && mod->capacity == 0) problems.push_back("boardable vehicle has capacity 0");
		if (mod->meshTransform.scale <= 0) problems.push_back("vehicle mesh scale must be positive");
		if (mod->blueprintPath.empty() && mod->transitMeshPath.empty() && mod->drivable) problems.push_back("drivable vehicle has neither blueprintPath nor transitMeshPath");
		ReferMakeScript(outcome, "vehicle scriptModName", mod);
	}

	void ValidateConcept(AllFactories&, ProductMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		mod->SetProperty();
		// 占位mod故意不填价格，Core::Product构造时判无效，不会进游戏。
		if (mod->retailPrice == 0 && mod->importPrice == 0 && mod->exportPrice == 0 && mod->ingredients.empty()) return;
		if (mod->batchSize <= 0) problems.push_back("product batchSize must be positive");
		// 价格规则见product_mod.h：retail > import > export > 0。
		if (!(mod->retailPrice > mod->importPrice && mod->importPrice > mod->exportPrice && mod->exportPrice > 0)) problems.push_back("product prices must satisfy retail > import > export > 0");
		for (const auto& [type, amount] : mod->ingredients) {
			if (type.empty() || amount <= 0) problems.push_back("product ingredient needs a type and a positive amount");
			Refer(outcome, "product ingredient", type);
		}
		for (const auto& [type, amount] : mod->byproducts) {
			if (type.empty() || amount <= 0) problems.push_back("product byproduct needs a type and a positive amount");
			Refer(outcome, "product byproduct", type);
		}
		if (!mod->serviceType.empty() && mod->serviceQuality <= 0) problems.push_back("product with a serviceType needs a positive serviceQuality");
	}

	void ValidateConcept(AllFactories&, JobMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		mod->SetProperty();
		ReferMakeScript(outcome, "job scriptModName", mod);
		for (const string& milestone : mod->milestoneNames) if (milestone.empty()) outcome.problems.push_back("job has an empty milestone name");
	}

	void ValidateConcept(AllFactories& all, ZoneMod*, const ModCheckContext& context, ModOutcome& outcome) {
		const unordered_map<int, Road*> noRoads;
		for (int round = 0; round < kLayoutRounds; round++) {
			ZoneMod* mod = all.zone.CreateZone(context.modId);
			if (!mod) return;
			// 300m~600m见方的样例园区(地图单位，1=10m)，四个朝向轮着来。
			const Quad quad(0.f, 0.f, 30.f + 10.f * (round % 4), 30.f + 15.f * (round / 4));
			{
				RandomScope scope(RandomRegistry::GetInstanceStream(mod));
				mod->Layout(FACE_WEST + round % 4, quad, noRoads);
			}
			ReferScript(outcome, "zone scriptModName", mod->scriptModName, !mod->milestoneNames.empty());
			for (const ZoneGateSpec& gate : mod->gates) ReferDoor(outcome, "zone gate", gate.door);
			for (const ZoneInternalBuildingSpec& building : mod->internalBuildings) {
				if (building.type.empty()) outcome.problems.push_back("zone internal building has an empty type");
				Refer(outcome, "zone internal building", building.type);
			}
			all.zone.DestroyZone(mod);
		}
	}

	// mod自定义的权重必须在[0,1]：防止为了让自己的东西出现得多写很大的权重(2026-12-11)。游戏运行时Core会夹紧并警告(ClampModWeight)。
	void CheckWeight(ModOutcome& outcome, const string& what, float weight) {
		if (weight >= 0.f && weight <= 1.f) return;
		char value[32];
		snprintf(value, sizeof(value), "%g", weight);
		outcome.problems.push_back(what + " weight " + value + " must be within [0,1]");
	}

	void ValidateConcept(AllFactories& all, BuildingMod* first, const ModCheckContext& context, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		if (first->stateOwnedChance < 0.f || first->stateOwnedChance > 1.f) problems.push_back("building stateOwnedChance must be within [0,1]");
		for (int area = AREA_NONE; area < AREA_END; area++) {
			if (area == AREA_PLACEHOLDER) continue; // 占位分区Core不问权重(BuildingFactory::GetPower直接返回0)
			CheckWeight(outcome, "building GetPower(area " + to_string(area) + ")", all.building.GetPower(context.modId, static_cast<AREA_TYPE>(area)));
		}
		const float acreageMin = all.building.GetAcreageMin(context.modId), acreageMax = all.building.GetAcreageMax(context.modId);
		const unordered_map<int, Road*> noRoads;
		for (int round = 0; round < kLayoutRounds; round++) {
			BuildingMod* mod = all.building.CreateBuilding(context.modId);
			if (!mod) return;
			// 样例地块：面积在这个建筑自己声明的范围里均匀取，长宽比两种轮换；没声明面积的(只做显式占位)给1公顷。
			// acreage是平方米，Quad是地图单位(1=10m)。朝向-1(由mod自己挑)和四个真实朝向都给到。
			const float acreage = acreageMax > 0.f ? acreageMin + (acreageMax - acreageMin) * round / (kLayoutRounds - 1) : 10000.f;
			const float area = max(acreage, 100.f) / 100.f, aspect = round % 2 ? 1.5f : 1.f / 1.5f;
			const Quad quad(0.f, 0.f, sqrt(area * aspect), sqrt(area / aspect));
			int direction = round % 5 == 4 ? -1 : FACE_WEST + round % 4;
			{
				RandomScope scope(RandomRegistry::GetInstanceStream(mod));
				mod->Layout(direction, quad, noRoads);
			}
			Refer(outcome, "building stationMod", mod->stationMod);
			ReferScript(outcome, "building scriptModName", mod->scriptModName, !mod->milestoneNames.empty());
			for (const ElevatorSpec& elevator : mod->elevators) {
				if (elevator.minFloor > elevator.maxFloor) problems.push_back("elevator minFloor > maxFloor");
				ReferScript(outcome, "elevator cabinScriptModName", elevator.cabinScriptModName, !elevator.cabinMilestoneNames.empty());
				ReferScript(outcome, "elevator frontScriptModName", elevator.frontScriptModName, !elevator.frontMilestoneNames.empty());
			}
			for (const auto& [tag, door] : mod->doorSpecs) ReferDoor(outcome, "building door '" + tag + "'", door);
			// 房间和组件：AssignRoom/ArrangeRow/ArrangeRowEach记下来的类型都是mod id，Core按它们找RoomFactory/ComponentFactory。
			for (const auto& [key, slots] : mod->singles) {
				Refer(outcome, "building component", key.first);
				for (const auto& slot : slots) Refer(outcome, "building room", get<2>(slot));
			}
			for (const auto& [key, slots] : mod->rows) {
				Refer(outcome, "building component", key.first);
				for (const auto& slot : slots) Refer(outcome, "building room", get<2>(slot));
			}
			for (const auto& slot : mod->eachRows) {
				Refer(outcome, "building room", get<2>(slot));
				Refer(outcome, "building component", get<4>(slot));
			}
			// 按tag分配：tag不是mod id、抽到的房间也不算依赖，只有退化房间和给了的component是引用。component为""时Refer跳过。
			for (const auto* list : { &mod->tagSingles, &mod->tagRows }) {
				for (const RoomTagSpec& spec : *list) {
					if (spec.tag.empty()) outcome.problems.push_back("building assigns a room by an empty tag");
					if (spec.fallbackRoom.empty()) outcome.problems.push_back("building assigns a room by tag '" + spec.tag + "' without a fallback room");
					Refer(outcome, "building fallback room", spec.fallbackRoom);
					Refer(outcome, "building component", spec.component);
				}
			}
			all.building.DestroyBuilding(mod);
		}
	}

	void ValidateConcept(AllFactories&, StationMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		mod->SetProperty();
		mod->Layout(0, 60.f, 60.f); // 端口在Layout里按站台尺寸摆
		const bool hasPorts = !mod->stops.empty() || !mod->inlets.empty() || !mod->outlets.empty();
		if (mod->stationType.empty() && !hasPorts) return; // 什么都不声明的占位站点
		if (mod->stationType.empty()) outcome.problems.push_back("station stationType is empty");
		// 没有端口的站点只能是贴路的(AssignRoads在注册时提供，这里看不到)，不算错。
	}

	void ValidateConcept(AllFactories&, RouteMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		mod->SetProperty();
		Refer(outcome, "route vehicleType", mod->vehicleType);
	}

	void ValidateConcept(AllFactories& all, OrganizationMod* mod, const ModCheckContext& context, ModOutcome& outcome) {
		ReferMakeScript(outcome, "organization scriptModName", mod);
		CheckWeight(outcome, "organization GetPower", all.organization.GetPower(context.modId));
		// 重启概率：几组典型的(营业, 倒闭)家数各问一遍，都必须在[0,1]。
		const pair<int, int> restartSamples[] = { { 0, 1 }, { 1, 1 }, { 10, 1 }, { 1, 10 }, { 100, 50 }, { 0, 200 } };
		for (const auto& [running, bankrupt] : restartSamples) {
			CheckWeight(outcome, "organization RestartChance(" + to_string(running) + "," + to_string(bankrupt) + ")",
				mod->RestartChance(running, bankrupt));
		}
		// 岗位类型是DesignJobsForRoom按(组件类型, 房间类型)现填的：拿这个组织要求的组件 × 加载进来的全部房间类型各问一遍，
		// 把它排出来的岗位类型(job的id)都算引用。它认哪些房间是写在判断条件里的，这里看不到。
		const vector<string> roomIds = all.room.GetRegisteredIds();
		RandomScope scope(RandomRegistry::GetInstanceStream(mod));
		for (const auto& [component, range] : all.organization.GetRequirements(context.modId)) {
			if (component.empty()) outcome.problems.push_back("organization requirement has an empty component type");
			Refer(outcome, "organization required component", component);
			for (const string& room : roomIds) {
				// 房间可能按id分配(roomTag为空)，也可能按它声明的任一tag分配：每种都问一遍。
				vector<string> roomTags = { "" };
				for (const auto& [tag, weight] : all.room.GetTags(room)) roomTags.push_back(tag);
				sort(roomTags.begin() + 1, roomTags.end());
				for (const string& roomTag : roomTags) {
					mod->DesignJobsForRoom(component, "component", room, roomTag, "room", 2, true);
					for (const Vacancy& vacancy : mod->vacancies) {
						if (vacancy.type.empty()) outcome.problems.push_back("organization plans a vacancy with an empty job type");
						Refer(outcome, "organization job", vacancy.type);
					}
				}
			}
		}
	}

	// ---- 房间家具布局检查 ----
	// 对一批尺寸/门窗组合调Layout。家具的锚点必须在房间里、yaw是90度的倍数；尺寸表(Basic的room_furniture_catalog.h)里查得到
	// 的家具再查占地：整件在房间内、互不重叠、不压门前、不挡窗。尺寸表里没有的家具(mod自带的模型)只查锚点，记一条Note。
	// 环境变量FURNITURE_DUMP=<路径>时把每个样本的布局写成json给Tools/Internal/Furniture/preview.html看，
	// FURNITURE_DUMP_MOD指定导出哪个mod(不设=room_flat)。
	struct FootRect { float u0, u1, v0, v1; float z0 = 0.f, z1 = 100.f; };
	bool Overlap(const FootRect& a, const FootRect& b, float eps) {
		return a.u0 < b.u1 - eps && b.u0 < a.u1 - eps && a.v0 < b.v1 - eps && b.v0 < a.v1 - eps && a.z0 < b.z1 - eps && b.z0 < a.z1 - eps;
	}

	string ReadEnv(const char* name) {
		char* value = nullptr;
		size_t length = 0;
		_dupenv_s(&value, &length, name);
		string result = value ? value : "";
		free(value);
		return result;
	}

	void CheckRoomLayouts(RoomFactory& factory, const string& id, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		struct Sample { float w, d; int doorWall; float doorA; bool windows; bool blocked = false; float height = 4.f; bool openAir = false; };
		const vector<Sample> samples = {
			{ 4, 3, ROOM_WALL_FRONT, 1.0f, false }, { 6, 5, ROOM_WALL_FRONT, 1.5f, true }, { 8, 7, ROOM_WALL_FRONT, 3.0f, true },
			{ 12, 10, ROOM_WALL_FRONT, 2.0f, true }, { 15, 20, ROOM_WALL_FRONT, 7.0f, true }, { 20, 15, ROOM_WALL_BACK, 10.0f, true },
			{ 10, 30, ROOM_WALL_FRONT, 4.0f, true }, { 3, 12, ROOM_WALL_FRONT, 1.0f, true }, { 25, 12, ROOM_WALL_U_MIN, 5.0f, true },
			{ 16, 16, ROOM_WALL_FRONT, 12.0f, true }, { 30, 8, ROOM_WALL_FRONT, 20.0f, true }, { 9, 9, ROOM_WALL_FRONT, 4.0f, false },
			{ 40, 30, ROOM_WALL_BACK, 18.0f, true, true, 8.f }, { 24, 18, ROOM_WALL_U_MAX, 3.0f, false, true }, { 60, 25, ROOM_WALL_BACK, 28.0f, false, true, 3.f, true },
		};
		const string dumpFile = ReadEnv("FURNITURE_DUMP");
		string dumpMod = ReadEnv("FURNITURE_DUMP_MOD");
		if (dumpMod.empty()) dumpMod = "room_flat";
		const bool dumping = !dumpFile.empty() && id == dumpMod;
		string dump = "[";
		int knownTotal = 0;
		vector<string> sparse;        // "大房间里家具太少"：只对用了尺寸表里家具的mod才算问题
		vector<string> unknownMeshes; // 尺寸表里没有的家具
		set<string> placedAssetTypes;                 // PlaceAsset点名过的物品mod id
		set<pair<string, bool>> fixtureScripts;       // PlaceFixture用过的(scriptModName, 有没有里程碑)
		for (int round = 0; round < 8; round++) {
			for (size_t si = 0; si < samples.size(); si++) {
				const Sample& sm = samples[si];
				RoomMod* mod = factory.CreateRoom(id);
				if (!mod) return;
				mod->SetProperty();
				const bool residence = mod->isResidence;
				RoomLayoutInfo info;
				info.width = sm.w; info.depth = sm.d; info.height = sm.height; info.openAir = sm.openAir;
				if (sm.blocked) info.blocked.push_back({ sm.w * 0.3f, sm.w * 0.3f + 4.f, sm.d * 0.6f, sm.d * 0.6f + 3.f });
				RoomOpening door; door.wall = sm.doorWall; door.a0 = sm.doorA; door.a1 = sm.doorA + 1.0f; door.z0 = 0.f; door.z1 = 2.2f; door.tag = "home";
				info.doors.push_back(door);
				if (sm.windows) {
					float wallLen = sm.w;
					int wallForWindows = sm.doorWall == ROOM_WALL_BACK ? ROOM_WALL_FRONT : ROOM_WALL_BACK;
					for (int k = 0; k < 3; k++) {
						RoomOpening win; win.wall = wallForWindows; win.a0 = wallLen * (0.15f + 0.3f * k); win.a1 = win.a0 + 1.6f; win.z0 = 0.9f; win.z1 = 2.4f;
						if (win.a1 < wallLen) info.windows.push_back(win);
					}
				}
				{
					RandomScope scope(RandomRegistry::GetInstanceStream(mod));
					mod->Layout(info);
				}
				string label = "w" + to_string(static_cast<int>(sm.w)) + "d" + to_string(static_cast<int>(sm.d)) + " round" + to_string(round);
				vector<FootRect> feet, overheadFeet;
				vector<string> names;
				string items;
				int knownHere = 0;
				// 房间mod放的物品(PlaceAsset)：锚点要在房间里；点名的物品mod算一次引用。
				for (const RoomAssetSpec& placed : mod->placedAssets) {
					if (placed.u < -0.03f || placed.u > sm.w + 0.03f || placed.v < -0.03f || placed.v > sm.d + 0.03f)
						problems.push_back(label + ": placed asset " + placed.assetType + " is outside the room");
					placedAssetTypes.insert(placed.assetType);
				}
				// 固定物品(PlaceFixture)和家具一样占地方：并进同一张表查占地(不出房间、不重叠、不挡门窗)。
				vector<FurnitureSpec> pieces(mod->furniture.begin(), mod->furniture.end());
				for (const RoomFixtureSpec& fixture : mod->placedFixtures) {
					FurnitureSpec piece;
					piece.assetPath = fixture.assetPath;
					piece.animPath = fixture.animPath;
					piece.u = fixture.u; piece.v = fixture.v; piece.z = fixture.z; piece.yaw = fixture.yaw;
					piece.scaleX = fixture.scaleX; piece.scaleY = fixture.scaleY; piece.scaleZ = fixture.scaleZ;
					pieces.push_back(piece);
					fixtureScripts.insert({ fixture.scriptModName, !fixture.milestoneNames.empty() });
				}
				for (const FurnitureSpec& spec : pieces) {
					const RoomFurnitureDims* dims = nullptr;
					string base = spec.assetPath.substr(spec.assetPath.rfind('/') + 1);
					base = base.substr(0, base.find('.'));
					for (const RoomFurnitureDims& d : kRoomFurnitureCatalog) if (base == d.name) dims = &d;
					int yaw = static_cast<int>(lround(spec.yaw));
					bool sideways = (abs(yaw) == 90);
					if (yaw != 0 && yaw != 180 && yaw != -180 && !sideways) problems.push_back(label + ": " + base + " has odd yaw " + to_string(yaw));
					if (!dims) {
						// 不知道尺寸：只能查锚点在不在房间里。
						if (spec.u < -0.03f || spec.u > sm.w + 0.03f || spec.v < -0.03f || spec.v > sm.d + 0.03f)
							problems.push_back(label + ": " + base + " anchor outside the room");
						if (find(unknownMeshes.begin(), unknownMeshes.end(), base) == unknownMeshes.end()) unknownMeshes.push_back(base);
						continue;
					}
					knownHere++;
					float eu = (sideways ? dims->depth : dims->width) * spec.scaleX, ev = (sideways ? dims->width : dims->depth) * spec.scaleX;
					FootRect f{ spec.u - eu / 2, spec.u + eu / 2, spec.v - ev / 2, spec.v + ev / 2, spec.z, spec.z + dims->height * spec.scaleZ };
					bool flat = base.rfind("Rug", 0) == 0 || base.rfind("Curtain", 0) == 0, overhead = spec.z > 1.5f;
					const bool hung = spec.z > 0.5f && (!residence || dims->depth < 0.1f); // 挂在墙上的画、牌子：只要不盖住门窗洞本身就行
					if (f.u0 < -0.03f || f.u1 > sm.w + 0.03f || f.v0 < -0.03f || f.v1 > sm.d + 0.03f)
						problems.push_back(label + ": " + base + " outside the room");
					if (!sm.openAir && f.z1 > sm.height) problems.push_back(label + ": " + base + " is taller than the room");
					for (const RoomArea& area : info.blocked) {
						if (Overlap({ area.u0, area.u1, area.v0, area.v1 }, f, 0.02f)) problems.push_back(label + ": " + base + " stands on a blocked area");
					}
					if (!flat) {
						// 窗前禁放区：窗洞两侧各0.25、向房内0.7(缩小后空间)，家具整体放大1.5倍(见room_flat.cpp ROOM_WINDOW_*)，
						// 住宅里任何高度的家具(含吊柜)都不许压进来；别的房间矮过窗台的可以放在窗前。
						const float k = 1.5f, winDepth = hung ? 0.3f : 0.7f * k, winSide = hung ? 0.f : 0.25f * k;
						for (const RoomOpening& win : info.windows) {
							if (f.z0 >= win.z1 || (!residence && f.z1 <= win.z0 + 0.3f)) continue;
							float a0 = win.a0 - winSide, a1 = win.a1 + winSide;
							FootRect wz{ 0, 0, 0, 0 };
							if (win.wall == ROOM_WALL_FRONT) wz = { a0, a1, sm.d - winDepth, sm.d };
							else if (win.wall == ROOM_WALL_BACK) wz = { a0, a1, 0.f, winDepth };
							else if (win.wall == ROOM_WALL_U_MIN) wz = { 0.f, winDepth, a0, a1 };
							else wz = { sm.w - winDepth, sm.w, a0, a1 };
							if (Overlap(wz, f, 0.02f)) problems.push_back(label + ": " + base + " blocks a window");
						}
					}
					if (overhead) {
						for (const FootRect& o : overheadFeet) if (Overlap(o, f, 0.02f)) problems.push_back(label + ": " + base + " (wall cabinet) overlaps another overhead piece");
						overheadFeet.push_back(f);
					}
					if (!flat && !overhead) {
						for (size_t i = 0; i < feet.size(); i++) {
							if (Overlap(feet[i], f, 0.02f)) problems.push_back(label + ": " + base + " overlaps " + names[i]);
						}
						// 门前清空区 = 1.6m深、门两侧各0.6m，家具整体放大1.5倍后清空区同比放大(见room_flat.cpp ROOM_FURNITURE_SCALE)。
						FootRect dz{ 0, 0, 0, 0 };
						const float k = 1.5f, clearDepth = hung ? 0.3f : 1.6f * k, clearSide = hung ? 0.f : 0.6f * k;
						float a0 = door.a0 - clearSide, a1 = door.a1 + clearSide;
						if (door.wall == ROOM_WALL_FRONT) dz = { a0, a1, sm.d - clearDepth, sm.d };
						else if (door.wall == ROOM_WALL_BACK) dz = { a0, a1, 0.f, clearDepth };
						else if (door.wall == ROOM_WALL_U_MAX) dz = { sm.w - clearDepth, sm.w, a0, a1 };
						else dz = { 0.f, clearDepth, a0, a1 };
						dz.z1 = door.z1;
						if (Overlap(dz, f, 0.02f)) problems.push_back(label + ": " + base + " blocks the door");
						feet.push_back(f);
						names.push_back(base);
					}
					items += string(items.empty() ? "" : ",") + "{\"n\":\"" + base + "\",\"u\":" + to_string(spec.u) + ",\"v\":" + to_string(spec.v) +
						",\"yaw\":" + to_string(yaw) + ",\"z\":" + to_string(spec.z) + ",\"s\":" + to_string(spec.scaleX) +
						",\"d\":" + to_string(dims->depth) + ",\"w\":" + to_string(dims->width) + ",\"h\":" + to_string(dims->height) + "}";
				}
				knownTotal += knownHere;
				if (residence && min(sm.w, sm.d) >= 5.f && sm.w * sm.d >= 40.f && pieces.size() < 5)
					sparse.push_back(label + ": only " + to_string(pieces.size()) + " furniture in a " + to_string(sm.w * sm.d) + " m2 home");
				if (dumping) {
					auto openings = [](const vector<RoomOpening>& v) {
						string r = "[";
						for (size_t i = 0; i < v.size(); i++) r += string(i ? "," : "") + "[" + to_string(v[i].wall) + "," + to_string(v[i].a0) + "," + to_string(v[i].a1) + "]";
						return r + "]";
					};
					dump += string(dump.size() > 1 ? "," : "") + "{\"label\":\"" + label + "\",\"w\":" + to_string(sm.w) + ",\"d\":" + to_string(sm.d) +
						",\"doors\":" + openings(info.doors) + ",\"windows\":" + openings(info.windows) + ",\"items\":[" + items + "]}";
				}
				factory.DestroyRoom(mod);
			}
		}
		if (dumping) {
			dump += "]";
			FILE* file = nullptr;
			if (fopen_s(&file, dumpFile.c_str(), "wb") == 0 && file) { fwrite(dump.data(), 1, dump.size(), file); fclose(file); }
		}
		// 房间里放的物品点名了别的mod：物品mod、固定物品脚本的ScriptMod。和别的字段一样只查"有dll提供"，不要求声明依赖。
		for (const string& assetType : placedAssetTypes) Refer(outcome, "room placed asset", assetType);
		for (const auto& [scriptModName, created] : fixtureScripts) ReferScript(outcome, "room fixture scriptModName", scriptModName, created);
		// 用了尺寸表里的家具=按内置家具集摆的住宅，大房间里摆不出几件算问题；完全不摆家具/全用自带模型的mod不查这一条。
		if (knownTotal > 0) problems.insert(problems.end(), sparse.begin(), sparse.end());
		if (!unknownMeshes.empty()) {
			string joined;
			for (const string& mesh : unknownMeshes) joined += (joined.empty() ? "" : ", ") + mesh;
			TestRun::Get().Note("note: " + id + " places furniture whose size is not in the built-in catalog (footprint checks skipped): " + joined);
		}
	}

	void ValidateConcept(AllFactories& all, RoomMod* mod, const ModCheckContext& context, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		mod->SetProperty();
		if (mod->residenceCapacity < 0 || mod->workspaceCapacity < 0) problems.push_back("room capacity is negative");
		if (mod->isResidence && mod->residenceCapacity == 0) problems.push_back("residence room has 0 beds");
		if (mod->isWorkspace && mod->workspaceCapacity == 0) problems.push_back("workspace room has 0 seats");
		if (mod->rent < 0) problems.push_back("room rent is negative");
		if (mod->isStorage) Refer(outcome, "room storageType", mod->storageType);
		if (mod->isManufacture) {
			for (const string& type : mod->manufactureTypes) {
				if (type.empty()) problems.push_back("room has an empty manufactureType");
				Refer(outcome, "room manufactureType", type);
			}
		}
		ReferScript(outcome, "room scriptModName", mod->scriptModName, !mod->milestoneNames.empty());
		for (const auto& [tag, door] : mod->doorSpecs) ReferDoor(outcome, "room door '" + tag + "'", door);
		// 按tag分配：tag非空、权重在[0,1](0=不参与抽签，只当建筑的退化房间用)。自带component可以不声明(那样建筑按tag抽它时必须给component，否则Core抛异常)。
		// 自带component算引用，要写进这个房间的存在依赖。
		const string component = all.room.GetComponent(context.modId);
		Refer(outcome, "room component", component);
		for (const auto& [tag, weight] : all.room.GetTags(context.modId)) {
			if (tag.empty()) problems.push_back("room declares an empty tag");
			CheckWeight(outcome, "room tag '" + tag + "'", weight);
		}
		// 灯的亮度：一天里各种情况都在0~1。
		for (int quarter = 0; quarter < 96; quarter++) {
			for (int kind = 0; kind < 8; kind++) {
				RoomLightInfo info;
				info.hour = quarter * 0.25f; info.night = kind & 1; info.player = kind & 2; info.citizens = kind & 4 ? 3 : 0;
				const float brightness = mod->GetLightBrightness(info);
				if (brightness >= 0.f && brightness <= 1.f) continue;
				problems.push_back("room GetLightBrightness is outside [0,1]: " + to_string(brightness));
				quarter = 96;
				break;
			}
		}
		CheckRoomLayouts(all.room, context.modId, outcome);
	}

	void ValidateConcept(AllFactories& all, SchedulerMod* mod, const ModCheckContext& context, ModOutcome& outcome) {
		mod->SetProperty();
		ReferMakeScript(outcome, "scheduler scriptModName", mod);
		CheckWeight(outcome, "scheduler GetPower", all.scheduler.GetPower(context.modId));
		// 保底人数：不能为负；要人就至少得接受一种人，否则永远分不出去。
		const int count = all.scheduler.GetCount(context.modId);
		if (count < 0) outcome.problems.push_back("scheduler GetCount is negative: " + to_string(count));
		bool accepts = false;
		for (int age = 0; age <= 100; age++) {
			if (all.scheduler.AcceptCitizen(context.modId, age, false) || all.scheduler.AcceptCitizen(context.modId, age, true)) accepts = true;
		}
		if (count > 0 && !accepts) outcome.problems.push_back("scheduler GetCount is " + to_string(count) + " but AcceptCitizen accepts nobody");
		// 基础属性：男女各问一遍。性别要是认得的写法，生日要能解析，身高体重是0(不指定)或合理的成年值。
		for (bool female : { false, true }) {
			mod->SetCitizen(female, Time(2000, 1, 1));
			const string& gender = mod->gender;
			if (!gender.empty() && gender != "male" && gender != "female" && gender != "男" && gender != "女") outcome.problems.push_back("scheduler gender is not male/female: " + gender);
			Time birthday;
			if (!mod->birthday.empty() && !(Time::TryParse(mod->birthday, birthday) && birthday.IsValid())) outcome.problems.push_back("scheduler birthday cannot be parsed: " + mod->birthday);
			if (mod->height != 0.f && (mod->height < 100.f || mod->height > 250.f)) outcome.problems.push_back("scheduler height (adult, cm) out of range: " + to_string(mod->height));
			if (mod->weight != 0.f && (mod->weight < 25.f || mod->weight > 300.f)) outcome.problems.push_back("scheduler weight (adult, kg) out of range: " + to_string(mod->weight));
		}
		// 选档：1~3档、资产为负/0/很多，返回的下标必须在范围内。
		mod->SetOccupantName("test");
		for (size_t tiers = 1; tiers <= 3; tiers++) {
			vector<ServiceOption> options;
			for (size_t i = 0; i < tiers; i++) options.push_back({ static_cast<int64_t>(1000 * (i + 1)), 0.2f * (i + 1) });
			for (int64_t wealth : { int64_t(-100000), int64_t(0), int64_t(100000000) }) {
				for (int assigned = 0; assigned < static_cast<int>(tiers); assigned++) {
					const int selected = mod->SelectService("food", options, wealth, assigned);
					if (selected >= 0 && selected < static_cast<int>(tiers)) continue;
					outcome.problems.push_back("scheduler SelectService returned " + to_string(selected) + " for " + to_string(tiers) + " options");
				}
			}
		}
	}

	void ValidateConcept(AllFactories& all, GreenMod*, const ModCheckContext& context, ModOutcome& outcome) {
		CheckWeight(outcome, "green GetPowerFree", all.green.GetPowerFree(context.modId));
		CheckWeight(outcome, "green GetPowerLinked", all.green.GetPowerLinked(context.modId));
	}

	void ValidateConcept(AllFactories&, AssetMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		mod->SetProperty();
		if (mod->weight < 0 || mod->size < 0 || mod->volume < 0) problems.push_back("asset weight/size/volume is negative");
		if (mod->weapon && mod->weaponType.empty()) problems.push_back("weapon asset has no weaponType");
		Refer(outcome, "asset weaponType", mod->weaponType);
		Refer(outcome, "asset productType", mod->productType);
		ReferMakeScript(outcome, "asset scriptModName", mod);
	}

	void ValidateConcept(AllFactories&, TerrainMod* mod, const ModCheckContext& context, ModOutcome& outcome) {
		mod->SetupTexture();
		if (!mod->hasMapColor && !context.isTemplate) outcome.problems.push_back("terrain has no map colour after SetupTexture (call SetMapColor)");
	}

	void ValidateConcept(AllFactories&, StorageMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		mod->SetProperty();
		if (mod->capacity < 0) problems.push_back("storage capacity is negative");
		if (!mod->canTake && !mod->canPut) problems.push_back("storage can neither take nor put");
		for (const auto& [type, demand] : mod->serviceTypeDemand) if (type.empty() || demand < 0) problems.push_back("storage serviceTypeDemand entry invalid");
		for (const auto& [type, demand] : mod->productDemand) {
			if (type.empty() || demand < 0) problems.push_back("storage productDemand entry invalid");
			Refer(outcome, "storage productDemand", type);
		}
	}

	void ValidateConcept(AllFactories&, ManufactureMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		mod->SetTargets();
		for (const auto& [type, batches] : mod->targets) {
			if (type.empty() || batches <= 0) outcome.problems.push_back("manufacture target needs a product type and a positive batch count");
			Refer(outcome, "manufacture target", type);
		}
	}

	void ValidateConcept(AllFactories&, WeaponMod* mod, const ModCheckContext&, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		mod->SetProperty();
		Refer(outcome, "weapon ammoType", mod->ammoType);
		ReferMakeScript(outcome, "weapon scriptModName", mod);
		// 不开火的工具(如相机)弹匣/射程都是0，不按枪检查。
		if (mod->magazineCapacity == 0 && mod->maxRange == 0) return;
		if (mod->magazineCapacity <= 0) problems.push_back("weapon magazine capacity must be positive");
		if (mod->maxRange <= 0) problems.push_back("weapon maxRange must be positive");
		if (mod->modelScale <= 0) problems.push_back("weapon modelScale must be positive");
	}

	// 服务需求(2026-12-11)：大类和显示名不为空、权重在[0,1]；用一组财富×年龄取每天需求的样本(都要有限且不为负)，
	// 对每个样本daily检查换算函数：端点(需求0=100%、100%=需求0、需求上限有限)、单调、需求值->百分数->需求值不变、
	// 需求值->百分数->扣减一天(86400秒)->需求值 = 需求值+daily(超过上限按上限)。Budget只调一遍看不抛异常。见service_mod.md。
	void ValidateConcept(AllFactories& all, ServiceMod* mod, const ModCheckContext& context, ModOutcome& outcome) {
		vector<string>& problems = outcome.problems;
		if (all.service.GetCategory(context.modId).empty()) problems.push_back("service declares no category (static GetCategory)");
		if (mod->statusName.empty()) problems.push_back("service has an empty statusName");
		CheckWeight(outcome, "service GetPower", all.service.GetPower(context.modId));

		RandomScope scope(RandomRegistry::GetInstanceStream(mod));
		const int64_t wealths[] = { -100000, 0, 100000, 200000, 500000, 1000000, 100000000 };
		const int ages[] = { 0, 5, 10, 15, 18, 40, 80 };
		set<float> dailies;
		for (int64_t wealth : wealths) {
			for (int age : ages) {
				const float daily = mod->DailyDemand(wealth, age);
				if (!isfinite(daily) || daily < 0.f) {
					problems.push_back("service DailyDemand(" + to_string(wealth) + ", " + to_string(age) + ") is not a finite non-negative number");
					continue;
				}
				dailies.insert(daily);
			}
		}
		for (int64_t wealth : wealths) (void)mod->Budget(wealth);

		auto near = [](float a, float b) { return fabs(a - b) <= 1e-3f * max(1.f, max(fabs(a), fabs(b))); };
		auto num = [](double value) { char text[32]; snprintf(text, sizeof(text), "%g", value); return string(text); };
		const int kSteps = 20;
		for (float daily : dailies) {
			const string at = " (dailyDemand " + num(daily) + ")";
			if (!near(mod->DemandToPercent(0.f, daily), 100.f)) problems.push_back("service DemandToPercent(0) is not 100" + at);
			if (!near(mod->PercentToDemand(100.f, daily), 0.f)) problems.push_back("service PercentToDemand(100) is not 0" + at);
			const float maxDemand = mod->PercentToDemand(0.f, daily);
			if (!isfinite(maxDemand) || maxDemand < 0.f) {
				problems.push_back("service demand cap PercentToDemand(0) is not a finite non-negative number" + at);
				continue;
			}
			if (daily > 0.f && maxDemand <= 0.f) problems.push_back("service demand cap PercentToDemand(0) is 0 although dailyDemand > 0" + at);
			bool monotone = true, roundTrip = true, oneDay = true;
			float lastPercent = 101.f, lastDemand = -1.f;
			for (int k = 0; k <= kSteps; k++) {
				const float demand = maxDemand * k / kSteps;
				const float percent = mod->DemandToPercent(demand, daily);
				if (percent > lastPercent + 1e-3f) monotone = false;
				lastPercent = percent;
				const float back = mod->PercentToDemand(percent, daily);
				if (roundTrip && !near(back, demand)) {
					roundTrip = false;
					problems.push_back("service demand -> percent -> demand changes " + num(demand) + " into " + num(back) + at);
				}
				const float afterDay = mod->PercentToDemand(mod->DecayPercent(percent, 86400.0, daily), daily);
				const float expected = min(demand + daily, maxDemand);
				if (oneDay && !near(afterDay, expected)) {
					oneDay = false;
					problems.push_back("service percent decayed for one day gives demand " + num(afterDay) + " but demand " + num(demand) +
						" plus one day is " + num(expected) + at);
				}
				const float demandAt = mod->PercentToDemand(100.f * (kSteps - k) / kSteps, daily);
				if (demandAt < lastDemand - 1e-3f) monotone = false;
				lastDemand = demandAt;
			}
			if (!monotone) problems.push_back("service DemandToPercent/PercentToDemand are not monotone" + at);
		}
	}

	// 引用核对：被引用的id必须有dll提供。同一个id只报一次。
	void CheckReferences(const ModCheckContext& context, ModOutcome& outcome) {
		vector<string> seen;
		for (const auto& [what, id] : outcome.references) {
			if (id == context.modId) continue;
			if (find(seen.begin(), seen.end(), id) != seen.end()) continue;
			seen.push_back(id);
			if (!context.isKnownId(id)) outcome.referenceProblems.push_back(what + " '" + id + "' is not provided by any loaded dll");
		}
	}

	// 几轮Layout会把同一条问题重复记几遍，只留第一次。
	void DropDuplicates(vector<string>& lines) {
		vector<string> unique;
		for (const string& line : lines) if (find(unique.begin(), unique.end(), line) == unique.end()) unique.push_back(line);
		lines.swap(unique);
	}

	// 创建实例 -> 在和Core包装类相同的随机作用域里跑UnitTest -> 字段检查(顺带收集引用) -> 核对引用
	// -> 再创建第二个实例检查名字唯一 -> 销毁。
	template <typename Factory, typename Mod>
	void RunMod(AllFactories& all, Factory& factory, Mod* (Factory::* create)(const string&), void (Factory::* destroy)(Mod*),
		const ModCheckContext& context, ModOutcome& outcome) {
		Mod* mod = (factory.*create)(context.modId);
		if (!mod) return;
		outcome.created = true;
		const unsigned long long before = RandomRegistry::UnscopedDraws();
		try {
			{
				RandomScope scope(RandomRegistry::GetInstanceStream(mod));
				outcome.passed = mod->UnitTest(TestPrintLine);
			}
			outcome.unscoped = RandomRegistry::UnscopedDraws() - before;
			ValidateConcept(all, mod, context, outcome);
			DropDuplicates(outcome.problems);
			CheckReferences(context, outcome);
		}
		catch (...) {
			// mod可能抛任何东西：统一转成一行文字(带类别；经工厂创建时出的错还带mod id)。
			outcome.passed = false;
			outcome.error = DescribeCurrentException().ToLine();
		}

		const string firstName = mod->GetName() ? mod->GetName() : "";
		Mod* second = (factory.*create)(context.modId);
		if (second) {
			const string secondName = second->GetName() ? second->GetName() : "";
			outcome.nameUnique = firstName != secondName;
			(factory.*destroy)(second);
		}
		(factory.*destroy)(mod);
	}

	template <typename Factory, typename Mod>
	ModConceptOps MakeOps(const char* conceptKey, AllFactories& all, Factory& factory, Mod* (Factory::* create)(const string&), void (Factory::* destroy)(Mod*)) {
		ModConceptOps ops;
		ops.conceptKey = conceptKey;
		ops.setArgs = [&factory](const unordered_map<string, string>& args) { factory.SetModArgs(args); };
		ops.registerDll = [&factory](void* registerSymbol, void* finishSymbol) {
			using Function = void(*)(Factory*);
			if (registerSymbol) reinterpret_cast<Function>(registerSymbol)(&factory);
			if (finishSymbol) reinterpret_cast<Function>(finishSymbol)(&factory);
		};
		ops.isRegistered = [&factory](const string& id) { return factory.CheckRegistered(id); };
		ops.run = [&all, &factory, create, destroy](const ModCheckContext& context, ModOutcome& outcome) {
			RunMod(all, factory, create, destroy, context, outcome);
		};
		return ops;
	}
}

struct ModTestHost::Factories : AllFactories {};

ModTestHost::ModTestHost() : factories(new Factories()) {
	Factories& f = *factories;
	// 和Dependence/common/mod.cpp的表一一对应(main.cpp启动时会核对有没有漏)。
	ops.push_back(MakeOps("Terrains", f, f.terrain, &TerrainFactory::CreateTerrain, &TerrainFactory::DestroyTerrain));
	ops.push_back(MakeOps("Roadnets", f, f.roadnet, &RoadnetFactory::CreateRoadnet, &RoadnetFactory::DestroyRoadnet));
	ops.push_back(MakeOps("Zones", f, f.zone, &ZoneFactory::CreateZone, &ZoneFactory::DestroyZone));
	ops.push_back(MakeOps("Greens", f, f.green, &GreenFactory::CreateGreen, &GreenFactory::DestroyGreen));
	ops.push_back(MakeOps("Buildings", f, f.building, &BuildingFactory::CreateBuilding, &BuildingFactory::DestroyBuilding));
	ops.push_back(MakeOps("Components", f, f.component, &ComponentFactory::CreateComponent, &ComponentFactory::DestroyComponent));
	ops.push_back(MakeOps("Rooms", f, f.room, &RoomFactory::CreateRoom, &RoomFactory::DestroyRoom));
	ops.push_back(MakeOps("Names", f, f.name, &NameFactory::CreateName, &NameFactory::DestroyName));
	ops.push_back(MakeOps("Schedulers", f, f.scheduler, &SchedulerFactory::CreateScheduler, &SchedulerFactory::DestroyScheduler));
	ops.push_back(MakeOps("Jobs", f, f.job, &JobFactory::CreateJob, &JobFactory::DestroyJob));
	ops.push_back(MakeOps("Organizations", f, f.organization, &OrganizationFactory::CreateOrganization, &OrganizationFactory::DestroyOrganization));
	ops.push_back(MakeOps("Scripts", f, f.script, &ScriptFactory::CreateScript, &ScriptFactory::DestroyScript));
	ops.push_back(MakeOps("Products", f, f.product, &ProductFactory::CreateProduct, &ProductFactory::DestroyProduct));
	ops.push_back(MakeOps("Storages", f, f.storage, &StorageFactory::CreateStorage, &StorageFactory::DestroyStorage));
	ops.push_back(MakeOps("Manufactures", f, f.manufacture, &ManufactureFactory::CreateManufacture, &ManufactureFactory::DestroyManufacture));
	ops.push_back(MakeOps("Vehicles", f, f.vehicle, &VehicleFactory::CreateVehicle, &VehicleFactory::DestroyVehicle));
	ops.push_back(MakeOps("Stations", f, f.station, &StationFactory::CreateStation, &StationFactory::DestroyStation));
	ops.push_back(MakeOps("Routes", f, f.route, &RouteFactory::CreateRoute, &RouteFactory::DestroyRoute));
	ops.push_back(MakeOps("Assets", f, f.asset, &AssetFactory::CreateAsset, &AssetFactory::DestroyAsset));
	ops.push_back(MakeOps("Puzzles", f, f.puzzle, &PuzzleFactory::CreatePuzzle, &PuzzleFactory::DestroyPuzzle));
	ops.push_back(MakeOps("Apps", f, f.app, &AppFactory::CreateApp, &AppFactory::DestroyApp));
	ops.push_back(MakeOps("Weapons", f, f.weapon, &WeaponFactory::CreateWeapon, &WeaponFactory::DestroyWeapon));
	ops.push_back(MakeOps("Parties", f, f.party, &PartyFactory::CreateParty, &PartyFactory::DestroyParty));
	ops.push_back(MakeOps("Services", f, f.service, &ServiceFactory::CreateService, &ServiceFactory::DestroyService));
}

ModTestHost::~ModTestHost() {
	delete factories;
}

const vector<ModConceptOps>& ModTestHost::GetOps() const {
	return ops;
}

const ModConceptOps* ModTestHost::FindOps(const string& conceptKey) const {
	for (const ModConceptOps& entry : ops) {
		if (entry.conceptKey == conceptKey) return &entry;
	}
	return nullptr;
}
