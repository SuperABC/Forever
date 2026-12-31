#pragma once

#include "class.h"

#include "traffic/route_mod.h"
#include "map/pier.h"
#include "traffic/route_factory.h"
#include "traffic/station.h"
#include "traffic/rail.h"

#include <map>
#include <set>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>


// 一条连续的路径：按行驶顺序首尾相接的Connection链。站内连线、站间连线、公交借用的路网车道都是它，shared_ptr共享。
// segments是mod给的几何值(存档/UE铺轨用，借用路网的链为空)；owned标记connections是不是自己new出来的(析构要delete)，
// 借用Station旁路(inEdge/outEdge)或Map既有车道图(FindVehiclePath结果)的不持有所有权。
struct TrackPath {
	std::vector<TrackSegment> segments;
	std::vector<Connection*> connections;
	std::vector<float> lengths; // 每个connection的CalcDistance()
	bool owned = false;
	float length = 0.f;

	TrackPath() = default;
	TrackPath(const TrackPath&) = delete;
	TrackPath& operator=(const TrackPath&) = delete;
	~TrackPath();

	// 按mod给的分段几何(值类型)建Connection链(owned=true)，segments为空返回nullptr。
	static std::shared_ptr<TrackPath> FromSegments(const std::vector<TrackSegment>& segments);
	// 在路径上按弧长arcLength取点，写出世界坐标+偏航角(角度制)+俯仰角(角度制)。
	void Evaluate(float arcLength, float& outX, float& outY, float& outZ, float& outYawDegrees, float& outPitchDegrees) const;
};

// Route：一类线路的实体，独占持有一个RouteMod实例(照抄Vehicle/Job持有mod的模式)。Build()
// 收集stationType匹配的Station端口、调mod->LayoutRoute()得到extern点/站间连线/停站顺序，建寻路图，按停站顺序寻路，
// 预算好每条线路的运动学；Update()按预算好的运动学驱动绑定在这条线路上的载具，见Core/traffic/route.md。
class Route {
	// 存档：TrafficSaveCodec直接读写私有字段(traffic.md)。
	friend class TrafficSaveCodec;
public:
	Route(RouteFactory* factory, const std::string& modId, const std::string& name);
	~Route();

	bool IsValid() const;
	const std::string& GetName() const;
	const std::string& GetStationType() const;
	const std::string& GetVehicleType() const;
	bool UsesRoadnet() const;
	bool ShouldInstantiate() const;
	float GetTrackWidth() const;
	// 第lineIndex条线路上的车辆数：mod为这条线路指定了(lineVehicleCounts，>=0)就用它——0=这条线不投放载具；没指定(缺项/负数)=1辆。
	int GetLineVehicleCount(size_t lineIndex) const;

	// 一段行驶路径的一块：path的全长，加这一块的速度上限(过站不停时经过的停靠位前后两段是passSpeed，其余是run的基础速度)。
	struct RoutePiece {
		std::shared_ptr<TrackPath> path;
		float length = 0.f;
		float speedCap = 0.f;
	};
	// 运动学相位(匀加速/匀速/匀减速)：相位内 s = s0 + v0*dt + 0.5*acc*dt^2，dt=t-t0。
	struct RunPhase {
		float t0 = 0.f, s0 = 0.f, v0 = 0.f, acc = 0.f, duration = 0.f;
	};
	// 线路上的一段：从一个停靠位开到下一个停靠位，两端速度为0。预算好的数据，运行时不再访问寻路图。
	struct RouteRun {
		Station* fromStation = nullptr;
		int fromStop = 0;
		Station* toStation = nullptr;
		int toStop = 0;
		std::vector<RoutePiece> pieces;
		float length = 0.f;
		std::vector<RunPhase> phases;
		float travelTime = 0.f;
	};
	// 一条运行线路(成环)：runs按行驶顺序，period=一圈的总时长(含每站停靠)。
	struct RouteLine {
		std::vector<RouteRun> runs;
		float period = 0.f;
		int vehicleCount = -1; // 这条线路上的车辆数，Assemble按mod->lineVehicleCounts填；负数=mod没指定(按1辆)，0=不投放
		std::string display;   // 给玩家看的线路名(编辑器里起的)，空=没有
	};

	// 收集map里stationType==mod->stationType的所有Station，调mod->LayoutRoute()；instantiate线路再调BuildTrack；
	// 然后Assemble()建寻路图+规划每条线路。
	void Build(Map* map, const std::vector<Station*>& stations);

