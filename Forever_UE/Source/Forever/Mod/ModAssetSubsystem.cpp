#include "Mod/ModAssetSubsystem.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"

namespace {
	// 量Actor包围盒时临时放的地方：地图中心很高处，同一帧就销毁。
	const FVector kMeasureLocation(0.f, 0.f, 500000.f);

	const TCHAR* KindName(const UObject* object)
	{
		if (!object) return TEXT("加载失败(路径不存在)");
		if (object->IsA<UStaticMesh>()) return TEXT("静态网格");
		if (object->IsA<USkeletalMesh>()) return TEXT("骨骼网格");
		if (const UClass* cls = Cast<UClass>(object)) return cls->IsChildOf(AActor::StaticClass()) ? TEXT("Actor蓝图") : TEXT("不是Actor的蓝图");
		return TEXT("不支持的资产类型");
	}

	const UObject* ObjectOf(const FModAsset& asset)
	{
		switch (asset.kind) {
		case EModAssetKind::StaticMesh: return asset.staticMesh;
		case EModAssetKind::SkeletalMesh: return asset.skeletalMesh;
		case EModAssetKind::Actor: return asset.actorClass;
		default: return nullptr;
		}
	}
}

FModAsset FModAsset::FromStaticMesh(UStaticMesh* mesh)
{
	FModAsset asset;
	if (mesh) {
		asset.kind = EModAssetKind::StaticMesh;
		asset.staticMesh = mesh;
	}
	return asset;
}

UModAssetSubsystem* UModAssetSubsystem::Get(const UObject* context)
{
	UWorld* world = GEngine && context ? GEngine->GetWorldFromContextObject(context, EGetWorldErrorMode::ReturnNull) : nullptr;
	return world ? world->GetSubsystem<UModAssetSubsystem>() : nullptr;
}

void UModAssetSubsystem::Warn(const FString& text)
{
	bool bSeen = false;
	warned.Add(text, &bSeen);
	if (!bSeen) UE_LOG(LogTemp, Warning, TEXT("资产路径：%s"), *text);
}

