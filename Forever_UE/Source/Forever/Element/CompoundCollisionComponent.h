#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "CompoundCollisionComponent.generated.h"

class UBodySetup;
class UStaticMesh;
class USceneComponent;

// 打包用的一个实例：网格(用它资产里的简单碰撞)和世界变换。
struct FCompoundCollisionItem {
	const UStaticMesh* mesh = nullptr;
	FTransform transform;
	int32 tag = -1; // 调用方自己的编号(≥0才记)：以后可以按它把这件的形状单独删掉(RemoveTag)，比如被打碎的窗
};

// 只碰不画的组合碰撞体：一个物理体里装很多个简单形状(盒子/球/胶囊)。设计见CompoundCollisionComponent.md。
// 用法：注册前用AddMeshCollision/AddBox把形状按世界坐标加进来，再RegisterComponent；注册时一次性建好物理体，之后不改。
UCLASS()
class FOREVER_API UCompoundCollisionComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UCompoundCollisionComponent();

	// 一种网格的碰撞能不能放进组合体：
	//   Supported 只有盒子/球/胶囊，放进组合体；
	//   Fallback  有凸包等不支持的形状，或者是"复杂碰撞当简单碰撞用"(三角网)——这种网格的实例照旧用ISM自己带碰撞(每个实例一个物理体)，
	//             和改之前一样，保证任何mod的网格都不会丢碰撞；
	//   None      资产里没有碰撞(地毯这类)，不建碰撞(和FurnitureCollision::Apply的规则一致)。
	enum class ESupport : uint8 { None, Supported, Fallback };
	static ESupport Classify(const UStaticMesh* mesh);
	// 网格的简单碰撞形状数(盒子+球+胶囊)。
	static int32 CountShapes(const UStaticMesh* mesh);

	// 打包规则(和网格来自哪个mod无关，见CompoundCollisionComponent.md"打包")：按层(kLayerHeight)分开，层内按Z字形曲线排序，
	// 相邻的实例依次装进一个组合体，直到形状数到kMaxShapes或者水平跨度(实例中心)超过maxExtent就另起一个；一件网格本身超过kMaxShapes的单独一个。
	// maxExtent：室内家具用kFurnitureMaxExtent(10米，用户定)；外壳(墙/楼板/窗/露天摆件)不限(kNoExtentLimit)——墙和楼板是大块盒子，
	// 10米里只有几块，限了会切成6万个组合体(实测开局多7秒、UObject多10万)。
	// 只收Supported的网格，None/Fallback的跳过(Fallback第一次遇到时打一条日志)。建好的组合体挂在attachParent上、归owner所有，
	// 调applyResponse设碰撞响应后注册。返回建好的组合体。
	static constexpr int32 kMaxShapes = 32;
	static constexpr float kFurnitureMaxExtent = 1000.f; // 10米(用户定，只用于室内家具)
	static constexpr float kNoExtentLimit = 1.0e9f;
	static constexpr float kLayerHeight = 400.f;
	static TArray<UCompoundCollisionComponent*> BuildPacked(AActor* owner, USceneComponent* attachParent, TArray<FCompoundCollisionItem>& items,
		TFunctionRef<void(UCompoundCollisionComponent*)> applyResponse, float maxExtent = kNoExtentLimit);

	// 把网格资产自带的简单碰撞(盒子/球/胶囊)按instanceWorld(世界变换，可带非均匀缩放)放进来。凸包和三角网不支持，跳过并计数。
	// 返回加进来的形状数。必须在RegisterComponent之前调用。
	// componentWorld是这个组件注册后的世界变换(挂在谁身上就是谁的根组件的世界变换)，形状按它换算到组件空间。
	int32 AddMeshCollision(const UStaticMesh* mesh, const FTransform& instanceWorld, const FTransform& componentWorld, int32 tag = -1);
	// 这个组合体里有哪些编号(去重)。
	void GetTags(TArray<int32>& outTags) const;
	// 把带这个编号的形状删掉并重建物理体(一个组合体最多kMaxShapes个形状，很便宜)；删光了就关掉碰撞。返回删了几个。注册前后都能调。
	int32 RemoveTag(int32 tag);
	int32 GetShapeCount() const { return geometry.GetElementCount(); }
	int32 GetSkippedShapeCount() const { return skippedShapes; }

	virtual UBodySetup* GetBodySetup() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

protected:
	virtual void OnRegister() override;

private:
	// 组件空间里的全部形状，注册时拷进bodySetup。
	FKAggregateGeom geometry;
	// 和geometry里盒子/球/胶囊三个数组一一对应的编号(-1=没有)。
	TArray<int32> boxTags, sphereTags, capsuleTags;
	int32 skippedShapes = 0;

	UPROPERTY(Transient)
	TObjectPtr<UBodySetup> bodySetup;
};
