#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ForeverConfigBridgeSubsystem.generated.h"

// 一行mod enable记录，对应Config::ModEntry——Blueprint侧用来在Mod screen按行生成
// ModCheckRow，见.dump/ModPanel.txt还原出的"每个concept一个ScrollBox，每个mod id一行"结构。
USTRUCT(BlueprintType)
struct FModRow
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FString DllPath;

	UPROPERTY(BlueprintReadOnly)
	FString ConceptKey;

	UPROPERTY(BlueprintReadOnly)
	FString ModId;

	UPROPERTY(BlueprintReadOnly)
	bool bEnabled = true;

	// 参数字符串(config.json里id后面的部分)，未启用时是内存暂存的。
	UPROPERTY(BlueprintReadOnly)
	FString Args;

	// 这个(ConceptKey,ModId)当前是否被"其它已启用mod/已添加主线剧情脚本"依赖。bEnabled为真时对应行
	// 整行变灰且不能取消勾选；bEnabled为假时对应行标红、勾选框保持未勾选(可点)，见ModCheckRowWidget。
	UPROPERTY(BlueprintReadOnly)
	bool bLocked = false;

	// bLocked时是谁在依赖它：已启用的mod id，或"剧情脚本 <文件名>"。不锁定时为空。
	UPROPERTY(BlueprintReadOnly)
	TArray<FString> Dependents;

	// 这个mod是否被某个已启用mod声明为消费依赖(Config::GetModConsumptions)。不锁定、不拦开局：
	// 未启用时名字标黄，提示那些mod没有它就不会生成，见ModCheckRowWidget。
	UPROPERTY(BlueprintReadOnly)
	bool bConsumed = false;

	// bConsumed时是哪些已启用的mod消费它。
	UPROPERTY(BlueprintReadOnly)
	TArray<FString> Consumers;
};

// 游戏启动配置界面(Story/Mod/Resource三screen)的Blueprint桥接层，见ForeverConfigBridgeSubsystem.md。
UCLASS()
class FOREVER_API UForeverConfigBridgeSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// ---- Mod screen ----

	// 当前已注册的dll根目录路径列表(Config::GetDllPaths())，即Mod screen左列要展示的
	// 内容——删除某一行=RemoveDllPath(这个根目录)，和AddDllPathButton添加的是同一个
	// 粒度。
	UFUNCTION(BlueprintCallable, Category = "Config")
	TArray<FString> GetDllPaths() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	TArray<FModRow> GetModRows() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void AddDllPath(const FString& Path);

	UFUNCTION(BlueprintCallable, Category = "Config")
	void RemoveDllPath(const FString& Path);

	UFUNCTION(BlueprintCallable, Category = "Config")
	void SetModEnabled(const FString& ConceptKey, const FString& ModId, bool bEnabled);

	// 某个mod的参数字符串(如"--path=x --skip")。未启用的mod也能读写(暂存在内存，不存盘，启用时带上)。
	UFUNCTION(BlueprintCallable, Category = "Config")
	FString GetModArgs(const FString& ConceptKey, const FString& ModId) const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void SetModArgs(const FString& ConceptKey, const FString& ModId, const FString& Args);

	// ---- Resource screen ----

	UFUNCTION(BlueprintCallable, Category = "Config")
	TArray<FString> GetResourceRootPaths() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void AddResourcePath(const FString& Path);

	UFUNCTION(BlueprintCallable, Category = "Config")
	void RemoveResourcePath(const FString& Path);

	// 截屏路径/默认存档路径(config.json的screenshot_path/save_path)：空=默认。不进存档，跟当前配置走。
	UFUNCTION(BlueprintCallable, Category = "Config")
	FString GetScreenshotPath() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void SetScreenshotPath(const FString& Path);

	UFUNCTION(BlueprintCallable, Category = "Config")
	FString GetSavePath() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void SetSavePath(const FString& Path);

	// 新开局的地图长宽(config.json的map_size，没配置时是默认值)。只影响开始新游戏，读档用存档里的地图。
	UFUNCTION(BlueprintCallable, Category = "Config")
	void GetMapSize(int32& OutWidth, int32& OutHeight) const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void SetMapSize(int32 Width, int32 Height);

	// ---- Story screen ----

	UFUNCTION(BlueprintCallable, Category = "Config")
	TArray<FString> GetStoryScripts() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void AddStoryScript(const FString& Path);

	UFUNCTION(BlueprintCallable, Category = "Config")
	void RemoveStoryScript(const FString& Path);

	// 主线剧情mod(config.json的main_story)：只能从已启用的script mod里选一个。
	// GetEnabledScriptMods返回script_mods里已启用的全部id；GetMainStory当前主线mod id(没设返回空串)；
	// SetMainStory只接受已启用的script mod id，其它忽略。
	UFUNCTION(BlueprintCallable, Category = "Config")
	TArray<FString> GetEnabledScriptMods() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	FString GetMainStory() const;

	UFUNCTION(BlueprintCallable, Category = "Config")
	void SetMainStory(const FString& ModId);

	// ---- 共用 ----

	// 校验Story screen全部脚本的mod_dependences + 每个已启用的mod id自己声明的
	// GetModDependences，是否都能在当前启用的mod id集合里找到。全部通过才会写回
	// config.json、触发UForeverModSubsystem::MountModContent()、OpenLevel进入
	// World.World，返回true；否则OutFailureMessage里拼好失败原因，返回false，不做任何
	// 状态改变(不写config.json，不触发注册，不切关卡)。
	UFUNCTION(BlueprintCallable, Category = "Config")
	bool ValidateAndStartGame(FString& OutFailureMessage);

	// 用命令行配置文件直接开局(Forever.exe <config路径>，菜单BeginPlay调用)：校验和进World同ValidateAndStartGame，但不写回配置文件。
	bool StartGameWithCommandLineConfig(FString& OutFailureMessage);

	// 弹保存对话框，把当前内存配置存成所选json(不校验、不动config.json)。取消时返回false
	// 且OutError为空。
	UFUNCTION(BlueprintCallable, Category = "Config")
	bool SaveConfigWithDialog(FString& OutError);

	// 弹打开对话框，用所选json替换当前配置并立即覆盖config.json。取消时返回false且OutError
	// 为空；文件无效时返回false，配置保持原状。成功后调用方需刷新三个面板。
	UFUNCTION(BlueprintCallable, Category = "Config")
	bool LoadConfigWithDialog(FString& OutError);

	// 原生文件夹选择器(IDesktopPlatform)，照抄老工程AStartBase::SelectFolder()。返回false
	// 表示用户取消了选择，OutPath不变。
	UFUNCTION(BlueprintCallable, Category = "Config")
	bool SelectFolder(FString& OutPath) const;

	// 原生文件选择器，FileFilter形如"Script Files (*.script)|*.script"。
	UFUNCTION(BlueprintCallable, Category = "Config")
	bool SelectFile(const FString& FileFilter, FString& OutPath) const;

private:
	// ValidateAndStartGame/StartGameWithCommandLineConfig共用：bWriteConfig决定校验通过后要不要写回配置文件。
	bool StartGame(FString& OutFailureMessage, bool bWriteConfig);

	// GetModRows用的闭包计算：当前"必需启用"的mod id集合=全部Story
	// screen脚本的mod_dependences(无条件计入)∪每个已启用的mod id自己声明的
	// GetModDependences(按modId粒度条件计入)。key=被依赖的mod id，value=依赖它的一方
	// (mod id或"剧情脚本 <文件名>"，去重)。
	TMap<FString, TArray<FString>> ComputeRequiredModIds() const;
};
