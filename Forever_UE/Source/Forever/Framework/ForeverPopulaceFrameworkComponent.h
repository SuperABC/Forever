#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "Containers/Queue.h"
#include "common/utility.h"

#include <atomic>
#include "traffic/traffic.h" // Traffic::TaskTrip(组织任务行程)出现在私有成员签名里

#include "ForeverPopulaceFrameworkComponent.generated.h"

class Map;
class Populace;
class Citizen;
class Room;
class Green;
class Vehicle;
class Traffic;
class Organization;
class ACitizenElement;

// 按玩家距离流式生成/销毁ACitizenElement，并负责市民走路(异步寻路)、瞬移、存档同步。
// 设计说明见ForeverPopulaceFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverPopulaceFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverPopulaceFrameworkComponent();

	// 由AForeverFrameworkActor在map->Checkin(*populace)之后调用一次：只缓存市民列表，不SpawnActor，
	// 真正的生成/销毁在TickComponent里按距离做。map生命周期由调用方持有。
	void GenerateCitizens(Map* inMap, Populace* inPopulace);

	// 运行中新增的市民(spawn_npc)加进流式生成列表，之后和其他市民一样按距离生成/销毁Actor。
	void AddCitizen(Citizen* citizen);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	// 只置空map，不主动Destroy场上的ACitizenElement(关卡卸载会清理)。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 按Citizen姓名查找/强制生成对应的ACitizenElement，不看玩家距离(剧情指定某个市民的场景)。
	// 找不到同名(或已死亡)citizen或生成失败时返回nullptr。
	// @name: 目标citizen姓名（UTF-8转FString比较）
	ACitizenElement* FindOrSpawnCitizenByName(const FString& name);

	// 让市民走向destination(Job的NPCNavigateChange转发到这里)。寻路派发到线程池异步算，结果经
	// pathResultQueue由TickComponent落地(ApplyWalkResult)；没有可用导航节点时直接同步落地。
	// 在途的市民从当前位置起算。流程与线程安全见.md。
	void RequestWalk(Citizen* citizen, Room* destination);
	// 让市民从他Actor现在站的地方走回家(玩家坐在载具上换人操控时，原来的角色下车后用)。玩家操控期间currentRoom不更新，
	// 还是接手前的旧房间，直接RequestWalk会从那里起算(旧房间就是家时干脆不走)，所以先清掉再走。没有家的留在原地。
	void WalkHomeFromHere(Citizen* citizen);
	// 让市民走向绿化区第circle个圆(npc_navigate的目的地是绿化地址时转发到这里)，终点是圆内随机一点。
	// 流程同RequestWalk，但不开车通勤、绿化里没有车位(进行中的通勤/任务被取消)。市民现在站在绿化区里：先直线走到
	// 所在圆的圆心再接导航图。到达后Citizen::SetCurrentGreen并给脚本发npc_arrive(address=Green::GetCircleAddress)。
	void RequestWalkToGreen(Citizen* citizen, Green* destination, int32 circle);
	// 立刻把市民放到绿化区第circle个圆内的随机点(同TeleportCitizen)。
	void TeleportCitizenToGreen(Citizen* citizen, Green* destination, int32 circle);
	// ACitizenController的FollowPath走完后目的地是绿化区的回调：SetCurrentGreen+记脚底位置+发npc_arrive。
	void NotifyArrivedGreen(Citizen* citizen, Green* destination, int32 circle);

	// 开车通勤：载具导航结束(车到了目的车位或没能出发)后由AForeverFrameworkActor转来。车上的乘客(Traffic的行程)
	// 在room(到达)或原来的停车房(失败)出现，再普通步行去最终目的地。没有对应行程什么也不做。
	void OnPassengerCarFinished(Vehicle* vehicle, Room* room, bool bArrived);

	// 组织派员工执行任务(assign_task，单程)：categories按顺序试(空串=走路，非空=开组织在员工当前建筑停车位里的这类载具去
	// destination所在建筑的车位)，取第一个可行的；闲置员工/车/目的车位都不满足就返回false(不占车不占人)，并给组织脚本发task_failed。
	// workerName空=自动挑工位上的闲置员工。成功后给该员工的Job脚本发execute_task；员工走进目的房间后给组织脚本发task_complete。
	// 详见Traffic::BeginTask和traffic.md"组织任务"。
	// speedScale=员工走路速度倍率(见Citizen::GetWalkSpeedFactor)，成功派出后写到员工身上。
	bool AssignTask(Organization* organization, const std::string& task, Room* destination,
		const std::vector<std::string>& categories, const std::string& workerName, float speedScale = 1.f);

	// 让citizen逃离target(citizen_flee Change转发到这里)，速度是它自己的走路速度的kFleeSpeedMultiplier倍(4)，沿行人导航线远离，
	// 见CitizenController的Flee指令。fromName是脚本里写的目标姓名(target没找到时也要能报告)。
	// 不能逃的(没有Actor/被玩家占有/在车里/目标无效/就是自己/跳时间中)直接返回，不进入逃跑状态、不发任何事件(脚本在flee_start里才记状态，
	// 所以不需要回滚)。已经在逃的只换目标、不发事件。真正开始时发flee_start(带上要回到的房间地址)。
	void RequestFlee(Citizen* citizen, Citizen* target, const std::string& fromName);

	// 逃跑选路(CitizenController调)：坐标是UE世界坐标。PlanFleeStart取离location最近的行人线，选两个端点里更背离awayFrom的；
	// PlanFleeNext从node出发选邻接里最背离awayFrom的(不回头走prev)。outPoint是下一个路点(脚底高度)，outNode/outPrev记在尾部供下一步用。
	bool PlanFleeStart(const FVector& location, const FVector& awayFrom, FVector& outPoint, int32& outNode, int32& outPrev) const;
	bool PlanFleeNext(int32 node, int32 prev, const FVector& awayFrom, FVector& outPoint, int32& outNode, int32& outPrev) const;
	// 逃跑中的市民是否已经跑出实例化距离阈值(取移动中市民的销毁距离的9成，保证先结束逃跑再被销毁)。
	bool IsFleeRangeExceeded(const FVector& location) const;
	// 逃跑结束(CitizenController::EndCommand回调)：清Citizen::fleeFrom并给它的Scheduler脚本发flee_end(reason: far/lost/interrupted)。
	void NotifyFleeEnded(Citizen* citizen, const char* reason);
	// 市民"要回到的房间地址"(flee_start事件的destination)：正在走路=目的房间，没在走=当前所在房间，都没有=空串。
	std::string DescribeReturnAddress(Citizen* citizen) const;

	// 任务车被玩家开走(ApplyEnterVehicle)：取消这辆车的任务行程并给组织脚本发task_failed(vehicle_taken)，没有对应行程什么也不做。
	void OnTaskVehicleTaken(Vehicle* vehicle);

	// npc_teleport：立刻把市民放到destination。有Actor就把Actor瞬移过去(取消正在走的路)，没有就只改
	// 逻辑位置，等进入流式范围时在那里生成。被玩家占有的市民不动，和RequestWalk一样。
	void TeleportCitizen(Citizen* citizen, Room* destination);

	// 跳时间(jump_time)期间：RequestWalk不再异步寻路，直接TeleportCitizen到目的地(同步到达，npc_arrive照常触发)。
	// Begin把全部在途的行走(异步寻路结果、Core推算中的、Actor正在走的)冲刷到各自的目的地，再开启这个模式；
	// 玩家占有的市民不动。End关闭模式。
	void BeginTimeSkip();
	// 结束：还没走完的步行腿在目标时刻按进度插值出位置，落成真实步行(Core推算/Actor)接着走。
	void EndTimeSkip();
	// 跳时间虚拟时钟：所有步行腿(含普通npc_navigate)按游戏时间推算，每个分步先Decrement(扣掉分步的游戏秒)，
	// 再反复Complete(落地剩余<=0的腿并触发真正的到达，返回是否有腿完成)直到没有腿再完成。
	void DecrementSkipLegs(double stepGameSeconds);
	bool CompleteSkipLegs();

	// ACitizenController的FollowPath指令走完后的回调：更新Citizen::SetCurrentRoom。
	void NotifyArrived(Citizen* citizen, Room* destination);

	// 市民的currentRoom换成了新房间(previousRoom是换之前的)：房间真的变了就给它自己的
	// Scheduler/Job脚本发npc_arrive。只在真正到达的地方调用(走完路、瞬移、寻路失败落地)，
	// 存档用的SyncPositionsToCore/RestoreAfterSave不发。
	void ReportArrival(Citizen* citizen, Room* previousRoom);
	// 绿化区版本：市民已经站在绿化区的圆里，广播npc_arrive(地址是圆地址)。
	void ReportArrivalGreen(Citizen* citizen, Green* green, int32 circle);

	// ACitizenController的GoToRoom指令用：规划from（世界坐标）到destination房间的行人路径点（世界坐标）。
	// 起点按citizen当前房间/from位置（Map::PlanPedestrianRoute），成功且路径非空返回true。
	bool PlanWalkPath(Citizen* citizen, Room* destination, const FVector& from, TArray<FVector>& outWaypoints) const;

	// ACitizenElement::EndPlay回调：Actor以任何方式结束（流式销毁、掉出世界被引擎销毁等）都从activeInstances摘掉
	// （那个TMap的Citizen*键没法UPROPERTY，GC不会置空，Actor被引擎销毁后会留下悬空指针）。
	void HandleElementEndPlay(Citizen* citizen, ACitizenElement* element);

	// citizen死亡或离城后调用：Destroy对应Actor并摘除，之后流式生成和FindOrSpawnCitizenByName都跳过它。
	// @citizen: 已经确认!IsActive()的citizen（死亡先调TakeDamage()判定，离城由Emigration置位）。
	// 自然死亡、离城、remove_npc和玩家复活前撤尸体用；被武器打死的市民走下面的HandleCitizenKilled，留下尸体。
	void HandleCitizenDeath(Citizen* citizen);

	// ---- 被打死的市民和尸体(2026-12-23，见.md"尸体") ----
	// 取消citizen手上的任务、通勤和排着队的走路(HandleCitizenDeath的前半段)。要在Core结算(岗位让出来)之前调：
	// 任务要趁岗位还挂着才能把岗位脚本里的task变量清掉。
	void CancelCitizenActivities(Citizen* citizen);
	// citizen被武器打死(Core已经结算过)：把他在场景里的Actor变成倒在地上的尸体，从activeInstances挪到corpseInstances，
	// 并在Core记下尸体的位置和朝向(Citizen::LeaveCorpse)。之后尸体按距离生成/销毁，直到复活。
	void HandleCitizenKilled(Citizen* citizen);
	// citizen复活了(Demography::Revive之后调)：撤掉他的尸体Actor。保证同一个人不会同时有尸体和活人。
	void HandleCitizenRevived(Citizen* citizen);
	// 这个市民的尸体Actor(没生成返回nullptr)和当前尸体Actor的数量。
	ACitizenElement* FindCorpse(Citizen* citizen) const;
	int32 GetCorpseCount() const { return corpseInstances.Num(); }

	// 供AForeverFrameworkActor::EndPlay/析构在delete map/populace之前调用：取消排队中的寻路任务，
	// 并忙等到已开始的任务全部结束(后台线程持有map裸指针)。原理见.md。
	static void WaitForPendingPathfinding();
	// 只等不取消：忙等到已派发的寻路任务全部算完，存档前用(后台线程在读map和市民，存档要临时改市民状态)。
	// 不置取消标志、不销毁线程池，游戏接着玩；算完的结果照常回游戏线程落地。
	static void FlushPendingPathfinding();
	// 已派发未算完的异步寻路任务数(测试/性能采样用)。
	static int32 GetPendingPathfindingTasks() { return pendingPathfindingTasks.load(); }

	// 流式生成/销毁距离(地图单位)和度量，供门的流式加载(ForeverDoorFrameworkComponent)跟随市民用同一套数值。
	float GetCitizenSpawnDistance() const { return citizenSpawnDistance; }
	float GetCitizenDespawnDistance() const { return citizenDespawnDistance; }
	float GetMovingDistanceScale() const { return movingDistanceScale; }
	// 与市民流式扫描同一个距离度量(Z差放大POPULACE_VERTICAL_DISTANCE_WEIGHT倍)，UE单位。
	static float StreamingDistanceBetween(const FVector& a, const FVector& b);

	// 开发调试(show_route)：市民当前的剩余步行路径(UE单位)，Actor在走/Core推算/跳时间腿都认；没在走返回false。
	bool GetRoutePath(Citizen* citizen, TArray<FVector>& outPath) const;

	// 这个市民当前在场景里的Actor(没生成时返回nullptr，不会触发生成)。
	ACitizenElement* FindActiveCitizen(Citizen* citizen) const;

	// 遍历当前已生成出Actor的所有人物(跳过已失效的)——识别模式用它枚举附近的人。
	void ForEachActiveCitizen(TFunctionRef<void(ACitizenElement*)> visitor) const;

	// 存档前调用：把场景里每个市民Actor的位置写回Core的Citizen，并记下"是否已实例化"(Citizen::SetWasSpawned)。
	// 正在走路的市民存即时状态：Actor在走的，把剩余路径(首点=当前位置)临时交给Core行进模拟；Core在推算的，
	// 改写成以当前位置为起点的剩余路径。存档读回后沿同一条路继续走。临时交给Core的那些存完必须调
	// RestoreAfterSave还原，不影响正在进行的游戏。已经算完、还没落地的寻路结果先落地，一起算作"在走路"。
	// 快照追加到调用方传入的 walking：调用返回后由调用方负责还原，异常中途退出时已追加的快照也可用于还原。
	struct FWalkingSnapshot {
		Citizen* citizen = nullptr;
		Room* currentRoom = nullptr;
		bool hasPosition = false;
		bool bCoreWalk = false; // 存档用的Core行进是临时的，RestoreAfterSave要EndWalk
		float x = 0.f, y = 0.f, z = 0.f;
	};
	void SyncPositionsToCore(TArray<FWalkingSnapshot>& walking);
	static void RestoreAfterSave(const TArray<FWalkingSnapshot>& walking);
	// 读档：把当前行走实例化概率恢复回来(不恢复会导致读档后街头人数和存档前不同)。
	float GetWalkInstantiateProbability() const { return walkInstantiateProbability; }
	void RestoreWalkInstantiateProbability(float value) { walkInstantiateProbability = FMath::Clamp(value, 0.f, 1.f); }

