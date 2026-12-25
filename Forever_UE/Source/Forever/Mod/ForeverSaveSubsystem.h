#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "common/save.h"

#include "ForeverSaveSubsystem.generated.h"

// 一次已经通过校验、等待World关卡开局时消费的读档请求。纯C++结构，不进反射。
struct FForeverPendingLoad {
	FString path;
	SaveArchive archive;
	SaveManifest manifest;
	// 旧世界卸载后、新世界开局时先拍下当时的配置；在本次读档成功完成前若失败，EndPlay用它恢复配置。
	SaveGame::ConfigSnapshot previousConfig;
	bool restoreConfigOnFailure = false;
};

// 存档/读档的UE侧入口，详见ForeverSaveSubsystem.md。
UCLASS()
class FOREVER_API UForeverSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// 把当前游戏写进Path(.fsav)。失败返回false并给出原因。
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool SaveToFile(const FString& Path, FString& OutError);

	// 先弹保存对话框再SaveToFile。用户取消时返回false、OutError为空。
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool SaveWithDialog(FString& OutError);

	// 读档第一步：读文件并做只依赖存档自身的校验，登记pendingLoad并OpenLevel(World)。
	// 目标mod配置由新世界BeginPlay在旧世界及其mod已完全卸载后才应用和校验，见ForeverSaveSubsystem.md。
	// 菜单和游戏内都调用这一个函数。
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool RequestLoad(const FString& Path, FString& OutError);

	// 先弹打开对话框再RequestLoad。用户取消时返回false、OutError为空。
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool LoadWithDialog(FString& OutError);

	bool HasPendingLoad() const { return pendingLoad.IsValid(); }

	// World关卡开局时取走读档请求(取走之后就清空)。
	TSharedPtr<FForeverPendingLoad> ConsumePendingLoad();

private:
	// 读文件+检查外层头+解压+解析分段容器。
	bool ReadArchive(const FString& Path, SaveArchive& OutArchive, FString& OutError) const;

	TSharedPtr<FForeverPendingLoad> pendingLoad;
};
