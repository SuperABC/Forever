#include "ForeverConfigBridgeSubsystem.h"

#include "common/error.h"

#include "ForeverModSubsystem.h"
#include "ForeverDialogUtils.h"
#include "UI/FadeSubsystem.h"
#include "Framework/ForeverFrameworkActor.h"

#include "common/config.h"
#include "story/script.h"

#include "Misc/Paths.h"
#include "Kismet/GameplayStatics.h"
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"

namespace {

	// 配置界面所有Config读写都走这同一个路径——和UForeverModSubsystem::Initialize()读的是同一个文件
	// (默认config.json，命令行带了配置文件路径时是那个文件)，Start Game校验通过时写回这里。
	FString GetConfigPath() {
		return UForeverModSubsystem::GetConfigFilePath();
	}

} // namespace

TMap<FString, TArray<FString>> UForeverConfigBridgeSubsystem::ComputeRequiredModIds() const {
	TMap<FString, TArray<FString>> required;
	lastModRowsError.Reset();

	// 全部Story screen脚本的mod_dependences——无条件计入，不看这份脚本自己有没有被启用
	// (Story screen里的脚本本来就是"要加载"的，没有单独的启用/禁用开关)。
	for (const std::string& scriptPath : Config::GetStoryScripts()) {
		FString dependent = FString::Printf(TEXT("剧情脚本 %s"), *FPaths::GetCleanFilename(UTF8_TO_TCHAR(scriptPath.c_str())));
		std::vector<std::string> dependences;
		std::string error;
		if (!Script::TryReadModDependences(scriptPath, dependences, error)) {
			// 菜单只是在算依赖锁定：脚本写坏不能让异常穿进 Slate。真正开局仍由完整解析拒绝。
			if (!lastModRowsError.IsEmpty()) lastModRowsError += TEXT("\n");
			lastModRowsError += FString::Printf(TEXT("%s: %s"),
				*FPaths::GetCleanFilename(UTF8_TO_TCHAR(scriptPath.c_str())), UTF8_TO_TCHAR(error.c_str()));
			continue;
		}
		for (const std::string& id : dependences) {
			required.FindOrAdd(UTF8_TO_TCHAR(id.c_str())).AddUnique(dependent);
		}
	}

	// 每个真正被启用的mod id自己声明的依赖——按modId粒度，不会因为同一个DLL里另一个不
	// 相关的mod被启用而被迫多算一堆依赖，见config.h GetModDependences()注释。
	for (const Config::ModEntry& entry : Config::GetModEnables()) {
		if (!entry.enabled) continue;
		FString dependent = UTF8_TO_TCHAR(entry.modId.c_str());
		for (const std::string& id : Config::GetModDependences(entry.modId)) {
			required.FindOrAdd(UTF8_TO_TCHAR(id.c_str())).AddUnique(dependent);
		}
	}

	return required;
}

TArray<FString> UForeverConfigBridgeSubsystem::GetDllPaths() const {
	TArray<FString> result;
	for (const std::string& path : Config::GetDllPaths()) {
		result.Add(UTF8_TO_TCHAR(path.c_str()));
	}
	return result;
}

TArray<FModRow> UForeverConfigBridgeSubsystem::GetModRows() const {
	TArray<FModRow> rows;
	TMap<FString, TArray<FString>> required = ComputeRequiredModIds();

	// 消费依赖：只收已启用mod声明的，key=被消费的mod id，value=消费它的已启用mod id。只用来提示，不锁定。
	TMap<FString, TArray<FString>> consumed;
	for (const Config::ModEntry& entry : Config::GetModEnables()) {
		if (!entry.enabled) continue;
		FString consumer = UTF8_TO_TCHAR(entry.modId.c_str());
		for (const std::string& id : Config::GetModConsumptions(entry.modId)) {
			consumed.FindOrAdd(UTF8_TO_TCHAR(id.c_str())).AddUnique(consumer);
		}
	}

	for (const Config::ModEntry& entry : Config::GetModEnables()) {
		FModRow row;
		row.DllPath = UTF8_TO_TCHAR(entry.dllPath.c_str());
		row.ConceptKey = UTF8_TO_TCHAR(entry.conceptKey.c_str());
		row.ModId = UTF8_TO_TCHAR(entry.modId.c_str());
		row.bEnabled = entry.enabled;
		row.Args = UTF8_TO_TCHAR(Config::GetModArgs(entry.conceptKey, entry.modId).c_str());
		if (const TArray<FString>* dependents = required.Find(row.ModId)) {
			row.bLocked = true;
			row.Dependents = *dependents;
		}
		if (const TArray<FString>* consumers = consumed.Find(row.ModId)) {
			row.bConsumed = true;
			row.Consumers = *consumers;
		}
		rows.Add(row);
	}

	return rows;
}

