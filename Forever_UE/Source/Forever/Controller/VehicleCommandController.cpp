#include "Controller/VehicleCommandController.h"

#include "Framework/CoreGuard.h"

#include "Element/VehicleElement.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"

#include "map/map.h"
#include "map/room.h"
#include "traffic/vehicle.h"
#include "traffic/junction.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"

namespace {
	// 地图单位 -> UE单位，同ForeverTrafficFrameworkComponent.cpp的TRAFFIC_WORLD_SCALE。
	constexpr float kVehicleControllerWorldScale = 1000.f;
	constexpr float kDefaultMaxSteerDegrees = 40.f;
	// 停车时的速度门限：高于它用刹车踩停，低于它松刹车拉手刹（Chaos的"倒车当刹车"在低速踩刹车会挂倒挡）。
	constexpr float kHandbrakeSpeed = 80.f;
	constexpr float kStuckSeconds = 5.f;
	constexpr float kStuckRemainDistance = 800.f;
	constexpr float kDropOnResumeUU = 20.f; // 运动学切回物理时往上抬一点，让它自己落到地面
	constexpr float kReverseSpeed = 250.f;  // 倒车出库的目标速度
	// 路径投影的"同层优先"：多层车库里上下两层的路线在水平面上会交叉/重叠，只按水平距离投影会落到另一层的线段上。
	// 水平最近的线段和pos的高差，如果比另一条水平上差不多近(最多远kLevelSwitchMargin)的线段大出kLevelGap以上，
	// 就改用后者。地下车库层高350uu，kLevelGap/kSameLevelMaxDz都要小于它。
	constexpr float kLevelSwitchMargin = 300.f;
	constexpr float kLevelGap = 100.f;
	constexpr float kSameLevelMaxDz = 200.f; // 前车判定：和我路径上对应点的高差超过它就是另一层的车
	// 偏离修正：测偏离时只在车附近这一段路径上投影(车身两倍长+这个余量)，免得掉头时投影到折返的另一条腿上。
	constexpr float kDeviationWindow = 600.f;
	constexpr float kRecoverMaxSeconds = 8.f;   // 一次倒车修正最长时间
	constexpr float kRecoverStuckSeconds = 1.f; // 倒车时退不动多久就放弃这次修正
	constexpr float kRecoverGraceSeconds = 3.f; // 恢复前进后最长宽限时间
	constexpr float kBlockedMaxSpeed = 30.f;      // 卡住脱困：比这慢算"不动"
	constexpr float kBlockedMinTargetSpeed = 150.f; // 卡住脱困：目标速度比这高才算"想开"(排队蠕行、站前减速不算)

	// 把pos投影到折线points的线段[first,last]上，返回线段下标，outT是线段内的比例，outDistSq是水平距离平方。
	int32 FindPathProjection(const TArray<FVector>& points, const FVector& pos, int32 first, int32 last, float& outT, float& outDistSq)
	{
		auto measure = [&](int32 i, float& t, float& distSq, float& dz) {
			const FVector a = points[i], b = points[i + 1];
			const FVector2D ab(b.X - a.X, b.Y - a.Y);
			const FVector2D ap(pos.X - a.X, pos.Y - a.Y);
			const float lenSq = ab.SizeSquared();
			t = lenSq > KINDA_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(ap, ab) / lenSq, 0.f, 1.f) : 0.f;
			distSq = (ap - ab * t).SizeSquared();
			dz = FMath::Abs(pos.Z - FMath::Lerp(a.Z, b.Z, t));
		};

		int32 bestSeg = first;
		float bestT = 0.f, bestDistSq = FLT_MAX, bestDz = 0.f;
		for (int32 i = first; i <= last; i++) {
			float t, distSq, dz;
			measure(i, t, distSq, dz);
			if (distSq < bestDistSq) {
				bestSeg = i;
				bestT = t;
				bestDistSq = distSq;
				bestDz = dz;
			}
		}
		// 水平最近的线段高差很大：看看附近有没有同层的线段（没有就维持原结果，路径z不准时不受影响）。
		if (bestDz > kLevelGap && bestDistSq < FLT_MAX) {
			const float reach = FMath::Sqrt(bestDistSq) + kLevelSwitchMargin;
			const float reachSq = reach * reach, maxDz = bestDz - kLevelGap;
			int32 levelSeg = -1;
			float levelT = 0.f, levelDistSq = FLT_MAX;
			for (int32 i = first; i <= last; i++) {
				float t, distSq, dz;
				measure(i, t, distSq, dz);
				if (dz <= maxDz && distSq <= reachSq && distSq < levelDistSq) {
					levelSeg = i;
					levelT = t;
					levelDistSq = distSq;
				}
			}
			if (levelSeg >= 0) {
				bestSeg = levelSeg;
				bestT = levelT;
				bestDistSq = levelDistSq;
			}
		}
		outT = bestT;
		outDistSq = bestDistSq;
		return bestSeg;
	}
}

// ---------------------------------------------------------------------------------------------
// FPath
// ---------------------------------------------------------------------------------------------

FVector AVehicleCommandController::FPath::Sample(float s, FVector* outTangent) const
{
	if (points.Num() < 2) {
		if (outTangent) *outTangent = FVector::ForwardVector;
		return points.Num() == 1 ? points[0] : FVector::ZeroVector;
	}
	s = FMath::Clamp(s, 0.f, total);
	// arc单调递增，二分找第一个>=s的下标。
	int32 lo = 0, hi = arc.Num() - 1;
	while (lo < hi) {
		int32 mid = (lo + hi) / 2;
		if (arc[mid] < s) lo = mid + 1; else hi = mid;
	}
	int32 b = FMath::Clamp(lo, 1, points.Num() - 1);
	int32 a = b - 1;
	float segLen = FMath::Max(arc[b] - arc[a], KINDA_SMALL_NUMBER);
	float t = FMath::Clamp((s - arc[a]) / segLen, 0.f, 1.f);
	if (outTangent) *outTangent = (points[b] - points[a]).GetSafeNormal();
	return FMath::Lerp(points[a], points[b], t);
}

float AVehicleCommandController::FPath::SpeedAt(float s) const
{
	if (speed.Num() < 2) return 0.f;
	s = FMath::Clamp(s, 0.f, total);
	int32 lo = 0, hi = arc.Num() - 1;
	while (lo < hi) {
		int32 mid = (lo + hi) / 2;
		if (arc[mid] < s) lo = mid + 1; else hi = mid;
	}
	int32 b = FMath::Clamp(lo, 1, points.Num() - 1);
	int32 a = b - 1;
	float segLen = FMath::Max(arc[b] - arc[a], KINDA_SMALL_NUMBER);
	float t = FMath::Clamp((s - arc[a]) / segLen, 0.f, 1.f);
	return FMath::Lerp(speed[a], speed[b], t);
}

int32 AVehicleCommandController::FPath::SegmentAt(float s) const
{
	if (points.Num() < 2) return 0;
	s = FMath::Clamp(s, 0.f, total);
	int32 lo = 0, hi = arc.Num() - 1;
	while (lo < hi) {
		int32 mid = (lo + hi) / 2;
		if (arc[mid] < s) lo = mid + 1; else hi = mid;
	}
	return FMath::Clamp(lo - 1, 0, points.Num() - 2);
}

float AVehicleCommandController::FPath::Project(const FVector& pos, bool bFullSearch)
{
	if (points.Num() < 2) return 0.f;
	int32 first = bFullSearch ? 0 : FMath::Max(0, cursor - 3);
	int32 last = bFullSearch ? points.Num() - 2 : FMath::Min(points.Num() - 2, cursor + 40);
	float bestT = 0.f, bestDistSq = FLT_MAX;
	const int32 bestSeg = FindPathProjection(points, pos, first, last, bestT, bestDistSq);
	cursor = bestSeg;
	return arc[bestSeg] + bestT * (arc[bestSeg + 1] - arc[bestSeg]);
}

float AVehicleCommandController::FPath::ProjectConst(const FVector& pos, int32 first, int32 last, float& outLateral) const
{
	outLateral = FLT_MAX;
	if (points.Num() < 2) return 0.f;
	first = FMath::Clamp(first, 0, points.Num() - 2);
	last = FMath::Clamp(last, first, points.Num() - 2);
	float bestT = 0.f, bestDistSq = FLT_MAX;
	const int32 bestSeg = FindPathProjection(points, pos, first, last, bestT, bestDistSq);
	outLateral = FMath::Sqrt(bestDistSq);
	return arc[bestSeg] + bestT * (arc[bestSeg + 1] - arc[bestSeg]);
}

