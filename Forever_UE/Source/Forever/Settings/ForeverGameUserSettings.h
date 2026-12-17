#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "ForeverGameUserSettings.generated.h"

// 一种声音类别：id对应Core音轨的category(空串和不认识的都按kWorld算)，display是设置界面上的名字。
struct FForeverSoundCategory
{
	const TCHAR* id;
	const TCHAR* display;
};

// 玩家设置：画面(以后)、操控(键位改动、鼠标灵敏度/反转)、文件(截屏路径、默认存档路径)、声音(各类别音量)。
// 用UE标准的GameUserSettings(DefaultEngine.ini登记成GameUserSettingsClassName)，引擎启动时自动读进内存，
// 存在GameUserSettings.ini：编辑器里是<项目>/Saved/Config/WindowsEditor/，打包版是%LOCALAPPDATA%/Forever/Saved/Config/Windows/。
// 和config.json、存档都无关。setter只改内存，改完调SaveSettings()写盘(界面每次改完调；滑条松手才调)。详见ForeverGameUserSettings.md。
UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class FOREVER_API UForeverGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	// 项目的设置对象(GEngine->GetGameUserSettings())。DefaultEngine.ini没登记本类时为空。
	static UForeverGameUserSettings* Get();

	// ---- 文件 ----
	// 截屏文件夹：没设置时是默认的<项目Saved>/Photos。
	FString GetScreenshotFolder() const;
	static FString GetDefaultScreenshotFolder();
	const FString& GetScreenshotPath() const { return screenshotPath; } // 空=默认
	void SetScreenshotPath(const FString& path) { screenshotPath = path; }
	// 默认存档路径：点保存游戏时对话框一打开所在的文件夹，空=系统对话框自己决定。实际存到哪由玩家选。
	const FString& GetSavePath() const { return savePath; }
	void SetSavePath(const FString& path) { savePath = path; }

	// ---- 操控 ----
	// 键位改动：只存玩家改过的动作，没改的用UForeverKeyBindingSubsystem里的默认键。
	bool FindKeyOverride(FName action, FKey& outKey) const;
	void SetKeyOverride(FName action, const FKey& key) { keyOverrides.Add(action, key); }
	void ClearKeyOverride(FName action) { keyOverrides.Remove(action); }
	void ClearAllKeyOverrides() { keyOverrides.Empty(); }
	// 鼠标视角：灵敏度倍数(kMinMouseSensitivity~kMaxMouseSensitivity，默认1)和Y轴反转，只作用于鼠标，不管手柄。
	static constexpr float kMinMouseSensitivity = 0.2f;
	static constexpr float kMaxMouseSensitivity = 3.f;
	float GetMouseSensitivity() const { return mouseSensitivity; }
	void SetMouseSensitivity(float value) { mouseSensitivity = FMath::Clamp(value, kMinMouseSensitivity, kMaxMouseSensitivity); }
	bool GetInvertMouseY() const { return bInvertMouseY; }
	void SetInvertMouseY(bool value) { bInvertMouseY = value; }
	// 把一帧的鼠标视角输入按灵敏度和反转换算(步行角色、载具的鼠标视角都走它)。没有设置对象时原样返回。
	static FVector2D ApplyMouseLook(const FVector2D& look);

	// ---- 声音 ----
	static constexpr const TCHAR* kWorld = TEXT("world");
	// 设置界面列出的声音类别(按顺序)，以后加类别在这里加一行，界面自动多一个音量条。
	static const TArray<FForeverSoundCategory>& GetSoundCategories();
	// 某个类别的音量(0~1，默认1)。category是Core音轨的类别：空串、不在表里的都按kWorld。
	float GetSoundVolume(const FString& category) const;
	void SetSoundVolume(const FString& category, float volume);

private:
	static FString NormalizeCategory(const FString& category);

	UPROPERTY(Config)
	FString screenshotPath;

	UPROPERTY(Config)
	FString savePath;

	UPROPERTY(Config)
	TMap<FName, FKey> keyOverrides;

	UPROPERTY(Config)
	float mouseSensitivity = 1.f;

	UPROPERTY(Config)
	bool bInvertMouseY = false;

	UPROPERTY(Config)
	TMap<FString, float> soundVolumes;
};
