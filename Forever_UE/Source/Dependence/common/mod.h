#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <utility>
#include "common/random.h"
#include "common/utility.h"


// mod单元测试的print回调：裸函数指针，函数体在宿主(测试程序)一侧，跨DLL安全(不传std::string/std容器)。
typedef void (*TestPrintFn)(const char* line);

// 通用身份检查：type非空、name非空(不检查type/id的格式——mod id可以是任意字符串)。conceptName只用来拼输出信息。
// 每个mod都带这一条，深度测试各自覆盖在UnitTest里。
// 通过返回true；失败时用print输出原因并返回false。
bool CheckModIdentity(const char* conceptName, const char* type, const char* name, TestPrintFn print);

// 每个XxxMod基类声明了纯虚 virtual bool UnitTest(TestPrintFn print) = 0;。
// 没有深度测试的mod在类体里写这一行，得到通用身份检查；有深度测试的mod自己实现UnitTest。
#define FOREVER_MOD_GENERIC_UNIT_TEST(conceptName) \
	virtual bool UnitTest(TestPrintFn print) override { return CheckModIdentity(conceptName, GetType(), GetName(), print); }


// 存档时mod写自己私有数据、读档时读回来用的接口——宿主(Core)实现、mod调用。所有方法都是
// virtual：mod DLL里调用时实际执行的是宿主编译的那份代码，存储容器的分配/释放始终在宿主一侧，
// 不跨DLL释放内存(CONVENTIONS.md §4)。键值式：在当前对象里按key写/读一个值，BeginObject/
// BeginArray进入嵌套层级，EndObject/EndArray退出。数组里的元素用空key写、按下标读。
// 详见mod.md。
class StateWriter {
public:
	virtual ~StateWriter() = default;

	virtual void SetInt(const char* key, int64_t value) = 0;
	virtual void SetDouble(const char* key, double value) = 0;
	virtual void SetBool(const char* key, bool value) = 0;
	virtual void SetString(const char* key, const char* value) = 0;
	// 任意二进制数据(宿主内部按base64之类的方式保存)，size是字节数。
	virtual void SetBytes(const char* key, const void* data, int64_t size) = 0;

	// 在当前层级下新建一个子对象/子数组并进入它；数组里的元素key传空串("")或nullptr。
	virtual void BeginObject(const char* key) = 0;
	virtual void EndObject() = 0;
	virtual void BeginArray(const char* key) = 0;
	virtual void EndArray() = 0;
};

class StateReader {
public:
	virtual ~StateReader() = default;

	// 这份数据保存时mod声明的GetStateVersion()——mod据此判断要不要按旧格式读、怎么迁移。
	virtual int GetSavedVersion() const = 0;

	virtual bool Has(const char* key) const = 0;
	virtual int64_t GetInt(const char* key, int64_t fallback = 0) const = 0;
	virtual double GetDouble(const char* key, double fallback = 0.0) const = 0;
	virtual bool GetBool(const char* key, bool fallback = false) const = 0;
	// 返回的指针指向宿主内存，只在下一次调用这个Reader之前有效，mod要自己拷贝。key不存在时返回fallback。
	virtual const char* GetString(const char* key, const char* fallback = "") const = 0;
	// 返回字节数，数据写入out(容量outCapacity字节，超出部分截断)；outCapacity传0可以只查大小。
	virtual int64_t GetBytes(const char* key, void* out, int64_t outCapacity) const = 0;

	// 进入子对象/子数组，key不存在或类型不对返回false(不进入)。数组用GetArraySize取长度，
	// 用EnterArrayElement(index)进入第index个元素(元素本身是对象时)，或者用下面按下标读的方法读标量。
	virtual bool EnterObject(const char* key) = 0;
	virtual void ExitObject() = 0;
	virtual bool EnterArray(const char* key) = 0;
	virtual void ExitArray() = 0;
	virtual int GetArraySize() const = 0;
	virtual bool EnterArrayElement(int index) = 0;
	virtual int64_t GetIntAt(int index, int64_t fallback = 0) const = 0;
	virtual double GetDoubleAt(int index, double fallback = 0.0) const = 0;
	virtual const char* GetStringAt(int index, const char* fallback = "") const = 0;
};