// ---------------------------------------------------------------------------------------------
// 生命周期 / 指令
// ---------------------------------------------------------------------------------------------

AVehicleCommandController::AVehicleCommandController()
{
	PrimaryActorTick.bCanEverTick = true;
	bStartAILogicOnPossess = false;
	bSetControlRotationFromPawnOrientation = false;
}

void AVehicleCommandController::Setup(Map* inMap, UForeverTrafficFrameworkComponent* inOwner)
{
	map = inMap;
	ownerFramework = inOwner;
	if (inOwner) inOwner->RegisterDriver(this);
}

void AVehicleCommandController::EndPlay(const EEndPlayReason::Type endPlayReason)
{
	ReleaseJunctions();
	Super::EndPlay(endPlayReason);
}

void AVehicleCommandController::OnPossess(APawn* inPawn)
{
	Super::OnPossess(inPawn);
	if (AVehicleElement* vehicle = Cast<AVehicleElement>(inPawn)) {
		drivenVehicle = vehicle;
	}
}

void AVehicleCommandController::PushCommand(const FVehicleCommand& command)
{
	commands.Push(command);
	if (state == EState::Idle) StartNextCommand();
}

void AVehicleCommandController::ClearCommands()
{
	if (state == EState::Dwelling && bStopEntered) OnStopLeft(stopNodeId);
	bStopEntered = false;
	commands.Clear();
	ReleaseJunctions();
	path = FPath();
	bReversing = false;
	state = EState::Idle;
	lastNodeId = -1;
	stopNodeId = -1;
	targetNode = -1;
	stuckSeconds = 0.f;
}

void AVehicleCommandController::FinishCommand()
{
	commands.Advance();
	ReleaseJunctions();
	path = FPath();
	bReversing = false;
	state = EState::Idle;
	StartNextCommand();
}

void AVehicleCommandController::StartNextCommand()
{
	FVehicleCommand* command = commands.Current();
	AVehicleElement* vehicle = drivenVehicle.Get();
	if (!command || !vehicle) return;

	if (command->type == FVehicleCommand::EType::NavigateToNode) {
		targetNode = command->node;
		if (!PlanAndFollow(-1, command->node)) {
			const int32 failedNode = command->node;
			FinishCommand();
			if (navigateFinished) navigateFinished(this, failedNode, false);
		}
		return;
	}

	if (command->type == FVehicleCommand::EType::FollowPath) {
		targetNode = command->node;
		const TArray<FVector> waypoints = command->waypoints;
		const bool bReverseFirst = command->bReverseFirst;
		// 这串点是Core推算的剩余路线(流式接手、读档恢复的车)，不带路口信息：按路口连线的起终锚点在点列里找出
		// 经过的路口，这些车也参与路口调度和红绿灯。
		TArray<FEdgeSpan> spans;
		if (ownerFramework.IsValid()) {
			if (JunctionTraffic* junctionTraffic = ownerFramework->GetJunctionTraffic()) {
				std::vector<std::pair<float, float>> points;
				points.reserve(waypoints.Num());
				for (const FVector& p : waypoints) points.emplace_back(p.X / kVehicleControllerWorldScale, p.Y / kVehicleControllerWorldScale);
				for (const JunctionTraffic::PathSpan& span : junctionTraffic->FindVehicleSpans(points)) {
					spans.Add({ span.connection, waypoints[span.fromIndex], waypoints[span.toIndex] });
				}
			}
		}
		if (!FollowPoints(waypoints, bReverseFirst, spans)) {
			const int32 failedNode = command->node;
			FinishCommand();
			if (navigateFinished) navigateFinished(this, failedNode, false);
		}
		return;
	}

	// LoopNodes
	const int32 count = command->nodes.Num();
	if (count < 2) {
		UE_LOG(LogTemp, Warning, TEXT("AVehicleCommandController: LoopNodes节点数不足2，丢弃"));
		FinishCommand();
		return;
	}
	loopIndex = ((command->loopStart % count) + count) % count;
	if (command->bStartAtStop) {
		const int32 prev = command->nodes[(loopIndex - 1 + count) % count];
		lastNodeId = prev;
		BeginDwell(prev, command->startDwellSeconds, command->bFireEnterAtStart, command->bStopAlreadyEntered);
		return;
	}
	// 中途接管：给了这一腿的出发站就沿站间原路线走(从最近点汇入)，不从当前位置重新规划；没给才从当前车位/位置出发。
	lastNodeId = command->legFromNode;
	targetNode = command->nodes[loopIndex];
	if (!PlanAndFollow(command->legFromNode, targetNode)) {
		// 规划失败：整个循环放弃（站点不通），避免每帧重试。
		FinishCommand();
	}
}

bool AVehicleCommandController::PlanAndFollow(int32 fromNode, int32 toNode)
{
	AVehicleElement* vehicle = drivenVehicle.Get();
	if (!vehicle || !map) return false;

	ReleaseJunctions();
	Map::VehicleRoutePlan plan;
	if (fromNode >= 0) {
		plan = map->PlanVehicleLeg(fromNode, toNode);
	}
	else {
		const FVector loc = vehicle->GetActorLocation();
		const FVector forward = vehicle->GetActorForwardVector();
		Vehicle* core = vehicle->GetVehicle();
		ParkingSlot* parkedSlot = core ? core->GetParkingSlot() : nullptr;
		if (parkedSlot && core->GetRoom()) {
			// 停在车位里：从车位节点出发，先倒出到与车位相连的connection另一端再远一个车长，再向前沿导航线拐弯。
			float sizeX = 450.f, sizeY = 0.f, sizeZ = 0.f;
			core->GetSize(sizeX, sizeY, sizeZ);
			plan = map->PlanVehicleRouteFromSlot(core->GetRoom(), parkedSlot, toNode, sizeX / kVehicleControllerWorldScale);
		}
		else {
			plan = map->PlanVehicleRouteToNode(core ? core->GetCurrentRoom() : nullptr,
				loc.X / kVehicleControllerWorldScale, loc.Y / kVehicleControllerWorldScale, toNode, true, forward.X, forward.Y);
		}
		// 已经从房间/停车位出发了，之后不再算"停在房间里"，车位也让出来。
		if (core && plan.status == Map::VehicleRoutePlan::OK) {
			core->ReleaseSlot();
			core->SetCurrentRoom(nullptr);
		}
	}
	if (plan.status != Map::VehicleRoutePlan::OK || plan.points.empty()) {
		Vehicle* failCore = vehicle->GetVehicle();
		Room* failRoom = failCore ? failCore->GetCurrentRoom() : nullptr;
		UE_LOG(LogTemp, Warning, TEXT("AVehicleCommandController: 规划不到节点 %d (from %d)，status=%d(0=OK,1=无路径到终点,2=起点无出路)，起点房间=%s"),
			toNode, fromNode, static_cast<int32>(plan.status), failRoom ? UTF8_TO_TCHAR(failRoom->GetAddress().c_str()) : TEXT("无(室外)"));
		return false;
	}

	TArray<FVector> raw;
	raw.Reserve(plan.points.size());
	for (const Map::NavPoint& p : plan.points) {
		raw.Add(FVector(p.x * kVehicleControllerWorldScale, p.y * kVehicleControllerWorldScale, p.z * kVehicleControllerWorldScale));
	}
	// 规划出的点里混进坏点(非有限数/离地图几百公里)：BuildPath会把那一段细分上亿段，卡死游戏线程并吃光内存
	// (打包版路边走路时公交被流式生成就触发过)。这里把现场(起终节点、坏点下标/值、覆盖该点的连线及其控制点权重)
	// 打出来，并放弃这条路径，不再往下建。
	for (int32 i = 0; i < raw.Num(); i++) {
		const FVector& p = raw[i];
		if (FMath::IsFinite(p.X) && FMath::IsFinite(p.Y) && FMath::IsFinite(p.Z) && FMath::Abs(p.X) < 1.0e8f && FMath::Abs(p.Y) < 1.0e8f) continue;
		FString edgeInfo = TEXT("(无覆盖该点的连线)");
		for (const Map::NavEdge& edge : plan.edges) {
			if (!edge.edge || i < edge.firstPoint || i > edge.lastPoint) continue;
			const Node s = edge.edge->GetStart(), e = edge.edge->GetEnd();
			const auto controls = edge.edge->GetControls();
			FString weights;
			for (const auto& c : controls) weights += FString::Printf(TEXT(" %.4g@(%.1f,%.1f)"), c.second, c.first.GetX(), c.first.GetY());
			edgeInfo = FString::Printf(TEXT("连线 点[%d..%d] 起(%.2f,%.2f) 终(%.2f,%.2f) 控制点%d个:%s 长度%.2f"),
				edge.firstPoint, edge.lastPoint, s.GetX(), s.GetY(), e.GetX(), e.GetY(), controls.size(), *weights, edge.edge->CalcDistance());
			break;
		}
		UE_LOG(LogTemp, Error, TEXT("AVehicleCommandController: 规划路径第 %d/%d 点是坏点 (%.4g, %.4g, %.4g)，from=%d to=%d，前一点(%.1f, %.1f)。%s。放弃这条路径。"),
			i, raw.Num(), p.X, p.Y, p.Z, fromNode, toNode, i > 0 ? raw[i - 1].X : 0.f, i > 0 ? raw[i - 1].Y : 0.f, *edgeInfo);
		return false;
	}
	// 路径里属于路口的连线记成区间，之后在这些弧长区间前向路口请求通行。
	TArray<FEdgeSpan> spans;
	if (ownerFramework.IsValid()) {
		if (JunctionTraffic* junctionTraffic = ownerFramework->GetJunctionTraffic()) {
			for (const Map::NavEdge& edge : plan.edges) {
				if (!edge.edge || !junctionTraffic->IsManaged(edge.edge)) continue;
				if (edge.firstPoint < 0 || edge.lastPoint >= static_cast<int32>(raw.Num()) || edge.firstPoint >= edge.lastPoint) continue;
				spans.Add({ edge.edge, raw[edge.firstPoint], raw[edge.lastPoint] });
			}
		}
	}
	return FollowPoints(raw, plan.reverseFirstSegment, spans);
}