private:
	// RequestWalk异步寻路的结果，TickComponent每帧drain：游戏线程读，多个后台线程写(Mpsc)。
	struct FPendingWalkResult {
		Citizen* citizen = nullptr;
		Room* destination = nullptr;
		Green* greenDest = nullptr; // 目的地是绿化区的圆时destination为空
		int32 greenCircle = -1;
		TArray<FVector> waypoints;
		uint32 serial = 0; // 发起时的请求序号，落地时和latestWalkRequest比，不是最新的说明已被新导航/瞬移取代
	};
	TQueue<FPendingWalkResult, EQueueMode::Mpsc> pathResultQueue;

	// 每个市民最近一次RequestWalk的序号（TeleportCitizen也会+1来作废在途的寻路）。只在游戏线程读写。
	// 异步寻路期间又来了新导航时，旧的结果晚到也不能落地，否则会把新路线覆盖掉。
	TMap<Citizen*, uint32> latestWalkRequest;

	// 把已算完的寻路结果落地（跳过已被取代的）。TickComponent和SyncPositionsToCore共用。
	void DrainPathResults();

	// 市民正在路上（Actor在走FollowPath，或Core在推算）时取当前脚底世界坐标；不在路上返回false。
	bool GetTransitPosition(Citizen* citizen, FVector& outFeet) const;

	// 已派发未算完的寻路任务数：回答"是否还有后台线程可能在读map"，见WaitForPendingPathfinding()。
	// 必须是static：组件在EndPlay/析构期间随时可能被回收，实例成员活不过等待窗口。
	static std::atomic<int32> pendingPathfindingTasks;
	// WaitForPendingPathfinding置位：还没开始跑的寻路任务直接跳过（只递减计数器），让关闭不用等完整个队列。
	static std::atomic<bool> bCancelPathfinding;

	// 路径落地(同步分支和异步drain共用)：按落地这一刻的状态重新查activeInstances/占有状态，
	// 分流为WalkTo / TeleportToRoom / Core推算(BeginWalk) / 纯瞬移，细节见.md。
	void ApplyWalkResult(Citizen* citizen, Room* destination, const TArray<FVector>& waypoints, Green* greenDest = nullptr, int32 greenCircle = -1);

	// RequestWalk的主体：不做通勤判定(通勤的第1/3段步行用它，避免递归)。
	// 目的地是房间(destination)或绿化区的圆(greenDest+greenCircle)，二选一。
	void RequestWalkInternal(Citizen* citizen, Room* destination, Green* greenDest = nullptr, int32 greenCircle = -1);
	// 市民站着(没在走路)时的脚底世界坐标：Actor在就取Actor，否则取Core记录的位置(没有位置返回false)。
	bool GetStandingFeet(Citizen* citizen, FVector& outFeet) const;
	// Core里直接把市民放进绿化区的圆(没有Actor的瞬移/寻路失败落地)：EndWalk+SetCurrentGreen+记圆内随机点的脚底位置。
	void PlaceCitizenInGreen(Citizen* citizen, Green* green, int32 circle);
	// 通勤行程：见Traffic::BeginCommute和traffic.md"通勤"。
	void StartCommute(Citizen* citizen);                 // 第1段：走向车所在的停车房(已经在里面就直接上车)
	void BoardCar(Citizen* citizen);                     // 走到车：市民消失，车开始自己导航到预订好的目的车位
	void CancelCommute(Citizen* citizen);                // 取消行程(瞬移/死亡/被新请求取代)
	// 跳时间步行腿：路径(UE单位)+游戏秒时长，不生成Actor。
	struct FSkipWalk {
		Room* destination = nullptr;   // 目的地是绿化区的圆时为空
		Green* greenDest = nullptr;
		int32 greenCircle = -1;
		Room* origin = nullptr;        // 出发时所在房间(到达时ReportArrival的previousRoom)
		TArray<FVector> waypoints;
		double totalSeconds = 0.0;
		double remainingSeconds = 0.0;
	};
	TMap<Citizen*, FSkipWalk> skipWalks;
	void StartSkipWalk(Citizen* citizen, Room* destination, Green* greenDest = nullptr, int32 greenCircle = -1);   // 跳时间期间的RequestWalkInternal
	void RegisterSkipWalk(Citizen* citizen, Room* destination, Room* origin, const TArray<FVector>& waypoints,
		Green* greenDest = nullptr, int32 greenCircle = -1);
	double GameSecondsPerRealSecond() const;
	// 组织任务行程：见AssignTask。
	void BoardTaskVehicle(Citizen* citizen);             // 员工走到组织的车(什么种类的车都一样)：员工消失，车开往预订好的目的车位
	void OnTaskVehicleFinished(Traffic::TaskTrip* trip, Room* room, bool bArrived); // 任务车导航结束
	// 员工从车里在room出现：failReason为空=接着走向目的房间；非空=车没能开成/被玩家开走，员工落在room、任务结束并给组织脚本发task_failed。
	// 没有员工(死亡/离城)就直接结束任务。
	void FinishTaskLanding(Traffic::TaskTrip* trip, Room* landing, const char* failReason);
	// 给员工所在组织的脚本发task_complete(failReason为空)或task_failed。员工没有组织/岗位就什么也不做。
	void NotifyTaskResult(Citizen* worker, const std::string& task, const std::string& destination, const std::string& origin,
		const char* failReason);
	// 员工的任务行程因瞬移/新请求/死亡中断。车在路上的任务继续开到站(worker置空)，其它直接取消。
	void AbortTaskOfWorker(Citizen* citizen);
	Traffic* GetTrafficCore() const;
	// 这个市民是不是玩家正在操控的(开车/坐车时也算，见AForeverFrameworkActor::GetControlledCitizen)。调度、瞬移、逃跑、派任务都不动他。
	// 不能用Actor的IsPlayerControlled()判断：上车以后Pawn是载具，藏起来的市民由自己的AI Controller占有。
	bool IsControlledByPlayer(const Citizen* citizen) const;



	// 读档后存档里标记为"已实例化"的市民，TickComponent先于流式扫描把它们全部生成出来(不看距离、
	// 不受数量上限限制)，保证看到的人不比存档前少。每帧最多maxSpawnsPerFrame个，生成完才恢复流式扫描。
	TArray<Citizen*> pendingRestoreSpawns;

	// 刚生成了Actor的市民如果在Core里行进，把剩余路径交给Actor接着走(流式生成和读档恢复共用)。
	void HandOffWalkToElement(Citizen* citizen, ACitizenElement* element, double now);
	// 读档/流式生成出Actor时：存档里这个市民正在逃跑(Citizen::IsFleeing)就让Actor接着逃；目标已经没了就以lost结束。
	void ResumeFleeOnSpawn(Citizen* citizen, ACitizenElement* element);

	// 生成citizen对应的ACitizenElement并登记进activeInstances(TickComponent和FindOrSpawnCitizenByName共用)。
	// 调用方负责保证citizen不为空、不在activeInstances里。
	// @citizen: 待生成的citizen
	ACitizenElement* SpawnCitizen(Citizen* citizen);

	Map* map = nullptr;

	// GenerateCitizens时缓存的扁平数组，用于按下标轮询分片；Citizen*不涉及所有权。
	TArray<Citizen*> allCitizens;
	TMap<Citizen*, TObjectPtr<ACitizenElement>> activeInstances;
	// 尸体Actor(Citizen::HasCorpse的死人)，和activeInstances分开：走路、逃跑、身份标签、脚印、卡住检测这些遍历活人的代码都碰不到它们。
	// 同样靠ACitizenElement::EndPlay回调HandleElementEndPlay摘除。
	TMap<Citizen*, TObjectPtr<ACitizenElement>> corpseInstances;
	// 按Core记的位置生成一具尸体并登记(调用方保证citizen->HasCorpse()、还没有尸体Actor)。
	ACitizenElement* SpawnCorpse(Citizen* citizen);
	// 把尸体现在停着的位置和朝向写回Core(流式销毁前、存档前)。
	void StoreCorpse(Citizen* citizen, ACitizenElement* element);
	// 销毁citizen的尸体Actor并摘除(没有就什么都不做)。
	void RemoveCorpseActor(Citizen* citizen);
	// 流式循环里处理一个留着尸体的死人：没有Actor且在生成距离内就生成，有Actor且超出销毁距离就渐隐后销毁。返回这次是否生成了Actor。
	bool StreamCorpse(Citizen* citizen, const FVector& playerLoc, float spawnDistUE, float despawnDistUE, double now);
	// 每帧对账：尸体表里已经不是尸体的(复活了)直接销毁。HandleCitizenRevived漏掉的路径靠它兜底。
	void ReconcileCorpses();
	// 市民网格LOD按离相机的距离强制，见UpdateCitizenLods。
	void UpdateCitizenLods(float deltaTime);
	float lodUpdateTimer = 0.f;
	// 脚部IK(网格LOD0)的距离(UE单位，默认20米，用户定)。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float citizenFootIkDistance = 2000.f;
	// 市民靠近检测盒只在玩家pawn这个距离(UE单位)以内打开，见ACitizenElement::SetProximityActive。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float citizenProximityActiveDistance = 1000.f;
	// 不在屏幕上的市民(被墙挡住也算)角色移动每隔这么久(秒)更新一次；在屏幕上的每帧更新(远处瞄准时不能卡，用户定)。每帧检查，见UpdateCitizenMoveRates。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float offscreenMoveInterval = 0.066f;
	void UpdateCitizenMoveRates();
	TMap<Citizen*, double> spawnTimes; // 最近一次生成的世界时间，minCitizenLifetime内不允许流式销毁

	// 脱困：物理市民在走路(有命令)却超过stuckTimeoutSeconds(现实时间)没前进，强制流式销毁并把剩余路径交回Core推算。
	struct FStuckState {
		FVector anchor = FVector::ZeroVector; // 上次"有前进"时的位置
		double sinceReal = 0.0;               // 在anchor附近停留的起始现实时间
		bool bRecycling = false;              // 判定卡住了、正在渐隐，淡完交还Core
	};
	TMap<Citizen*, FStuckState> stuckStates;
	TMap<Citizen*, double> respawnBlockedUntil; // 脱困后到这个世界时间前不在原地立刻重新生成(否则又卡回去)
	void CheckStuckCitizens(double now);
	// 销毁Actor并把剩余路径交回Core(距离销毁和脱困共用)；还在走路但拿不到剩余路径时不销毁，返回false。
	bool HandBackCitizenToCore(Citizen* citizen, ACitizenElement* element, double now, bool bForce);

	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float stuckTimeoutSeconds = 60.f;
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float stuckMoveThreshold = 100.f; // UE单位：离锚点超过这么远才算前进

	// 市民生成后至少存活这么多秒才允许流式销毁(刚生成就销毁可能碰上物理/组件还没初始化完)。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float minCitizenLifetime = 2.f;
	int32 pollCursor = 0;

	bool bTimeSkipping = false;

	// 非故事市民每趟行走参与实例化的概率(全局)：初始1，扫描中记录进入生成距离的行走者数峰值x，
	// 日内取1.5*maxMovingCitizens/x(只降不升)；每到新的一天向1靠近一半并重新开始记当天峰值。
	// 故事市民在Citizen上单独设成1，不受它影响。
	float walkInstantiateProbability = 1.f;
	int32 peakWalkersInRange = 0;
	int32 sweepWalkersInRange = 0;
	Time walkProbabilityDate; // 上次算"明天"用的游戏日期；无效=还没记过

	// 每帧只轮询1/streamingBatchStride的citizen，避免每帧全量距离检测。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	int32 streamingBatchStride = 20;

	// 每帧最多生成几个市民Actor：一次SpawnActor约5ms，连生成几个会出现单帧尖峰。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	int32 maxSpawnsPerFrame = 1;

	// 进入这个距离(地图单位)才生成Actor。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float citizenSpawnDistance = 2.f;

	// 超过这个距离才销毁；比spawn距离大形成迟滞区，避免临界距离来回生成/销毁。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float citizenDespawnDistance = 4.f;

	// 同时存在的市民Actor数量上限，静止的和移动中的分开算(免销毁的不算)。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	int32 maxStationaryCitizens = 16;

	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	int32 maxMovingCitizens = 16;

	// 同时存在的尸体Actor数量上限(Core里的尸体不限，只是不同时显示)。距离和静止的市民用同一套。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	int32 maxCorpses = 16;

	// 移动中的市民生成/销毁距离是静止的这么多倍。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	float movingDistanceScale = 2.f;

	// 在屏幕左上角实时显示寻路队列长度（调试用）。
	UPROPERTY(EditDefaultsOnly, Category = "Populace")
	bool bShowPathfindingQueue = true;

};
