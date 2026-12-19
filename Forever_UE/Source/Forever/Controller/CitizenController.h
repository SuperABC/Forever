#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Controller/CommandQueue.h"

#include "CitizenController.generated.h"

class ACitizenElement;
class AVehicleElement;
class Room;
class Green;
class Citizen;
class Connection;
class JunctionTraffic;
class UForeverTrafficFrameworkComponent;

// 人物Controller的一条指令。
struct FCharacterCommand
{
	enum class EType
	{
		// 沿waypoints（UE世界坐标）逐点走过去，走完回调framework->NotifyArrived(citizen, room)。
		FollowPath,
		// Controller自己向framework要一条从当前位置到room的行人路径再走（见UForeverPopulaceFrameworkComponent::PlanWalkPath）。
		GoToRoom,
		// 逃跑：沿行人导航线逐个节点远离fleeTarget，没有路线序列(waypoints是边走边追加的，始终比当前目标点多提前一个)，
		// 直到跑出销毁距离阈值(far)或目标没了(lost)，被别的指令取代/清空算interrupted，结束时回调framework->NotifyFleeEnded。
		Flee,
	};

	EType type = EType::FollowPath;
	TArray<FVector> waypoints;
	Room* room = nullptr;
	Green* green = nullptr;       // FollowPath目的地是绿化区的圆(此时room为空)，走完回调framework->NotifyArrivedGreen
	int32 greenCircle = -1;
	float speedScale = 1.f;       // 走路速度倍率
	bool bExemptDespawn = false;  // 执行期间不被距离流式销毁
	Citizen* fleeTarget = nullptr; // 仅Flee：要远离的市民

	static FCharacterCommand MakeFollowPath(const TArray<FVector>& inWaypoints, Room* inRoom)
	{
		FCharacterCommand command;
		command.type = EType::FollowPath;
		command.waypoints = inWaypoints;
		command.room = inRoom;
		return command;
	}

	static FCharacterCommand MakeFollowPathToGreen(const TArray<FVector>& inWaypoints, Green* inGreen, int32 inCircle)
	{
		FCharacterCommand command;
		command.type = EType::FollowPath;
		command.waypoints = inWaypoints;
		command.green = inGreen;
		command.greenCircle = inCircle;
		return command;
	}

	static FCharacterCommand MakeFlee(Citizen* inTarget, float inSpeedScale)
	{
		FCharacterCommand command;
		command.type = EType::Flee;
		command.fleeTarget = inTarget;
		command.speedScale = inSpeedScale;
		command.bExemptDespawn = true; // 逃跑中不被距离销毁(逃出阈值时自己结束)，也不被卡住检测强制交回Core
		return command;
	}

	static FCharacterCommand MakeGoToRoom(Room* inRoom)
	{
		FCharacterCommand command;
		command.type = EType::GoToRoom;
		command.room = inRoom;
		return command;
	}
};

// 一个ACitizenElement的"自主行动"Controller：只在市民被spawn期间存在（ACitizenElement::Init里创建并
// Possess，EndPlay里销毁），市民被流式销毁时它跟着销毁，正在执行的指令/路径一并消失。
// 玩家占有市民时引擎会让出这个Controller（OnUnPossess里清空指令），玩家放手后由ACitizenElement重新Possess。
// 移动：每帧朝当前路径点AddMovementInput，只判水平距离（不用UPathFollowingComponent，它的到达判定
// 含竖直方向，会因为行人图节点Z和胶囊体脚底对不上而原地打转，见CitizenElement.md）。空闲时关Tick。
UCLASS()
class FOREVER_API ACitizenController : public AAIController
{
	GENERATED_BODY()

public:
	ACitizenController();