UObject* UModAssetSubsystem::Resolve(const FString& path)
{
	// ".名字"和"_C"都可以省。蓝图在编辑器里按"X.X"加载到的是UBlueprint、打包后只有"X.X_C"，两种都落到生成类上。
	TArray<FString, TInlineAllocator<2>> candidates;
	const FString full = path.Contains(TEXT(".")) ? path : path + TEXT(".") + FPackageName::GetShortName(path);
	candidates.Add(full);
	if (!full.EndsWith(TEXT("_C"))) candidates.Add(full + TEXT("_C"));
	for (const FString& candidate : candidates) {
		UObject* object = StaticLoadObject(UObject::StaticClass(), nullptr, *candidate, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (const UBlueprint* blueprint = Cast<UBlueprint>(object)) object = blueprint->GeneratedClass;
		if (object) return object;
	}
	return nullptr;
}

FModAsset UModAssetSubsystem::Load(const UObject* context, const FString& assetPath, const FString& animPath, const TCHAR* who)
{
	UModAssetSubsystem* self = Get(context);
	if (!self || assetPath.IsEmpty()) return FModAsset();
	const FString key = animPath.IsEmpty() ? assetPath : assetPath + TEXT("|") + animPath;
	if (const FModAsset* found = self->assets.Find(key)) return *found;

	FModAsset asset;
	UObject* object = Resolve(assetPath);
	if (UStaticMesh* staticMesh = Cast<UStaticMesh>(object)) {
		asset.kind = EModAssetKind::StaticMesh;
		asset.staticMesh = staticMesh;
	}
	else if (USkeletalMesh* skeletalMesh = Cast<USkeletalMesh>(object)) {
		asset.kind = EModAssetKind::SkeletalMesh;
		asset.skeletalMesh = skeletalMesh;
	}
	else if (UClass* cls = Cast<UClass>(object); cls && cls->IsChildOf(AActor::StaticClass()) && !cls->HasAnyClassFlags(CLASS_Abstract)) {
		asset.kind = EModAssetKind::Actor;
		asset.actorClass = cls;
	}
	else {
		self->Warn(FString::Printf(TEXT("%s 的 %s 要填静态网格、骨骼网格或Actor蓝图，实际：%s，跳过"), who, *assetPath, KindName(object)));
	}

	if (!animPath.IsEmpty() && asset.IsValid()) {
		if (asset.kind != EModAssetKind::SkeletalMesh) {
			self->Warn(FString::Printf(TEXT("%s 的 %s 是%s，动画 %s 只对骨骼网格有用，忽略"), who, *assetPath, KindName(ObjectOf(asset)), *animPath));
		}
		else {
			UObject* anim = Resolve(animPath);
			UClass* animClass = Cast<UClass>(anim);
			if (UAnimSequenceBase* sequence = Cast<UAnimSequenceBase>(anim)) asset.animation = sequence;
			else if (animClass && animClass->IsChildOf(UAnimInstance::StaticClass())) asset.animClass = animClass;
			else self->Warn(FString::Printf(TEXT("%s 的动画 %s 加载失败，或不是动画序列/动画蓝图，%s 保持静止"), who, *animPath, *assetPath));
		}
	}
	self->assets.Add(key, asset);
	return asset;
}

FModAsset UModAssetSubsystem::Load(const UObject* context, const std::string& assetPath, const std::string& animPath, const TCHAR* who)
{
	return Load(context, FString(UTF8_TO_TCHAR(assetPath.c_str())), FString(UTF8_TO_TCHAR(animPath.c_str())), who);
}

UStaticMesh* UModAssetSubsystem::LoadStaticMesh(const UObject* context, const FString& path, const TCHAR* who)
{
	const FModAsset asset = Load(context, path, FString(), who);
	if (asset.IsValid() && !asset.IsStaticMesh()) {
		if (UModAssetSubsystem* self = Get(context)) {
			self->Warn(FString::Printf(TEXT("%s 的 %s 只能填静态网格，实际：%s，跳过"), who, *path, KindName(ObjectOf(asset))));
		}
	}
	return asset.staticMesh;
}

UStaticMesh* UModAssetSubsystem::LoadStaticMesh(const UObject* context, const std::string& path, const TCHAR* who)
{
	return LoadStaticMesh(context, FString(UTF8_TO_TCHAR(path.c_str())), who);
}

UClass* UModAssetSubsystem::LoadClassOf(const UObject* context, const FString& path, UClass* base, const TCHAR* who)
{
	UModAssetSubsystem* self = Get(context);
	if (!self || path.IsEmpty() || !base) return nullptr;
	const FString key = path + TEXT("|") + base->GetName();
	if (const TObjectPtr<UClass>* found = self->classes.Find(key)) return *found;

	UObject* object = Resolve(path);
	UClass* cls = Cast<UClass>(object);
	if (cls && !cls->IsChildOf(base)) {
		self->Warn(FString::Printf(TEXT("%s 的 %s 必须继承 %s，现在的父类是 %s，跳过"), who, *path, *base->GetName(),
			cls->GetSuperClass() ? *cls->GetSuperClass()->GetName() : TEXT("无")));
		cls = nullptr;
	}
	else if (!cls) {
		self->Warn(FString::Printf(TEXT("%s 的 %s 要填继承 %s 的蓝图，实际：%s，跳过"), who, *path, *base->GetName(), KindName(object)));
	}
	self->classes.Add(key, cls);
	return cls;
}

FBox UModAssetSubsystem::GetLocalBounds(const UObject* context, const FModAsset& asset)
{
	if (asset.staticMesh) return asset.staticMesh->GetBounds().GetBox();
	if (asset.skeletalMesh) return asset.skeletalMesh->GetBounds().GetBox();
	UModAssetSubsystem* self = Get(context);
	if (!self || !asset.actorClass) return FBox(FVector(-50.f), FVector(50.f));
	if (const FBox* found = self->actorBounds.Find(asset.actorClass.Get())) return *found;

	// 只构造组件、不走FinishSpawning：不会触发蓝图的BeginPlay(声音、计时器之类)。
	FBox box(FVector(-50.f), FVector(50.f));
	FActorSpawnParameters params;
	params.bDeferConstruction = true;
	params.ObjectFlags |= RF_Transient;
	params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform transform(kMeasureLocation);
	if (AActor* actor = self->GetWorld()->SpawnActor<AActor>(asset.actorClass, transform, params)) {
		actor->ExecuteConstruction(transform, nullptr, nullptr, /*bIsDefaultTransform=*/false);
		const FBox measured = actor->CalculateComponentsBoundingBoxInLocalSpace(/*bNonColliding=*/true);
		if (measured.IsValid && !measured.GetSize().IsNearlyZero()) box = measured;
		actor->Destroy();
	}
	self->actorBounds.Add(asset.actorClass.Get(), box);
	return box;
}
