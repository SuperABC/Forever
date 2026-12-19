#include "ForeverAssetTools.h"

#include "AnimationRuntime.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "FileHelpers.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BoxElem.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "UObject/UnrealType.h"
#include "Engine/Texture2D.h"
#include "Engine/Texture2DArray.h"
#include "Engine/SkinnedAssetCommon.h"
#include "SkeletalMeshEditorSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogForeverTools, Log, All);

bool UForeverAssetTools::MountContent(const FString& rootPath, const FString& contentDir)
{
	FString root = rootPath;
	if (!root.StartsWith(TEXT("/"))) root = TEXT("/") + root;
	if (!root.EndsWith(TEXT("/"))) root += TEXT("/");
	FString dir = FPaths::ConvertRelativePathToFull(contentDir);
	if (!dir.EndsWith(TEXT("/"))) dir += TEXT("/");
	if (!FPaths::DirectoryExists(dir)) {
		UE_LOG(LogForeverTools, Error, TEXT("MountContent: directory does not exist: %s"), *dir);
		return false;
	}
	if (!FPackageName::MountPointExists(root)) {
		FPackageName::RegisterMountPoint(root, dir);
	}
	FAssetRegistryModule& registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	registry.Get().ScanPathsSynchronous({ root.LeftChop(1) }, /*bForceRescan=*/true);
	UE_LOG(LogForeverTools, Log, TEXT("MountContent: %s -> %s"), *root, *dir);
	return true;
}

UPhysicsAsset* UForeverAssetTools::BuildBoxPhysicsAsset(USkeletalMesh* mesh, const FString& assetPath, const TArray<FForeverBoxBody>& boxes)
{
	if (!mesh || boxes.IsEmpty()) {
		UE_LOG(LogForeverTools, Error, TEXT("BuildBoxPhysicsAsset: mesh is null or no boxes."));
		return nullptr;
	}
	const FReferenceSkeleton& refSkeleton = mesh->GetRefSkeleton();
	for (const FForeverBoxBody& box : boxes) {
		if (refSkeleton.FindBoneIndex(box.bone) == INDEX_NONE) {
			UE_LOG(LogForeverTools, Error, TEXT("BuildBoxPhysicsAsset: bone %s not in %s."), *box.bone.ToString(), *mesh->GetPathName());
			return nullptr;
		}
	}

	// 取已有的或新建一个物理资产。已有的原地清空重建，引用它的蓝图/骨骼网格不用改。
	const FString assetName = FPackageName::GetShortName(assetPath);
	UPackage* package = CreatePackage(*assetPath);
	package->FullyLoad();
	UPhysicsAsset* asset = FindObject<UPhysicsAsset>(package, *assetName);
	const bool bCreated = asset == nullptr;
	if (!asset) asset = NewObject<UPhysicsAsset>(package, *assetName, RF_Public | RF_Standalone);
	asset->Modify();
	asset->SkeletalBodySetups.Empty();
	asset->ConstraintSetup.Empty();
	asset->CollisionDisableTable.Empty();
	asset->UpdateBodySetupIndexMap();
	asset->PreviewSkeletalMesh = mesh;

	// 一根骨骼只有一个body：同一骨骼上的多个盒子(车身+驾驶室、机身+机翼...)都加进这个body的AggGeom。
	// CreateNewBody对已有body的骨骼返回原来那个；只在第一次清空，否则每个盒子都把前面的清掉，只剩最后一个
	// (2026-12-18 修：船的重心落在最后一个盒子上翻船、飞机只剩平尾的碰撞)。
	TSet<FName> filledBones;
	for (const FForeverBoxBody& box : boxes) {
		const int32 bodyIndex = FPhysicsAssetUtils::CreateNewBody(asset, box.bone, FPhysAssetCreateParams());
		USkeletalBodySetup* body = asset->SkeletalBodySetups[bodyIndex];
		// 盒体按模型坐标轴对齐给出，换算到骨骼局部：骨骼(如履带板)在参考姿势下可能带旋转。
		const FTransform boneTransform = FAnimationRuntime::GetComponentSpaceTransformRefPose(refSkeleton, refSkeleton.FindBoneIndex(box.bone));
		FKBoxElem elem;
		elem.Center = boneTransform.InverseTransformPosition(box.center);
		elem.Rotation = boneTransform.InverseTransformRotation(FQuat::Identity).Rotator();
		elem.X = box.halfExtent.X * 2.f;
		elem.Y = box.halfExtent.Y * 2.f;
		elem.Z = box.halfExtent.Z * 2.f;
		if (!filledBones.Contains(box.bone)) {
			body->AggGeom.EmptyElements();
			filledBones.Add(box.bone);
		}
		body->AggGeom.BoxElems.Add(elem);
		body->PhysicsType = box.bFollowAnimation ? EPhysicsType::PhysType_Kinematic : EPhysicsType::PhysType_Default;
		body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		body->InvalidatePhysicsData();
		body->CreatePhysicsMeshes();
	}
	// 同一辆车的碰撞体之间不互相碰撞：跟随动画的碰撞体会顶着参与模拟的车体乱跳。
	for (int32 i = 0; i < asset->SkeletalBodySetups.Num(); i++) {
		for (int32 j = i + 1; j < asset->SkeletalBodySetups.Num(); j++) {
			asset->DisableCollision(i, j);
		}
	}
	asset->UpdateBodySetupIndexMap();
	asset->UpdateBoundsBodiesArray();
	asset->MarkPackageDirty();
	if (bCreated) FAssetRegistryModule::AssetCreated(asset);

	mesh->Modify();
	mesh->SetPhysicsAsset(asset);
	mesh->MarkPackageDirty();

	if (!UEditorLoadingAndSavingUtils::SavePackages({ package, mesh->GetOutermost() }, /*bOnlyDirty=*/false)) {
		UE_LOG(LogForeverTools, Error, TEXT("BuildBoxPhysicsAsset: failed to save %s."), *assetPath);
		return nullptr;
	}
	UE_LOG(LogForeverTools, Log, TEXT("BuildBoxPhysicsAsset: %s with %d box bodies for %s."), *assetPath, boxes.Num(), *mesh->GetPathName());
	return asset;
}