	// 追加一条指令；之前是空闲的话立刻开始执行。
	void PushCommand(const FCharacterCommand& command);
	// 清空全部指令并还原市民状态（速度/免销毁标记/移动模式）。
	void ClearCommands();
	bool HasCommands() const { return !commands.IsEmpty(); }
	// 当前正在走的指令的目标房间，没有则nullptr（存档时用来把走路中的市民记成"已经到了"）。
	Room* GetCurrentDestination() const;
	// 当前FollowPath指令的剩余路径（世界坐标，第一个点是市民当前位置）和目标房间。没有可走的指令返回false。
	// 市民被流式销毁时用它把行进交还给Core（Citizen::BeginWalk/BeginWalkToGreen），"你在去哪"折线也用它。
	// 目的地是绿化区时outDestination为空、outGreen/outGreenCircle有值(不关心绿化区的调用方可以不传后两个，但这时要自己判断返回true且outDestination为空的情况)。
	bool GetRemainingWaypoints(TArray<FVector>& outWaypoints, Room*& outDestination, Green** outGreen = nullptr, int32* outGreenCircle = nullptr) const;
	// 当前正在走的指令的目的地是绿化区的圆时返回true。
	bool GetCurrentGreenDestination(Green*& outGreen, int32& outCircle) const;
	// 当前指令正在逃跑时把要远离的目标换成target(不重新开始、不发事件)并返回true；否则返回false。
	bool RetargetFlee(Citizen* target);

	virtual void OnPossess(APawn* inPawn) override;
	virtual void OnUnPossess() override;
	virtual void Tick(float deltaTime) override;

private:
	// 过马路的路口通行：走到人行横道前向路口请求，没放行就在路沿等，放行后走过去，过完Leave。
	// 返回true=这一帧要原地等。waypoints是节点坐标串，这里靠坐标匹配JunctionTraffic里的人行横道连线。
	bool GateCrosswalk(ACitizenElement* element, const FCharacterCommand& command, const FVector& toTarget);
	void ReleaseCrosswalk();

	// 绕开停着的车：车被行人挡住会一直停着让行、不会倒车，行人沿直线走就会和它顶住，所以由行人绕，见CitizenController.md。
	// 绕行时把toTarget换成朝当前绕行点的方向；返回true=这一帧原地等(目标点被车压着，已经走到车边)。
	// 绕行点不进command.waypoints：过横道判定、交还Core、存档都按原来的路径点下标算。
	bool TickDetour(ACitizenElement* element, FCharacterCommand& command, FVector& toTarget, float deltaTime);
	void ScanDetour(ACitizenElement* element, FCharacterCommand& command);
	// 朝direction方向distance以内有没有在路网上跑的载具(IsRoadVehicle)挡着。
	// 前方挡路的车：真车(AVehicleElement，只认路网车辆)或停车替身(AParkedVehicleProxy)。
	AActor* FindVehicleAhead(const ACitizenElement* element, const FVector& direction, float distance) const;
	// 结束这次绕行；bForget=连"哪辆车挡着、哪边试过"也忘掉(换路线/指令结束时)。
	void ClearDetour(bool bForget);

	// 逃跑：每0.25秒检查结束条件和跑向(跑向目标就立刻掉头)，返回true=这条指令已经结束(command失效)。
	bool TickFlee(ACitizenElement* element, FCharacterCommand& command, float deltaTime);
	// 从当前尾节点再选一个更背离目标的节点追加成路径点，选不出来返回false。
	bool ExtendFlee(FCharacterCommand& command);
	// 保证路径点始终比当前目标点多提前一个(跨过横道的判定要看下一个点)。
	void ExtendFleeAhead(FCharacterCommand& command);

	void BeginCommand(FCharacterCommand& command);
	// 离当前路径点多近算到达(水平距离)：一般是固定的小圈；最后一个点、而且目的房间有车位时放宽到parkingArrivalDistance。
	float ArrivalDistance(const ACitizenElement* element, const FCharacterCommand& command) const;
	// arrived=true 表示走到了终点；false 表示被打断。
	void EndCommand(bool arrived);

	TCommandQueue<FCharacterCommand> commands;
	TWeakObjectPtr<ACitizenElement> citizenElement;

	bool bCommandStarted = false;
	int32 waypointIndex = 0;
	float savedMaxWalkSpeed = 0.f;

	// 逃跑状态：路径尾节点和它的"前一个节点"(下一步不回头)，目标最近一次检查到的位置，检查计时，结束原因(空=按arrived判断)。
	int32 fleeTailNode = -1;
	int32 fleePrevNode = -1;
	FVector fleeTargetLocation = FVector::ZeroVector;
	float fleeCheckTimer = 0.f;
	float fleeTurnCooldown = 0.f; // 掉头之后的冷却(秒)，避免在两个都朝向目标的端点之间来回抖
	const char* fleeEndReason = nullptr;