void UForeverConfigBridgeSubsystem::AddDllPath(const FString& Path) {
	Config::AddDllPath(TCHAR_TO_UTF8(*Path));
}

void UForeverConfigBridgeSubsystem::RemoveDllPath(const FString& Path) {
	Config::RemoveDllPath(TCHAR_TO_UTF8(*Path));
}

FString UForeverConfigBridgeSubsystem::GetModArgs(const FString& ConceptKey, const FString& ModId) const {
	return UTF8_TO_TCHAR(Config::GetModArgs(TCHAR_TO_UTF8(*ConceptKey), TCHAR_TO_UTF8(*ModId)).c_str());
}

void UForeverConfigBridgeSubsystem::SetModArgs(const FString& ConceptKey, const FString& ModId, const FString& Args) {
	Config::SetModArgs(TCHAR_TO_UTF8(*ConceptKey), TCHAR_TO_UTF8(*ModId), TCHAR_TO_UTF8(*Args.TrimStartAndEnd()));
}

void UForeverConfigBridgeSubsystem::SetModEnabled(const FString& ConceptKey, const FString& ModId, bool bEnabled) {
	Config::SetModEnabled(TCHAR_TO_UTF8(*ConceptKey), TCHAR_TO_UTF8(*ModId), bEnabled);
}

TArray<FString> UForeverConfigBridgeSubsystem::GetResourceRootPaths() const {
	TArray<FString> result;
	for (const std::string& path : Config::GetResourceRootPaths()) {
		result.Add(UTF8_TO_TCHAR(path.c_str()));
	}
	return result;
}

void UForeverConfigBridgeSubsystem::AddResourcePath(const FString& Path) {
	Config::AddResourcePath(TCHAR_TO_UTF8(*Path));
}

void UForeverConfigBridgeSubsystem::RemoveResourcePath(const FString& Path) {
	Config::RemoveResourcePath(TCHAR_TO_UTF8(*Path));
}

void UForeverConfigBridgeSubsystem::GetMapSize(int32& OutWidth, int32& OutHeight) const {
	int width = 0, height = 0;
	AForeverFrameworkActor::GetNewMapSize(width, height);
	OutWidth = width;
	OutHeight = height;
}

void UForeverConfigBridgeSubsystem::SetMapSize(int32 Width, int32 Height) {
	Config::SetMapSize(Width, Height);
}

TArray<FString> UForeverConfigBridgeSubsystem::GetEnabledScriptMods() const {
	TArray<FString> result;
	for (const auto& [id, args] : Config::GetConceptMods("script_mods")) {
		if (Config::IsModDiscovered("Scripts", id)) result.Add(UTF8_TO_TCHAR(id.c_str())); // 藏起来的陈旧id不算
	}
	return result;
}

FString UForeverConfigBridgeSubsystem::GetMainStory() const {
	// 主线mod被取消启用/不在当前加载的dll里就算没选。
	const FString mainStory = UTF8_TO_TCHAR(Config::GetMainStoryScriptModName().c_str());
	return GetEnabledScriptMods().Contains(mainStory) ? mainStory : FString();
}

void UForeverConfigBridgeSubsystem::SetMainStory(const FString& ModId) {
	if (!GetEnabledScriptMods().Contains(ModId)) return;
	Config::SetMainStoryScriptModName(TCHAR_TO_UTF8(*ModId));
}

TArray<FString> UForeverConfigBridgeSubsystem::GetStoryScripts() const {
	TArray<FString> result;
	for (const std::string& path : Config::GetStoryScripts()) {
		result.Add(UTF8_TO_TCHAR(path.c_str()));
	}
	return result;
}

