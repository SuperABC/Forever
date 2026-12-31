#include "ForeverPerfRecorder.h"

#include "RHIStats.h"
#include "Misc/FileHelper.h"

DEFINE_LOG_CATEGORY_STATIC(LogForeverPerf, Log, All);

namespace {
	// 慢帧阈值(ms)：低于30fps。
	constexpr float kSlowFrameMs = 33.3f;

	enum EUnit : int32 { UnitGame, UnitRender, UnitRHI, UnitGPU, UnitCount };
	const TCHAR* const kUnitNames[UnitCount] = { TEXT("game"), TEXT("render"), TEXT("rhi"), TEXT("gpu") };

	double PercentileOf(const TArray<float>& Sorted, double P)
	{
		return Sorted.Num() == 0 ? 0.0 : static_cast<double>(Sorted[FMath::Min(Sorted.Num() - 1, static_cast<int32>(Sorted.Num() * P))]);
	}
}

void FForeverPerfRecorder::Begin()
{
	Samples.Reset();
	bActive = true;
}

void FForeverPerfRecorder::ProcessFrame(const FFrameData& FrameData)
{
	if (!bActive) return;
	FSample& S = Samples.AddDefaulted_GetRef();
	S.Frame = static_cast<float>(FrameData.TrueDeltaSeconds * 1000.0);
	S.Game = static_cast<float>(FrameData.GameThreadTimeSeconds * 1000.0);
	S.Render = static_cast<float>(FrameData.RenderThreadTimeSeconds * 1000.0);
	S.RHI = static_cast<float>(FrameData.RHIThreadTimeSeconds * 1000.0);
	S.GPU = static_cast<float>(FrameData.GPUTimeSeconds * 1000.0);
	S.DrawCalls = GNumDrawCallsRHI[0];
	S.Primitives = GNumPrimitivesDrawnRHI[0];
	S.FlushAsyncLoadingMs = static_cast<float>(FrameData.FlushAsyncLoadingTime * 1000.0);
	S.SyncLoads = FrameData.SyncLoadCount;
	S.AsyncPackages = FrameData.NumAsyncPackages;
	S.bHitch = FrameData.HitchStatus != EFrameHitchType::NoHitch;
}