	// 桥墩：墩顶(x,y,topZ)是链上该点；墩底不存，UE画时贴当时的地形(水底)。mesh空串=默认圆柱。
	using Pier = ::Pier; // 共用定义见map/pier.h
	// Build()之后调(只新开局，读档的桥墩来自存档)：把mod->piers请求选位成piers。others是已经建好的其它route，
	// 它们的轨道(instantiate且不借路网)和路网一样是墩的障碍；先建的route不会为后建的让位。见route.md"桥墩"。
	void PlacePiers(Map* map, const std::vector<const Route*>& others);
	const std::vector<Pier>& GetPiers() const;

	const std::vector<RouteLine>& GetLines() const;
	// 非路网线路寻路图里的全部路径(站内连线+站间连线，已去重)，UE按它铺轨/画图。
	const std::vector<std::shared_ptr<TrackPath>>& GetTrackPaths() const;

	// 把一辆车绑定到第lineIndex条线路，供Update()按时刻表驱动——Traffic::InitTransitVehicles()按
	// GetLineVehicleCount()创建车辆后逐个调用这个方法。
	void AddVehicleToLine(size_t lineIndex, Vehicle* vehicle);
	// 把一辆车从它所在的线路上拿掉(车要被销毁时调，见Traffic::DetachVehicle)：车辆列表、停站状态、相位修正、
	// 还没取走的进站/离站事件里都不再有它。同一条线路上剩下的车按新的数量重新均匀排开(相位是按"第几辆/共几辆"算的)。
	// 这辆车不在任何线路上时什么都不做。
	void RemoveVehicle(Vehicle* vehicle);

	// 按elapsedSeconds(Traffic::Tick累加的游戏总秒数，单调递增)更新每条线路每辆车的位姿/停靠状态：
	// localTime=(elapsedSeconds+均分相位+phaseAdjust) mod period，直接调vehicle->SetTransform(...)写回。
	// 非路网线路在正常帧间隔还会排队、改写phaseAdjust并先推进本线的有轨载具；物理接管的车辆跳过。
	// 见route.md"Update / 停站事件"和"排队"。
	void Update(double elapsedSeconds);

	// 停站/离站事件：载具进入/离开停靠状态的边沿。Update()每次算完一辆车的相位后，和上一次
	// 记下的状态比较——上次不在站这次在某个站=entering，上次在站这次不在=leaving，上次在站A这次
	// 在站B(两次Update之间隔了整个停站)=先A的leaving再B的entering。事件放进待取队列，由
	// Traffic::ConsumeStopEvents()汇总交给UE层发给载具自己的script，Core自己不碰script。
	struct StopEvent {
		Vehicle* vehicle = nullptr;
		Station* station = nullptr;
		bool entering = true;
	};
	std::vector<StopEvent> ConsumeStopEvents();

	// 读档后调用：下一次Update()只记录每辆车当前的停靠状态、不发事件(载具script的变量/选项已经
	// 随存档恢复，再发一次enter_stop会让script重复加选项)。新开局不调，第一次Update()正常发。
	void SilenceInitialStopEvents();

	// 载具当前在时刻表上的状态（公交远近切换用：近处换成物理公交+Controller时据此接管，见
	// Source/Forever/Framework/ForeverTrafficFrameworkComponent.md）。按最近一次Update()的elapsedSeconds算，
	// 不改变任何状态。载具不在这条Route的任何线路上 -> valid=false。
	//   line：线路下标；legIndex：正在行驶/刚到达的那一段(run)；dwelling：正停靠在run终点站里，
	//   dwellRemainingSeconds是剩余停靠时间（真实秒）；speedMapPerRealSecond：巡航速度（地图单位/真实秒，
	//   缓动阶段的瞬时速度不精确，仅供给物理车一个初速度）。时刻表本身按游戏秒算，这两个真实秒的量按调用方
	//   传入的gameSecondsPerRealSecond(=60*全局设置time_flow_ratio，当前实际倍率)换算。
	struct ScheduleState {
		bool valid = false;
		int line = -1;
		int legIndex = -1;
		bool dwelling = false;
		float dwellRemainingSeconds = 0.f;
		float speedMapPerRealSecond = 0.f;
	};
	ScheduleState QueryVehicleState(const Vehicle* vehicle, double gameSecondsPerRealSecond) const;

	// 载具从物理段交还时刻表前调用：把它在时刻表上的进度对齐到实车当前位置，之后时刻表从这里接着走，
	// 不会因为物理车比名义速度慢而一交还就瞬移到"早该跑完一圈"的位置。做法是给这辆车记一个相位修正量，
	// 让"现在"对应的时刻表时间正好等于目标进度。legIndex是实车所在的那一段(run)，
	// legFraction是这一段已走的路程比例[0,1]；dwelling=true 表示实车停在run终点站里，dwellFraction是停靠已过的比例。
	// 找不到这辆车返回false。
	bool SyncVehicleProgress(const Vehicle* vehicle, int legIndex, float legFraction, bool dwelling, float dwellFraction);