	// 前进方向的横向扰动：相向而行的两个人沿同一条线对撞时会顶牛，每个人加一个随时间缓慢摆动的横向分量
	// （相位每人随机），两人摆到不同侧就错开了。amplitude是横向分量占前进分量的比例（0=关闭），
	// 离当前路径点不到wanderFadeDistance（UE单位）时线性衰减到0，保证能走进到达判定圈。
	UPROPERTY(EditAnywhere, Category = "Citizen|Steering")
	float wanderAmplitude = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Citizen|Steering")
	float wanderFrequency = 1.2f; // 弧度/秒

	UPROPERTY(EditAnywhere, Category = "Citizen|Steering")
	float wanderFadeDistance = 250.f;

	float wanderPhase = 0.f;

	// 人行横道通行状态：crossing非空=正持有这条横道(每requestInterval续租)，走到crossingEndIndex这个路径点后Leave。
	const Connection* crossing = nullptr;
	int32 crossingEndIndex = -1;
	const Connection* pendingCrossing = nullptr; // 下一段是横道，还没放行
	int32 pendingCheckedIndex = -1;              // pendingCrossing是为哪个路径点算的
	double nextCrossingRequest = 0.0;

	UPROPERTY(EditAnywhere, Category = "Citizen|Traffic")
	float crossingRequestDistance = 350.f; // 离横道起点多近开始请求(UE单位)
	UPROPERTY(EditAnywhere, Category = "Citizen|Traffic")
	float crossingWaitDistance = 120.f;    // 没放行时停在离横道起点多近
	UPROPERTY(EditAnywhere, Category = "Citizen|Traffic")
	float crossingRequestInterval = 0.1f;  // 交通时钟秒

	// 绕车状态。detourPoints非空=正在绕；bDetourHold=目标点被车压着，已经走到车边等它走。
	TArray<FVector> detourPoints;
	int32 detourIndex = 0;
	int32 detourWaypoint = -1;          // 这次绕行是为哪个路径点做的，路径点变了就作废
	bool bDetourToSide = false;         // 最后一个绕行点是车边的等待点(目标点被车压着)
	bool bDetourHold = false;
	int32 detourTurn = 0;               // 绕着车心转的方向：1或-1
	int32 detourTried = 0;              // 这辆车哪个方向试过走不通：1=正转，2=反转
	TWeakObjectPtr<AActor> detourVehicle; // 最近一次扫到挡路的车(真车或停车替身)
	FVector detourVehicleLocation = FVector::ZeroVector;
	float detourScanTimer = 0.f;
	float detourCooldown = 0.f;         // 两边都走不通之后多久不再尝试
	float detourBestDistance = FLT_MAX; // 离当前绕行点最近到过多近，多久没更近就算走不通
	float detourStuckTimer = 0.f;
	// 目的房间有车位(停车场)时，离终点这么近就算到了(UE单位)：车常常正好停在房间中间压着终点，人走不到，也就上不了车。
	UPROPERTY(EditAnywhere, Category = "Citizen|Traffic")
	float parkingArrivalDistance = 400.f;
	UPROPERTY(EditAnywhere, Category = "Citizen|Detour")
	float detourScanInterval = 0.2f;    // 多久往前探一次车(秒)
	UPROPERTY(EditAnywhere, Category = "Citizen|Detour")
	float detourLookahead = 250.f;      // 往前探多远(UE单位)
	UPROPERTY(EditAnywhere, Category = "Citizen|Detour")
	float detourClearance = 60.f;       // 绕行点离车身的距离=胶囊半径+它
	UPROPERTY(EditAnywhere, Category = "Citizen|Detour")
	float detourStuckSeconds = 1.f;     // 朝绕行点走这么久没有进展就换另一侧
	UPROPERTY(EditAnywhere, Category = "Citizen|Detour")
	float detourRetrySeconds = 3.f;     // 两侧都走不通时隔多久再试
};
