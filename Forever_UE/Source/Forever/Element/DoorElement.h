#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Element/SceneElement.h"

#include "DoorElement.generated.h"

class Door;
class Citizen;
class UDoorAnimInstance;
class UBoxComponent;
class UPrimitiveComponent;
struct FHitResult;

// 门用的骨骼网格组件：包围盒固定为"关门状态的网格盒 + 门扇绕铰链转到任意角度扫过的范围"，不随动画/Physics Asset每帧重算。
// 默认的重算在门扇转开后跟不上姿势，门会被可见性/遮挡剔除成一帧有一帧无；等比放大包围盒则会让包围球过大拖慢阴影/灯光，
// 所以这里按门的形状精确给盒子。盒子是组件局部(缩放前的网格)空间，见CalcBounds。
UCLASS()
class FOREVER_API UDoorMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	void SetDoorLocalBounds(const FBoxSphereBounds& inBounds) { doorLocalBounds = inBounds; }

	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override {
		return doorLocalBounds.TransformBy(LocalToWorld);
	}

private:
	FBoxSphereBounds doorLocalBounds = FBoxSphereBounds(FVector::ZeroVector, FVector(50.f), 50.f);
};

// 自动门的基类Actor：触发盒+挡板+开合度，绑定Core端Door*，由UForeverDoorFrameworkComponent按玩家距离流式生成/销毁。
// mod的门蓝图(DoorSpec::blueprintPath)必须继承它，模型挂在DoorRoot下面，两种做法(可以混用)：
//   骨骼动画：给自带的DoorMesh选骨骼网格和动画类(父类UDoorAnimInstance)，开合度自动写进动画实例；
//   自己动：重写事件OnOpenProgressChanged，用开合度移动/转动自己加的网格。
// 门禁判定是Door::CanPass()，这里只负责"谁进触发盒→该不该开→开合度插值"，实现要点见DoorElement.md。
UCLASS()
class FOREVER_API ADoorElement : public ASceneElement
{
	GENERATED_BODY()

public:
	ADoorElement();

	// 这扇门该生成在哪：门洞底边中点，+X沿墙，+Y=墙外法线。
	static FTransform MakeTransform(const Door& door);
	// 绑定Core端Door*(生成之后立刻调一次)：按门洞尺寸缩放模型，建挡板和触发盒。
	void Init(Door* inDoor);
	// 交互选项在运行中变了(add_option/remove_option，由AForeverFrameworkActor::RefreshInteractOptions
	// 在游戏线程上调用)：重新烘焙cachedOptions；玩家正站在旁边时同步替换MeetOption列表里的选项。
	void RefreshOptions();
	// 按当前玩家Pawn重新判定自己在不在触发盒里并弹/收交互选项(换Pawn不会补发Overlap)。
	void SyncOptionsForPlayer();

	// 当前存在的门(按Door*查)，供RefreshInteractOptions找到要刷新的那一扇门。门按距离
	// 流式创建/销毁，没生成时返回nullptr。
	static ADoorElement* FindForDoor(const Door* door);

	// 开合度：0=全关，1=全开。
	UFUNCTION(BlueprintPure, Category = "Door")
	float GetOpenProgress() const { return openProgress; }

	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	// 开合度变了(开关过程中每帧一次，刚生成时按0调一次)。progress 0~1按DoorSpec::openSeconds线性变化，缓动自己加；
	// side=这次往哪一侧开：+1=往Actor的+Y(墙外法线)一侧，-1=往另一侧，永远是远离触发者的一侧。
	// 这个事件之外不要在门蓝图里用Event Tick：门全关后Actor停止Tick。
	UFUNCTION(BlueprintImplementableEvent, Category = "Door")
	void OnOpenProgressChanged(float progress, float side);

	// 门的全部模型挂在它下面，按门洞缩放的是它；触发盒和挡板不在里面。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<USceneComponent> doorRoot;

	// 骨骼动画门的网格，不用就空着。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UDoorMeshComponent> doorMesh;

private:
	// 按门洞宽高缩放doorRoot：X、Y等比(系数=门宽/包围盒宽，绕Z的平开不变形)，Z独立缩放到门高；包围盒中心落在(0,0,门高/2)。
	// 规则见DoorSpec::widthScale/heightScale/thicknessFollowsHeight。outWidth/outHeight：缩放后门实际的宽/高(cm)，挡板、触发盒按它摆。
	void FitModel(float doorWidth, float doorHeight, float& outWidth, float& outHeight);
	// doorRoot下面全部网格在关门姿势下的包围盒(doorRoot坐标系，缩放前)，没有网格返回无效的盒子。
	FBox MeasureModel() const;
	// 把开合度写给动画实例，并通知蓝图。
	void ApplyOpenProgress();
	// 挡板：门关着时挡人，开到一半以上放行。
	void BuildBlocker(float doorWidth, float doorHeight);
	void BuildTriggerBox(float doorWidth, float doorHeight);

	// 门从全关开始打开时调用一次，按approacher在门平面哪一侧(本地Y的正负)记下OpenSide：
	// 从房间外靠近就往房间内开，从房间内靠近就往外开。门已经开着(或正在关、还没关严)时不调用，
	// 避免门在半空中反向翻转。
	void ChooseOpenSide(AActor* approacher);

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 按OtherActor解出(Citizen*,isPlayer)这对身份——ACitizenElement取GetCitizen()；玩家
	// pawn(含被ChangeControlChange换去操控的任意AForeverCharacter)isPlayer=true；
	// AVehicleElement有人驾驶时用GetPreviousPawn()递归判定，空车返回(nullptr,false)(只开
	// Open的门，见Door::CanPass)；其余(公交载具等)也是(nullptr,false)。
	void ResolvePasserIdentity(AActor* actor, Citizen*& outCitizen, bool& outIsPlayer) const;

	void UpdateOpenState();
	// 玩家离开(或被核对移出passers)时撤掉这扇门弹出的交互选项。
	void RemoveMeetOptions(AActor* actor);

	Door* door = nullptr;

	static TMap<const Door*, TWeakObjectPtr<ADoorElement>> elementsByDoor;

	UPROPERTY()
	TObjectPtr<UBoxComponent> blocker;

	UPROPERTY()
	TObjectPtr<UBoxComponent> trigger;

	// 当前在触发盒内、且CanPass()通过的Actor集合——非空就该开，清空后delayedCloseSeconds
	// 秒再关，见door.md"开关状态"一节。TWeakObjectPtr防止Actor销毁后变成悬空指针。
	TSet<TWeakObjectPtr<AActor>> passers;
	float closeAtTime = -1.f; // <0表示没有正在倒计时的关门请求
	float passerCheckTimer = 0.f; // 门开着时每隔一段时间核对passers，见Tick
	bool bWantsOpen = false;
	float openProgress = 0.f; // 0=全关，1=全开，Tick()按openSeconds插值趋近bWantsOpen对应的目标
	float openSide = 1.f;     // 见ChooseOpenSide
	float notifiedProgress = -1.f; // 上一次通知蓝图的开合度和方向
	float notifiedSide = 0.f;

	// 动画实例的暂停：全关且空闲时，先多Tick一帧把0写给动画实例并让它评估一次，再暂停动画、停Tick。
	bool bAnimPaused = false;
	int32 idleTicks = 0;
	bool bBlockerEnabled = true;
	bool bWarnedAnimClass = false;

	// 这扇门的交互名(烘焙快照，Overlap回调只读这份，不解引用door)。
	FString interactNameOnly;
	TArray<FString> cachedOptions;
};
