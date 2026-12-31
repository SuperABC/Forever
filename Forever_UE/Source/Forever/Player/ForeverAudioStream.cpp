#include "Player/ForeverAudioStream.h"

#include "Audio.h"
#include "Decoders/VorbisAudioInfo.h"
#include "Interfaces/IAudioFormat.h"
#if WITH_DR_LIBS_MP3
#include "dr_libs_mp3decoder.h"
#endif

// 带名字的命名空间：Unity构建会把本文件和ForeverAudioDecode.cpp拼在一起，匿名命名空间里的同名常量会重定义。
namespace ForeverAudioStreamDetail {
	constexpr uint16 kWaveFormatPcm = 1;
	constexpr uint16 kWaveFormatExtensible = 0xFFFE;
	constexpr int32 kMp3MaxSamplesPerFrame = 1152 * 2; // 一帧最多1152个样本×2声道

	// WAV：数据段本来就是16位PCM，直接按游标拷。
	class FWavStream : public FForeverAudioStream {
	public:
		bool Init(FForeverAudioBytes inBytes, FString& error) {
			bytes = inBytes;
			FWaveModInfo info;
			if (!info.ReadWaveInfo(bytes->GetData(), bytes->Num(), &error)) return false;
			const uint16 format = info.pFormatTag ? *info.pFormatTag : 0;
			if ((format != kWaveFormatPcm && format != kWaveFormatExtensible) || !info.pBitsPerSample || *info.pBitsPerSample != 16) {
				error = TEXT("WAV只支持16位PCM");
				return false;
			}
			channels = *info.pChannels;
			sampleRate = static_cast<int32>(*info.pSamplesPerSec);
			data = reinterpret_cast<const int16*>(info.SampleDataStart);
			totalFrames = channels > 0 ? static_cast<int64>(info.SampleDataSize) / (2 * channels) : 0;
			return true;
		}
		virtual int32 Read(int16* out, int32 frames) override {
			const int32 count = static_cast<int32>(FMath::Min<int64>(frames, totalFrames - cursor));
			if (count <= 0) return 0;
			FMemory::Memcpy(out, data + cursor * channels, static_cast<SIZE_T>(count) * channels * 2);
			cursor += count;
			return count;
		}
		virtual bool Seek(int64 frame) override {
			cursor = FMath::Clamp<int64>(frame, 0, totalFrames);
			return true;
		}
	private:
		const int16* data = nullptr;
		int64 cursor = 0;
	};

