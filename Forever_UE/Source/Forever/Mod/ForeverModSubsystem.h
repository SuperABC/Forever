#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ForeverModSubsystem.generated.h"

// mod发现(Initialize)与mod的Plugin/Pak内容挂载(MountModContent)两阶段，见ForeverModSubsystem.md。
// mod dll的加载和Factory注册不在这里：由Core的Registry单例负责(每局开始Registry::RefreshMods)。
UCLASS()
class FOREVER_API UForeverModSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// 挂载mod自带的UE内容(编辑器下挂Plugin的Content目录，打包版挂.pak)，每次开局调用，可重复。
	// 返回false时OutFailure给出会导致mod内容不可用的原因；调用方必须阻止进入World（按F5直接PIE也一样）。
	bool MountModContent(FString& OutFailure);

	// 用任意路径的配置文件替换内存里的Config状态(菜单"读取配置")。文件打不开/无效(解析后
	// dll_paths、resource_paths、story_scripts全空)时恢复成config.json的内容并返回false。
	// 只更新内存发现状态，不挂载不注册。
	bool ReloadConfigFrom(const FString& Path);

	// Forever模块StartupModule里调用一次：命令行里第一个不带'-'、以.json结尾的参数就是配置文件
	// (Forever.exe <config路径>，拖到图标上打开也是这样传)。记下它(相对路径按启动目录解析)并从命令行里删掉，
	// 否则UE会把它当成要打开的地图URL。必须在引擎读地图参数(UGameEngine::Init)之前调用。
	static void CaptureCommandLineConfig();
	// 命令行带的配置文件路径(CaptureCommandLineConfig记下的)；没带时返回空。
	static FString GetCommandLineConfigPath();
	// 这个进程用的配置文件：命令行指定了就是它，否则是Resource/Config/config.json。读配置和菜单写回都用它。
	static FString GetConfigFilePath();

	// 命令行指定了config、还没开过局时返回true并清掉标记(只生效一次)：菜单据此跳过界面直接开局。
	// 不经菜单直接进World关卡时也会清掉，免得之后退回菜单又自动开局。
	bool ConsumeCommandLineStart();

	// 命令行带了配置文件的进程不回菜单(不给用户在菜单里改那份配置的机会)：退出这一局、开局失败、
	// 这一局出异常都直接退出程序。
	static bool IsCommandLineSession();
	// failure为空：正常退出程序。非空：打Error日志，有人值守时弹框显示原因，再以退出码1退出。
	static void QuitCommandLineSession(const UObject* worldContext, const FString& failure);

private:
	static FString commandLineConfigPath;
	bool bCommandLineStartPending = false;

	// ReadConfig + dll_paths缺省时回退扫描默认目录(resource_paths不回退)，Initialize和ReloadConfigFrom共用。
	void ReadConfigWithFallbacks(const FString& configPath);

	// 已经挂载过的Plugin/Pak挂载点("/PluginName/")，重复调用MountModContent时跳过。
	TSet<FString> mountedMountPoints;
	// 因蓝图接口版本不一致被拒绝挂载的pak：挂载点 -> 原因(给日志、开局错误提示和测试看)。只有打包版会有。
	TMap<FString, FString> rejectedPaks;

public:
	// 被拒绝挂载的mod pak和原因(蓝图接口版本和主程序不一致或缺版本文件)，见ForeverBlueprintVersion.h。
	const TMap<FString, FString>& GetRejectedPaks() const { return rejectedPaks; }
};