	// 第lineIndex条线路每一站的车站节点id（Map辅助导航节点，见Map::AuxNavNode），顺序即行驶顺序：
	// 第i个元素是 run i 的起点站。任何一站没有road link（没接上路网）时返回空。
	std::vector<int> GetLineStopNodeIds(size_t lineIndex) const;

	// 载具从物理段交还给时刻表时调用：忘掉它的停靠状态，下一次Update()当作第一次观察（正好停着就补发进站事件）。
	void ResetStopState(Vehicle* vehicle);

	// ---- 有轨载具(见rail.md) ----
	// 停在车位里的车：车型是这条线路的vehicleType、车位在本线路某个站的建筑里、车位压在本线路的轨道上，就吸附成有轨载具
	// (车头朝轨道行驶方向那一端，横向找最近的轨道)，交给本线路推进。成功返回true。非路网线路才有轨道。
	bool TryAttachRailVehicle(Vehicle* vehicle);
	// 车要被销毁时调(Traffic::DetachVehicle)。
	void RemoveRailVehicle(Vehicle* vehicle);
	const std::vector<Vehicle*>& GetRailVehicles() const { return railVehicles; }
	const RailNetwork& GetRailNetwork() const { return railNet; }
	// 无人的有轨载具挡线路满kRailUnattendedLimit被送回车位的通知(UE发短信)。
	struct RailDispatch {
		Vehicle* vehicle = nullptr;
		Station* station = nullptr;
	};
	std::vector<RailDispatch> ConsumeRailDispatches();
	// 线路车排队晚了多少游戏秒(phaseAdjust为负的部分；准点为0)。
	float GetDelaySeconds(const Vehicle* vehicle) const { return std::max(0.f, -GetPhaseAdjust(vehicle)); }
	// 最近一次排队更新后的实际速度(地图单位/游戏秒)；还没参与过排队/不是线路车时为0。诊断与测试用。
	float GetLineSpeed(const Vehicle* vehicle) const {
		auto it = lineSpeed.find(vehicle);
		return it == lineSpeed.end() ? 0.f : it->second;
	}
	// 车身总长(地图单位)：多节车厢=节数×transitCarSpacing，单节=sizeX。
	static float VehicleBodyLength(const Vehicle* vehicle);
	// 按车身链摆有轨载具(车头SetTransform、后面的车厢SetCarPose)。读档恢复车身链后也调一次。
	void PlaceRailVehicle(Vehicle* vehicle) const;
	// 读档：把恢复好的有轨载具登记进来(状态已经在vehicle上)。
	void AddRailVehicle(Vehicle* vehicle);

private:
	// 站点表+mod输出(externs/links/lines)都就位后建寻路图并规划每条线路；Build()和读档共用，读档时几何来自存档，不重新LayoutRoute。
	void Assemble(Map* map);

	// ---- 寻路图(非路网线路) ----
	enum EdgeClass { EDGE_STATION_IN, EDGE_STATION_OUT, EDGE_LINK };
	struct GraphNode {
		int station = -1;           // 站点下标，extern为-1
		PortKind kind = PortKind::Inlet;
		int index = 0;              // 端口下标，extern为extern下标
		bool isExtern = false;
	};
	struct GraphEdge {
		int to = -1;
		std::shared_ptr<TrackPath> path;
		EdgeClass edgeClass = EDGE_LINK;
		bool withinStation = false;
	};
	int GraphNodeIndex(const GraphNode& node);
	void AddGraphEdge(int from, int to, std::shared_ptr<TrackPath> path, EdgeClass edgeClass, bool withinStation);
	// 从src到dst的最短路径(Dijkstra，边权=长度)；除src/dst外，停靠位只能从同下标的进站口进、同下标的出站口出(过站不停)。
	bool FindGraphPath(int src, int dst, std::vector<const GraphEdge*>& outEdges) const;
	// 非路网线路：按一圈经过的停靠位+途经点的节点序列规划，生成run并预算运动学。失败返回false。
	bool PlanGraphLine(const std::vector<int>& waypoints, RouteLine& outLine) const; // waypoints=一圈依次经过的节点(停靠位/extern)
	// 路网线路(公交)：相邻两个停靠位之间用Station旁路+Map::FindVehiclePath(含同车道特例)拼路径。
	bool BuildRoadRun(Map* map, Station* from, int fromStop, Station* to, int toStop, RouteRun& outRun) const;
	// 给run按pieces的速度上限预算相位表(0->限速->0，同一个加速度)。
	void ComputeRunPhases(RouteRun& run) const;
	// run内按时间/弧长换算。
	static float RunArcAtTime(const RouteRun& run, float t);
	static float RunTimeAtArc(const RouteRun& run, float s);
	// 时刻表在run内t时刻的瞬时速度(地图单位/游戏秒)。
	static float RunSpeedAtTime(const RouteRun& run, float t);
	void EvaluateRun(const RouteRun& run, float t, float& x, float& y, float& z, float& yaw, float& pitch) const;
	// 沿整条线路(一圈，runs首尾相接)在弧长arc处的位置和切线方向；arc对一圈总长取模。多节车厢量每节两端的位置用。
	struct LinePoint { float x = 0.f, y = 0.f, z = 0.f, yaw = 0.f, pitch = 0.f; };
	LinePoint EvaluateLineArc(const RouteLine& line, float arc) const;
	void FinalizeLine(RouteLine& line) const;

