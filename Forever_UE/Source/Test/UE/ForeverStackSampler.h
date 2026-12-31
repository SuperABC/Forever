#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include <atomic>

class FRunnableThread;

// 游戏线程堆栈采样器(只在 Windows、命令行带 -ForeverTestSample 时用)：另起一个线程，每隔约2毫秒把游戏线程挂起、
// 取上下文、沿栈回溯出返回地址再恢复，采样结束后把地址解析成函数名，写成"函数 -> 包含次数/自身次数"和折叠调用栈两份文本。
// 用来回答"游戏线程一帧里时间花在哪个函数上"(Core 和 mod 的代码没有 UE 的统计作用域，stat/Insights 里只能看到一整块 Tick)。
// 回溯只用 RtlLookupFunctionEntry/RtlVirtualUnwind，挂起期间不分配内存、不进 dbghelp，所以被挂起的线程正好握着堆锁也不会死锁。
// 引擎没装调试符号时引擎里的帧只能解析到模块名(或最近的导出函数)，项目自己的模块(Forever、Core、Basic 等有 pdb)能解析到函数。
class FForeverStackSampler : public FRunnable
{
public:
	~FForeverStackSampler();

	// 开始采样游戏线程。已经在采样时先停掉上一段(丢弃数据)。
	void Start();
	// 停止采样并把结果写到 Path(函数统计)和 Path 去掉扩展名加 _folded.txt(折叠栈：a;b;c 次数)。返回采到的样本数。
	int32 StopAndDump(const FString& Path);
	bool IsRunning() const { return Thread != nullptr; }

	virtual uint32 Run() override;
	virtual void Stop() override { bStop = true; }

private:
	static constexpr int32 kMaxDepth = 64;

	FRunnableThread* Thread = nullptr;
	std::atomic<bool> bStop{ false };
	uint32 TargetThreadId = 0;
	// 样本连续存放：[深度N, 叶子地址, ..., 根地址] 重复。
	TArray<uint64> Buffer;
	int32 NumSamples = 0;
};
