#pragma once

#include <string>
#include <functional>

#include "common/json.h"
#include "map/terrain_mod.h"
#include "map/roadnet_mod.h"
#include "map/zone_mod.h"
#include "map/green_mod.h"
#include "polit/party_mod.h"
#include "society/service_mod.h"
#include "map/building_mod.h"
#include "map/component_mod.h"
#include "map/room_mod.h"
#include "player/asset_mod.h"
#include "player/app_mod.h"
#include "player/puzzle_mod.h"
#include "populace/name_mod.h"
#include "populace/scheduler_mod.h"
#include "society/job_mod.h"
#include "society/organization_mod.h"
#include "story/script_mod.h"
#include "industry/product_mod.h"
#include "industry/storage_mod.h"
#include "industry/manufacture_mod.h"
#include "traffic/route_mod.h"
#include "traffic/station_mod.h"
#include "traffic/vehicle_mod.h"

class EmptyTerrain : public TerrainMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("terrain")
	EmptyTerrain(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "terrain_empty"; }
	virtual const char* GetType() const override { return "terrain_empty"; }
	virtual const char* GetName() override { return name.data(); }

	virtual float GetPriority() const override { return 0.0f; }
	virtual void SetupTexture() override {}
	virtual void DistributeTerrain(int width, int height,
		const std::function<const std::string&(int, int)>& getTerrain,
		const std::function<bool(int, int, const std::string&)>& setTerrain,
		const std::function<float(int, int)>& getHeight,
		const std::function<bool(int, int, float)>& setHeight,
		const std::function<bool(int, int, bool, float)>& setWater,
		const std::function<bool(int, int, const float*)>& setFineHeights) const override {}

private:
	std::string name;
};

class EmptyRoadnet : public RoadnetMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("roadnet")
	EmptyRoadnet(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "roadnet_empty"; }
	virtual const char* GetType() const override { return "roadnet_empty"; }
	virtual const char* GetName() override { return name.data(); }

	virtual void DistributeRoadnet(int width, int height,
		const std::function<const std::string&(int, int)>& getTerrain,
		const std::function<bool(int, int)>& isConstruction,
		const std::function<std::pair<bool, float>(int, int)>& getWater,
		const std::function<float(float, float)>& getHeight,
		int nodeStaticCount) override {}

private:
	std::string name;
};

class EmptyZone : public ZoneMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("zone")
	EmptyZone() { lastName = std::string("empty") + std::to_string(count++); }

	static const char* GetId() { return "zone_empty"; }
	virtual const char* GetType() const override { return "zone_empty"; }
	virtual const char* GetName() override { return lastName.c_str(); }

	static void Assign(const std::vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {}
	virtual void Layout(int direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override {}

private:
	std::string lastName;
public:
	// 存档保存/恢复命名计数器count，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
};

class EmptyGreen : public GreenMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("green")
	EmptyGreen() { lastName = std::string("empty") + std::to_string(count++); }

	static const char* GetId() { return "green_empty"; }
	virtual const char* GetType() const override { return "green_empty"; }
	virtual const char* GetName() override { return lastName.c_str(); }

	static float GetPowerFree() { return 0.f; }
	static float GetPowerLinked() { return 0.f; }

private:
	std::string lastName;
public:
	// 存档保存/恢复命名计数器count，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
};

class EmptyParty : public PartyMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("party")
	EmptyParty() { lastName = std::string("empty") + std::to_string(count++); }

	static const char* GetId() { return "party_empty"; }
	virtual const char* GetType() const override { return "party_empty"; }
	virtual const char* GetName() override { return lastName.c_str(); }
	// memberCount保持0：没有党员、没有提议、没有党代会、没有会议室。

private:
	std::string lastName;
public:
	// 存档保存/恢复命名计数器count，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
};

class EmptyService : public ServiceMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("service")
	EmptyService() { lastName = std::string("empty") + std::to_string(count++); }

	static const char* GetId() { return "service_empty"; }
	// 占位大类，权重0：Core不按它给任何市民分配，不产生需求，暂停面板也不显示。
	static const char* GetCategory() { return "empty"; }
	static float GetPower() { return 0.f; }
	virtual const char* GetType() const override { return "service_empty"; }
	virtual const char* GetName() override { return lastName.c_str(); }
	virtual void SetProperty() override { statusName = "empty"; }

private:
	std::string lastName;
public:
	// 存档保存/恢复命名计数器count，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
};

class EmptyBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	EmptyBuilding() { lastName = std::string("empty") + std::to_string(count++); }

	static const char* GetId() { return "building_empty"; }
	virtual const char* GetType() const override { return "building_empty"; }
	virtual const char* GetName() override { return lastName.c_str(); }

	static void Assign(const std::vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {}
	static float RandomAcreage() { return 0.f; }
	static float GetAcreageMin() { return 0.f; }
	static float GetAcreageMax() { return 0.f; }
	static float GetPower(AREA_TYPE area) { return 0.f; }

private:
	std::string lastName;
public:
	// 存档保存/恢复命名计数器count，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
};

class EmptyComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	EmptyComponent(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "component_empty"; }
	virtual const char* GetType() const override { return "component_empty"; }
	virtual const char* GetName() override { return name.data(); }

private:
	std::string name;
};

class EmptyRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	// 每个房间一个mod实例：名字带编号(EmptyRoom0、EmptyRoom1...)，和别的房间mod一样。玩家所在房间按名字记
	// (player.room)，进出事件的打印也用名字，同名的话分不清是哪一间。参数不再显示在名字里。
	EmptyRoom(const std::string& args) { name = std::string("EmptyRoom") + std::to_string(count++); }

	static const char* GetId() { return "room_empty"; }
	// 自带component：建筑按tag分配、没抽到房间退化成room_empty又没给component时用它，见Dependence/map/room_factory.md。
	static const char* GetComponent() { return "component_empty"; }
	virtual const char* GetType() const override { return "room_empty"; }
	virtual const char* GetName() override { return name.data(); }
	// 存档保存/恢复命名计数器count，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
	// 挂示例脚本entity_event(玩家进出这个房间的事件只发给它自己的Script，脚本里debug_print)，
	// 见Forever_UE/Resource/Story/entity_event.script。没有这份Script，空房间的进出事件没有接收者。
	virtual void SetProperty() override { milestoneNames = { "entity_event" }; }

private:
	static int count;
	std::string name;
};

class EmptyAsset : public AssetMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("asset")
	EmptyAsset(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "asset_empty"; }
	virtual const char* GetType() const override { return "asset_empty"; }
	virtual const char* GetDisplay() override { return "空物品"; }
	virtual const char* GetName() override { return name.data(); }

private:
	std::string name;
};

class EmptyApp : public AppMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("app")
	EmptyApp(const std::string& args) {
		name = "empty(" + args + ")";
		showOnDesktop = false; // 占位模板，不在手机桌面上放图标
	}

	static const char* GetId() { return "app_empty"; }
	virtual const char* GetType() const override { return "app_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位：不产生任何画面/逻辑。
	virtual void Init(Canvas* canvas, RequestHandle* request) override {}
	virtual void Loop(Canvas* canvas, int ms, RequestHandle* request) override {}
	virtual void Back(Canvas* canvas, RequestHandle* request) override {}
	virtual void Refresh(Canvas* canvas, RequestHandle* request) override {}

private:
	std::string name;
};

class EmptyPuzzle : public PuzzleMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("puzzle")
	EmptyPuzzle(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "puzzle_empty"; }
	virtual const char* GetType() const override { return "puzzle_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 记下剧情脚本start_puzzle传来的本次启动参数(跟构造时config.json的args不是一回事)，
	// 供Loop打印出来，用来验证param确实在Init之前到达。
	virtual void SetParam(const std::string& param) override { this->param = param; }

	// 空占位：没有任何游戏逻辑，只在窗口最左上角打印本次启动的param，Loop固定返回nullptr(永不结束)。
	virtual void Init(Canvas* canvas, RequestHandle* request) override {}
	virtual JsonValue* Loop(Canvas* canvas, int ms, RequestHandle* request) override {
		canvas->ClearScreen();
		canvas->SetColor(255, 255, 255);
		canvas->SetFontSize(24);
		canvas->PutString("param: " + param, 0, 0);
		return nullptr;
	}

private:
	std::string name;
	std::string param;
};

class EmptyName : public NameMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("name")
	EmptyName(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "name_empty"; }
	virtual const char* GetType() const override { return "name_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位，不持有任何姓名词库，按接口约定的"失败"语义统一不调用setResult。
	virtual void GetSurname(const std::string& fullName,
		const std::function<void(const std::string&)>& setResult) const override {}
	virtual void GenerateName(bool allowMale, bool allowFemale, bool allowNeutral,
		const std::function<void(const std::string&)>& setResult) const override {}
	virtual void GenerateName(const std::string& surname,
		bool allowMale, bool allowFemale, bool allowNeutral,
		const std::function<void(const std::string&)>& setResult) const override {}

private:
	std::string name;
};