namespace {
	UObject* FindSubobject(UObject* asset, const FString& subobjectPath)
	{
		if (!asset) return nullptr;
		UPackage* package = asset->GetOutermost();
		TArray<UObject*> objects;
		GetObjectsWithPackage(package, objects, /*bIncludeNestedObjects=*/true);
		for (UObject* object : objects) {
			if (object && object->GetPathName(package) == subobjectPath) return object;
		}
		UE_LOG(LogForeverTools, Error, TEXT("subobject %s not found in %s."), *subobjectPath, *package->GetName());
		return nullptr;
	}
}

TArray<FString> UForeverAssetTools::ListSubobjects(UObject* asset, const FString& classFilter)
{
	TArray<FString> result;
	if (!asset) return result;
	UPackage* package = asset->GetOutermost();
	TArray<UObject*> objects;
	GetObjectsWithPackage(package, objects, /*bIncludeNestedObjects=*/true);
	for (UObject* object : objects) {
		if (!object) continue;
		const FString className = object->GetClass()->GetName();
		if (!classFilter.IsEmpty() && !className.Contains(classFilter, ESearchCase::IgnoreCase)) continue;
		result.Add(FString::Printf(TEXT("%s (%s)"), *object->GetPathName(package), *className));
	}
	result.Sort();
	return result;
}

TArray<FString> UForeverAssetTools::DumpSubobject(UObject* asset, const FString& subobjectPath)
{
	TArray<FString> result;
	UObject* object = FindSubobject(asset, subobjectPath);
	if (!object) return result;
	for (TFieldIterator<FProperty> it(object->GetClass()); it; ++it) {
		FProperty* property = *it;
		if (!property->HasAnyPropertyFlags(CPF_Edit)) continue;
		FString value;
		property->ExportTextItem_InContainer(value, object, nullptr, object, PPF_None);
		result.Add(property->GetName() + TEXT("=") + value);
	}
	return result;
}

