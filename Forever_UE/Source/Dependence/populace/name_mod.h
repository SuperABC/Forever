#pragma once

#include "common/mod.h"

#include <string>
#include <functional>


// 设计见name_mod.md。结果必须通过setResult回调传出,不能按值返回std::string(跨DLL安全)。
class NameMod {
public:
	NameMod() = default;
	virtual ~NameMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 创建后由工厂调用一次的初始化钩子；需要填公开字段的mod重写它，不在构造函数里赋值。
	virtual void SetProperty() {}
	// 从完整姓名截取"姓"(新生儿继承父亲的姓用);失败(如空字符串)时不调用setResult。
	virtual void GetSurname(const std::string& fullName,
		const std::function<void(const std::string&)>& setResult) const = 0;

	// 全随机生成姓名;allowMale/allowFemale/allowNeutral是独立开关(可混合多个词库),
	// 都为false时由实现兜底;失败(词库为空)时不调用setResult。
	virtual void GenerateName(bool allowMale, bool allowFemale, bool allowNeutral,
		const std::function<void(const std::string&)>& setResult) const = 0;

	// 给定姓只生成名。
	virtual void GenerateName(const std::string& surname,
		bool allowMale, bool allowFemale, bool allowNeutral,
		const std::function<void(const std::string&)>& setResult) const = 0;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