class EmptyScheduler : public SchedulerMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("scheduler")
	EmptyScheduler(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "scheduler_empty"; }
	virtual const char* GetType() const override { return "scheduler_empty"; }
	virtual const char* GetName() override { return name.data(); }

	static float GetPower() { return 0.f; }
	// 开局先保证这么多市民分到它，0=没有保底；只从AcceptCitizen返回true的人里挑。这两个都可以不写。
	static int GetCount() { return 0; }
	static bool AcceptCitizen(int age, bool female) { return true; }
	virtual void DailyPlan(const Time&, RequestHandle*) override {}
	// 今天去哪一档买，返回options的下标；原样返回assigned=听Core的。可以不写。
	virtual int SelectService(const std::string& category, const std::vector<ServiceOption>& options, int64_t wealth, int assigned) override { return assigned; }

private:
	std::string name;
};

class EmptyJob : public JobMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("job")
	EmptyJob(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "job_empty"; }
	virtual const char* GetType() const override { return "job_empty"; }
	virtual const char* GetName() override { return name.data(); }

	virtual void DailyPlan(const Time&, RequestHandle*) override {}

private:
	std::string name;
};

class EmptyOrganization : public OrganizationMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("organization")
	EmptyOrganization(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "organization_empty"; }
	virtual const char* GetType() const override { return "organization_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// GetRequirements返回空表，Society::Init会跳过它。
	static float GetPower() { return 0.f; }
	static const std::unordered_map<std::string, std::pair<int, int>>& GetRequirements() {
		static const std::unordered_map<std::string, std::pair<int, int>> requirements;
		return requirements;
	}
	virtual void DesignJobsForRoom(const std::string&, const std::string&,
		const std::string&, const std::string&, const std::string&, int, bool) override {}

private:
	std::string name;
};

class EmptyScript : public ScriptMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("script")
	EmptyScript(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "script_empty"; }
	virtual const char* GetType() const override { return "script_empty"; }
	virtual const char* GetName() override { return name.data(); }

	virtual void WrapScript(const Event* event, const std::vector<ScriptAction>& actions,
		const ScriptContext& context, RequestHandle* request) override {
		AutoCopy(actions);

		int idx = FindLabel("control", context);
		if (idx < 0 || !request) return;

		if (request->Get("random citizen") != RequestStatus::Ok) return;
		controlChange.SetName(request->GetResponse()["name"].AsString());

		actionStack.back()[idx] = static_cast<const Change*>(&controlChange);
	}

private:
	std::string name;
	ChangeControlChange controlChange;
};

class EmptyProduct : public ProductMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("product")
	EmptyProduct(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "product_empty"; }
	virtual const char* GetType() const override { return "product_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位：字段保持基类默认值。
	virtual void SetProperty() override {}

private:
	std::string name;
};

class EmptyStorage : public StorageMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("storage")
	EmptyStorage(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "storage_empty"; }
	virtual const char* GetType() const override { return "storage_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位：categories/capacity保持基类默认值不填。
	virtual void SetProperty() override {}

private:
	std::string name;
};

class EmptyManufacture : public ManufactureMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("manufacture")
	EmptyManufacture(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "manufacture_empty"; }
	virtual const char* GetType() const override { return "manufacture_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位：targets保持基类默认值(空map)不填。
	virtual void SetTargets() override {}

private:
	std::string name;
};

class EmptyRoute : public RouteMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("route")
	EmptyRoute(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "route_empty"; }
	virtual const char* GetType() const override { return "route_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位：stationType/vehicleType等选项字段保持基类默认值不填。
	virtual void SetProperty() override {}

	// 空占位：不连任何图，nodes/links/lines保持基类默认值(全空)。
	virtual void LayoutRoute(const std::vector<RouteStationInfo>&, int, int) override {}

private:
	std::string name;
};

class EmptyStation : public StationMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("station")
	EmptyStation(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "station_empty"; }
	virtual const char* GetType() const override { return "station_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位：stationType保持基类默认值不填。
	virtual void SetProperty() override {}

	// 空占位：不贴任何路，见station_mod.h StationMod::AssignRoads的约定(static方法)。
	static void AssignRoads(const std::vector<Road*>&, RoadStationEmitFunc, void*) {}

private:
	std::string name;
};

class EmptyVehicle : public VehicleMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("vehicle")
	EmptyVehicle(const std::string& args) { name = "empty(" + args + ")"; }

	static const char* GetId() { return "vehicle_empty"; }
	static const char* GetCategory() { return "empty"; } // 占位种类，不会被任何停车位选中
	virtual const char* GetType() const override { return "vehicle_empty"; }
	virtual const char* GetName() override { return name.data(); }

	// 空占位：blueprintPath/scriptModName等字段保持基类默认值不填。
	virtual void SetProperty() override {}

private:
	std::string name;
};