bool AVehicleCommandController::FollowPoints(const TArray<FVector>& raw, bool bReverseFirst, const TArray<FEdgeSpan>& spans)
{
	AVehicleElement* vehicle = drivenVehicle.Get();
	if (!vehicle || raw.Num() == 0) return false;

	ReleaseJunctions();
	bReversing = false;
	if (bReverseFirst && raw.Num() >= 2 && FVector::Dist2D(raw[0], raw[1]) > 50.f) {
		reverseStart = raw[0];
		reverseTarget = raw[1];
		const FVector back = reverseStart - reverseTarget; // 倒车时车头朝向：从倒车终点指向起点
		reverseYaw = FVector(back.X, back.Y, 0.f).Rotation().Yaw;
		reverseTravelled = 0.f;
		afterReverseRaw.Reset();
		for (int32 i = 1; i < raw.Num(); i++) afterReverseRaw.Add(raw[i]);
		afterReverseSpans = spans;
		path = FPath();
		bReversing = true;
		stuckSeconds = 0.f;
		state = EState::Driving;
		return true;
	}

	BuildPath(raw);
	if (path.IsValid()) BuildJunctionMarkers(spans);
	if (!path.IsValid()) {
		// 起点就是终点（已经在那里）：当作立刻到达。
		state = EState::Driving;
		OnArrived();
		return true;
	}

	pathS = path.Project(vehicle->GetActorLocation(), true);
	stuckSeconds = 0.f;
	state = EState::Driving;
	return true;
}

void AVehicleCommandController::BuildPath(const TArray<FVector>& rawInput)
{
	path = FPath();
	ResetDeviationRecovery();
	if (rawInput.Num() == 0) return;

	// 拐点圆角：折线拐点处提前切入、做一段二次贝塞尔弧，拐角越大提前量越大（d=R*tan(θ/2)，不超过相邻
	// 两段各一半长度）。这样车在拐点之前就开始转，不会冲出拐点外侧；起点终点（站）不动。
	TArray<FVector> raw;
	raw.Add(rawInput[0]);
	for (int32 i = 1; i < rawInput.Num(); i++) {
		if (i == rawInput.Num() - 1) {
			raw.Add(rawInput[i]);
			break;
		}
		const FVector v = rawInput[i];
		FVector inVec = v - rawInput[i - 1];
		FVector outVec = rawInput[i + 1] - v;
		inVec.Z = 0.f;
		outVec.Z = 0.f;
		const float inLen = inVec.Size(), outLen = outVec.Size();
		if (inLen < 1.f || outLen < 1.f) {
			raw.Add(v);
			continue;
		}
		const FVector inDir = inVec / inLen, outDir = outVec / outLen;
		const float turn = FMath::Acos(FMath::Clamp(FVector::DotProduct(inDir, outDir), -1.f, 1.f)); // 拐角（弧度）
		if (turn < FMath::DegreesToRadians(8.f)) {
			raw.Add(v);
			continue;
		}
		// tan(turn/2)在turn接近180°(掉头：路径顶点处原路折返)时爆炸，float下turn恰好=π还会变成很大的负数，
		// d为负会把p0/p2推到几百亿uu外，二次贝塞尔再把它放大，BuildPath细分上亿段卡死(死胡同掉头边引入后必现)。
		// 半角限制在85°内，d再夹到[0, 相邻两段各一半]。
		const float halfTurn = FMath::Min(turn * 0.5f, FMath::DegreesToRadians(85.f));
		const float d = FMath::Clamp(cornerRadius * FMath::Tan(halfTurn), 0.f, 0.5f * FMath::Min(inLen, outLen));
		const FVector p0 = v - FVector(inDir.X, inDir.Y, 0.f) * d;
		const FVector p2 = v + FVector(outDir.X, outDir.Y, 0.f) * d;
		// 圆角输入有坏值(非有限数/离谱的量级)：二次贝塞尔会把它放大成上亿uu的点。打出现场并跳过这个圆角。
		if (!FMath::IsFinite(d) || !FMath::IsFinite(turn) || d < 0.f || FMath::Abs(v.X) > 1.0e8f || FMath::Abs(v.Y) > 1.0e8f || FMath::Abs(p0.X) > 1.0e8f || FMath::Abs(p2.X) > 1.0e8f) {
			UE_LOG(LogTemp, Error, TEXT("BuildPath: 圆角输入异常，跳过。点%d/%d v=(%.4g,%.4g,%.4g) 前(%.4g,%.4g) 后(%.4g,%.4g) inLen=%.4g outLen=%.4g turn=%.4g d=%.4g cornerRadius=%.4g"),
				i, rawInput.Num(), v.X, v.Y, v.Z, rawInput[i - 1].X, rawInput[i - 1].Y, rawInput[i + 1].X, rawInput[i + 1].Y, inLen, outLen, turn, d, cornerRadius);
			raw.Add(v);
			continue;
		}
		const int32 steps = 6;
		for (int32 k = 0; k <= steps; k++) {
			const float t = static_cast<float>(k) / steps;
			raw.Add((1 - t) * (1 - t) * p0 + 2 * (1 - t) * t * v + t * t * p2);
		}
	}

	// 保留原始折线的全部顶点（弯角位置准），长段按pathSpacing细分，过近的点（<100uu）丢掉免得曲率被噪声放大。
	TArray<FVector>& pts = path.points;
	pts.Add(raw[0]);
	for (int32 i = 1; i < raw.Num(); i++) {
		const FVector from = raw[i - 1];
		const FVector segment = raw[i] - from;
		const float segLen = segment.Size();
		if (segLen < 1.f) continue;
		const int32 pieces = FMath::Max(1, FMath::CeilToInt(segLen / pathSpacing));
		// 仅诊断(不改变行为)：单段细分出上千个点基本是路径里混进了坏点(NaN/极远坐标)，下面的循环会因此卡很久
		// (2026-11-16 游戏内10:40的分钟级卡顿即此处)。先把车辆和坐标打出来，方便下次发生时查根因。
		if (!(pieces <= 5000)) {
			path = FPath();
			pts.Reset();
			UE_LOG(LogTemp, Error, TEXT("BuildPath: 放弃这条路径(单段细分超过5000段会卡死游戏线程)。raw共%d点，输入共%d点，输入首尾(%.0f,%.0f)->(%.0f,%.0f)。"),
				raw.Num(), rawInput.Num(), rawInput[0].X, rawInput[0].Y, rawInput.Last().X, rawInput.Last().Y);
			return;
		}
		if (false) {
			UE_LOG(LogTemp, Error, TEXT("BuildPath: 车辆 %s 的路径第 %d 段长度异常(%.0f uu，细分 %d 段)。起点(%.0f, %.0f, %.0f) 终点(%.0f, %.0f, %.0f)，共 %d 个点。"),
				drivenVehicle.IsValid() ? *drivenVehicle->GetName() : TEXT("?"), i, segLen, pieces, from.X, from.Y, from.Z,
				raw[i].X, raw[i].Y, raw[i].Z, raw.Num());
		}
		for (int32 k = 1; k <= pieces; k++) {
			const FVector p = from + segment * (static_cast<float>(k) / pieces);
			const bool bLast = (i == raw.Num() - 1 && k == pieces);
			if (!bLast && FVector::Dist(p, pts.Last()) < 100.f) continue;
			if (bLast && FVector::Dist(p, pts.Last()) < 100.f && pts.Num() > 1) {
				pts.Last() = p; // 终点覆盖过近的前一个点
				continue;
			}
			pts.Add(p);
		}
	}
	if (pts.Num() < 2) {
		path = FPath();
		return;
	}

	const int32 n = pts.Num();
	path.arc.SetNum(n);
	path.arc[0] = 0.f;
	for (int32 i = 1; i < n; i++) {
		path.arc[i] = path.arc[i - 1] + FVector::Dist2D(pts[i], pts[i - 1]);
	}
	path.total = path.arc.Last();

	// 每点曲率（三点外接圆，Menger），再取相邻三点最大值，偏保守。
	TArray<float> curvature;
	curvature.Init(0.f, n);
	for (int32 i = 1; i < n - 1; i++) {
		FVector2D a(pts[i - 1].X, pts[i - 1].Y), b(pts[i].X, pts[i].Y), c(pts[i + 1].X, pts[i + 1].Y);
		float ab = FVector2D::Distance(a, b), bc = FVector2D::Distance(b, c), ca = FVector2D::Distance(c, a);
		float cross = FMath::Abs(FVector2D::CrossProduct(b - a, c - a)); // 2*面积
		float denom = ab * bc * ca;
		curvature[i] = denom > KINDA_SMALL_NUMBER ? 2.f * cross / denom : 0.f;
	}
	TArray<float> smooth = curvature;
	for (int32 i = 1; i < n - 1; i++) {
		smooth[i] = FMath::Max3(curvature[i - 1], curvature[i], curvature[i + 1]);
	}

	path.speed.SetNum(n);
	for (int32 i = 0; i < n; i++) {
		float k = FMath::Max(smooth[i], 1e-6f);
		path.speed[i] = FMath::Clamp(FMath::Sqrt(maxLateralAccel / k), minCornerSpeed, maxSpeed);
	}
	path.speed[n - 1] = 0.f; // 每条腿的终点（车站/目的地）都要停
	for (int32 i = n - 2; i >= 0; i--) {
		float ds = path.arc[i + 1] - path.arc[i];
		path.speed[i] = FMath::Min(path.speed[i], FMath::Sqrt(path.speed[i + 1] * path.speed[i + 1] + 2.f * maxBrakeDecel * ds));
	}
	// 正向扫描：过弯后只能按profileAccel加速，两个相距很近的弯之间不会被允许冲起来。
	for (int32 i = 1; i < n; i++) {
		float ds = path.arc[i] - path.arc[i - 1];
		path.speed[i] = FMath::Min(path.speed[i], FMath::Sqrt(path.speed[i - 1] * path.speed[i - 1] + 2.f * profileAccel * ds));
	}
	path.cursor = 0;
}