bool UForeverAssetTools::SetSubobjectProperty(UObject* asset, const FString& subobjectPath, const FString& property, const FString& value)
{
	UObject* object = FindSubobject(asset, subobjectPath);
	if (!object) return false;
	FProperty* target = object->GetClass()->FindPropertyByName(*property);
	if (!target) {
		UE_LOG(LogForeverTools, Error, TEXT("SetSubobjectProperty: %s has no property %s."), *object->GetClass()->GetName(), *property);
		return false;
	}
	object->Modify();
	object->PreEditChange(target);
	if (!target->ImportText_InContainer(*value, object, object, PPF_None)) {
		UE_LOG(LogForeverTools, Error, TEXT("SetSubobjectProperty: cannot parse '%s' for %s.%s."), *value, *subobjectPath, *property);
		return false;
	}
	FPropertyChangedEvent event(target, EPropertyChangeType::ValueSet);
	object->PostEditChangeProperty(event);
	object->MarkPackageDirty();
	return true;
}

UTexture2DArray* UForeverAssetTools::BuildTextureArray(const FString& assetPath, const TArray<UTexture2D*>& textures, int32 maxSize) {
	if (textures.Num() == 0 || textures.Contains(nullptr)) {
		UE_LOG(LogTemp, Error, TEXT("BuildTextureArray %s: empty texture list or null entry"), *assetPath);
		return nullptr;
	}
	const FString packageName = FPackageName::ObjectPathToPackageName(assetPath);
	const FString assetName = FPackageName::GetLongPackageAssetName(packageName);
	UPackage* package = CreatePackage(*packageName);
	UTexture2DArray* array = FindObject<UTexture2DArray>(package, *assetName);
	if (!array) {
		array = NewObject<UTexture2DArray>(package, *assetName, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(array);
	}
	array->Modify();
	array->SourceTextures.Reset();
	for (UTexture2D* texture : textures) array->SourceTextures.Add(texture);
	const UTexture2D* first = textures[0];
	array->SRGB = first->SRGB;
	array->CompressionSettings = first->CompressionSettings;
	array->LODGroup = first->LODGroup;
	array->MaxTextureSize = FMath::Max(0, maxSize);
	if (!array->CheckArrayTexturesCompatibility()) {
		UE_LOG(LogTemp, Error, TEXT("BuildTextureArray %s: textures differ in size/format"), *assetPath);
		return nullptr;
	}
	if (!array->UpdateSourceFromSourceTextures(true)) {
		UE_LOG(LogTemp, Error, TEXT("BuildTextureArray %s: UpdateSourceFromSourceTextures failed"), *assetPath);
		return nullptr;
	}
	array->PostEditChange();
	package->MarkPackageDirty();
	UEditorLoadingAndSavingUtils::SavePackages({ package }, false);
	return array;
}

bool UForeverAssetTools::GenerateSkeletalLods(USkeletalMesh* mesh, const TArray<float>& trianglePercents, const TArray<float>& screenSizes) {
	if (!mesh || trianglePercents.Num() != screenSizes.Num()) {
		UE_LOG(LogTemp, Error, TEXT("GenerateSkeletalLods: null mesh or mismatched arrays"));
		return false;
	}
	mesh->Modify();
	// 旧的LOD1以上先删掉，再按参数重新加LODInfo(减面设置)，最后统一重新生成。
	USkeletalMeshEditorSubsystem::RegenerateLOD(mesh, 1, true, false);
	for (int32 i = 0; i < trianglePercents.Num(); i++) {
		FSkeletalMeshLODInfo& info = mesh->AddLODInfo();
		info.ReductionSettings.TerminationCriterion = SkeletalMeshTerminationCriterion::SMTC_NumOfTriangles;
		info.ReductionSettings.NumOfTrianglesPercentage = FMath::Clamp(trianglePercents[i], 0.01f, 1.f);
		info.ReductionSettings.BaseLOD = 0;
		info.ScreenSize = screenSizes[i];
	}
	const bool ok = USkeletalMeshEditorSubsystem::RegenerateLOD(mesh, trianglePercents.Num() + 1, true, false);
	// RegenerateLOD可能按默认值重设切换距离，这里再写一遍。
	for (int32 i = 0; i < screenSizes.Num(); i++) {
		if (FSkeletalMeshLODInfo* info = mesh->GetLODInfo(i + 1)) info->ScreenSize = screenSizes[i];
	}
	mesh->PostEditChange();
	mesh->MarkPackageDirty();
	if (!ok) UE_LOG(LogTemp, Error, TEXT("GenerateSkeletalLods %s: RegenerateLOD failed"), *mesh->GetPathName());
	return ok;
}
