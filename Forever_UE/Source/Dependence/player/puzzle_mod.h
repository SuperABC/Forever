#pragma once

#include "common/mod.h"
#include "player/canvas.h"
#include "common/handle.h"
#include "common/json.h"

#include <string>


// 设计见puzzle_mod.md。Canvas由UE侧宿主创建并定好尺寸,Init只接收已就绪的Canvas*。
class PuzzleMod {
public:
	PuzzleMod() = default;
	virtual ~PuzzleMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 创建后由工厂调用一次的初始化钩子；需要填公开字段的mod重写它，不在构造函数里赋值。
	virtual void SetProperty() {}
	// 剧情脚本start_puzzle的param动态启动参数,Init之前调一次,默认忽略;不同于config.json的静态args,不进存档,见puzzle_mod.md。
	virtual void SetParam(const std::string& param) {}

	// 小游戏开始时调用一次;canvas已定好尺寸,按GetWidth()/GetHeight()布局初始状态,不持有所有权。
	virtual void Init(Canvas* canvas, RequestHandle* request) = 0;

	// 每帧调用:读取canvas里宿主注入的键鼠事件、推进逻辑、画到canvas上;ms为距上一帧毫秒数。
	// 返回nullptr继续;非空=这局结束,指针是结果(root必须是object),由实例自己持有,Core只读不改不释放。
	virtual JsonValue* Loop(Canvas* canvas, int ms, RequestHandle* request) = 0;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