void AVehicleCommandController::BeginDwell(int32 nodeId, float seconds, bool bFireEnter, bool bAlreadyEntered)
{
	state = EState::Dwelling;
	stopNodeId = nodeId;
	dwellRemaining = seconds;
	dwellTotal = seconds;
	bStopEntered = bFireEnter || bAlreadyEntered;
	if (bFireEnter) OnStopEntered(nodeId, true);
}

bool AVehicleCommandController::QueryLoopProgress(int32& outLegIndex, float& outLegFraction, bool& outDwelling, float& outDwellFraction) const
{
	const FVehicleCommand* command = commands.Current();
	if (!command || command->type != FVehicleCommand::EType::LoopNodes) return false;
	const int32 count = command->nodes.Num();
	if (count < 2) return false;

	if (state == EState::Driving) {
		if (!path.IsValid()) return false;
		outDwelling = false;
		outLegIndex = ((loopIndex - 1) % count + count) % count; // 正驶向nodes[loopIndex]
		outLegFraction = FMath::Clamp(pathS / path.total, 0.f, 1.f);
		outDwellFraction = 0.f;
		return true;
	}
	if (state == EState::Dwelling) {
		outDwelling = true;
		outLegIndex = ((loopIndex - 2) % count + count) % count; // 停在nodes[loopIndex-1]，到达它的那一腿
		outLegFraction = 1.f;
		outDwellFraction = dwellTotal > 0.f ? FMath::Clamp(1.f - dwellRemaining / dwellTotal, 0.f, 1.f) : 1.f;
		return true;
	}
	return false;
}

bool AVehicleCommandController::GetRemainingWaypoints(TArray<FVector>& outWaypoints, bool* outReverseFirst) const
{
	AVehicleElement* vehicle = drivenVehicle.Get();
	if (outReverseFirst) *outReverseFirst = false;
	if (vehicle && state == EState::Driving && bReversing) {
		outWaypoints.Reset();
		outWaypoints.Add(vehicle->GetActorLocation());
		outWaypoints.Add(reverseTarget);
		for (int32 i = 1; i < afterReverseRaw.Num(); i++) outWaypoints.Add(afterReverseRaw[i]);
		if (outReverseFirst) *outReverseFirst = true;
		return true;
	}
	if (!vehicle || state != EState::Driving || !path.IsValid()) return false;
	outWaypoints.Reset();
	outWaypoints.Add(vehicle->GetActorLocation());
	for (int32 i = path.cursor + 1; i < path.points.Num(); i++) {
		outWaypoints.Add(path.points[i]);
	}
	return outWaypoints.Num() >= 2;
}

void AVehicleCommandController::DepartFromDwell()
{
	if (bStopEntered) OnStopLeft(stopNodeId);
	bStopEntered = false;

	FVehicleCommand* command = commands.Current();
	if (!command) {
		state = EState::Idle;
		return;
	}
	lastNodeId = stopNodeId;
	stopNodeId = -1;
	targetNode = command->nodes[loopIndex];
	if (!PlanAndFollow(lastNodeId, targetNode)) {
		FinishCommand();
	}
}

void AVehicleCommandController::OnArrived()
{
	FVehicleCommand* command = commands.Current();
	if (!command) {
		state = EState::Idle;
		return;
	}

	if (command->type == FVehicleCommand::EType::NavigateToNode || command->type == FVehicleCommand::EType::FollowPath) {
		lastNodeId = targetNode;
		const int32 arrivedNode = targetNode;
		FinishCommand();
		if (navigateFinished) navigateFinished(this, arrivedNode, true);
		return;
	}

	// LoopNodes：到了nodes[loopIndex]，进站、停靠，之后去下一个。
	const int32 count = command->nodes.Num();
	const int32 arrivedNode = command->nodes[loopIndex];
	loopIndex = (loopIndex + 1) % count;
	lastNodeId = arrivedNode;
	BeginDwell(arrivedNode, GetDwellSeconds(arrivedNode), true);
}

// ---------------------------------------------------------------------------------------------
// 有序通行：跟车 + 路口请求
// ---------------------------------------------------------------------------------------------

float AVehicleCommandController::GetHalfLength(AVehicleElement* vehicle)
{
	if (halfLength <= 0.f && vehicle) {
		if (USkeletalMeshComponent* mesh = vehicle->GetCarMesh()) {
			halfLength = mesh->CalcBounds(FTransform::Identity).BoxExtent.X;
		}
		if (halfLength < 100.f) halfLength = 250.f; // 取不到/异常小：按普通轿车半长兜底
	}
	return halfLength;
}

bool AVehicleCommandController::GetTrafficState(FTrafficState& out) const
{
	AVehicleElement* vehicle = drivenVehicle.Get();
	if (!vehicle) return false;
	out.location = vehicle->GetActorLocation();
	out.forward = vehicle->GetActorForwardVector();
	out.speed = bKinematic ? kinSpeed : vehicle->GetForwardSpeed();
	out.halfLength = halfLength > 0.f ? halfLength : 250.f;
	return true;
}