void UForeverConfigBridgeSubsystem::AddStoryScript(const FString& Path) {
	Config::AddStoryScript(TCHAR_TO_UTF8(*Path));
}

void UForeverConfigBridgeSubsystem::RemoveStoryScript(const FString& Path) {
	Config::RemoveStoryScript(TCHAR_TO_UTF8(*Path));
}

bool UForeverConfigBridgeSubsystem::ValidateAndStartGame(FString& OutFailureMessage) {
	return StartGame(OutFailureMessage, true);
}

bool UForeverConfigBridgeSubsystem::StartGameWithCommandLineConfig(FString& OutFailureMessage) {
	return StartGame(OutFailureMessage, false);
}

bool UForeverConfigBridgeSubsystem::StartGame(FString& OutFailureMessage, bool bWriteConfig) try {
	TArray<FString> failures;

	// 刷新缓存的.layout/.script文件列表，让运行中往资源目录里增删的文件在这次开局生效。
	Config::RescanFiles();
	// .script的解析结果有缓存：清掉再读，改过的mod_dependences才会被下面的校验看到(还有Script活着时不清)。
	Script::ClearCache();

	for (const std::string& scriptPath : Config::GetStoryScripts()) {
		for (const std::string& id : Script::GetModDependences(scriptPath)) {
			if (!Config::IsModIdEnabled(id)) {
				failures.Add(FString::Printf(TEXT("剧情脚本 %s 依赖的mod \"%s\" 未启用"),
					UTF8_TO_TCHAR(scriptPath.c_str()), UTF8_TO_TCHAR(id.c_str())));
			}
		}
	}

	for (const Config::ModEntry& entry : Config::GetModEnables()) {
		if (!entry.enabled) continue;
		for (const std::string& id : Config::GetModDependences(entry.modId)) {
			if (!Config::IsModIdEnabled(id)) {
				failures.Add(FString::Printf(TEXT("Mod \"%s\" 依赖的mod \"%s\" 未启用"),
					UTF8_TO_TCHAR(entry.modId.c_str()), UTF8_TO_TCHAR(id.c_str())));
			}
		}
	}

	// 路网和取名必须且只能启用一个mod，缺一个游戏就没法生成地图/市民。
	struct FUniqueConcept { const char* key; const TCHAR* label; };
	for (const FUniqueConcept& item : { FUniqueConcept{ "Roadnets", TEXT("路网(Roadnet)") }, FUniqueConcept{ "Names", TEXT("取名(Name)") } }) {
		int32 enabledCount = 0;
		for (const Config::ModEntry& entry : Config::GetModEnables()) {
			if (entry.enabled && entry.conceptKey == item.key) enabledCount++;
		}
		if (enabledCount == 0) {
			failures.Add(FString::Printf(TEXT("没有启用任何%s mod，必须且只能启用一个"), item.label));
		}
		else if (enabledCount > 1) {
			failures.Add(FString::Printf(TEXT("启用了%d个%s mod，必须且只能启用一个"), enabledCount, item.label));
		}
	}

	// 主线剧情mod必须从已启用的script mod里选一个。
	{
		// GetMainStory在main_story没设、或所选script mod已被取消启用/不在当前dll里时都返回空：统一报"没有选择"。
		if (GetMainStory().IsEmpty()) {
			failures.Add(TEXT("没有选择主线剧情mod(Story面板的主线列表里选一个)"));
		}
	}

	if (failures.Num() > 0) {
		OutFailureMessage = FString::Join(failures, TEXT("\n"));
		return false;
	}

	UGameInstance* gameInstance = GetGameInstance();
	if (gameInstance) {
		if (UForeverModSubsystem* modSubsystem = gameInstance->GetSubsystem<UForeverModSubsystem>()) {
			FString mountFailure;
			if (!modSubsystem->MountModContent(mountFailure)) {
				OutFailureMessage = FString::Printf(TEXT("无法开始游戏：\n%s"), *mountFailure);
				return false;
			}
		}
	}
	// 全部校验通过(包括mod UE内容挂载检查)才写回config.json——只在这一刻保存一次，中途编辑不自动保存。
	// 用命令行配置文件直接开局时没经过编辑，不写回(不改动那个文件)。
	if (bWriteConfig) Config::WriteConfig(TCHAR_TO_UTF8(*GetConfigPath()));

	if (gameInstance) {
		// 先变黑再进World(OpenLevel要同步加载很久，期间画面不刷新)，见UFadeSubsystem。
		if (UFadeSubsystem* fade = gameInstance->GetSubsystem<UFadeSubsystem>()) {
			fade->OpenWorldLevel();
		}
		else {
			UGameplayStatics::OpenLevel(gameInstance, FName(TEXT("/Game/Levels/World.World")));
		}
	}

	return true;
}
catch (...) {
	// 开始游戏途中抛了异常(多半来自mod或坏数据)：变成一条错误提示，不让它穿进引擎。
	const ErrorReport report = DescribeCurrentException();
	UE_LOG(LogTemp, Error, TEXT("开始游戏失败：\n%s"), UTF8_TO_TCHAR(report.ToText().c_str()));
	OutFailureMessage = FString::Printf(TEXT("开始游戏失败：%s"), UTF8_TO_TCHAR(report.ToLine().c_str()));
	return false;
}