// mod参数串的统一解析器。config.json里 "<concept>_mods" 的条目写成 "id --key value --flag --key=value"，
// 工厂把"id"之后的参数串原样交给mod的creator；mod在构造函数里 `ModArgs args(argString);` 然后按key取值。
// 语法、取值规则、为什么不会越界传递见mod.md。
class ModArgs {
public:
	ModArgs() = default;
	explicit ModArgs(const std::string& args);

	// key不带"--"。同一个key出现多次取最后一次。
	bool Has(const std::string& key) const;

	// 取不到(没写)返回def。写了但没有值("--flag")：GetString返回""，GetBool返回true，数字类返回def。
	std::string GetString(const std::string& key, const std::string& def = "") const;
	// 数字必须整个值都能解析，否则当没写(返回def)；带min/max的重载会把结果夹到[min,max]。
	int GetInt(const std::string& key, int def) const;
	int GetInt(const std::string& key, int def, int minValue, int maxValue) const;
	float GetFloat(const std::string& key, float def) const;
	float GetFloat(const std::string& key, float def, float minValue, float maxValue) const;
	double GetDouble(const std::string& key, double def) const;
	// false/0/no/off(大小写不敏感)是false；没有值或其它值是true；没写返回def。
	bool GetBool(const std::string& key, bool def = false) const;
	// 逗号分隔的列表("--script a,b")：按逗号切开、去掉每项首尾空白、丢掉空项；没写或没有值返回空表。
	std::vector<std::string> GetList(const std::string& key) const;

	// 没挂在任何--key后面的散装参数(出现在第一个--key之前的部分)，按空白切分。
	const std::vector<std::string>& Positionals() const { return positionals; }
	// 出现过的key(按首次出现顺序，不带"--")。
	std::vector<std::string> Keys() const;

	// 返回args里去掉"--key ..."(含它的值)之后的参数串，其余部分按单个空格重新拼接；
	// found/value给出被去掉的那一项的值(没找到则found=false，返回原串不动)。Core用它从参数串里剥离--seed。
	static std::string Remove(const std::string& args, const std::string& key, bool& found, std::string& value);

private:
	struct Option {
		std::string key;
		std::string value;
		bool hasValue = false;
	};
	std::vector<Option> options;
	std::vector<std::string> positionals;

	const Option* Find(const std::string& key) const;
};


// 宿主和mod dll之间的导出符号约定，设计见mod.md。
// 每个concept三个导出函数：Get(返回本dll提供的mod id列表)、Register(把creator/deleter注册进宿主的Factory)、Finish(注册收尾)。
struct ModConceptDescriptor {
	const char* conceptKey;        // "Terrains"这种复数名，也是配置界面按钮的名字
	const char* getModSymbol;      // void* GetModTerrains()，返回static std::vector<std::string>*
	const char* registerModSymbol; // void RegisterModTerrains(TerrainFactory*)
	const char* finishModSymbol;   // void FinishModTerrains(TerrainFactory*)
};

// 全部23个concept，顺序即配置界面Mod screen按钮的显示顺序(人为分组，不是字母序)。
const std::vector<ModConceptDescriptor>& GetModConceptDescriptors();
// 按conceptKey("Terrains")找，没有返回nullptr。
const ModConceptDescriptor* FindModConceptDescriptor(const std::string& conceptKey);

