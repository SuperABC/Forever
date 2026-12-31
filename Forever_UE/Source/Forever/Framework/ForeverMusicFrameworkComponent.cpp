#include "Framework/ForeverMusicFrameworkComponent.h"

#include "Framework/CoreGuard.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Player/ForeverAudioDecode.h"
#include "Player/ForeverVoiceSubsystem.h"
#include "Settings/ForeverGameUserSettings.h"

#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

#include "player/music.h"
#include "player/player.h"

namespace {
	// 音轨组件的声音分类(中性：不受"世界声音"混音影响)、世界声音分类(项目默认声音分类，DefaultEngine.ini)、调世界音量的混音。
	// 运行时才加载(不在构造函数里用ConstructorHelpers：编辑器里会被常驻，生成工具没法重建这些资产)。
	const TCHAR* kTrackSoundClassPath = TEXT("/Game/Asset/Core/Sound/Class/SC_Track.SC_Track");
	const TCHAR* kWorldSoundClassPath = TEXT("/Game/Asset/Core/Sound/Class/SC_World.SC_World");
	const TCHAR* kVolumeMixPath = TEXT("/Game/Asset/Core/Sound/Class/SM_Volume.SM_Volume");
}

// ---- UForeverStreamSoundWave ----

void UForeverStreamSoundWave::Setup(FForeverAudioStreamPtr inStream, int64 startFrame, bool bInLoop) {
	stream = inStream;
	NumChannels = stream ? stream->GetChannels() : 1;
	SetSampleRate(static_cast<uint32>(stream ? stream->GetSampleRate() : 44100));
	// 时长交给音频组件就会按它自己算的播放时间停，跳转后从中间开始就对不上了：按无限长处理，停由组件这边管。
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = false;
	SoundGroup = SOUNDGROUP_Music;
	frameCursor.store(stream ? FMath::Clamp<int64>(startFrame, 0, stream->GetTotalFrames()) : 0);
	bLoopPlayback.store(bInLoop);
	bFinished.store(false);
}

double UForeverStreamSoundWave::GetPositionSeconds() const {
	if (!stream || stream->GetSampleRate() <= 0) return 0.0;
	return static_cast<double>(frameCursor.load()) / stream->GetSampleRate();
}

int32 UForeverStreamSoundWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) {
	// 音频线程。返回0时引擎补静音。
	if (!stream || NumSamples <= 0 || bFinished.load()) return 0;
	const int32 channels = FMath::Max(1, stream->GetChannels());
	const int32 wantFrames = NumSamples / channels;
	if (wantFrames <= 0) return 0;
	OutAudio.SetNumUninitialized(wantFrames * channels * 2);
	int16* dst = reinterpret_cast<int16*>(OutAudio.GetData());
	int32 written = 0;
	int64 cursor = frameCursor.load();
	while (written < wantFrames) {
		const int32 got = stream->Read(dst + written * channels, wantFrames - written);
		written += got;
		cursor += got;
		if (got > 0) continue;
		// 到结尾了：循环就跳回开头接着解，否则之后只喂静音。
		if (!bLoopPlayback.load() || cursor == 0) {
			bFinished.store(true);
			break;
		}
		stream->Seek(0);
		cursor = 0;
	}
	frameCursor.store(cursor);
	if (written == 0) {
		OutAudio.Reset();
		return 0;
	}
	OutAudio.SetNum(written * channels * 2, EAllowShrinking::No);
	return written * channels;
}

// ---- UForeverMusicFrameworkComponent ----

UForeverMusicFrameworkComponent::UForeverMusicFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true; // 暂停游戏时音乐照常放，进度照常回写
}

void UForeverMusicFrameworkComponent::EndPlay(const EEndPlayReason::Type endPlayReason) {
	TArray<FString> names;
	audioComponents.GetKeys(names);
	for (const FString& name : names) StopAudio(name);
	playing.Reset();
	cache.Reset();
	cachedBytes = 0;
	opening.Reset(); // 还没打开完的任务各自持有自己的数据，结果没人要了就随它释放
	Super::EndPlay(endPlayReason);
}

