#include "ForeverModSubsystem.h"

#include "common/config.h"

#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/App.h"
#include "Misc/MessageDialog.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/PackageName.h"
#include "Misc/CoreDelegates.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ShaderCodeLibrary.h"
#include "Misc/FileHelper.h"
#include "Mod/ForeverBlueprintVersion.h"

void UForeverModSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	bCommandLineStartPending = !GetCommandLineConfigPath().IsEmpty();
	ReadConfigWithFallbacks(GetConfigFilePath());
}

FString UForeverModSubsystem::commandLineConfigPath;

void UForeverModSubsystem::CaptureCommandLineConfig() {
	const FString original = FCommandLine::Get();
	const TCHAR* begin = *original;
	const TCHAR* cursor = begin;
	while (true) {
		while (*cursor && FChar::IsWhitespace(*cursor)) cursor++;
		const TCHAR* tokenStart = cursor;
		FString token;
		if (!FParse::Token(cursor, token, false)) break;
		if (token.StartsWith(TEXT("-"))) continue; // 开关参数
		const FString value = token.TrimQuotes();
		if (!value.EndsWith(TEXT(".json"), ESearchCase::IgnoreCase)) continue; // .uproject、地图名等
		commandLineConfigPath = FPaths::ConvertRelativePathToFull(FPaths::LaunchDir(), value);
		// 删掉这个参数，剩下的原样拼回去(UE会把第一个不带'-'的参数当地图URL)。
		const FString rest = FString::ConstructFromPtrSize(begin, static_cast<int32>(tokenStart - begin)) + FString(cursor);
		FCommandLine::Set(*rest);
		UE_LOG(LogTemp, Log, TEXT("ForeverModSubsystem: 命令行配置文件 %s"), *commandLineConfigPath);
		return;
	}
}

FString UForeverModSubsystem::GetCommandLineConfigPath() {
	return commandLineConfigPath;
}

FString UForeverModSubsystem::GetConfigFilePath() {
	const FString commandLinePath = GetCommandLineConfigPath();
	return commandLinePath.IsEmpty() ? FPaths::Combine(FPaths::ProjectDir(), TEXT("Resource/Config/config.json")) : commandLinePath;
}

bool UForeverModSubsystem::ConsumeCommandLineStart() {
	const bool bPending = bCommandLineStartPending;
	bCommandLineStartPending = false;
	return bPending;
}

bool UForeverModSubsystem::IsCommandLineSession() {
	return !commandLineConfigPath.IsEmpty();
}

void UForeverModSubsystem::QuitCommandLineSession(const UObject* worldContext, const FString& failure) {
	if (failure.IsEmpty()) {
		// 走玩家控制器的quit命令(PIE里只结束PIE，不会关掉编辑器)。
		UKismetSystemLibrary::QuitGame(worldContext, nullptr, EQuitPreference::Quit, false);
		return;
	}
	UE_LOG(LogTemp, Error, TEXT("ForeverModSubsystem: 命令行配置文件%s的这一局失败，退出程序：\n%s"), *commandLineConfigPath, *failure);
	if (!FApp::IsUnattended()) FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(failure));
	FPlatformMisc::RequestExitWithStatus(false, 1);
}

bool UForeverModSubsystem::ReloadConfigFrom(const FString& Path) {
	Config::ReadConfig(TCHAR_TO_UTF8(*Path));

	// ReadConfig对打不开/语法错误的文件只会留空状态、不报错，这里据此判定无效，恢复成这个进程的配置文件。
	if (Config::GetDllPaths().empty() && !Config::HasResourcePaths() && Config::GetStoryScripts().empty()) {
		ReadConfigWithFallbacks(GetConfigFilePath());
		return false;
	}

	ReadConfigWithFallbacks(Path);
	return true;
}

void UForeverModSubsystem::ReadConfigWithFallbacks(const FString& configPath) {
	// Config内部用std::cerr打印警告，进程(尤其-game Standalone)不一定把它接进Forever.log，所以这里用UE_LOG打印诊断信息。
	UE_LOG(LogTemp, Log, TEXT("ForeverModSubsystem: configPath=%s, exists=%d"),
		*configPath, FPaths::FileExists(configPath) ? 1 : 0);
	Config::ReadConfig(TCHAR_TO_UTF8(*configPath));
	UE_LOG(LogTemp, Log, TEXT("ForeverModSubsystem: ReadConfig后GetDllPaths().size()=%d, GetMods().size()=%d"),
		static_cast<int>(Config::GetDllPaths().size()), static_cast<int>(Config::GetMods().size()));

	std::vector<std::string> mods = Config::GetMods();
	if (mods.empty()) {
		// config.json缺失、解析失败或dll_paths为空时,回退扫描默认的Forever_Mod/目录
		// (和ForeverKeyBindingSubsystem"缺配置就用硬编码默认值"的容错风格一致)。
		const FString defaultModDir = FPaths::ConvertRelativePathToFull(
			FPaths::Combine(FPaths::ProjectDir(), TEXT("../Forever_Mod")));
		UE_LOG(LogTemp, Warning, TEXT("ForeverModSubsystem: config.json 未提供任何dll_paths,回退扫描默认目录 %s。"), *defaultModDir);
		Config::AddDllPath(TCHAR_TO_UTF8(*defaultModDir));
		mods = Config::GetMods();
	}

	// resource_paths不做回退：config.json里没有就是没有。
}

