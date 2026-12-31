#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"

#include "ForeverWindowFrameworkComponent.generated.h"

class Building;
class Room;
class UCompoundCollisionComponent;
class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;

// 打碎窗户。设计见ForeverWindowFrameworkComponent.md。
// 窗的模型是mod指定的，这里不认识任何具体的窗：只用到每扇窗的位置、缩放和网格包围盒，碎了以后的样子(发光假窗、
// 地上的碎玻璃、飞溅的碎片、声音)全用主程序自带的默认资产。碎没碎记在Core(Building::IsWindowBroken，随存档)。
UCLASS()
class FOREVER_API UForeverWindowFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverWindowFrameworkComponent();

	// 外壳提交后由UForeverBuildingFrameworkComponent逐扇登记；全部登记完调FinishRegistering，把Core里已经碎了的(读档)摆成碎的。
	// body：这扇窗的碰撞形状所在的组合体(编号=index)；碰撞是凸包/三角网的窗没有(它的外壳ISM自己带碰撞)。
	void RegisterWindow(AActor* owner, Building* building, int32 index, UInstancedStaticMeshComponent* ism, int32 instance, UStaticMesh* mesh,
		const FTransform& transform, const Room* room, UCompoundCollisionComponent* body);
	void FinishRegistering();

	// 子弹、扔出去的物品碰到了component上的point：那里是一扇没碎的窗就打碎。direction=来的方向(碎片顺着它飞)。返回有没有打碎。
	bool BreakWindowAt(const UPrimitiveComponent* component, const FVector& point, const FVector& direction);
	// 爆炸：半径内的窗全碎。bOcclusion=被墙挡住的不碎(同area_damage的occlusion)。返回打碎了几扇。
	int32 BreakWindowsInRadius(const FVector& center, float radius, bool bOcclusion);

	int32 GetWindowCount() const { return windows.Num(); }
	int32 GetBrokenCount() const { return brokenCount; }
	// 测试用：离point最近的一扇没碎的窗的中心(没有返回false)。
	bool FindNearestIntactWindow(const FVector& point, float maxDistance, FVector& outCenter, FVector& outOutward) const;

	// 离玩家镜头多远以内才放飞溅的碎片和声音(cm)。更远的只改状态。
	UPROPERTY(EditAnywhere, Category = "Window")
	float effectDistance = 10000.f;
	// 地上碎玻璃的显示距离(cm)。
	UPROPERTY(EditAnywhere, Category = "Window")
	float debrisCullDistance = 8000.f;
	// 飞溅的碎片：每平方米多少片、最多多少片。
	UPROPERTY(EditAnywhere, Category = "Window")
	float shardsPerSquareMeter = 8.f;
	UPROPERTY(EditAnywhere, Category = "Window")
	int32 maxShards = 40;
	// 飞溅的碎片放大多少倍(默认网格一片约9厘米；每片再随机0.6~1.6倍)。2026-12-22用户嫌小，从1调到2.5。
	UPROPERTY(EditAnywhere, Category = "Window")
	float shardScale = 2.5f;
	// 碎玻璃声能听到多远(cm)。
	UPROPERTY(EditAnywhere, Category = "Window")
	float soundDistance = 6000.f;

private:
	struct FWindow {
		TWeakObjectPtr<AActor> owner;
		Building* building = nullptr;
		int32 index = -1;
		TWeakObjectPtr<UInstancedStaticMeshComponent> ism;
		int32 instance = 0;
		FTransform transform;           // 世界(带洞口的非均匀缩放)
		FBox localBox = FBox(ForceInit); // 网格包围盒(网格空间)
		const Room* room = nullptr;
		TWeakObjectPtr<UCompoundCollisionComponent> body;
		bool broken = false;
	};

	void Break(int32 id, const FVector& direction, bool bEffects);
	FIntVector CellOf(const FVector& point) const;
	FVector Center(const FWindow& window) const;
	FVector Outward(const FWindow& window) const;
	UInstancedStaticMeshComponent* GetPool(TObjectPtr<UInstancedStaticMeshComponent>& pool, const TCHAR* meshPath, int32 customFloats, float cullDistance);
	bool TraceGround(const FVector& from, float depth, FVector& outPoint) const;
	// 开局预热默认资产(FinishRegistering里调一次)：不预热的话第一次打碎窗时网格/材质还没准备好，会闪一下引擎的默认方块。
	void Warmup();
	void LoadSound();

	TArray<FWindow> windows;
	TMap<FIntVector, TArray<int32>> grid; // 8米一格 -> 包围盒碰到这一格的窗
	int32 brokenCount = 0;

	// 碎窗的发光假窗、地上的碎玻璃：各一个ISM，挂在框架Actor上，用到时才建。
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> glowPool;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> debrisPool;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> shardMesh;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> breakSound;
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> breakAttenuation;
	bool bSoundLoaded = false;
};