	// 沿line按localTime(已经对线路总周期取模)驱动一辆车。outDwellStation：这一刻载具正停靠在哪个站(没有停靠=nullptr)，
	// Update()拿它检测停站/离站边沿。
	void DriveVehicle(Vehicle* vehicle, const RouteLine& line, float localTime, Station** outDwellStation) const;

	RouteFactory* factory = nullptr;
	RouteMod* mod = nullptr;
	std::string name;

	// Build()里mod->LayoutRoute用的站点表，RouteEndpoint::station就是这张表的下标；存档靠它把下标换成站点名。
	std::vector<Station*> stopStations;
	// 和mod->lines一一对应的线路显示名：Build()时从mod->lineDisplays拷过来，随存档保存(读档不重跑LayoutRoute)；Assemble填进RouteLine::display。
	std::vector<std::string> lineDisplays;

	std::vector<GraphNode> graphNodes;
	std::vector<std::vector<GraphEdge>> graphEdges;
	std::map<std::string, int> graphNodeIndexByKey;
	std::set<int> lineStopIndices; // 线路条目里停靠过的停靠位下标；过站不停只经过这些下标的停靠位(Assemble里算)
	std::vector<std::shared_ptr<TrackPath>> trackPaths;
	std::vector<Pier> piers;
	std::vector<RouteLine> lines;
	std::vector<std::vector<Vehicle*>> lineVehicles; // 下标和lines一一对应

	// 停站/离站边沿检测：key是载具，value是上次Update()时它正停靠的站(nullptr=在行驶)；key不存在
	// 表示还没观察过这辆车。不进存档(读档后第一次Update重新观察，见SilenceInitialStopEvents)。
	std::unordered_map<Vehicle*, Station*> lastStopStation;

	// 每辆车的相位修正量（游戏秒）：SyncVehicleProgress对齐物理段进度，非路网线路排队等待时往回拨(负=晚点)。随存档。
	std::unordered_map<const Vehicle*, float> phaseAdjust;
	// ---- 有轨(非路网线路) ----
	RailNetwork railNet;
	RailOccupancy occupancy;
	std::vector<int> trackPathFrom, trackPathTo; // 和trackPaths一一对应：路径两端的图节点
	std::unordered_map<const TrackPath*, int> trackPathIndex;
	std::vector<Vehicle*> railVehicles;
	std::unordered_map<const Vehicle*, float> lineSpeed; // 线路车上一帧的实际速度(地图单位/游戏秒)，排队起停限加速度用；随存档
	// 最近一次正常排队时挡住线路车的对象。长步/跳时间不重新排队(线路车可以穿过)，但这辆车仍在挡线，
	// 用这份名单继续累计blockingSeconds；只用于UpdateRailBlocking的脱困计时，不参与移动。
	std::vector<const void*> railBlockers;
	std::vector<RailDispatch> pendingRailDispatches;
	bool hasUpdated = false;
	float RailAcceleration() const;
	// 线路上从fromArc往前length这一段覆盖的(路径,起止弧长)，按行进顺序，绕圈。
	void LineSpans(const RouteLine& line, float fromArc, float length, std::vector<RailBody::Span>& out) const;
	// 排队：按占用表决定这一帧线路车最多走到哪，必要时把phaseAdjust往回拨；晚点时停站停满最短停站就提前开。
	void AdvanceLineVehicle(Vehicle* vehicle, const RouteLine& line, double previousBase, double base, float dt,
		std::vector<const void*>& blockers);
	void UpdateRailVehicles(float dt);
	void UpdateRailBlocking(float dt, const std::vector<const void*>& blockers);
	float GetPhaseAdjust(const Vehicle* vehicle) const;
	std::vector<StopEvent> pendingStopEvents;
	bool silentInitialStopState = false;
	double lastElapsedSeconds = 0.0; // 最近一次Update()的elapsedSeconds，QueryVehicleState用
};