bool UForeverModSubsystem::MountModContent(FString& OutFailure) {
	OutFailure.Reset();
	TArray<FString> failures;
	// 挂载mod自己的UE资产Plugin，Editor/打包分两条路径，原因见ForeverModSubsystem.md。
#if WITH_EDITOR
	// Editor/PIE：直接挂载Plugin的Content目录，不需要cook/pak，也不用在主.uproject里启用。
	for (const std::string& pluginPath : Config::GetPlugins()) {
		FString pluginFile(UTF8_TO_TCHAR(pluginPath.c_str()));
		FString pluginDir = FPaths::GetPath(pluginFile);
		FString pluginName = FPaths::GetBaseFilename(pluginFile);
		FString contentDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(pluginDir, TEXT("Content")));
		FString mountPoint = TEXT("/") + pluginName + TEXT("/");
		if (mountedMountPoints.Contains(mountPoint)) continue; // 上一局已经挂载过
		if (FPaths::DirectoryExists(contentDir)) {
			mountedMountPoints.Add(mountPoint);
			FPackageName::RegisterMountPoint(mountPoint, contentDir);
			if (IAssetRegistry* assetRegistry = IAssetRegistry::Get()) {
				assetRegistry->ScanPathsSynchronous({ mountPoint }, true);
			}
			UE_LOG(LogTemp, Log, TEXT("ForeverModSubsystem: mounted plugin %s -> %s"), *pluginName, *contentDir);
		}
		else {
			failures.Add(FString::Printf(TEXT("mod插件 %s 的Content目录不存在: %s"), *pluginFile, *contentDir));
		}
	}
#else
	// 打包/Shipping：挂载mod的.pak，内部路径固定为"../../../<PluginName>/Content/"(mod自己的pak.bat生成filelist时必须对得上)。
	for (const std::string& pakPath : Config::GetPakFiles()) {
		FString pakFile(UTF8_TO_TCHAR(pakPath.c_str()));
		FString pluginName = FPaths::GetBaseFilename(pakFile);
		FString mountPoint = TEXT("/") + pluginName + TEXT("/");
		if (mountedMountPoints.Contains(mountPoint)) continue; // 上一局已经挂载过
		if (const FString* previousReason = rejectedPaks.Find(mountPoint)) {
			// 上次开局已经判过不兼容。配置里仍保留这个mod时，重试开始游戏必须继续失败，
			// 不能因为这一轮没有再走到版本校验就当成功。
			failures.Add(*previousReason);
			continue;
		}
		if (FCoreDelegates::MountPaksEx.IsBound()) {
			TArray<UE::FMountPaksExArgs> mountArgsArr;
			UE::FMountPaksExArgs& mountArgs = mountArgsArr.AddDefaulted_GetRef();
			mountArgs.PakFilePath = *pakFile;
			mountArgs.Order = 4;
			mountArgs.MountOptions.MountFlags = FPakMountOptions::EMountFlags::SkipContainerFile;
			// 不能靠返回值gate下面的RegisterMountPoint：pak挂载成功时它仍可能返回false，
			// 否则会停在"Mount point ... is not mounted to a valid Root Path yet"的半挂载状态。
			FCoreDelegates::MountPaksEx.Execute(mountArgsArr);
			{
				FString virtualContentDir = TEXT("../../../") + pluginName + TEXT("/Content/");
				// 蓝图接口版本：pak里的蓝图是按某一版主程序的类cook的，版本不一致时蓝图里引用的函数/属性可能已经不在了，
				// 要到运行中用到才出错。所以先读pak里记的版本号(pak已经挂上，文件读得到；还没注册挂载点，资产还加载不了)，
				// 不一致或没有这个文件就卸掉这个pak、不注册挂载点——这个mod的UE资产整体不可用，日志里给出原因。
				FString versionText;
				const bool bHasVersion = FFileHelper::LoadFileToString(versionText, *(virtualContentDir + FOREVER_BLUEPRINT_VERSION_FILE));
				const int32 pakVersion = bHasVersion ? FCString::Atoi(*versionText.TrimStartAndEnd()) : -1;
				if (pakVersion != FOREVER_BLUEPRINT_VERSION) {
					const FString reason = bHasVersion
						? FString::Printf(TEXT("mod pak %s 的蓝图接口版本为 %d，当前游戏需要 %d；请用匹配版本的 SDK 重新打包并重启游戏"),
							*pakFile, pakVersion, FOREVER_BLUEPRINT_VERSION)
						: FString::Printf(TEXT("mod pak %s 缺少 %s（不是用当前 SDK 的 pak.bat 打的包），当前游戏需要蓝图接口版本 %d；请重新打包并重启游戏"),
							*pakFile, FOREVER_BLUEPRINT_VERSION_FILE, FOREVER_BLUEPRINT_VERSION);
					UE_LOG(LogTemp, Error, TEXT("ForeverModSubsystem: mod pak rejected: %s"), *reason);
					rejectedPaks.Add(mountPoint, reason);
					failures.Add(reason);
					if (FCoreDelegates::OnUnmountPak.IsBound()) FCoreDelegates::OnUnmountPak.Execute(pakFile);
					continue;
				}
				mountedMountPoints.Add(mountPoint);
				FPackageName::RegisterMountPoint(mountPoint, virtualContentDir);
				FShaderCodeLibrary::OpenLibrary(pluginName, virtualContentDir);
				if (IAssetRegistry* assetRegistry = IAssetRegistry::Get()) {
					assetRegistry->ScanPathsSynchronous({ mountPoint }, true);
				}
				UE_LOG(LogTemp, Log, TEXT("ForeverModSubsystem: mounted pak %s"), *pluginName);
			}
		}
	}
#endif
	if (!failures.IsEmpty()) {
		OutFailure = FString::Printf(TEXT("以下 mod 的 UE 资产无法挂载：\n%s"), *FString::Join(failures, TEXT("\n")));
		return false;
	}
	return true;
}
