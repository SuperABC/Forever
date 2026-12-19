#pragma once

#include "CoreMinimal.h"
#include "ChartCreation.h"

// 带画面套件的逐帧性能记录(相当于 stat unit + stat rhi 的一部分)：挂成引擎的 IPerformanceDataConsumer，
// 引擎每帧在 UEngine::TickPerformanceMonitoring 里把 FFrameData(游戏线程/渲染线程/RHI线程/GPU 各自耗时、异步加载)交过来，
// 这里再补上 draw call/图元数。只在 Begin()~Report() 之间记录，其它时候收到的帧丢掉。
// -nullrhi 下渲染相关的值全是0，Report 会把 gpu.available 记成0。
class FForeverPerfRecorder : public IPerformanceDataConsumer
{
public:
	using FMetricFunc = TFunctionRef<void(const FString& Name, double Value, const FString& Unit)>;

	// 清空并开始记录。
	void Begin();
	// 停止记录，把统计写成 <Prefix>.<项> 指标，并打一行日志汇总。返回记录到的帧数。
	int32 Report(const FString& Prefix, FMetricFunc Metric);
	int32 Num() const { return Samples.Num(); }
	bool IsActive() const { return bActive; }
	// 把记录到的逐帧数据写成csv(每帧一行：frame,game,render,rhi,gpu(ms),draw_calls,primitives,flush_ms,sync_loads,async_packages,hitch)，看抖动和尖峰用。
	bool SaveCsv(const FString& Path) const;

	virtual void StartCharting() override {}
	virtual void ProcessFrame(const FFrameData& FrameData) override;
	virtual void StopCharting() override {}

private:
	// 一帧的各段耗时(ms)。Frame 是真实帧间隔(含空闲)，其余四段是各单元自己的忙碌时间，可以重叠，不能相加。
	struct FSample {
		float Frame = 0.f, Game = 0.f, Render = 0.f, RHI = 0.f, GPU = 0.f;
		int32 DrawCalls = 0, Primitives = 0;
		float FlushAsyncLoadingMs = 0.f;
		uint32 SyncLoads = 0;
		int32 AsyncPackages = 0;
		bool bHitch = false;
	};

	bool bActive = false;
	TArray<FSample> Samples;
};