void AVehicleCommandController::BuildJunctionMarkers(const TArray<FEdgeSpan>& spans)
{
	path.junctions.Reset();
	path.junctionCursor = 0;
	bObstacle = false;
	const int32 last = path.points.Num() - 2;
	float previousEnd = 0.f;
	for (const FEdgeSpan& span : spans) {
		float lateral;
		const float startS = path.ProjectConst(span.from, 0, last, lateral);
		const float endS = path.ProjectConst(span.to, 0, last, lateral);
		// 圆角和采样会让投影有几十cm误差；起点不回退到上一条之前，太短/反向的丢掉。
		if (endS <= startS + 1.f || startS < previousEnd - 100.f) continue;
		FJunctionMarker marker;
		marker.conn = span.conn;
		marker.startS = FMath::Max(startS, previousEnd);
		marker.endS = endS;
		path.junctions.Add(marker);
		previousEnd = endS;
	}
}

void AVehicleCommandController::ReleaseJunctions()
{
	UForeverTrafficFrameworkComponent* framework = ownerFramework.Get();
	JunctionTraffic* junctionTraffic = framework ? framework->GetJunctionTraffic() : nullptr;
	if (junctionTraffic) {
		const int64_t entity = JunctionTraffic::MakeEntity(JunctionTraffic::EntityKind::Vehicle, GetUniqueID());
		for (FJunctionMarker& marker : path.junctions) {
			if (marker.bHeld || marker.bRequested) junctionTraffic->Leave(marker.conn, entity);
			marker.bHeld = marker.bRequested = false;
		}
	}
}

bool AVehicleCommandController::FindLeader(float minCenterS, float myHalfLength, FLeader& out) const
{
	UForeverTrafficFrameworkComponent* framework = ownerFramework.Get();
	AVehicleElement* self = drivenVehicle.Get();
	if (!framework || !self || !path.IsValid()) return false;

	const FVector myLocation = self->GetActorLocation();
	const int32 first = FMath::Max(0, path.cursor - 3);
	const int32 last = path.cursor + 120;
	bool bFound = false;
	for (const TWeakObjectPtr<AVehicleCommandController>& weak : framework->GetDrivers()) {
		const AVehicleCommandController* other = weak.Get();
		if (!other || other == this) continue;
		FTrafficState otherState;
		if (!other->GetTrafficState(otherState)) continue;
		if (FVector::Dist2D(otherState.location, myLocation) > trafficLookahead + myHalfLength + otherState.halfLength) continue;

		float lateral;
		const float s = path.ProjectConst(otherState.location, first, last, lateral);
		if (lateral > pathHalfWidth || s <= minCenterS) continue;
		if (bFound && s >= out.centerS) continue;

		FVector tangent;
		const FVector onPath = path.Sample(s, &tangent);
		if (FMath::Abs(onPath.Z - otherState.location.Z) > kSameLevelMaxDz) continue; // 上下层（桥/隧道/多层车库）不算前车

		const FVector2D forward2D(otherState.forward.X, otherState.forward.Y);
		const float along = otherState.speed * FVector2D::DotProduct(forward2D.GetSafeNormal(), FVector2D(tangent.X, tangent.Y).GetSafeNormal());
		out.centerS = s;
		out.rearS = s - otherState.halfLength;
		out.speed = FMath::Max(0.f, along);
		bFound = true;
	}
	return bFound;
}

void AVehicleCommandController::ScanObstacles(AVehicleElement* vehicle, float frontS, float speed, double now)
{
	if (now < nextObstacleScan) return;
	nextObstacleScan = now + 0.1;
	bObstacle = false;

	UWorld* world = GetWorld();
	UForeverTrafficFrameworkComponent* framework = ownerFramework.Get();
	if (!world || !framework) return;

	const float decel = maxBrakeDecel * 0.8f;
	const float forwardSpeed = FMath::Max(speed, 0.f);
	const float scanLength = FMath::Min(trafficLookahead, forwardSpeed * forwardSpeed / (2.f * decel) + forwardSpeed * followTimeGap + 1200.f);

	// 已登记的被驱动车辆由FindLeader按路径判断(带速度)，这里只找其它东西：行人、玩家、没人驾驶的车。
	FCollisionQueryParams params(SCENE_QUERY_STAT(VehicleObstacleScan), false, vehicle);
	for (const TWeakObjectPtr<AVehicleCommandController>& weak : framework->GetDrivers()) {
		if (const AVehicleCommandController* other = weak.Get()) {
			if (AVehicleElement* otherVehicle = other->GetDrivenVehicle()) params.AddIgnoredActor(otherVehicle);
		}
	}
	FCollisionObjectQueryParams objects;
	objects.AddObjectTypesToQuery(ECC_Pawn);
	objects.AddObjectTypesToQuery(ECC_Vehicle);

	constexpr float kStep = 250.f;
	constexpr float kRadius = 170.f;
	for (float distance = 100.f; distance <= scanLength; distance += kStep) {
		const float s = frontS + distance;
		if (s >= path.total) break;
		FVector tangent;
		const FVector point = path.Sample(s, &tangent);
		TArray<FOverlapResult> overlaps;
		if (!world->OverlapMultiByObjectType(overlaps, point + FVector(0.f, 0.f, 150.f), FQuat::Identity, objects,
			FCollisionShape::MakeSphere(kRadius), params)) continue;
		for (const FOverlapResult& overlap : overlaps) {
			const AActor* actor = overlap.GetActor();
			if (!actor) continue;
			obstacle.centerS = s;
			obstacle.rearS = s - kRadius;
			obstacle.speed = FMath::Max(0.f, static_cast<float>(FVector::DotProduct(actor->GetVelocity(), tangent)));
			bObstacle = true;
			return;
		}
	}
}

float AVehicleCommandController::ComputeTrafficLimit(AVehicleElement* vehicle, float speed, bool& bOutStopping)
{
	bOutStopping = false;
	UForeverTrafficFrameworkComponent* framework = ownerFramework.Get();
	if (!bEnableTraffic || !framework || !vehicle || !path.IsValid()) return FLT_MAX;

	const float half = GetHalfLength(vehicle);
	const float frontS = pathS + half;
	const float decel = maxBrakeDecel * 0.8f; // 留余量：实际刹车达不到标称减速度
	const float speedForward = FMath::Max(speed, 0.f);
	float limit = FLT_MAX;

	// 1. 同路径前车：Krauss安全速度 v = -bT + sqrt((bT)^2 + vl^2 + 2*b*gap)，保证前车急刹也撞不上。
	FLeader leader;
	const bool bHasLeader = FindLeader(pathS, half, leader);
	if (bHasLeader) {
		const float gap = FMath::Max(0.f, leader.rearS - frontS - standstillGap);
		const float bt = decel * followTimeGap;
		limit = FMath::Min(limit, -bt + FMath::Sqrt(bt * bt + leader.speed * leader.speed + 2.f * decel * gap));
	}

	// 1b. 行人/玩家等不在登记表里的障碍：同样按Krauss提前减速，不能等撞上之后靠推挤。
	ScanObstacles(vehicle, frontS, speed, framework->GetTrafficClock());
	if (bObstacle) {
		const float gap = FMath::Max(0.f, obstacle.rearS - frontS - standstillGap);
		const float bt = decel * followTimeGap;
		limit = FMath::Min(limit, -bt + FMath::Sqrt(bt * bt + obstacle.speed * obstacle.speed + 2.f * decel * gap));
	}

	// 2. 路口：只和连线打交道。进入视距后每junctionRequestInterval请求一次，放行后继续续租，
	//    车尾出了连线终点才Leave；没放行就在停止线前停住。
	JunctionTraffic* junctionTraffic = path.junctions.Num() > 0 ? framework->GetJunctionTraffic() : nullptr;
	if (junctionTraffic) {
		const double now = framework->GetTrafficClock();
		const int64_t entity = JunctionTraffic::MakeEntity(JunctionTraffic::EntityKind::Vehicle, GetUniqueID());
		const float lengthMap = 2.f * half / kVehicleControllerWorldScale;
		for (int32 i = path.junctionCursor; i < path.junctions.Num(); i++) {
			FJunctionMarker& marker = path.junctions[i];
			if (pathS - half > marker.endS) { // 车尾已经出了这条连线
				if (marker.bHeld || marker.bRequested) junctionTraffic->Leave(marker.conn, entity);
				marker.bHeld = marker.bRequested = false;
				if (i == path.junctionCursor) path.junctionCursor++;
				continue;
			}

			const float distToEntry = marker.startS - frontS;
			const float lookDistance = speedForward * speedForward / (2.f * decel) + speedForward * junctionRequestInterval + junctionRequestMargin;
			if (!marker.bHeld && distToEntry > lookDistance) break;
			// 只有队头才请求：我和入口之间还有别的车时，前车自己会请求，我靠跟车限速排队。
			if (!marker.bHeld && bHasLeader && leader.centerS < marker.startS) break;

			if (now >= marker.nextRequest) {
				marker.nextRequest = now + junctionRequestInterval;
				// 出口检查：连线终点之后的车道还剩多少空位（地图单位）。
				float exitFree = 1e9f;
				FLeader ahead;
				if (FindLeader(marker.endS, half, ahead)) exitFree = FMath::Max(0.f, ahead.rearS - marker.endS) / kVehicleControllerWorldScale;
				const bool bGo = junctionTraffic->Request(marker.conn, entity, now, lengthMap, exitFree);
				marker.bRequested = true;
				// 车头已经压进连线了就不再退回去(停在路口里更糟)，当作持有。
				marker.bHeld = bGo || distToEntry < 0.f;
			}
			if (!marker.bHeld) {
				const float distToStop = marker.startS - stopLineMargin - frontS;
				limit = FMath::Min(limit, distToStop <= 0.f ? 0.f : FMath::Sqrt(2.f * decel * distToStop));
				break; // 被挡在这条前面，后面的路口不用看
			}
		}
	}

	bOutStopping = limit < 30.f;
	return limit;
}