void UForeverMusicFrameworkComponent::SetupTrackComponent(UAudioComponent* component) {
	if (!bSoundAssetsLoaded) {
		bSoundAssetsLoaded = true;
		trackSoundClass = LoadObject<USoundClass>(nullptr, kTrackSoundClassPath);
		worldSoundClass = LoadObject<USoundClass>(nullptr, kWorldSoundClassPath);
		volumeMix = LoadObject<USoundMix>(nullptr, kVolumeMixPath);
		if (!trackSoundClass || !worldSoundClass || !volumeMix) {
			UE_LOG(LogTemp, Warning, TEXT("音乐：声音分类/混音资产缺失(%s、%s、%s)，音量设置不完整。"), kTrackSoundClassPath, kWorldSoundClassPath, kVolumeMixPath);
		}
	}
	component->bIsUISound = true;
	if (trackSoundClass) component->SoundClassOverride = trackSoundClass;
}

void UForeverMusicFrameworkComponent::ApplyWorldVolume() {
	const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	const float volume = settings ? settings->GetSoundVolume(UForeverGameUserSettings::kWorld) : 1.f;
	if (volume == appliedWorldVolume) return;
	if (!bSoundAssetsLoaded) {
		bSoundAssetsLoaded = true;
		trackSoundClass = LoadObject<USoundClass>(nullptr, kTrackSoundClassPath);
		worldSoundClass = LoadObject<USoundClass>(nullptr, kWorldSoundClassPath);
		volumeMix = LoadObject<USoundMix>(nullptr, kVolumeMixPath);
	}
	appliedWorldVolume = volume;
	if (!worldSoundClass || !volumeMix) return;
	UGameplayStatics::SetSoundMixClassOverride(this, volumeMix, worldSoundClass, volume, 1.f, 0.f, true);
	if (!bMixPushed) {
		UGameplayStatics::PushSoundMixModifier(this, volumeMix);
		bMixPushed = true;
	}
}

void UForeverMusicFrameworkComponent::StopAudio(const FString& track) {
	if (TObjectPtr<UAudioComponent>* found = audioComponents.Find(track)) {
		if (UAudioComponent* component = found->Get()) {
			component->OnAudioFinishedNative.RemoveAll(this);
			component->OnAudioPlaybackPercentNative.RemoveAll(this);
			component->Stop();
			component->DestroyComponent();
		}
	}
	audioComponents.Remove(track);
}