// 整个dll只有一份的导出符号，返回这个dll里每个mod id各自的依赖列表(std::vector<std::pair<modId, std::vector<depId>>>*)，
// 静态对象指针、调用方只读不释放；不在GetModConceptDescriptors表里(表的行是3个per-concept符号)。两种依赖，见mod.md"依赖的两种"：
// 存在依赖(GetModDependencies，必须导出)：缺了它，这个mod即使生成出来也是坏的(楼点名的房间/组件→空楼、
//   组织要生成的岗位→空壳组织、线路的车辆→没车跑)。配置界面标红、开局校验拦截、读档校验报错。
inline constexpr const char* kModDependenciesSymbol = "GetModDependencies";
// 消费依赖(GetModConsumptions，可选导出，格式同上)：缺了游戏照常运行，只是这个mod不会生成/没东西可用
//   (工坊只从点名它的房间里生成，汉堡工坊可以在A类或B类食品厂房间，不要求都在)。只在配置界面提示(标黄)，不校验。
inline constexpr const char* kModConsumptionsSymbol = "GetModConsumptions";

// ---- 宿主绑定 ----
// 每个mod dll静态链接各自一份Dependence，随机流的host、debugf的输出函数在dll里都是它自己的那份。
// 宿主加载dll后通过dll导出的BindModHost把自己的交过去：GetRandom才受种子控制，debugf才进宿主的日志。
struct ModHostBinding {
	RandomHost* random = nullptr;  // 见common/random.h
	DebugSink debugSink = nullptr; // 见common/utility.h的debugf；nullptr=dll用默认的(写标准错误)
};
// 调用方所在模块当前的host和输出函数，宿主加载mod dll后把它传给BindModHost。
inline ModHostBinding CurrentModHostBinding() { return { GetRandomHost(), GetDebugSink() }; }

// ---- Dependence版本 ----
// Dependence的二进制接口版本。**Dependence有任何改动(头文件、mod.h、实现)都把它+1**：mod dll静态链接了编译那一刻的
// Dependence，宿主只加载版本和自己一致的dll，不一致说明mod是拿旧(或新)的Dependence编的，虚表/结构体布局可能对不上，
// 跨dll调用会读越界或崩溃。版本号编进mod dll(FOREVER_MOD_BIND_HOST导出GetDependenceVersion)，见mod.md"Dependence版本"。
#define FOREVER_DEPENDENCE_VERSION 14

// mod dll导出的int GetDependenceVersion()：返回编这个dll时的FOREVER_DEPENDENCE_VERSION。没导出(这个机制之前编的dll)按0算。
inline constexpr const char* kDependenceVersionSymbol = "GetDependenceVersion";
using GetDependenceVersionFunc = int (*)();

// 每个mod dll的入口cpp写一行 FOREVER_MOD_BIND_HOST 即可：导出BindModHost和GetDependenceVersion。
#define FOREVER_MOD_BIND_HOST \
	extern "C" __declspec(dllexport) void BindModHost(const ModHostBinding* binding) { \
		if (!binding) return; \
		if (binding->random) SetRandomHost(binding->random); \
		SetDebugSink(binding->debugSink); \
	} \
	extern "C" __declspec(dllexport) int GetDependenceVersion() { return FOREVER_DEPENDENCE_VERSION; }

inline constexpr const char* kBindModHostSymbol = "BindModHost";

// concept名 -> config.json里的key："Terrains"->"terrain_mods"，"Parties"->"party_mods"(ies结尾改y，其余去掉末尾的s，再转小写)。
std::string ModConceptJsonKey(const std::string& conceptKey);

// 不加载、不执行，只读文件判断一个dll是不是mod dll(解析PE的导出表/导入表)，见mod.md"探测"。
// 扫描目录找mod时先用它筛：只有isMod且不是isDebug的dll才值得LoadLibrary，无关dll的代码一行都不会被执行。
struct ModDllProbe {
	bool readable = false; // 是能解析的64位PE文件(读不了/不是PE/32位都是false)
	bool isMod = false;    // 导出了至少一个GetMod<Concepts>符号
	bool isDebug = false;  // 导入了调试版CRT(MSVCP140D/VCRUNTIME140D/ucrtbased...)：std::string布局和Release不兼容，不能加载
};
ModDllProbe ProbeModDll(const std::string& path);