	// OGG：引擎的Vorbis解码器按块解(ReadCompressedData)，跳转用SeekToFrame。总帧数来自文件头。
	class FOggStream : public FForeverAudioStream {
	public:
		bool Init(FForeverAudioBytes inBytes, FString& error) {
			bytes = inBytes;
			FSoundQualityInfo quality = {};
			if (!vorbis.ReadCompressedInfo(bytes->GetData(), static_cast<uint32>(bytes->Num()), &quality)) {
				error = TEXT("不是有效的Ogg Vorbis文件");
				return false;
			}
			channels = static_cast<int32>(quality.NumChannels);
			sampleRate = static_cast<int32>(quality.SampleRate);
			totalFrames = channels > 0 ? static_cast<int64>(quality.SampleDataSize) / (2 * channels) : 0;
			return true;
		}
		virtual int32 Read(int16* out, int32 frames) override {
			const int32 count = static_cast<int32>(FMath::Min<int64>(frames, totalFrames - cursor));
			if (count <= 0) return 0;
			vorbis.ReadCompressedData(reinterpret_cast<uint8*>(out), false, static_cast<uint32>(count * channels * 2));
			cursor += count;
			return count;
		}
		virtual bool Seek(int64 frame) override {
			cursor = FMath::Clamp<int64>(frame, 0, totalFrames);
			vorbis.SeekToFrame(static_cast<uint32>(cursor));
			return true;
		}
	private:
		FVorbisAudioInfo vorbis;
		int64 cursor = 0;
	};

#if WITH_DR_LIBS_MP3
	// MP3：引擎dr_libs的FMP3Decoder逐帧解，解出来的一帧先放在pending里慢慢给。跳转=从头重新解到目标帧。
	// 总帧数要整个扫一遍才知道(不存PCM，只数)，同一个文件第二次打开由调用方把上次的数传进来。
	class FMp3Stream : public FForeverAudioStream {
	public:
		bool Init(FForeverAudioBytes inBytes, int64 knownTotalFrames, FString& error) {
			bytes = inBytes;
			const TArray<uint8>& file = *bytes;
			// 开头的ID3v2标签：10字节头 + 同步安全整数的标签长度(+可选的10字节尾)，直接跳过。
			if (file.Num() >= 10 && file[0] == 'I' && file[1] == 'D' && file[2] == '3') {
				const int32 tagSize = (file[6] & 0x7F) << 21 | (file[7] & 0x7F) << 14 | (file[8] & 0x7F) << 7 | (file[9] & 0x7F);
				dataStart = 10 + tagSize + ((file[5] & 0x10) ? 10 : 0);
			}
			frameBuffer.SetNumUninitialized(kMp3MaxSamplesPerFrame);
			Restart();
			if (!DecodeNextFrame()) { // 第一帧定下声道和采样率
				error = TEXT("不是有效的MP3文件");
				return false;
			}
			if (knownTotalFrames > 0) totalFrames = knownTotalFrames;
			else {
				int64 frames = static_cast<int64>(pending.Num()) / channels;
				while (DecodeNextFrame()) frames += pending.Num() / channels;
				totalFrames = frames;
			}
			Restart();
			return totalFrames > 0;
		}
		virtual int32 Read(int16* out, int32 frames) override {
			int32 written = 0;
			while (written < frames) {
				if (pendingPos >= pending.Num() && !DecodeNextFrame()) break;
				const int32 count = FMath::Min(frames - written, (pending.Num() - pendingPos) / channels);
				FMemory::Memcpy(out + written * channels, pending.GetData() + pendingPos, static_cast<SIZE_T>(count) * channels * 2);
				pendingPos += count * channels;
				written += count;
			}
			return written;
		}
		virtual bool Seek(int64 frame) override {
			Restart();
			int64 skip = FMath::Clamp<int64>(frame, 0, totalFrames);
			while (skip > 0) {
				if (pendingPos >= pending.Num() && !DecodeNextFrame()) break;
				const int64 available = (pending.Num() - pendingPos) / channels;
				const int64 take = FMath::Min(skip, available);
				pendingPos += static_cast<int32>(take) * channels;
				skip -= take;
			}
			return true;
		}
	private:
		void Restart() {
			decoder.Reset();
			offset = dataStart;
			pending.Reset();
			pendingPos = 0;
		}
		// 解下一个有效帧放进pending，后面没有帧了返回false。
		bool DecodeNextFrame() {
			const TArray<uint8>& file = *bytes;
			while (offset < file.Num()) {
				FMP3Decoder::FFrameInfo info;
				const int decoded = decoder.Decode(&info, frameBuffer.GetData(), kMp3MaxSamplesPerFrame * static_cast<int>(sizeof(float)),
					file.GetData() + offset, file.Num() - offset);
				if (decoded < 0 || info.NumFrameBytes <= 0) return false; // 出错或者后面没有帧了
				offset += info.NumFrameBytes;
				if (decoded == 0) continue; // 跳过的垃圾数据/标签
				if (channels == 0) {
					channels = info.NumChannels;
					sampleRate = info.SampleRate;
				}
				if (info.NumChannels != channels || info.SampleRate != sampleRate) continue; // 中途变格式的帧不要
				const int32 count = decoded * info.NumChannels;
				pending.SetNumUninitialized(count);
				for (int32 i = 0; i < count; i++) {
					pending[i] = static_cast<int16>(FMath::Clamp(FMath::RoundToInt(frameBuffer[i] * 32767.f), -32768, 32767));
				}
				pendingPos = 0;
				return true;
			}
			return false;
		}

		FMP3Decoder decoder;
		TArray<float> frameBuffer;
		TArray<int16> pending;
		int32 pendingPos = 0;
		int32 dataStart = 0;
		int32 offset = 0;
	};
#endif
}

using namespace ForeverAudioStreamDetail;

FForeverAudioStreamPtr FForeverAudioStream::Open(FForeverAudioBytes bytes, const FString& extension, int64 knownTotalFrames, FString& error)
{
	if (!bytes || bytes->Num() == 0) {
		error = TEXT("文件是空的");
		return nullptr;
	}
	const FString lower = extension.ToLower();
	FForeverAudioStreamPtr stream;
	bool ok = false;
	if (lower == TEXT("wav")) {
		TSharedPtr<FWavStream, ESPMode::ThreadSafe> wav = MakeShared<FWavStream, ESPMode::ThreadSafe>();
		ok = wav->Init(bytes, error);
		stream = wav;
	}
	else if (lower == TEXT("ogg")) {
		TSharedPtr<FOggStream, ESPMode::ThreadSafe> ogg = MakeShared<FOggStream, ESPMode::ThreadSafe>();
		ok = ogg->Init(bytes, error);
		stream = ogg;
	}
	else if (lower == TEXT("mp3")) {
#if WITH_DR_LIBS_MP3
		TSharedPtr<FMp3Stream, ESPMode::ThreadSafe> mp3 = MakeShared<FMp3Stream, ESPMode::ThreadSafe>();
		ok = mp3->Init(bytes, knownTotalFrames, error);
		stream = mp3;
#else
		error = TEXT("这个平台的引擎不带MP3解码");
#endif
	}
	else error = TEXT("只支持.wav/.ogg/.mp3");
	if (!ok) return nullptr;
	if (stream->channels < 1 || stream->channels > 2 || stream->sampleRate <= 0 || stream->totalFrames <= 0) {
		error = FString::Printf(TEXT("只支持单声道/立体声(这个文件%d声道、%dHz)"), stream->channels, stream->sampleRate);
		return nullptr;
	}
	return stream;
}
