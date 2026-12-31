#pragma once

#include "CoreMinimal.h"

// 压缩的整个音频文件(几MB)，多个解码器共用。
using FForeverAudioBytes = TSharedPtr<const TArray<uint8>, ESPMode::ThreadSafe>;

// 流式解码器：持有压缩的整个文件，要多少解多少(16位有符号PCM，声道交错)，不把整首解进内存。
// 音乐(UForeverMusicFrameworkComponent的UForeverStreamSoundWave)用；对话语音很短，仍用ForeverAudioDecode整段解。
// 一个解码器同一时间只给一个线程用：Open和起始跳转在线程池里做，之后只在音频线程里Read/Seek。见ForeverAudioStream.md。
class FOREVER_API FForeverAudioStream
{
public:
	virtual ~FForeverAudioStream() = default;

	// 按扩展名(wav/ogg/mp3，不分大小写)打开，只支持单声道/立体声。失败返回空并给出原因。
	// knownTotalFrames：上次打开同一个文件得到的总帧数(GetTotalFrames)，MP3给了就不用整个扫一遍去数(0=不知道)。
	// OGG要先在游戏线程调过ForeverAudioDecode::EnsureDecodersLoaded。
	static TSharedPtr<FForeverAudioStream, ESPMode::ThreadSafe> Open(FForeverAudioBytes bytes, const FString& extension,
		int64 knownTotalFrames, FString& error);

	int32 GetSampleRate() const { return sampleRate; }
	int32 GetChannels() const { return channels; }
	int64 GetTotalFrames() const { return totalFrames; } // 一帧=所有声道各一个样本
	double GetDuration() const { return sampleRate > 0 ? static_cast<double>(totalFrames) / sampleRate : 0.0; }

	// 读最多frames帧到out(out要能放下frames*声道数个样本)，返回实际读到的帧数，0=到结尾了。
	virtual int32 Read(int16* out, int32 frames) = 0;
	// 跳到第frame帧(钳到[0,总帧数])。WAV/OGG直接跳；MP3从头重新解到那里(在线程池里做起始跳转，循环回到0很快)。
	virtual bool Seek(int64 frame) = 0;

protected:
	FForeverAudioBytes bytes;
	int32 sampleRate = 0;
	int32 channels = 0;
	int64 totalFrames = 0;
};

using FForeverAudioStreamPtr = TSharedPtr<FForeverAudioStream, ESPMode::ThreadSafe>;