bool FForeverPerfRecorder::SaveCsv(const FString& Path) const
{
	FString Text = TEXT("frame_ms,game_ms,render_ms,rhi_ms,gpu_ms,draw_calls,primitives,flush_ms,sync_loads,async_packages,hitch\n");
	Text.Reserve(Samples.Num() * 64);
	for (const FSample& S : Samples) {
		Text += FString::Printf(TEXT("%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%.3f,%u,%d,%d\n"), S.Frame, S.Game, S.Render, S.RHI, S.GPU, S.DrawCalls, S.Primitives,
			S.FlushAsyncLoadingMs, S.SyncLoads, S.AsyncPackages, S.bHitch ? 1 : 0);
	}
	return FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

int32 FForeverPerfRecorder::Report(const FString& Prefix, FMetricFunc Metric)
{
	bActive = false;
	const int32 N = Samples.Num();
	Metric(Prefix + TEXT(".units.frames"), N, FString());
	if (N == 0) return 0;

	// 真实帧间隔的分布，和抖动：相邻两帧间隔之差的平均值、比中位数慢一半以上/一倍以上的帧数(平时15ms突然一帧50ms这种)。
	{
		TArray<float> Frames;
		Frames.Reserve(N);
		double Sum = 0, Jitter = 0;
		for (int32 I = 0; I < N; I++) {
			Frames.Add(Samples[I].Frame);
			Sum += Samples[I].Frame;
			if (I > 0) Jitter += FMath::Abs(Samples[I].Frame - Samples[I - 1].Frame);
		}
		Frames.Sort();
		const double Median = PercentileOf(Frames, 0.50);
		int32 Over150 = 0, Over200 = 0;
		for (float V : Frames) { if (V > Median * 1.5) Over150++; if (V > Median * 2.0) Over200++; }
		const FString Base = Prefix + TEXT(".frame");
		Metric(Base + TEXT(".avg"), Sum / N, TEXT("ms"));
		Metric(Base + TEXT(".p50"), Median, TEXT("ms"));
		Metric(Base + TEXT(".p95"), PercentileOf(Frames, 0.95), TEXT("ms"));
		Metric(Base + TEXT(".p99"), PercentileOf(Frames, 0.99), TEXT("ms"));
		Metric(Base + TEXT(".max"), Frames.Last(), TEXT("ms"));
		Metric(Base + TEXT(".jitter_avg"), N > 1 ? Jitter / (N - 1) : 0.0, TEXT("ms"));
		Metric(Base + TEXT(".over_1p5x_median"), Over150, FString());
		Metric(Base + TEXT(".over_2x_median"), Over200, FString());
	}

	// 每个单元的耗时分布。
	TArray<float> PerUnit[UnitCount];
	for (TArray<float>& A : PerUnit) A.Reserve(N);
	for (const FSample& S : Samples) {
		PerUnit[UnitGame].Add(S.Game);
		PerUnit[UnitRender].Add(S.Render);
		PerUnit[UnitRHI].Add(S.RHI);
		PerUnit[UnitGPU].Add(S.GPU);
	}
	double Avg[UnitCount] = {}, P95[UnitCount] = {};
	for (int32 U = 0; U < UnitCount; U++) {
		TArray<float>& A = PerUnit[U];
		double Sum = 0;
		for (float V : A) Sum += V;
		A.Sort();
		Avg[U] = Sum / N;
		P95[U] = PercentileOf(A, 0.95);
		const FString Base = Prefix + TEXT(".") + kUnitNames[U];
		Metric(Base + TEXT(".avg"), Avg[U], TEXT("ms"));
		Metric(Base + TEXT(".p50"), PercentileOf(A, 0.50), TEXT("ms"));
		Metric(Base + TEXT(".p95"), P95[U], TEXT("ms"));
		Metric(Base + TEXT(".p99"), PercentileOf(A, 0.99), TEXT("ms"));
		Metric(Base + TEXT(".max"), A.Last(), TEXT("ms"));
	}
	const bool bGpuMeasured = PerUnit[UnitGPU].Last() > 0.f;
	Metric(Prefix + TEXT(".gpu.available"), bGpuMeasured ? 1 : 0, FString());

	// 瓶颈：每帧四个单元里最忙的那个(stat unit 的看法)。全部帧的占比，和慢帧(低于30fps)里各单元当瓶颈的帧数。
	int32 Bound[UnitCount] = {}, SlowBound[UnitCount] = {};
	int32 Slow = 0, Hitches = 0, WorstIndex = 0;
	double DrawSum = 0, PrimSum = 0, FlushSum = 0;
	int32 DrawMax = 0, PrimMax = 0, AsyncPeak = 0;
	float FlushMax = 0.f;
	uint32 SyncLoads = 0;
	for (int32 I = 0; I < N; I++) {
		const FSample& S = Samples[I];
		const float Values[UnitCount] = { S.Game, S.Render, S.RHI, S.GPU };
		int32 Top = 0;
		for (int32 U = 1; U < UnitCount; U++) if (Values[U] > Values[Top]) Top = U;
		Bound[Top]++;
		if (S.Frame > kSlowFrameMs) { Slow++; SlowBound[Top]++; }
		if (S.bHitch) Hitches++;
		if (S.Frame > Samples[WorstIndex].Frame) WorstIndex = I;
		DrawSum += S.DrawCalls; DrawMax = FMath::Max(DrawMax, S.DrawCalls);
		PrimSum += S.Primitives; PrimMax = FMath::Max(PrimMax, S.Primitives);
		FlushSum += S.FlushAsyncLoadingMs; FlushMax = FMath::Max(FlushMax, S.FlushAsyncLoadingMs);
		SyncLoads += S.SyncLoads;
		AsyncPeak = FMath::Max(AsyncPeak, S.AsyncPackages);
	}
	for (int32 U = 0; U < UnitCount; U++) {
		Metric(Prefix + TEXT(".bound.") + kUnitNames[U], 100.0 * Bound[U] / N, TEXT("%"));
		Metric(Prefix + TEXT(".slow.bound.") + kUnitNames[U], SlowBound[U], FString());
	}
	Metric(Prefix + TEXT(".slow.frames"), Slow, FString());
	Metric(Prefix + TEXT(".hitches"), Hitches, FString());

	// 最慢那一帧的分解：帧慢了到底卡在哪个单元。
	const FSample& W = Samples[WorstIndex];
	Metric(Prefix + TEXT(".worst.frame"), W.Frame, TEXT("ms"));
	Metric(Prefix + TEXT(".worst.game"), W.Game, TEXT("ms"));
	Metric(Prefix + TEXT(".worst.render"), W.Render, TEXT("ms"));
	Metric(Prefix + TEXT(".worst.rhi"), W.RHI, TEXT("ms"));
	Metric(Prefix + TEXT(".worst.gpu"), W.GPU, TEXT("ms"));
	Metric(Prefix + TEXT(".worst.draw_calls"), W.DrawCalls, FString());
	Metric(Prefix + TEXT(".worst.flush_async_loading"), W.FlushAsyncLoadingMs, TEXT("ms"));

	Metric(Prefix + TEXT(".draw_calls.avg"), DrawSum / N, FString());
	Metric(Prefix + TEXT(".draw_calls.max"), DrawMax, FString());
	Metric(Prefix + TEXT(".primitives.avg"), PrimSum / N, FString());
	Metric(Prefix + TEXT(".primitives.max"), PrimMax, FString());
	Metric(Prefix + TEXT(".loading.flush_total"), FlushSum, TEXT("ms"));
	Metric(Prefix + TEXT(".loading.flush_max"), FlushMax, TEXT("ms"));
	Metric(Prefix + TEXT(".loading.sync_loads"), SyncLoads, FString());
	Metric(Prefix + TEXT(".loading.async_packages_peak"), AsyncPeak, FString());

	UE_LOG(LogForeverPerf, Display, TEXT("%s: %d frames, avg game %.1f render %.1f rhi %.1f gpu %.1f ms (p95 %.1f/%.1f/%.1f/%.1f), bound game %.0f%% render %.0f%% rhi %.0f%% gpu %.0f%%, "
		"%d slow frames, worst %.1fms (game %.1f render %.1f rhi %.1f gpu %.1f), draw calls avg %.0f max %d"),
		*Prefix, N, Avg[UnitGame], Avg[UnitRender], Avg[UnitRHI], Avg[UnitGPU], P95[UnitGame], P95[UnitRender], P95[UnitRHI], P95[UnitGPU],
		100.0 * Bound[UnitGame] / N, 100.0 * Bound[UnitRender] / N, 100.0 * Bound[UnitRHI] / N, 100.0 * Bound[UnitGPU] / N,
		Slow, W.Frame, W.Game, W.Render, W.RHI, W.GPU, DrawSum / N, DrawMax);
	return N;
}
