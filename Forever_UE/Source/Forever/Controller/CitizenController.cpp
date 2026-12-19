#include "Controller/CitizenController.h"
#include "Element/ParkedVehicleProxy.h"
#include "Components/BoxComponent.h"

#include "Framework/CoreGuard.h"

#include "Element/CitizenElement.h"
#include "Element/VehicleElement.h"
#include "Framework/ForeverPopulaceFrameworkComponent.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"
#include "traffic/junction.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

#include "populace/citizen.h"
#include "map/room.h"

namespace {
	// 到达路径点的判定阈值(UE单位)——只判水平距离，Z由CharacterMovement自己的地面检测/重力处理，
	// 不需要精确匹配路径点的高度。
	constexpr float kWaypointArrivalThresholdUU = 80.f;
	// 停车场放宽到达距离时，脚底和终点的高差不能超过它(小于地下车库层高350)。
	constexpr float kParkingArrivalMaxDz = 150.f;
	// 地图单位 -> UE单位，同ForeverPopulaceFrameworkComponent.cpp的POPULACE_WORLD_SCALE。
	constexpr float kCitizenWorldScale = 1000.f;

	// ---- 绕车(见.md"绕开停着的车") ----
	constexpr float kDetourStillDistance = 10.f;  // 两次扫描之间车挪动小于它才算停着
	constexpr float kDetourMovedDistance = 50.f;  // 绕行途中车挪动超过它才算开走了
	constexpr float kDetourArrival = 40.f;        // 到达绕行点的水平距离
	constexpr float kDetourProgress = 20.f;       // 比之前最近的距离又近了这么多才算有进展

	// 线段a->b(车的局部坐标)是否穿过以原点为中心、半尺寸half的矩形内部；只贴着边不算。
	bool SegmentCrossesRect(const FVector2D& a, const FVector2D& b, const FVector2D& half) {
		double enter = 0.0, leave = 1.0;
		for (int32 axis = 0; axis < 2; axis++) {
			const double start = a[axis], delta = b[axis] - a[axis], extent = half[axis];
			if (FMath::Abs(delta) < 1e-6) {
				if (FMath::Abs(start) >= extent) return false;
				continue;
			}
			const double t1 = (-extent - start) / delta, t2 = (extent - start) / delta;
			enter = FMath::Max(enter, FMath::Min(t1, t2));
			leave = FMath::Min(leave, FMath::Max(t1, t2));
		}
		return enter < leave;
	}

	// 从start绕过矩形block走到goal的最短拐点(矩形corner的角，corner比block大)，都是车的局部坐标。tried里的方向不用(1=正转，2=反转)。
	// 直着走就不碰车时返回true、没有拐点、turn=0(有方向试过走不通时不算：人可能正卡在车身侧面，直着看碰不到车，得退回去从另一侧绕)；
	// 所有方向都试过了返回false。
	bool PlanAroundRect(FVector2D start, const FVector2D& goal, const FVector2D& block, const FVector2D& corner, int32 tried,
		TArray<FVector2D>& outPoints, int32& outTurn) {
		outPoints.Reset();
		outTurn = 0;
		// 人已经贴在车上：按最近的一条边挪到矩形外面再算，不然从这里出发的每条线都算穿过。
		if (FMath::Abs(start.X) < block.X && FMath::Abs(start.Y) < block.Y) {
			if (block.X - FMath::Abs(start.X) < block.Y - FMath::Abs(start.Y)) start.X = start.X < 0.0 ? -block.X : block.X;
			else start.Y = start.Y < 0.0 ? -block.Y : block.Y;
		}
		if (tried == 0 && !SegmentCrossesRect(start, goal, block)) return true;

		const FVector2D corners[4] = { { corner.X, corner.Y }, { -corner.X, corner.Y }, { -corner.X, -corner.Y }, { corner.X, -corner.Y } };
		double best = TNumericLimits<double>::Max();
		for (int32 first = 0; first < 4; first++) {
			if (SegmentCrossesRect(start, corners[first], block)) continue;
			const int32 turn = FVector2D::CrossProduct(start, corners[first]) >= 0.0 ? 1 : -1;
			if (tried & (turn > 0 ? 1 : 2)) continue;
			double length = FVector2D::Distance(start, corners[first]);
			TArray<FVector2D> points = { corners[first] };
			for (int32 index = first; points.Num() <= 3;) {
				// 换侧时(tried非0)最后一段也得从选定的方向绕过车：车短的话从同一侧的车角就能直接看到目标，
				// 不查方向就会退回车角又从走不通的那一侧过去，来回走不出来。
				const bool bRightSide = tried == 0 || FVector2D::CrossProduct(corners[index], goal) * turn >= 0.0;
				if (bRightSide && !SegmentCrossesRect(corners[index], goal, block)) {
					const double total = length + FVector2D::Distance(corners[index], goal);
					if (total < best) { best = total; outPoints = points; outTurn = turn; }
					break;
				}
				const int32 next = (index + turn + 4) % 4;
				length += FVector2D::Distance(corners[index], corners[next]);
				index = next;
				points.Add(corners[index]);
			}
		}
		return outPoints.Num() > 0;
	}
}

