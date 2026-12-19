#include "ForeverStackSampler.h"

#include "HAL/PlatformProcess.h"
#include "HAL/PlatformStackWalk.h"
#include "HAL/RunnableThread.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace {
#if PLATFORM_WINDOWS
	// 挂起目标线程后沿栈回溯。不能有需要析构的局部对象(用了SEH)，也不能分配内存。返回帧数。
	int32 CaptureSuspendedStack(void* ThreadHandle, uint64* OutFrames, int32 MaxDepth)
	{
		int32 Depth = 0;
		if (::SuspendThread(static_cast<HANDLE>(ThreadHandle)) == static_cast<DWORD>(-1)) return 0;
		__try {
			CONTEXT Context;
			Context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
			if (::GetThreadContext(static_cast<HANDLE>(ThreadHandle), &Context)) {
				while (Depth < MaxDepth && Context.Rip != 0) {
					OutFrames[Depth++] = Context.Rip;
					DWORD64 ImageBase = 0;
					PRUNTIME_FUNCTION Function = ::RtlLookupFunctionEntry(Context.Rip, &ImageBase, nullptr);
					if (!Function) {
						// 叶子函数(没有展开信息)：返回地址就在栈顶。
						if (Context.Rsp == 0) break;
						Context.Rip = *reinterpret_cast<DWORD64*>(Context.Rsp);
						Context.Rsp += 8;
					}
					else {
						void* HandlerData = nullptr;
						DWORD64 EstablisherFrame = 0;
						::RtlVirtualUnwind(UNW_FLAG_NHANDLER, ImageBase, Context.Rip, Function, &Context, &HandlerData, &EstablisherFrame, nullptr);
					}
				}
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER) {
		}
		::ResumeThread(static_cast<HANDLE>(ThreadHandle));
		return Depth;
	}
#endif
}

FForeverStackSampler::~FForeverStackSampler()
{
	if (Thread) {
		bStop = true;
		Thread->WaitForCompletion();
		delete Thread;
		Thread = nullptr;
	}
}

void FForeverStackSampler::Start()
{
#if PLATFORM_WINDOWS
	if (Thread) {
		bStop = true;
		Thread->WaitForCompletion();
		delete Thread;
		Thread = nullptr;
	}
	Buffer.Reset();
	Buffer.Reserve(4 * 1024 * 1024);
	NumSamples = 0;
	bStop = false;
	TargetThreadId = GGameThreadId;
	Thread = FRunnableThread::Create(this, TEXT("ForeverStackSampler"), 0, TPri_AboveNormal);
#endif
}

uint32 FForeverStackSampler::Run()
{
#if PLATFORM_WINDOWS
	HANDLE Handle = ::OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, 0, TargetThreadId);
	if (!Handle) return 1;
	uint64 Frames[kMaxDepth];
	while (!bStop) {
		const int32 Depth = CaptureSuspendedStack(Handle, Frames, kMaxDepth);
		if (Depth > 0 && Buffer.Num() + Depth + 1 <= Buffer.Max()) {
			// 预留的容量用完就不再记(不在采样线程里扩容大数组，也免得内存涨个没完)。
			Buffer.Add(static_cast<uint64>(Depth));
			Buffer.Append(Frames, Depth);
			NumSamples++;
		}
		FPlatformProcess::SleepNoStats(0.002f);
	}
	::CloseHandle(Handle);
#endif
	return 0;
}

int32 FForeverStackSampler::StopAndDump(const FString& Path)
{
	if (!Thread) return 0;
	bStop = true;
	Thread->WaitForCompletion();
	delete Thread;
	Thread = nullptr;

	// 地址 -> "模块!函数"。同一个函数里的不同地址合并成一个名字。
	TMap<uint64, int32> NameIndexOfAddress;
	TArray<FString> Names;
	TMap<FString, int32> IndexOfName;
	auto Resolve = [&](uint64 Address) -> int32 {
		if (const int32* Found = NameIndexOfAddress.Find(Address)) return *Found;
		FProgramCounterSymbolInfo Info;
		FPlatformStackWalk::ProgramCounterToSymbolInfo(Address, Info);
		FString Module = FPaths::GetBaseFilename(ANSI_TO_TCHAR(Info.ModuleName));
		FString Function = ANSI_TO_TCHAR(Info.FunctionName);
		if (Function.IsEmpty()) Function = TEXT("?");
		Function.ReplaceInline(TEXT(";"), TEXT(":"));
		Function.ReplaceInline(TEXT(" "), TEXT(""));
		const FString Name = Module + TEXT("!") + Function;
		int32 Index;
		if (const int32* Existing = IndexOfName.Find(Name)) Index = *Existing;
		else { Index = Names.Add(Name); IndexOfName.Add(Name, Index); }
		NameIndexOfAddress.Add(Address, Index);
		return Index;
	};

	TMap<int32, int32> Inclusive, Self;
	TMap<FString, int32> Folded;
	TArray<int32> Stack;
	TSet<int32> Seen;
	for (int32 Cursor = 0; Cursor < Buffer.Num();) {
		const int32 Depth = static_cast<int32>(Buffer[Cursor++]);
		Stack.Reset();
		Seen.Reset();
		for (int32 I = 0; I < Depth; I++) Stack.Add(Resolve(Buffer[Cursor + I]));
		Cursor += Depth;
		if (Stack.Num() == 0) continue;
		Self.FindOrAdd(Stack[0])++;
		FString Line;
		for (int32 I = Stack.Num() - 1; I >= 0; I--) {
			if (!Seen.Contains(Stack[I])) { Seen.Add(Stack[I]); Inclusive.FindOrAdd(Stack[I])++; }
			if (!Line.IsEmpty()) Line += TEXT(";");
			Line += Names[Stack[I]];
		}
		Folded.FindOrAdd(Line)++;
	}

	Inclusive.ValueSort([](int32 A, int32 B) { return A > B; });
	FString Text = FString::Printf(TEXT("samples %d\ninclusive\tself\tfunction\n"), NumSamples);
	for (const TPair<int32, int32>& Pair : Inclusive) {
		const int32* SelfCount = Self.Find(Pair.Key);
		Text += FString::Printf(TEXT("%d\t%d\t%s\n"), Pair.Value, SelfCount ? *SelfCount : 0, *Names[Pair.Key]);
	}
	FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	FString FoldedText;
	for (const TPair<FString, int32>& Pair : Folded) FoldedText += FString::Printf(TEXT("%s %d\n"), *Pair.Key, Pair.Value);
	FFileHelper::SaveStringToFile(FoldedText, *(FPaths::ChangeExtension(Path, TEXT("")) + TEXT("_folded.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Buffer.Empty();
	return NumSamples;
}
