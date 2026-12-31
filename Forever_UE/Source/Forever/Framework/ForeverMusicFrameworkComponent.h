#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "Async/Future.h"

#include <atomic>

#include "Player/ForeverAudioStream.h"

#include "ForeverMusicFrameworkComponent.generated.h"

class UAudioComponent;
class USoundBase;
class USoundClass;
class USoundMix;

// 文件音乐的声音对象：音频线程要多少就从流式解码器(FForeverAudioStream)里解多少，不把整首解进内存。
// 进度=已经交出去的帧数，暂停时音频线程不来取所以进度停住，循环时读到结尾跳回开头。不循环时读到结尾就只喂静音，
// 由UForeverMusicFrameworkComponent看到IsFinished()后停掉。解码器只在音频线程里用(起始跳转在线程池里提前做好)。
UCLASS()
class FOREVER_API UForeverStreamSoundWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	void Setup(FForeverAudioStreamPtr inStream, int64 startFrame, bool bInLoop);
	double GetPositionSeconds() const;
	bool IsFinished() const { return bFinished.load(); }

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	FForeverAudioStreamPtr stream;
	std::atomic<int64> frameCursor{ 0 }; // 下一帧的下标
	std::atomic<bool> bLoopPlayback{ false };
	std::atomic<bool> bFinished{ false };
};

// 音乐音轨的UE侧：每帧对照Core的MusicTracks(Player::GetMusic)去播，并把实际进度/时长/状态写回Core，详见
// ForeverMusicFrameworkComponent.md。一律2D、按界面声音处理(暂停游戏时继续放)。
// 音量：每条音轨按Core记的声音类别每帧从玩家设置里取(拖音量条正在放的歌马上变)；不走音轨的声音(音效、对话语音……)
// 都在项目默认声音分类SC_World里，由这里按"世界声音"音量用混音SM_Volume实时调。
UCLASS()
class FOREVER_API UForeverMusicFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverMusicFrameworkComponent();
	virtual void TickComponent(float deltaTime, ELevelTick tickType, FActorComponentTickFunction* thisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type endPlayReason) override;

	// 压缩文件缓存上限(字节)：切回最近放过的歌不用重新读盘。不缓存解码出来的PCM(流式解码)。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	int64 maxCachedBytes = 64ll * 1024 * 1024;

private:
	// UE这边正在放的一条音轨(声音对象和音频组件在下面的UPROPERTY表里，按轨道名)。
	struct FPlaying {
		uint64 generation = 0;     // 对应Core Track::generation，变了就从Core记的进度重新开始
		FString asset;
		FString category;          // Core记的声音类别，按它取音量
		bool bLoop = false;
		bool bAssetSound = false;  // UE资产(否则是文件)
		double startSeconds = 0.0; // 这次从哪开始
		double duration = 0.0;
		double assetPosition = 0.0; // UE资产的进度(OnAudioPlaybackPercent回调写)
		bool bAssetFinished = false;
		bool bEnded = false;
		bool bError = false;
		bool bLoading = false;     // 文件资产：在等线程池打开解码器并跳到起始位置(opening表)
		bool bPausedApplied = false; // 已经对音频组件SetPaused过的状态，和Core不一样时再设
	};

	// 线程池打开解码器的结果。
	struct FOpened {
		FForeverAudioStreamPtr stream;
		FForeverAudioBytes bytes;
		FString fullPath;
		FDateTime stamp;
		int64 totalFrames = 0;
	};

	// 开始/重新开始一条音轨(generation变了时)。文件在线程池里读盘(没缓存时)、打开解码器、跳到起始位置，状态先是加载中。
	void Start(const FString& track, double startSeconds, const FString& asset, bool bLoop, uint64 generation);
	void BeginFilePlayback(const FString& track, FPlaying& playing, const FOpened& opened);
	void StopAudio(const FString& track);
	// 给新建的音频组件设声音分类(SC_Track：不受"世界声音"混音影响，音量由音轨类别单独管)。
	void SetupTrackComponent(UAudioComponent* component);
	// "世界声音"音量变了就更新混音(SM_Volume对SC_World的覆盖)，第一次顺带把混音推上去。
	void ApplyWorldVolume();

	TMap<FString, FPlaying> playing;
	UPROPERTY()
	TMap<FString, TObjectPtr<UAudioComponent>> audioComponents;

	// 压缩文件缓存(完整路径 -> 原文件字节+修改时间+总帧数)，MP3的总帧数要整首扫一遍才知道，记下来下次打开不用再扫。
	struct FCached {
		FForeverAudioBytes bytes;
		FDateTime stamp;
		int64 totalFrames = 0;
		uint64 lastUsed = 0;
	};
	TMap<FString, FCached> cache;
	// 每条音轨正在线程池里打开的解码器(轨道名 -> 结果)。generation变了重新开始时直接换掉，旧结果没人要了随它释放。
	TMap<FString, TFuture<TSharedPtr<FOpened, ESPMode::ThreadSafe>>> opening;
	int64 cachedBytes = 0;
	uint64 useCounter = 0;
	TSet<FString> warned;

	UPROPERTY()
	TObjectPtr<USoundClass> trackSoundClass;
	UPROPERTY()
	TObjectPtr<USoundClass> worldSoundClass;
	UPROPERTY()
	TObjectPtr<USoundMix> volumeMix;
	bool bSoundAssetsLoaded = false;
	bool bMixPushed = false;
	float appliedWorldVolume = -1.f;
};