void UForeverMusicFrameworkComponent::Start(const FString& track, double startSeconds, const FString& asset, bool bLoop, uint64 generation) {
	StopAudio(track);
	FPlaying& entry = playing.FindOrAdd(track);
	entry = FPlaying();
	entry.generation = generation;
	entry.asset = asset;
	entry.bLoop = bLoop;
	entry.startSeconds = startSeconds;

	auto warnOnce = [this](const FString& key, const FString& message) {
		if (warned.Contains(key)) return;
		warned.Add(key);
		UE_LOG(LogTemp, Warning, TEXT("音乐：%s"), *message);
	};

	// UE资产(/Game/...或mod插件的/<Mod>/...)：普通音频组件，进度用播放百分比回调，循环在播完回调里重新Play。
	if (asset.StartsWith(TEXT("/"))) {
		USoundBase* sound = LoadObject<USoundBase>(nullptr, *UForeverVoiceSubsystem::ToObjectPath(asset));
		if (!sound) {
			warnOnce(asset, FString::Printf(TEXT("加载不到UE声音资产 %s"), *asset));
			entry.bError = true;
			return;
		}
		entry.bAssetSound = true;
		const float duration = sound->GetDuration();
		entry.duration = duration >= INDEFINITELY_LOOPING_DURATION ? 0.0 : duration;
		UAudioComponent* component = UGameplayStatics::CreateSound2D(this, sound, 1.f, 1.f, 0.f, nullptr, false, false);
		if (!component) {
			entry.bError = true; // 没有音频设备(-nosound)
			return;
		}
		SetupTrackComponent(component);
		component->OnAudioPlaybackPercentNative.AddWeakLambda(this, [this, track](const UAudioComponent*, const USoundWave*, float percent) {
			if (FPlaying* current = playing.Find(track)) current->assetPosition = percent * current->duration;
		});
		component->OnAudioFinishedNative.AddWeakLambda(this, [this, track](UAudioComponent*) {
			if (FPlaying* current = playing.Find(track)) current->bAssetFinished = true;
		});
		component->Play(static_cast<float>(startSeconds));
		entry.assetPosition = startSeconds;
		audioComponents.Add(track, component);
		return;
	}

	// 文件：resource_paths里按文件名找。线程池里读盘(缓存里有就不读)、打开流式解码器、跳到起始位置，状态先是加载中。
	const FString fullPath = ForeverAudioDecode::ResolveResourceFile(asset);
	if (fullPath.IsEmpty()) {
		warnOnce(asset, FString::Printf(TEXT("resource_paths里找不到音乐文件 %s"), *asset));
		entry.bError = true;
		return;
	}
	FForeverAudioBytes cachedBytesPtr;
	int64 knownFrames = 0;
	const FDateTime stamp = IFileManager::Get().GetTimeStamp(*fullPath);
	if (FCached* hit = cache.Find(fullPath)) {
		if (hit->stamp == stamp) {
			cachedBytesPtr = hit->bytes;
			knownFrames = hit->totalFrames;
			hit->lastUsed = ++useCounter;
		}
		else { // 文件改过：重新读
			cachedBytes -= hit->bytes ? hit->bytes->Num() : 0;
			cache.Remove(fullPath);
		}
	}
	entry.bLoading = true;
	ForeverAudioDecode::EnsureDecodersLoaded(); // vorbis动态库要在游戏线程先加载
	opening.Add(track, Async(EAsyncExecution::ThreadPool, [fullPath, stamp, cachedBytesPtr, knownFrames, startSeconds]() -> TSharedPtr<FOpened, ESPMode::ThreadSafe> {
		FForeverAudioBytes bytes = cachedBytesPtr;
		if (!bytes) {
			TSharedPtr<TArray<uint8>, ESPMode::ThreadSafe> loaded = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
			if (!FFileHelper::LoadFileToArray(*loaded, *fullPath)) {
				UE_LOG(LogTemp, Warning, TEXT("音乐：读不了文件 %s"), *fullPath);
				return nullptr;
			}
			bytes = loaded;
		}
		FString error;
		FForeverAudioStreamPtr stream = FForeverAudioStream::Open(bytes, FPaths::GetExtension(fullPath), knownFrames, error);
		if (!stream) {
			UE_LOG(LogTemp, Warning, TEXT("音乐：解码失败 %s：%s"), *fullPath, *error);
			return nullptr;
		}
		stream->Seek(static_cast<int64>(FMath::Max(0.0, startSeconds) * stream->GetSampleRate()));
		TSharedPtr<FOpened, ESPMode::ThreadSafe> opened = MakeShared<FOpened, ESPMode::ThreadSafe>();
		opened->stream = stream;
		opened->bytes = bytes;
		opened->fullPath = fullPath;
		opened->stamp = stamp;
		opened->totalFrames = stream->GetTotalFrames();
		return opened;
	}));
}

void UForeverMusicFrameworkComponent::BeginFilePlayback(const FString& track, FPlaying& entry, const FOpened& opened) {
	entry.bLoading = false;
	entry.duration = opened.stream->GetDuration();
	// 压缩文件进缓存(总帧数一起记下)，超了按最近使用淘汰(正在放的音轨自己的解码器持有一份，淘汰了也照常放完)。
	if (FCached* old = cache.Find(opened.fullPath)) cachedBytes -= old->bytes ? old->bytes->Num() : 0;
	FCached cached;
	cached.bytes = opened.bytes;
	cached.stamp = opened.stamp;
	cached.totalFrames = opened.totalFrames;
	cached.lastUsed = ++useCounter;
	cache.Add(opened.fullPath, cached);
	cachedBytes += opened.bytes->Num();
	while (cachedBytes > maxCachedBytes && cache.Num() > 1) {
		FString oldest;
		uint64 oldestUse = MAX_uint64;
		for (const auto& [path, item] : cache) {
			if (path != opened.fullPath && item.lastUsed < oldestUse) { oldest = path; oldestUse = item.lastUsed; }
		}
		if (oldest.IsEmpty()) break;
		cachedBytes -= cache[oldest].bytes ? cache[oldest].bytes->Num() : 0;
		cache.Remove(oldest);
	}

	UForeverStreamSoundWave* wave = NewObject<UForeverStreamSoundWave>(this);
	wave->Setup(opened.stream, static_cast<int64>(FMath::Max(0.0, entry.startSeconds) * opened.stream->GetSampleRate()), entry.bLoop);
	UAudioComponent* component = UGameplayStatics::CreateSound2D(this, wave, 1.f, 1.f, 0.f, nullptr, false, false);
	if (!component) {
		entry.bError = true; // 没有音频设备(-nosound)
		return;
	}
	SetupTrackComponent(component);
	component->Play();
	entry.bPausedApplied = false;
	audioComponents.Add(track, component);
}

