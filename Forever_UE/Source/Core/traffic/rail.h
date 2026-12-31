#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

struct TrackPath;
class Vehicle;
class Room;
class Station;

// 轨道图上的通用有轨运动：玩家可驾驶的有轨载具(车身链+岔道选择+推进)和所有非路网线路车共用的轨道占用表。
// 只认Route的轨道图(TrackPath+端点节点)，不认识具体线路/车型，见rail.md。

// 车身链里的一段：path是Route::trackPaths下标；headForward=车头方向是沿这段路径弧长增大的方向。
struct RailLink {
	int path = -1;
	bool headForward = true;
	bool operator==(const RailLink& other) const { return path == other.path && headForward == other.headForward; }
	bool operator!=(const RailLink& other) const { return !(*this == other); }
};

// 一辆有轨载具(不在线路上、玩家能开的那种)的状态，挂在Vehicle上(Vehicle::GetRailState)，归它所在的Route推进。
struct RailState {
	// 车身链：chain[0]含车头，往后依次覆盖到车尾(末段只用到一部分)。headArc是车头在chain[0]那条路径上的弧长(路径自己的弧长坐标)。
	std::vector<RailLink> chain;
	float headArc = 0.f;
	// 速度(地图单位/游戏秒)：正=车头方向，负=倒车。
	float speed = 0.f;
	// 操控输入(UE每帧写)：油门/刹车0~1；preference=-1靠左、+1靠右。driven=有人在开(玩家操控中)。
	float throttle = 0.f;
	float brake = 0.f;
	int preference = 1;
	bool driven = false;
	// 无人时挡住线路车累计的游戏秒，满kRailUnattendedLimit送回车位(见Route::Update)。
	float blockingSeconds = 0.f;
	// 这一帧前方有车挡着(HUD显示"前方占用")。
	bool blockedAhead = false;
	// 车位：送回时停回这里。车位一直归它(slot->parkedVehicle不清)，送回总能成功。homeChain/homeHeadArc是吸附到车位时的车身，
	// homeStation是车位所在的站(调度短信里说送回了哪座站)。
	Room* homeRoom = nullptr;
	int homeSlot = -1;
	std::vector<RailLink> homeChain;
	float homeHeadArc = 0.f;
	Station* homeStation = nullptr;
};

// 无人的有轨载具挡住线路车累计这么久(游戏秒)就送回车位。
constexpr float kRailUnattendedLimit = 2.f * 3600.f;

// 一个图节点上相接的路径端点(不分方向)。
struct RailEndpoint {
	int path = -1;
	bool atStart = true; // 这个节点是路径的起点(弧长0)还是终点
};

// 轨道网络：每条路径的两端节点 + 每个节点上相接的端点。Route::Assemble建好。
class RailNetwork {
public:
	void Reset(int nodeCount);
	void AddPath(int pathIndex, int fromNode, int toNode);
	void SetPaths(const std::vector<std::shared_ptr<TrackPath>>* trackPaths) { paths = trackPaths; }

	const TrackPath* GetPath(int index) const;
	int PathCount() const;
	float PathLength(int index) const;
	// 路径在弧长arc处的点和单位切线(沿路径方向)。
	void Sample(int path, float arc, float& x, float& y, float& z, float& tx, float& ty) const;

	// 从path的一端(atEnd=true是终点端)离开、行进方向的平面单位向量是(hx,hy)时，按偏好在该端节点上选下一段。
	// 候选是这个节点上相接的其它路径端点(顺着或逆着走都行)，夹角超过90度的(往回折)不要；剩多条取最左(-1)/最右(+1)。
	// 找不到返回false。outLink.headForward表示在新路径上沿弧长增大方向走。
	bool ChooseNext(int path, bool atEnd, float hx, float hy, int preference, RailLink& outLink) const;

private:
	const std::vector<std::shared_ptr<TrackPath>>* paths = nullptr;
	std::vector<int> pathFrom, pathTo;
	std::vector<std::vector<RailEndpoint>> nodeEndpoints;
};

// 车身链的几何操作(不改速度/输入)。length=车身总长(车头前端到车尾后端，地图单位)。
namespace RailBody {
	// 车头往后dist处在哪条路径的哪个弧长。超出链尾返回链尾末端。
	void Locate(const RailNetwork& net, const RailState& state, float dist, int& outPath, float& outArc);
	// 车头往后dist处的点(世界坐标，地图单位)。
	void PointAt(const RailNetwork& net, const RailState& state, float dist, float& x, float& y, float& z);
	// 整体沿车头方向移动ds(可为负=倒车)。车头/车尾越过路径端点时按偏好选岔道；走到头(没有可走的)就停在端头，返回实际移动量。
	float Move(const RailNetwork& net, RailState& state, float ds, int preference, float length);
	// 把链裁成正好覆盖length(多余的尾段去掉)。
	void Trim(const RailNetwork& net, RailState& state, float length);
	// 车尾往外接到覆盖length为止(初次铺车身用)。接不上(轨道到头)返回false，车身就短一截。
	bool EnsureLength(const RailNetwork& net, RailState& state, float length, int preference);
	// 从车头沿行进方向(forward=车头方向，否则车尾方向)往前预测distance，按偏好逐段列出要经过的(路径,起止弧长)。
	struct Span { int path; float arc0; float arc1; };
	void PredictAhead(const RailNetwork& net, const RailState& state, bool forward, float distance, int preference, float length,
		std::vector<Span>& outSpans);
	// 车身覆盖的(路径,起止弧长)。
	void BodySpans(const RailNetwork& net, const RailState& state, float length, std::vector<Span>& outSpans);
}

// 轨道占用表：每条路径按kRailCellStep切成格子，不同路径上几何相交(距离<kRailConflictDistance)的格子互相冲突。
// 每辆车每帧先释放自己的格子，再占车身下的、预约前方的；前方格子(或和它冲突的格子)归别的车就停在它前面。
class RailOccupancy {
public:
	void Build(const RailNetwork& net);
	void Clear();

	// 释放owner占的全部格子。
	void Release(const void* owner);
	// 占住spans覆盖的格子(车身，不检查冲突)。
	void Claim(const void* owner, const std::vector<RailBody::Span>& spans);
	// 沿spans(按行进顺序)逐格预约，碰到被别人占(或冲突格被别人占)的格子就停：返回能自由走的距离(从spans起点量)，
	// outBlocker是挡路的车(没挡返回nullptr，此时返回spans总长)。
	float Reserve(const void* owner, const std::vector<RailBody::Span>& spans, const void** outBlocker);

private:
	struct Cell {
		std::vector<int> conflicts;
		const void* owner = nullptr;
	};
	int CellIndex(int path, float arc) const;
	bool IsFree(const void* owner, int cell, const void** outBlocker) const;
	void Take(const void* owner, int cell);

	std::vector<int> pathFirstCell, pathCellCount;
	std::vector<Cell> cells;
	std::unordered_map<const void*, std::vector<int>> owned;
};

constexpr float kRailCellStep = 0.5f;         // 格子长度(地图单位，5米)
constexpr float kRailConflictDistance = 0.35f; // 两条路径上的点离得比车身宽还近就算冲突(一节车厢宽约3.3米)
