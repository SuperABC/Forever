#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include <string>

#include "ModAssetSubsystem.generated.h"

class UAnimSequenceBase;
class USkeletalMesh;
class UStaticMesh;

// 一个资产路径加载出来是什么。
enum class EModAssetKind : uint8 { None, StaticMesh, SkeletalMesh, Actor };

// 加载好的一份资产。资产由UModAssetSubsystem的缓存持有到这一局结束，这个结构随便拷贝。
USTRUCT()
struct FOREVER_API FModAsset
{
	GENERATED_BODY()

	EModAssetKind kind = EModAssetKind::None;
	UPROPERTY()
	TObjectPtr<UStaticMesh> staticMesh;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> skeletalMesh;
	UPROPERTY()
	TObjectPtr<UClass> actorClass;
	// 骨骼网格的动画，最多一个非空，都空=静止姿势。
	UPROPERTY()
	TObjectPtr<UAnimSequenceBase> animation;
	UPROPERTY()
	TObjectPtr<UClass> animClass;

	bool IsValid() const { return kind != EModAssetKind::None; }
	bool IsStaticMesh() const { return kind == EModAssetKind::StaticMesh; }
	static FModAsset FromStaticMesh(UStaticMesh* mesh);
};

// mod(和脚本)填的资产路径统一从这里加载：按加载出来的实际类型认，成功失败都缓存，同一路径只报一次警告。
// 规则见ModAssetSubsystem.md和Dependence/common/mod.md"资产路径规则"。
// who是用途(写进警告里，如"家具")。context是世界里的任意对象。
UCLASS()
class FOREVER_API UModAssetSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 自由摆放的：静态网格/骨骼网格/任意Actor蓝图。路径为空返回None，不报警告。
	static FModAsset Load(const UObject* context, const FString& assetPath, const FString& animPath, const TCHAR* who);
	static FModAsset Load(const UObject* context, const std::string& assetPath, const std::string& animPath, const TCHAR* who);
	// 重复铺、拉伸的：只认静态网格，别的类型报警告返回nullptr。
	static UStaticMesh* LoadStaticMesh(const UObject* context, const FString& path, const TCHAR* who);
	static UStaticMesh* LoadStaticMesh(const UObject* context, const std::string& path, const TCHAR* who);
	// 必须继承base的蓝图类(路灯、门、载具)，没继承报警告返回nullptr。
	static UClass* LoadClassOf(const UObject* context, const FString& path, UClass* base, const TCHAR* who);

	// 模型在自己坐标系里的包围盒(cm，不含摆放缩放)。Actor要临时构造一个来量，每个类只量一次。
	static FBox GetLocalBounds(const UObject* context, const FModAsset& asset);

	// 这一局报过几条警告(测试用)。
	int32 GetWarningCount() const { return warned.Num(); }

private:
	static UModAssetSubsystem* Get(const UObject* context);
	static UObject* Resolve(const FString& path);
	// 同一条只打一次。
	void Warn(const FString& text);

	UPROPERTY()
	TMap<FString, FModAsset> assets;
	UPROPERTY()
	TMap<FString, TObjectPtr<UClass>> classes;
	TMap<TWeakObjectPtr<UClass>, FBox> actorBounds;
	TSet<FString> warned;
};