// ---------------------------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------------------------

void AVehicleCommandController::Tick(float deltaTime)
{
	Super::Tick(deltaTime);
	CORE_GUARD_BEGIN("AVehicleCommandController::Tick")

	AVehicleElement* vehicle = drivenVehicle.Get();
	if (!vehicle) {
		Destroy();
		return;
	}

	// 玩家放手（下车）后车没有Controller了，自动收回；玩家驾驶/搭乘期间它是玩家的。
	if (!vehicle->GetController()) {
		Possess(vehicle);
	}
	const bool bRiding = vehicle->IsRideMode();
	if (vehicle->GetController() != this && !bRiding) return; // 玩家正在自己开

	UpdateExecMode(vehicle);

	if (commands.IsEmpty() && state == EState::Idle) {
		HoldStill(vehicle);
		return;
	}
	if (state == EState::Idle) {
		StartNextCommand();
		if (state == EState::Idle) {
			HoldStill(vehicle);
			return;
		}
	}

	if (state == EState::Dwelling) {
		HoldStill(vehicle);
		dwellRemaining -= deltaTime;
		if (dwellRemaining <= 0.f) DepartFromDwell();
		return;
	}

	TickDriving(vehicle, deltaTime);
	CORE_GUARD_END
}

void AVehicleCommandController::HoldStill(AVehicleElement* vehicle)
{
	if (bKinematic) {
		kinSpeed = 0.f;
		return;
	}
	const float speed = vehicle->GetForwardSpeed();
	if (FMath::Abs(speed) > kHandbrakeSpeed) {
		// 还在滑行：踩刹车停下来（命令刚清空/刚到站速度还没降完）。
		vehicle->SetDriveInput(0.f, 1.f, 0.f);
		vehicle->SetHandbrake(false);
	}
	else {
		vehicle->SetDriveInput(0.f, 0.f, 0.f);
		vehicle->SetHandbrake(true);
	}
}

void AVehicleCommandController::UpdateExecMode(AVehicleElement* vehicle)
{
	bool bWantPhysics = true;
	if (physicsRangeQuery && !vehicle->IsRideMode()) {
		bWantPhysics = physicsRangeQuery(vehicle->GetActorLocation(), !bKinematic);
	}
	if (bWantPhysics && bKinematic) SwitchToPhysics(vehicle);
	else if (!bWantPhysics && !bKinematic) SwitchToKinematic(vehicle);
}

void AVehicleCommandController::ForcePhysicsMode()
{
	AVehicleElement* vehicle = drivenVehicle.Get();
	if (vehicle && bKinematic) SwitchToPhysics(vehicle);
}

void AVehicleCommandController::SwitchToKinematic(AVehicleElement* vehicle)
{
	kinSpeed = FMath::Max(0.f, vehicle->GetForwardSpeed());
	kinYaw = vehicle->GetActorRotation().Yaw;
	if (USkeletalMeshComponent* mesh = vehicle->GetCarMesh()) {
		const FBoxSphereBounds local = mesh->CalcBounds(FTransform::Identity);
		kinZOffset = FMath::Max(0.f, -(local.Origin.Z - local.BoxExtent.Z));
	}
	if (path.IsValid()) pathS = path.Project(vehicle->GetActorLocation(), false);
	if (bReversing) {
		const FVector axis = FVector(reverseTarget.X - reverseStart.X, reverseTarget.Y - reverseStart.Y, 0.f).GetSafeNormal();
		reverseTravelled = FMath::Max(reverseTravelled, FVector::DotProduct(vehicle->GetActorLocation() - reverseStart, axis));
		kinSpeed = FMath::Min(0.f, vehicle->GetForwardSpeed()); // 倒车时kinSpeed为负
	}
	vehicle->SetKinematicMode(true);
	bKinematic = true;
	ResetDeviationRecovery(); // 运动学严格沿路径走，用不着修正
}