void UForeverMusicFrameworkComponent::TickComponent(float deltaTime, ELevelTick tickType, FActorComponentTickFunction* thisTickFunction) {
	Super::TickComponent(deltaTime, tickType, thisTickFunction);
	CORE_GUARD_BEGIN("UForeverMusicFrameworkComponent::TickComponent")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (!player) return;
	MusicTracks& music = player->GetMusic();
	ApplyWorldVolume();
	const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();

	// Core里已经没有的轨道(stop了)：停掉。
	TArray<FString> names;
	playing.GetKeys(names);
	for (const FString& name : names) {
		if (!music.Find(TCHAR_TO_UTF8(*name))) {
			StopAudio(name);
			playing.Remove(name);
			opening.Remove(name);
		}
	}

	for (const auto& [trackName, track] : music.GetTracks()) {
		const FString name = UTF8_TO_TCHAR(trackName.c_str());
		FPlaying* entry = playing.Find(name);
		if (!entry || entry->generation != track.generation) {
			Start(name, track.position, UTF8_TO_TCHAR(track.asset.c_str()), track.loop, track.generation);
			entry = playing.Find(name);
		}
		if (!entry) continue;
		entry->category = UTF8_TO_TCHAR(track.category.c_str());

		// 在等线程池打开解码器的：好了就开始放；打开失败就是出错。
		if (entry->bLoading) {
			TFuture<TSharedPtr<FOpened, ESPMode::ThreadSafe>>* future = opening.Find(name);
			if (!future) {
				entry->bLoading = false;
				entry->bError = true;
			}
			else if (future->IsReady()) {
				TSharedPtr<FOpened, ESPMode::ThreadSafe> opened = future->Get();
				opening.Remove(name);
				if (opened) BeginFilePlayback(name, *entry, *opened);
				else {
					entry->bLoading = false;
					entry->bError = true;
				}
			}
		}

		UAudioComponent* component = audioComponents.FindRef(name);
		// 音量：按音轨的声音类别从玩家设置里取，每帧设，拖音量条正在放的歌马上变。
		if (component) component->SetVolumeMultiplier(settings ? settings->GetSoundVolume(entry->category) : 1.f);
		if (component && !entry->bEnded && entry->bPausedApplied != track.paused) {
			component->SetPaused(track.paused);
			entry->bPausedApplied = track.paused;
		}

		double position = track.position;
		MusicTracks::Status status = MusicTracks::Status::Playing;
		if (entry->bError) status = MusicTracks::Status::Error;
		else if (entry->bLoading) status = MusicTracks::Status::Loading;
		else if (!entry->bEnded && !entry->bAssetSound) {
			UForeverStreamSoundWave* wave = component ? Cast<UForeverStreamSoundWave>(component->Sound) : nullptr;
			if (wave) position = wave->GetPositionSeconds();
			if (wave && wave->IsFinished()) entry->bEnded = true;
		}
		else if (!entry->bEnded && entry->bAssetSound) {
			position = entry->assetPosition;
			if (entry->bAssetFinished) {
				entry->bAssetFinished = false;
				if (entry->bLoop && component) {
					component->Play(0.f);
					entry->assetPosition = 0.0;
					position = 0.0;
				}
				else entry->bEnded = true;
			}
		}
		if (entry->bEnded) {
			if (component) StopAudio(name);
			status = MusicTracks::Status::Ended;
			position = entry->duration;
		}
		music.Report(trackName, position, entry->duration, status);
	}
	CORE_GUARD_END
}