ACitizenController::ACitizenController() {
	// 空闲时不跑Tick：绝大多数市民静止不动，PushCommand时才打开，指令全部做完自己关掉。
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void ACitizenController::OnPossess(APawn* inPawn) {
	Super::OnPossess(inPawn);
	citizenElement = Cast<ACitizenElement>(inPawn);
}

void ACitizenController::OnUnPossess() {
	// 玩家接管/市民销毁：正在走的路作废，还原速度等状态（此时pawn还没被摘走）。
	ClearCommands();
	ReleaseCrosswalk();
	citizenElement.Reset();
	Super::OnUnPossess();
}

void ACitizenController::PushCommand(const FCharacterCommand& command) {
	if (!citizenElement.IsValid()) return;
	commands.Push(command);
	SetActorTickEnabled(true);
}

void ACitizenController::ClearCommands() {
	while (!commands.IsEmpty()) {
		EndCommand(false);
	}
	SetActorTickEnabled(false);
}

Room* ACitizenController::GetCurrentDestination() const {
	const FCharacterCommand* command = commands.Current();
	return (command && bCommandStarted) ? command->room : nullptr;
}

bool ACitizenController::RetargetFlee(Citizen* target) {
	FCharacterCommand* command = commands.Current();
	if (!command || command->type != FCharacterCommand::EType::Flee) return false;
	command->fleeTarget = target;
	return true;
}

bool ACitizenController::GetCurrentGreenDestination(Green*& outGreen, int32& outCircle) const {
	const FCharacterCommand* command = commands.Current();
	if (!command || !bCommandStarted || !command->green) return false;
	outGreen = command->green;
	outCircle = command->greenCircle;
	return true;
}

bool ACitizenController::GetRemainingWaypoints(TArray<FVector>& outWaypoints, Room*& outDestination, Green** outGreen, int32* outGreenCircle) const {
	const FCharacterCommand* command = commands.Current();
	ACitizenElement* element = citizenElement.Get();
	if (!command || !element || command->type != FCharacterCommand::EType::FollowPath || (!command->room && !command->green)) return false;
	outWaypoints.Reset();
	// 路径点是脚底高度（行人图节点在地面上），Actor位置是胶囊体中心，要减掉半高，否则折线/交还Core的路径会整体抬高。
	outWaypoints.Add(element->GetActorLocation() - FVector(0.f, 0.f, element->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	for (int32 i = bCommandStarted ? waypointIndex : 0; i < command->waypoints.Num(); i++) {
		outWaypoints.Add(command->waypoints[i]);
	}
	outDestination = command->room;
	if (outGreen) *outGreen = command->green;
	if (outGreenCircle) *outGreenCircle = command->greenCircle;
	return true;
}

void ACitizenController::BeginCommand(FCharacterCommand& command) {
	ACitizenElement* element = citizenElement.Get();
	if (!element) return;

	if (command.type == FCharacterCommand::EType::GoToRoom) {
		TArray<FVector> planned;
		UForeverPopulaceFrameworkComponent* framework = element->GetFramework();
		if (!framework || !framework->PlanWalkPath(element->GetCitizen(), command.room, element->GetActorLocation(), planned)) {
			EndCommand(false);
			return;
		}
		command.type = FCharacterCommand::EType::FollowPath;
		command.waypoints = MoveTemp(planned);
	}

	if (command.type == FCharacterCommand::EType::Flee) {
		// 起点：离市民最近的行人导航线，在两个端点里选更背离目标的；再提前选好下一个节点。
		UForeverPopulaceFrameworkComponent* framework = element->GetFramework();
		ACitizenElement* targetElement = (framework && command.fleeTarget) ? framework->FindActiveCitizen(command.fleeTarget) : nullptr;
		FVector start;
		int32 node = -1, prev = -1;
		const FVector feet = element->GetActorLocation();
		if (!targetElement || !command.fleeTarget->IsActive()) {
			fleeEndReason = "lost";
			EndCommand(false);
			return;
		}
		fleeTargetLocation = targetElement->GetActorLocation();
		command.waypoints.Reset();
		if (!framework->PlanFleeStart(feet, fleeTargetLocation, start, node, prev)) {
			fleeEndReason = "far";
			EndCommand(false);
			return;
		}
		command.waypoints.Add(start);
		fleeTailNode = node;
		fleePrevNode = prev;
		fleeCheckTimer = 0.25f;
		ExtendFlee(command);
	}

	if (command.waypoints.Num() == 0) {
		EndCommand(false);
		return;
	}

	bCommandStarted = true;
	waypointIndex = 0;
	ClearDetour(true);
	detourScanTimer = FMath::FRand() * detourScanInterval; // 错开，免得同时出发的人总在同一帧扫
	wanderPhase = FMath::FRand() * UE_TWO_PI; // 每条路线重抽，不能放构造函数（实例会拷贝CDO的值，所有人相位相同）

	UCharacterMovementComponent* movement = element->GetCharacterMovement();
	savedMaxWalkSpeed = movement->MaxWalkSpeed;
	movement->MaxWalkSpeed = savedMaxWalkSpeed * command.speedScale;
	movement->SetMovementMode(MOVE_Walking);
	if (command.bExemptDespawn) element->SetDespawnExempt(true);
}

void ACitizenController::EndCommand(bool arrived) {
	FCharacterCommand* current = commands.Current();
	if (!current) return;
	ReleaseCrosswalk();
	ClearDetour(true);
	FCharacterCommand finished = *current;
	const char* fleeReason = fleeEndReason; // 取走：EndCommand里面可能再被脚本事件重入
	fleeEndReason = nullptr;

	ACitizenElement* element = citizenElement.Get();
	if (bCommandStarted && element) {
		UCharacterMovementComponent* movement = element->GetCharacterMovement();
		if (savedMaxWalkSpeed > 0.f) movement->MaxWalkSpeed = savedMaxWalkSpeed;
		if (finished.bExemptDespawn) element->SetDespawnExempt(false);
		// 玩家已经接管时不能把移动模式切回MOVE_None（PossessedBy刚把它设成Walking）。
		if (element->GetController() == this) movement->SetMovementMode(MOVE_None);
	}
	savedMaxWalkSpeed = 0.f;
	bCommandStarted = false;
	waypointIndex = 0;

	commands.Advance();
	if (commands.IsEmpty()) SetActorTickEnabled(false);

	UForeverPopulaceFrameworkComponent* framework = element ? element->GetFramework() : nullptr;
	Citizen* citizen = element ? element->GetCitizen() : nullptr;
	if (!framework || !citizen) return;
	if (finished.type == FCharacterCommand::EType::Flee) {
		// 逃跑结束：自己判定的原因优先；路径选不下去(arrived)算far，被清空/取代(其余)算interrupted。
		framework->NotifyFleeEnded(citizen, fleeReason ? fleeReason : (arrived ? "far" : "interrupted"));
		return;
	}
	if (arrived && finished.room) {
		framework->NotifyArrived(citizen, finished.room);
	}
	else if (arrived && finished.green) {
		framework->NotifyArrivedGreen(citizen, finished.green, finished.greenCircle);
	}
}

bool ACitizenController::ExtendFlee(FCharacterCommand& command) {
	ACitizenElement* element = citizenElement.Get();
	UForeverPopulaceFrameworkComponent* framework = element ? element->GetFramework() : nullptr;
	if (!framework) return false;
	FVector point;
	int32 node = -1, prev = -1;
	if (!framework->PlanFleeNext(fleeTailNode, fleePrevNode, fleeTargetLocation, point, node, prev)) return false;
	command.waypoints.Add(point);
	fleeTailNode = node;
	fleePrevNode = prev;
	return true;
}

void ACitizenController::ExtendFleeAhead(FCharacterCommand& command) {
	while (command.waypoints.Num() < waypointIndex + 2) {
		if (!ExtendFlee(command)) break;
	}
}

bool ACitizenController::TickFlee(ACitizenElement* element, FCharacterCommand& command, float deltaTime) {
	fleeTurnCooldown -= deltaTime;
	fleeCheckTimer -= deltaTime;
	if (fleeCheckTimer > 0.f) return false;
	fleeCheckTimer = 0.25f;

	UForeverPopulaceFrameworkComponent* framework = element->GetFramework();
	ACitizenElement* targetElement = (framework && command.fleeTarget) ? framework->FindActiveCitizen(command.fleeTarget) : nullptr;
	if (!targetElement || !command.fleeTarget->IsActive()) {
		fleeEndReason = "lost"; // 目标被销毁(流式销毁/死亡/离城)
		EndCommand(false);
		return true;
	}
	fleeTargetLocation = targetElement->GetActorLocation();
	if (framework && framework->IsFleeRangeExceeded(element->GetActorLocation())) {
		fleeEndReason = "far"; // 跑出实例化距离阈值
		EndCommand(false);
		return true;
	}

	// 检查跑的方向：当前前进方向(指向下一个路点)和"市民→目标"连线的夹角小于90度，说明已经在朝目标跑了(目标绕过来了/
	// 路线拐向了目标)，立刻掉头：以现在的位置重新选最近的行人线、取背离目标的端点，路径点整个换掉。
	// 正在过横道时不掉头(横道占用要先放掉再转，等过完)。
	if (fleeTurnCooldown <= 0.f && !crossing && command.waypoints.IsValidIndex(waypointIndex)) {
		const FVector here = element->GetActorLocation();
		FVector heading = command.waypoints[waypointIndex] - here;
		FVector toTarget = fleeTargetLocation - here;
		heading.Z = 0.f;
		toTarget.Z = 0.f;
		if (heading.Normalize() && toTarget.Normalize() && FVector::DotProduct(heading, toTarget) > 0.f) {
			FVector start;
			int32 node = -1, prev = -1;
			if (framework && framework->PlanFleeStart(here, fleeTargetLocation, start, node, prev)) {
				ReleaseCrosswalk();
				ClearDetour(true);
				command.waypoints.Reset();
				command.waypoints.Add(start);
				fleeTailNode = node;
				fleePrevNode = prev;
				waypointIndex = 0;
				ExtendFlee(command);
				fleeTurnCooldown = 0.75f;
			}
		}
	}
	return false;
}

void ACitizenController::ReleaseCrosswalk() {
	if (crossing || pendingCrossing) {
		ACitizenElement* element = citizenElement.Get();
		UForeverPopulaceFrameworkComponent* populace = element ? element->GetFramework() : nullptr;
		AActor* owner = populace ? populace->GetOwner() : nullptr;
		UForeverTrafficFrameworkComponent* traffic = owner ? owner->FindComponentByClass<UForeverTrafficFrameworkComponent>() : nullptr;
		JunctionTraffic* junctionTraffic = traffic ? traffic->GetJunctionTraffic() : nullptr;
		if (junctionTraffic) {
			const int64_t entity = JunctionTraffic::MakeEntity(JunctionTraffic::EntityKind::Pedestrian, GetUniqueID());
			if (crossing) junctionTraffic->Leave(crossing, entity);
			if (pendingCrossing) junctionTraffic->Leave(pendingCrossing, entity);
		}
	}
	crossing = nullptr;
	pendingCrossing = nullptr;
	crossingEndIndex = -1;
	pendingCheckedIndex = -1;
}

bool ACitizenController::GateCrosswalk(ACitizenElement* element, const FCharacterCommand& command, const FVector& toTarget) {
	UForeverPopulaceFrameworkComponent* populace = element->GetFramework();
	AActor* owner = populace ? populace->GetOwner() : nullptr;
	UForeverTrafficFrameworkComponent* traffic = owner ? owner->FindComponentByClass<UForeverTrafficFrameworkComponent>() : nullptr;
	JunctionTraffic* junctionTraffic = traffic ? traffic->GetJunctionTraffic() : nullptr;
	if (!junctionTraffic) return false;

	const double now = traffic->GetTrafficClock();
	const int64_t entity = JunctionTraffic::MakeEntity(JunctionTraffic::EntityKind::Pedestrian, GetUniqueID());

	// 正在过横道：续租；走过横道终点就放行。
	if (crossing) {
		if (waypointIndex > crossingEndIndex) {
			junctionTraffic->Leave(crossing, entity);
			crossing = nullptr;
			crossingEndIndex = -1;
		}
		else {
			if (now >= nextCrossingRequest) {
				nextCrossingRequest = now + crossingRequestInterval;
				junctionTraffic->Request(crossing, entity, now, 0.f, 1e9f);
			}
			return false;
		}
	}

	// 下一段(当前目标点 -> 再下一个点)是横道吗：每个目标点只匹配一次。
	if (pendingCheckedIndex != waypointIndex) {
		if (pendingCrossing) junctionTraffic->Leave(pendingCrossing, entity);
		pendingCrossing = nullptr;
		pendingCheckedIndex = waypointIndex;
		if (waypointIndex + 1 < command.waypoints.Num()) {
			const FVector& a = command.waypoints[waypointIndex];
			const FVector& b = command.waypoints[waypointIndex + 1];
			pendingCrossing = junctionTraffic->FindCrosswalk(a.X / kCitizenWorldScale, a.Y / kCitizenWorldScale, b.X / kCitizenWorldScale, b.Y / kCitizenWorldScale);
		}
	}
	if (!pendingCrossing) return false;

	const float distance = toTarget.Size();
	if (distance > crossingRequestDistance) return false;
	if (now >= nextCrossingRequest) {
		nextCrossingRequest = now + crossingRequestInterval;
		if (junctionTraffic->Request(pendingCrossing, entity, now, 0.f, 1e9f)) {
			crossing = pendingCrossing;
			crossingEndIndex = waypointIndex + 1;
			pendingCrossing = nullptr;
			return false;
		}
	}
	return distance <= crossingWaitDistance; // 没放行：走到路沿就停，别再往前
}

void ACitizenController::ClearDetour(bool bForget) {
	detourPoints.Reset();
	detourIndex = 0;
	detourWaypoint = -1;
	bDetourToSide = bDetourHold = false;
	detourBestDistance = FLT_MAX;
	detourStuckTimer = 0.f;
	if (bForget) {
		detourVehicle.Reset();
		detourTried = 0;
		detourCooldown = 0.f;
	}
}

AActor* ACitizenController::FindVehicleAhead(const ACitizenElement* element, const FVector& direction, float distance) const {
	const UCapsuleComponent* capsule = element->GetCapsuleComponent();
	const FVector start = element->GetActorLocation();
	TArray<FHitResult> hits;
	FCollisionQueryParams params(SCENE_QUERY_STAT(CitizenVehicleScan), false, element);
	GetWorld()->SweepMultiByObjectType(hits, start, start + direction * distance, FQuat::Identity, FCollisionObjectQueryParams(ECC_Vehicle),
		FCollisionShape::MakeCapsule(capsule->GetScaledCapsuleRadius(), capsule->GetScaledCapsuleHalfHeight()), params);
	for (const FHitResult& hit : hits) {
		AVehicleElement* vehicle = Cast<AVehicleElement>(hit.GetActor());
		if (vehicle && vehicle->IsRoadVehicle()) return vehicle;
		// 停车替身(停着没人用的车，见ParkedVehicleProxy.md)同样要绕。
		if (AParkedVehicleProxy* proxy = Cast<AParkedVehicleProxy>(hit.GetActor())) return proxy;
	}
	return nullptr;
}

void ACitizenController::ScanDetour(ACitizenElement* element, FCharacterCommand& command) {
	const FVector here = element->GetActorLocation();
	FVector toWaypoint = command.waypoints[waypointIndex] - here;
	toWaypoint.Z = 0.f;
	const float distance = toWaypoint.Size();
	AActor* ahead = distance > 1.f ? FindVehicleAhead(element, toWaypoint / distance, FMath::Min(detourLookahead, distance)) : nullptr;

	if (detourPoints.Num() > 0) {
		// 绕行途中：车没挪就照走；车开走了、去路也通了才提前结束。
		const AActor* vehicle = detourVehicle.Get();
		const bool bMoved = !vehicle || FVector::Dist2D(vehicle->GetActorLocation(), detourVehicleLocation) > kDetourMovedDistance;
		const bool bSkip = bDetourToSide && !pendingCrossing && waypointIndex + 1 < command.waypoints.Num(); // 等到横道放行，可以跳过被压着的点了
		if ((bMoved && !ahead) || (bDetourHold && bMoved) || bSkip) ClearDetour(false);
		else return;
	}
	// 有一侧走不通时人多半卡在车身侧面，直着往前看碰不到车：只要车没挪，还是绕它。
	if (!ahead && detourTried != 0 && detourVehicle.IsValid()
		&& FVector::Dist2D(detourVehicle->GetActorLocation(), detourVehicleLocation) < kDetourStillDistance) ahead = detourVehicle.Get();
	if (!ahead) {
		detourVehicle.Reset();
		detourTried = 0;
		return;
	}
	// 只绕停着的车：连续两次扫到同一辆、位置没变才算停着。还在动的车自己会为行人刹停。
	const bool bStill = detourVehicle.Get() == ahead && FVector::Dist2D(ahead->GetActorLocation(), detourVehicleLocation) < kDetourStillDistance;
	if (detourVehicle.Get() != ahead) detourTried = 0;
	detourVehicle = ahead;
	detourVehicleLocation = ahead->GetActorLocation();
	if (!bStill) return;
	// 车身在自己朝向下的矩形(带缩放，不带位置旋转)，下面都在这个局部坐标里算。真车用车身骨骼网格，停车替身用它的碰撞盒。
	FBoxSphereBounds bounds;
	FTransform frame;
	if (const AVehicleElement* car = Cast<AVehicleElement>(ahead)) {
		USkeletalMeshComponent* mesh = car->GetCarMesh();
		if (!mesh) return;
		bounds = mesh->CalcBounds(FTransform(FQuat::Identity, FVector::ZeroVector, mesh->GetComponentScale()));
		frame = FTransform(FRotator(0.f, mesh->GetComponentRotation().Yaw, 0.f), mesh->GetComponentLocation());
	}
	else if (const AParkedVehicleProxy* proxy = Cast<AParkedVehicleProxy>(ahead)) {
		const UBoxComponent* body = proxy->GetBodyBox();
		bounds = FBoxSphereBounds(body->GetRelativeLocation(), body->GetUnscaledBoxExtent(), body->GetUnscaledBoxExtent().Size());
		frame = FTransform(FRotator(0.f, proxy->GetActorRotation().Yaw, 0.f), proxy->GetActorLocation());
	}
	else {
		return;
	}
	const FVector2D origin(bounds.Origin.X, bounds.Origin.Y);
	auto ToLocal = [&](const FVector& world) { return FVector2D(frame.InverseTransformPositionNoScale(world)) - origin; };
	auto ToWorld = [&](const FVector2D& local) { return frame.TransformPositionNoScale(FVector(local + origin, 0.f)); };
	const float radius = element->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector2D body(bounds.BoxExtent.X, bounds.BoxExtent.Y);
	const FVector2D block = body + FVector2D(radius + 5.f);
	const FVector2D corner = body + FVector2D(radius + detourClearance);

	FVector2D goal = ToLocal(command.waypoints[waypointIndex]);
	const bool bCovered = FMath::Abs(goal.X) < block.X && FMath::Abs(goal.Y) < block.Y;
	if (bCovered) {
		// 目标点被车压着：后面还有路就跳过它(横道起点还没放行时不能跳，不然就闯过去了)，下次扫描再按下一个点绕；
		// 否则到车身侧面等车走，不站在车头车尾，免得车一直让着走不了。
		if (!pendingCrossing && waypointIndex + 1 < command.waypoints.Num()) {
			waypointIndex++;
			if (command.type == FCharacterCommand::EType::Flee) ExtendFleeAhead(command);
			return;
		}
		goal.X = FMath::Clamp(goal.X, -body.X, body.X);
		const bool bLeft = (ToLocal(here).Y < 0.0) != (detourTried != 0); // 这一侧走不通就去对面
		goal.Y = bLeft ? -corner.Y : corner.Y;
	}

	TArray<FVector2D> points;
	if (!PlanAroundRect(ToLocal(here), goal, block, corner, detourTried, points, detourTurn)) {
		// 两边都试过了：先照原来的走法直走，过一阵再试。
		detourTried = 0;
		detourCooldown = detourRetrySeconds;
		return;
	}
	if (bCovered) points.Add(goal);
	for (const FVector2D& point : points) detourPoints.Add(ToWorld(point));
	detourWaypoint = waypointIndex;
	bDetourToSide = bCovered;
}

bool ACitizenController::TickDetour(ACitizenElement* element, FCharacterCommand& command, FVector& toTarget, float deltaTime) {
	if (detourPoints.Num() > 0 && detourWaypoint != waypointIndex) ClearDetour(false);
	detourCooldown = FMath::Max(0.f, detourCooldown - deltaTime);
	detourScanTimer -= deltaTime;
	if (detourScanTimer <= 0.f && detourCooldown <= 0.f) {
		detourScanTimer = detourScanInterval;
		const int32 previous = waypointIndex;
		ScanDetour(element, command);
		if (waypointIndex != previous) return true; // 跳过了被压着的点：这一帧不动，下一帧按新的点算方向、查横道
	}
	if (detourPoints.Num() == 0) return false;
	if (bDetourHold) return true;

	const FVector here = element->GetActorLocation();
	// 跑得快时一帧能迈过到达圈，圈至少有一帧的位移那么大。
	const float arrival = FMath::Max(kDetourArrival, element->GetVelocity().Size2D() * deltaTime);
	while (FVector::Dist2D(detourPoints[detourIndex], here) <= arrival) {
		detourBestDistance = FLT_MAX;
		detourStuckTimer = 0.f;
		if (++detourIndex < detourPoints.Num()) continue;
		if (bDetourToSide) {
			detourIndex = detourPoints.Num() - 1;
			bDetourHold = true;
			return true;
		}
		// 绕过去了：接着朝原来的路径点走。
		ClearDetour(false);
		detourTried = 0;
		return false;
	}

	FVector toPoint = detourPoints[detourIndex] - here;
	toPoint.Z = 0.f;
	const float distance = toPoint.Size();
	if (distance < detourBestDistance - kDetourProgress) {
		detourBestDistance = distance;
		detourStuckTimer = 0.f;
	}
	else if ((detourStuckTimer += deltaTime) >= detourStuckSeconds) {
		// 这一侧有墙/护栏之类走不过去：记下来，下次扫描换另一侧。
		detourTried |= detourTurn > 0 ? 1 : 2;
		ClearDetour(false);
		return false;
	}
	toTarget = toPoint;
	return false;
}

float ACitizenController::ArrivalDistance(const ACitizenElement* element, const FCharacterCommand& command) const {
	if (waypointIndex != command.waypoints.Num() - 1 || !command.room || command.room->GetParkingSlots().empty()) return kWaypointArrivalThresholdUU;
	// 平时不看高度，但圈放大后要排除还在上下一层(楼梯、坡道上)的情况。
	const float feet = element->GetActorLocation().Z - element->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (FMath::Abs(command.waypoints[waypointIndex].Z - feet) > kParkingArrivalMaxDz) return kWaypointArrivalThresholdUU;
	return FMath::Max(kWaypointArrivalThresholdUU, parkingArrivalDistance);
}

void ACitizenController::Tick(float deltaTime) {
	Super::Tick(deltaTime);
	CORE_GUARD_BEGIN("ACitizenController::Tick")

	ACitizenElement* element = citizenElement.Get();
	FCharacterCommand* command = commands.Current();
	if (!element || !command) {
		SetActorTickEnabled(false);
		return;
	}

	if (!bCommandStarted) {
		BeginCommand(*command);
		command = commands.Current();
		if (!bCommandStarted || !command) return;
	}

	if (command->type == FCharacterCommand::EType::Flee && TickFlee(element, *command, deltaTime)) return;

	if (waypointIndex >= command->waypoints.Num()) {
		EndCommand(true);
		return;
	}

	FVector toTarget = command->waypoints[waypointIndex] - element->GetActorLocation();
	toTarget.Z = 0.f;
	if (toTarget.SizeSquared() <= FMath::Square(ArrivalDistance(element, *command))) {
		waypointIndex++;
		if (command->type == FCharacterCommand::EType::Flee) ExtendFleeAhead(*command);
		if (waypointIndex >= command->waypoints.Num()) EndCommand(true);
		return;
	}

	if (GateCrosswalk(element, *command, toTarget)) return; // 路口没放行：原地等
	if (TickDetour(element, *command, toTarget, deltaTime)) return; // 绕开停着的车；true=在车边等

	FVector direction = toTarget.GetSafeNormal();
	if (wanderAmplitude > 0.f && detourPoints.Num() == 0) {
		const float fade = FMath::Clamp(toTarget.Size() / FMath::Max(wanderFadeDistance, 1.f), 0.f, 1.f);
		const float sway = FMath::Sin(GetWorld()->GetTimeSeconds() * wanderFrequency + wanderPhase) * wanderAmplitude * fade;
		direction = (direction + FVector(-direction.Y, direction.X, 0.f) * sway).GetSafeNormal();
	}
	element->AddMovementInput(direction, 1.f);
	CORE_GUARD_END
}