void AVehicleCommandController::SwitchToPhysics(AVehicleElement* vehicle)
{
	bKinematic = false;
	FVector tangent = vehicle->GetActorForwardVector();
	if (path.IsValid()) {
		FVector pos = path.Sample(pathS, &tangent);
		pos.Z += kinZOffset + kDropOnResumeUU;
		vehicle->SetActorLocationAndRotation(pos, FRotator(0.f, tangent.Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	}
	else {
		FVector pos = vehicle->GetActorLocation();
		pos.Z += kDropOnResumeUU;
		vehicle->SetActorLocation(pos, false, nullptr, ETeleportType::TeleportPhysics);
	}
	vehicle->ResumePhysics(tangent * (state == EState::Driving ? kinSpeed : 0.f));
	stuckSeconds = 0.f;
}

void AVehicleCommandController::TickDriving(AVehicleElement* vehicle, float deltaTime)
{
	if (bReversing) {
		TickReversing(vehicle, deltaTime);
		return;
	}
	if (!path.IsValid()) {
		FinishCommand();
		return;
	}
	if (bKinematic) TickDrivingKinematic(vehicle, deltaTime);
	else TickDrivingPhysics(vehicle, deltaTime);
}

void AVehicleCommandController::TickReversing(AVehicleElement* vehicle, float deltaTime)
{
	const FVector axis3 = reverseTarget - reverseStart;
	const FVector axis(axis3.X, axis3.Y, 0.f);
	const float total = axis.Size();
	const FVector dir = axis.GetSafeNormal(); // 倒车方向(车尾朝向)
	const float maxDecel = maxBrakeDecel;

	if (bKinematic) {
		float reverseSpeed = -kinSpeed;
		const float remain = total - reverseTravelled;
		const float targetSpeed = FMath::Clamp(FMath::Sqrt(2.f * maxDecel * FMath::Max(remain, 0.f)), 60.f, kReverseSpeed);
		if (reverseSpeed < targetSpeed) reverseSpeed = FMath::Min(targetSpeed, reverseSpeed + maxAccel * deltaTime);
		else reverseSpeed = FMath::Max(targetSpeed, reverseSpeed - maxDecel * deltaTime);
		reverseTravelled = FMath::Min(total, reverseTravelled + reverseSpeed * deltaTime);
		kinSpeed = -reverseSpeed;

		FVector pos = reverseStart + dir * reverseTravelled;
		pos.Z = FMath::Lerp(reverseStart.Z, reverseTarget.Z, total > 1.f ? reverseTravelled / total : 1.f) + kinZOffset;
		kinYaw = FMath::FixedTurn(kinYaw, reverseYaw, 120.f * deltaTime);
		vehicle->SetActorLocationAndRotation(pos, FRotator(0.f, kinYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (total - reverseTravelled < 5.f) {
			kinSpeed = 0.f;
			FinishReversing(vehicle);
		}
		return;
	}

	const FVector pos = vehicle->GetActorLocation();
	reverseTravelled = FMath::Max(reverseTravelled, FVector::DotProduct(pos - reverseStart, dir));
	const float remain = total - reverseTravelled;
	const float speed = vehicle->GetForwardSpeed(); // 倒车为负
	if (remain < 40.f) {
		FinishReversing(vehicle);
		return;
	}
	if (FMath::Abs(speed) < 20.f && reverseTravelled > 20.f) { // 被挡住退不动：放弃剩下的倒车，直接往前走
		stuckSeconds += deltaTime;
		if (stuckSeconds >= kStuckSeconds) {
			FinishReversing(vehicle);
			return;
		}
	}
	else {
		stuckSeconds = 0.f;
	}

	// 倒车保持直线：车头朝reverseYaw，横向偏差用小角度修正。倒车时打方向的效果和前进相反，所以取负。
	float maxSteer = vehicle->GetMaxSteerAngleDegrees();
	if (maxSteer < 1.f) maxSteer = kDefaultMaxSteerDegrees;
	const FVector noseDir = -dir;
	const FVector right(-noseDir.Y, noseDir.X, 0.f);
	const float crossTrack = FVector::DotProduct(pos - reverseStart, right);
	const float crossAngle = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(crossTrackGain * crossTrack, 300.f)), -20.f, 20.f);
	const float headingError = FMath::FindDeltaAngleDegrees(vehicle->GetActorRotation().Yaw, reverseYaw + crossAngle);
	const float steer = FMath::Clamp(-headingError / maxSteer, -1.f, 1.f);

	const float reverseSpeed = -speed;
	const float targetSpeed = FMath::Clamp(FMath::Sqrt(2.f * maxDecel * FMath::Max(remain, 0.f)), 60.f, kReverseSpeed);
	const float error = targetSpeed - reverseSpeed;
	vehicle->SetHandbrake(false);
	if (error > 0.f) {
		// Chaos的"倒车当刹车"：刹车输入在低速/倒车时就是倒挡油门。
		vehicle->SetDriveInput(0.f, FMath::Clamp(FMath::Max(throttleKp * error, 0.25f), 0.f, 1.f), steer);
	}
	else {
		// 倒车中踩油门就是减速。
		vehicle->SetDriveInput(FMath::Clamp(-brakeKp * error, 0.f, 1.f), 0.f, steer);
	}
}

void AVehicleCommandController::FinishReversing(AVehicleElement* vehicle)
{
	bReversing = false;
	stuckSeconds = 0.f;
	const TArray<FVector> raw = afterReverseRaw;
	const TArray<FEdgeSpan> spans = afterReverseSpans;
	afterReverseRaw.Reset();
	afterReverseSpans.Reset();

	BuildPath(raw);
	if (path.IsValid()) BuildJunctionMarkers(spans);
	if (!path.IsValid()) {
		if (!bKinematic) {
			vehicle->SetDriveInput(0.f, 0.f, 0.f);
			vehicle->SetHandbrake(true);
		}
		OnArrived();
		return;
	}
	pathS = path.Project(vehicle->GetActorLocation(), true);
	state = EState::Driving;
	// 刚倒出车位，车头和导航线本来就差很多：先按正常转向开一段再做偏离检测。
	bRecoverGrace = true;
	recoverSeconds = 0.f;
	recoverAnchor = vehicle->GetActorLocation();
}

void AVehicleCommandController::TickDrivingPhysics(AVehicleElement* vehicle, float deltaTime)
{
	const FVector pos = vehicle->GetActorLocation();
	pathS = FMath::Max(pathS, path.Project(pos, false));
	const float speed = vehicle->GetForwardSpeed();
	const float remain = path.total - pathS;
	// 跟车/路口限速每2帧算一次(按Actor编号错开)，另一帧沿用上次的结果(2026-12-19，OPTIMIZATION.md方案B)：
	// 两帧之间速度变化很小，找前车和路口查询是这里最贵的一块。
	if (!bHasCachedTrafficLimit || (GFrameCounter + GetUniqueID()) % 2 == 0) {
		bool bStopping = false;
		cachedTrafficLimit = ComputeTrafficLimit(vehicle, speed, bStopping);
		cachedTrafficStopping = bStopping;
		bHasCachedTrafficLimit = true;
	}
	const bool bTrafficStopping = cachedTrafficStopping;
	const float trafficLimit = cachedTrafficLimit;
	bTrafficStoppingNow = bTrafficStopping;

	// 到站判定：够近且够慢；或者非常近；或者在终点附近卡住不动。
	if (remain < 40.f || (remain <= arriveDistance && FMath::Abs(speed) < arriveSpeed)) {
		vehicle->SetDriveInput(0.f, 0.f, 0.f);
		vehicle->SetHandbrake(true);
		OnArrived();
		return;
	}
	if (remain < kStuckRemainDistance && FMath::Abs(speed) < 20.f && !bTrafficStopping) { // 被前车/路口挡住不算卡住
		stuckSeconds += deltaTime;
		if (stuckSeconds >= kStuckSeconds) {
			vehicle->SetDriveInput(0.f, 0.f, 0.f);
			vehicle->SetHandbrake(true);
			OnArrived();
			return;
		}
	}
	else {
		stuckSeconds = 0.f;
	}

	// 急弯/掉头转不过来冲出导航线：倒车修正（见.md"偏离修正"）。
	if (TickDeviationRecovery(vehicle, deltaTime, speed, bTrafficStopping)) return;

	// 转向：Stanley（航向误差 + 横向偏差修正），紧贴导航线，偏一点就打方向。
	// 航向参考取前方一小段（lookaheadBase+lookaheadGain*v）处的路径切线，弯道提前开始转。
	float maxSteer = vehicle->GetMaxSteerAngleDegrees();
	if (maxSteer < 1.f) maxSteer = kDefaultMaxSteerDegrees;
	const float preview = lookaheadBase + lookaheadGain * FMath::Max(speed, 0.f);
	// 用前轴位置（不是车中心）判断离导航线多远：前轴才是转向的作用点。
	const FVector frontPos = vehicle->GetFrontAxleLocation();
	const float frontS = path.Project(frontPos, false);
	FVector nearTangent;
	const FVector nearest = path.Sample(frontS, &nearTangent);
	FVector aheadTangent;
	path.Sample(frontS + preview, &aheadTangent);
	const float pathYaw = aheadTangent.Rotation().Yaw;
	const float headingError = FMath::FindDeltaAngleDegrees(vehicle->GetActorRotation().Yaw, pathYaw); // >0：路径在右边
	// 车相对导航线的横向偏差（右为正）；偏右就往左修（负）。
	const FVector right(-nearTangent.Y, nearTangent.X, 0.f);
	const float crossTrack = FVector::DotProduct(frontPos - nearest, right.GetSafeNormal());
	const float crossTrackAngle = FMath::RadiansToDegrees(FMath::Atan2(-crossTrackGain * crossTrack, FMath::Max(speed, 0.f) + 150.f));
	const float steer = FMath::Clamp((headingError + crossTrackAngle) / maxSteer, -1.f, 1.f);

	// 速度：剖面已经包含弯前/站前提前减速；这里只做油门/刹车的P控制。
	const float targetSpeed = FMath::Min(path.SpeedAt(pathS + FMath::Max(speed, 0.f) * 0.3f), trafficLimit);
	if (bTrafficStopping && FMath::Abs(speed) < kHandbrakeSpeed) {
		// 要停住且已经很慢：松刹车拉手刹原地等（同HoldStill，低速踩刹车会挂倒挡）。
		vehicle->SetDriveInput(0.f, 0.f, 0.f);
		vehicle->SetHandbrake(true);
		return;
	}
	// 卡住脱困：想往前开、没人要求停，却几乎不动(撞上树/墙/路边的东西)，过一阵就倒车再走。终点附近交给到站判定。
	if (bEnableDeviationRecovery && !bRecovering && targetSpeed > kBlockedMinTargetSpeed && FMath::Abs(speed) < kBlockedMaxSpeed &&
		remain > 2.f * GetHalfLength(vehicle)) {
		blockedSeconds += deltaTime;
		if (blockedSeconds >= blockedRecoverSeconds) {
			UE_LOG(LogTemp, Log, TEXT("AVehicleCommandController: %s 想开却 %.0f 秒没动，倒车脱困"), *vehicle->GetName(), blockedSeconds);
			BeginRecovery(true);
		}
	}
	else {
		blockedSeconds = 0.f;
	}
	const float error = targetSpeed - speed;
	float throttle = 0.f, brake = 0.f;
	if (error > 0.f) {
		throttle = FMath::Clamp(throttleKp * error, 0.f, 1.f);
	}
	else if (speed > kHandbrakeSpeed) {
		brake = FMath::Clamp(-brakeKp * error, 0.f, 1.f);
	}
	vehicle->SetHandbrake(false);
	vehicle->SetDriveInput(throttle, brake, steer);
}

// ---------------------------------------------------------------------------------------------
// 偏离修正：急弯/掉头时车的最小转弯半径比导航线大，冲出导航线就倒车调整再前进
// ---------------------------------------------------------------------------------------------

void AVehicleCommandController::ResetDeviationRecovery()
{
	bRecovering = false;
	bRecoverGrace = false;
	deviationCheckTimer = 0.f;
	recoverSeconds = 0.f;
	recoverReversed = 0.f;
	recoverStuckSeconds = 0.f;
	bRecoverFromBlocked = false;
	blockedSeconds = 0.f;
}

void AVehicleCommandController::BeginRecovery(bool bBlocked)
{
	bRecovering = true;
	bRecoverGrace = false;
	bRecoverFromBlocked = bBlocked;
	recoverSeconds = 0.f;
	recoverReversed = 0.f;
	recoverStuckSeconds = 0.f;
	blockedSeconds = 0.f;
}

void AVehicleCommandController::MeasureDeviation(AVehicleElement* vehicle, float& outDistance, float& outAngle, float& outAimError) const
{
	const float half = halfLength > 0.f ? halfLength : 250.f;
	const FVector frontPos = vehicle->GetFrontAxleLocation();
	// 只在车附近这一段找：掉头时折返的那条腿离得也很近，投影过去会把夹角算成180°。
	const int32 first = FMath::Max(0, path.cursor - 3);
	const int32 last = path.SegmentAt(pathS + 2.f * half + kDeviationWindow);
	float lateral = 0.f;
	const float frontS = path.ProjectConst(frontPos, first, last, lateral);
	FVector tangent;
	path.Sample(frontS, &tangent);
	const float yaw = vehicle->GetActorRotation().Yaw;
	outDistance = lateral;
	outAngle = FMath::Abs(FMath::FindDeltaAngleDegrees(yaw, tangent.Rotation().Yaw));
	// 瞄点：导航线上前轴投影点再往前一个车身长。车头对准它往前开就能回到导航线上。
	const FVector aim = path.Sample(frontS + FMath::Max(2.f * half, 400.f));
	const FVector toAim(aim.X - frontPos.X, aim.Y - frontPos.Y, 0.f);
	outAimError = toAim.SizeSquared() > 1.f ? FMath::FindDeltaAngleDegrees(yaw, toAim.Rotation().Yaw) : 0.f;
}

bool AVehicleCommandController::TickDeviationRecovery(AVehicleElement* vehicle, float deltaTime, float speed, bool bTrafficStopping)
{
	if (!bEnableDeviationRecovery) {
		bRecovering = bRecoverGrace = false;
		return false;
	}
	const float half = GetHalfLength(vehicle);

	if (!bRecovering) {
		// 刚倒完：先开出一段再检测，不然还没回到导航线就又触发。
		if (bRecoverGrace) {
			recoverSeconds += deltaTime;
			if (FVector::Dist2D(vehicle->GetActorLocation(), recoverAnchor) < recoverGraceDistance && recoverSeconds < kRecoverGraceSeconds) return false;
			bRecoverGrace = false;
		}
		deviationCheckTimer -= deltaTime;
		if (deviationCheckTimer > 0.f) return false;
		deviationCheckTimer = deviationCheckInterval;
		// 排队/等灯时不动它；终点附近交给到站判定（停车位终点前的倒车会和到站打架）。
		if (bTrafficStopping || path.total - pathS < 2.f * half) return false;
		float distance, angle, aimError;
		MeasureDeviation(vehicle, distance, angle, aimError);
		if (distance <= deviationMaxDistance && angle <= deviationMaxAngle) return false;
		BeginRecovery(false);
	}

	recoverSeconds += deltaTime;
	recoverReversed += FMath::Max(0.f, -speed) * deltaTime;
	float distance, angle, aimError;
	MeasureDeviation(vehicle, distance, angle, aimError);

	// 结束条件：车头已经对准瞄点 / 倒够了 / 超时 / 退不动(撞到后面的东西)。还偏的话宽限期后会再触发一次。
	// 卡住脱困触发的：车头本来就对着路，先至少倒 blockedReverseDistance 再看对没对准。
	const bool bReversedEnough = !bRecoverFromBlocked || recoverReversed >= blockedReverseDistance;
	const float maxReverse = bRecoverFromBlocked ? FMath::Max(recoverMaxDistance, blockedReverseDistance) : recoverMaxDistance;
	bool bDone = (bReversedEnough && FMath::Abs(aimError) <= recoverResumeAngle) || recoverReversed >= maxReverse || recoverSeconds >= kRecoverMaxSeconds;
	if (!bDone && FMath::Abs(speed) < 20.f && recoverReversed > 20.f) {
		recoverStuckSeconds += deltaTime;
		bDone = recoverStuckSeconds >= kRecoverStuckSeconds;
	}
	else {
		recoverStuckSeconds = 0.f;
	}
	if (bDone) {
		bRecovering = false;
		bRecoverFromBlocked = false;
		bRecoverGrace = true;
		recoverSeconds = 0.f;
		recoverAnchor = vehicle->GetActorLocation();
		deviationCheckTimer = 0.f;
		stuckSeconds = 0.f;
		return false; // 本帧照常往前开
	}

	float maxSteer = vehicle->GetMaxSteerAngleDegrees();
	if (maxSteer < 1.f) maxSteer = kDefaultMaxSteerDegrees;
	// 往前开要打的方向（>0右）；倒车时打反方向，车头同样往瞄点那边转（三点掉头）。
	const float forwardSteer = FMath::Clamp(2.f * aimError / maxSteer, -1.f, 1.f);
	vehicle->SetHandbrake(false);
	if (speed > 20.f) {
		// 还在往前滑：先刹停。
		vehicle->SetDriveInput(0.f, 1.f, forwardSteer);
		return true;
	}
	const float error = recoverSpeed - (-speed);
	if (error > 0.f) {
		// Chaos的"倒车当刹车"：刹车输入在低速/倒车时就是倒挡油门。
		vehicle->SetDriveInput(0.f, FMath::Clamp(FMath::Max(throttleKp * error, 0.25f), 0.f, 1.f), -forwardSteer);
	}
	else {
		vehicle->SetDriveInput(FMath::Clamp(-brakeKp * error, 0.f, 1.f), 0.f, -forwardSteer);
	}
	return true;
}

void AVehicleCommandController::TickDrivingKinematic(AVehicleElement* vehicle, float deltaTime)
{
	bool bTrafficStopping = false;
	const float trafficLimit = ComputeTrafficLimit(vehicle, kinSpeed, bTrafficStopping);
	bTrafficStoppingNow = bTrafficStopping;
	const float targetSpeed = FMath::Min(path.SpeedAt(pathS), trafficLimit);
	if (kinSpeed < targetSpeed) kinSpeed = FMath::Min(targetSpeed, kinSpeed + maxAccel * deltaTime);
	else kinSpeed = FMath::Max(targetSpeed, kinSpeed - maxBrakeDecel * deltaTime);
	// 离终点很近时给一个最低爬行速度，避免离散积分在终点前停住。
	const float remain = path.total - pathS;
	if (remain > 40.f && kinSpeed < 60.f && trafficLimit >= 60.f) kinSpeed = FMath::Min(60.f, FMath::Max(targetSpeed, 60.f));
	pathS = FMath::Min(path.total, pathS + kinSpeed * deltaTime);

	FVector tangent;
	FVector pos = path.Sample(pathS, &tangent);
	pos.Z += kinZOffset;
	const float targetYaw = tangent.Rotation().Yaw;
	kinYaw = FMath::FixedTurn(kinYaw, targetYaw, 120.f * deltaTime);
	const float horiz = FVector(tangent.X, tangent.Y, 0.f).Size();
	const float pitch = FMath::RadiansToDegrees(FMath::Atan2(tangent.Z, FMath::Max(horiz, KINDA_SMALL_NUMBER)));
	vehicle->SetActorLocationAndRotation(pos, FRotator(pitch, kinYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);

	const float remainNow = path.total - pathS;
	if (remainNow < 5.f || (remainNow <= arriveDistance && kinSpeed < arriveSpeed)) {
		kinSpeed = 0.f;
		OnArrived();
	}
}
