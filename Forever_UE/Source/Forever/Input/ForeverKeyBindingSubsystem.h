#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ForeverKeyBindingSubsystem.generated.h"

class UInputAction;
class UInputMappingContext;

// 设置界面"操控"页的一行：一个可绑定的单键动作。
struct FForeverKeyBindingInfo
{
	FName name;
	FText display;   // 中文名
	FText group;     // 分组(步行/载具/交互/界面/测试)
	FKey key;        // 现在生效的键
	FKey defaultKey;
};

// 全部单键动作的按键：默认键写在本类的表里，玩家改过的存在玩家设置(UForeverGameUserSettings)里。
// 动作和映射都是运行时NewObject出来的；移动的前后左右四个键映射到IA_Move(带方向修饰)。改键后马上重建映射。见.md。
UCLASS()
class FOREVER_API UForeverKeyBindingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UInputAction* GetAction(FName bindingName) const;
	// 某个绑定现在生效的按键——UI Only模式下的widget(比如暂停界面)收不到Enhanced Input，
	// 要在NativeOnKeyDown里自己比对按键时用。未知名字返回EKeys::Invalid。
	FKey GetKey(FName bindingName) const;
	UInputMappingContext* GetBindingContext() const { return bindingContext; }

	// 设置界面用：全部可绑定动作(按表的顺序)。
	TArray<FForeverKeyBindingInfo> GetBindings() const;
	// 改一个动作的键：存进玩家设置并写盘，马上重建映射。key无效时不改，返回false。
	bool SetKey(FName bindingName, const FKey& key);
	// 恢复默认：一个/全部。
	void ResetKey(FName bindingName);
	void ResetAllKeys();

private:
	struct FBindingDefinition
	{
		FName name;
		FKey defaultKey;
		const TCHAR* display;
		const TCHAR* group;
		// 移动键：映射到IA_Move，bSwizzle=前后(值放到Y轴)，bNegate=后退/左移(取反)。普通单键动作两个都是false且不是移动。
		bool bMove = false;
		bool bSwizzle = false;
		bool bNegate = false;
	};

	static const TArray<FBindingDefinition>& GetBindingDefinitions();
	static const FBindingDefinition* FindDefinition(FName bindingName);

	// 按"默认键+玩家设置里的改动"重新算keys并把bindingContext的映射整个重建，再通知本地玩家的Enhanced Input重建。
	void RebuildMappings();
	void SaveAndRebuild();

	UPROPERTY()
	TObjectPtr<UInputMappingContext> bindingContext;

	UPROPERTY()
	TMap<FName, TObjectPtr<UInputAction>> actions;

	// 移动键映射的目标动作(/Game/Blueprint/Player/Input/Actions/IA_Move，步行角色和载具都绑它)。
	UPROPERTY()
	TObjectPtr<UInputAction> moveAction;

	TMap<FName, FKey> keys;
};