bool UForeverConfigBridgeSubsystem::SaveConfigWithDialog(FString& OutError) try {
	FString path;
	if (!ForeverDialog::SaveFile(TEXT("保存配置"), TEXT("JSON (*.json)|*.json"), TEXT("config.json"), path)) {
		return false;
	}
	Config::WriteConfig(TCHAR_TO_UTF8(*path));
	return true;
}
catch (...) {
	// 保存配置途中抛了异常(多半来自mod或坏数据)：变成一条错误提示，不让它穿进引擎。
	const ErrorReport report = DescribeCurrentException();
	UE_LOG(LogTemp, Error, TEXT("保存配置失败：\n%s"), UTF8_TO_TCHAR(report.ToText().c_str()));
	OutError = FString::Printf(TEXT("保存配置失败：%s"), UTF8_TO_TCHAR(report.ToLine().c_str()));
	return false;
}

bool UForeverConfigBridgeSubsystem::LoadConfigWithDialog(FString& OutError) try {
	FString path;
	if (!ForeverDialog::OpenFile(TEXT("读取配置"), TEXT("JSON (*.json)|*.json"), path)) {
		return false;
	}

	UGameInstance* gameInstance = GetGameInstance();
	UForeverModSubsystem* modSubsystem = gameInstance ? gameInstance->GetSubsystem<UForeverModSubsystem>() : nullptr;
	if (!modSubsystem || !modSubsystem->ReloadConfigFrom(path)) {
		OutError = TEXT("配置文件无效或为空");
		return false;
	}

	// 写绝对路径，所选文件里的相对路径已按它自己所在目录解析。
	Config::WriteConfig(TCHAR_TO_UTF8(*GetConfigPath()));
	return true;
}
catch (...) {
	// 读取配置途中抛了异常(多半来自mod或坏数据)：变成一条错误提示，不让它穿进引擎。
	const ErrorReport report = DescribeCurrentException();
	UE_LOG(LogTemp, Error, TEXT("读取配置失败：\n%s"), UTF8_TO_TCHAR(report.ToText().c_str()));
	OutError = FString::Printf(TEXT("读取配置失败：%s"), UTF8_TO_TCHAR(report.ToLine().c_str()));
	return false;
}

bool UForeverConfigBridgeSubsystem::SelectFolder(FString& OutPath) const {
	IDesktopPlatform* desktopPlatform = FDesktopPlatformModule::Get();
	if (!desktopPlatform) {
		return false;
	}

	FString selected;
	bool success = desktopPlatform->OpenDirectoryDialog(
		ForeverDialog::GetParentWindowHandle(), TEXT("选择文件夹"), TEXT(""), selected);
	if (success) {
		OutPath = selected;
	}
	return success;
}

bool UForeverConfigBridgeSubsystem::SelectFile(const FString& FileFilter, FString& OutPath) const {
	return ForeverDialog::OpenFile(TEXT("选择文件"), FileFilter, OutPath);
}
